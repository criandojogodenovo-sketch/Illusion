// editor-bridge/EditorBridge.cpp — a implementação da ponte (o contrato
// vive no EditorBridge.h).
//
// ILLUSION 1.0.0 (STAGE 1): a bridge existe para a UI Compose do editor
// falar com a engine SEM tocar no estado dela. Tudo o que este ficheiro
// faz é: (1) fila de comandos drenada no ponto seguro do frame; (2) JSON
// de estado publicado por troca de string; (3) blobs de miniaturas
// servidos por orçamento por frame; (4) operações de ficheiro DELEGADAS
// ao ProjectStorage (o mesmo caminho SAF/Fs do editor C++ — o scoped
// storage é respeitado por construção, e uma operação que falhou devolve
// false e a CAUSA — nunca um sucesso fingido).
//
// CAMADAS: esta bridge lê core/ (Scene, ComponentStore, ProjectStorage,
// TransformSystem), assets/ (ThumbIndex) e platform/ (EngineLog) — NÃO lê
// ui/ (a UI C++ são pares de camada, não estado) e NÃO desenha nada. O
// main.cpp instala o Host e chama frameTick 1× por frame; o
// StorageBridge.cpp expõe os 4 nativos JNI (a tabela jni_parity afere).
#include "editor-bridge/EditorBridge.h"
#include "editor-bridge/ComponentProps.h"   // 1.2.13: a tabela de reflexão
#include "editor-bridge/AnimationBridge.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <cstring>
#include <deque>
#include <iterator>
#include <map>
#include <mutex>
#include <strings.h>

#include "assets/ThumbIndex.h"
#include "assets/GltfAnim.h"   // 1.2.16: o attachGAnim do animAttachGm
#include "assets/GOwnFormats.h"   // 1.2.16: o readGAnim do .gm
#include "core/CameraUtil.h"    // 1.1.0: clearActiveCamera (detach de Câmara)
#include "core/ComponentStore.h"
#include "core/Json.h"
#include "core/Presets.h"      // 1.1.0: o catálogo nasce do PresetKind REAL
#include "ui/TerrainSculpt.h"   // fase/terreno T2: os params da escultura
#include "ui/UiRuntime.h"     // 1.2.11 (FASE 4): o espelho uiTree do Canva
#include "components/TerrainComp.h"   // fase/terreno T1: o heightmap
#include "core/Scene.h"
#include "core/TransformSystem.h"
#include "core/VoniSystem.h"   // Phase 1 Script: detach releases the live VM
#include "editor-bridge/ScriptBridge.h"
#include "platform/EngineLog.h"
#include "platform/FileApi.h"   // ILLUSION 1.0.0: o fsListPublic (o import)
#include "platform/StorageBridge.h"   // 1.2.10: safIoStatsText no probe
#include "platform/BootTrace.h"   // 1.2.28: os ATÓMICOS do boot passivo (o snapshot mínimo nasce no POLL)
#include "core/Parked.h"   // 1.2.28: os presets estacionados (fora do catálogo «Criar TIC»)
#include "physics/Shapes.h"    // 1.1.0: os defaults dos shapes do BodyComp
#include "render/Mesh.h"        // 1.2.4.3: drainMeshUploads (a vigia do «colar»)
#include "render/SceneScale.h"

// componentes lidos pelo inspector da bridge (os MESMOS campos do C++)
#include "components/AmbientEnvironment.h"
#include "components/AnimationPlayer.h"
#include "components/AudioPlayer.h"
#include "components/BodyComp.h"
#include "components/CameraComp.h"
#include "components/Collider.h"     // 1.2.6 (ADR-001): os colisores do TIC
#include "components/RopeComp.h"    // 1.2.8 (ADR-011): a corda do TIC
#include "components/WaterComp.h"     // 1.2.9 (ADR-006): a água do TIC
#include "components/VegetationComp.h" // 1.2.9 (ADR-006): a vegetação do TIC
#include "components/DialogComp.h"   // 1.2.12 (ADR-008): o diálogo do TIC
#include "components/NpcComp.h"      // 1.2.12 (ADR-008): o NPC do TIC
#include "components/HealthComp.h"   // 1.3.4 (a linha TPS): a vida
#include "components/Control.h"
#include "components/Environment.h"
#include "components/InputMap.h"       // 1.1.0: o attach e a leitura honesta
#include "components/Light.h"
#include "components/MeshRenderer.h"
#include "components/ParticleEmitter.h"
#include "components/ScriptComp.h"
#include "components/SkeletonComp.h"   // 1.1.0: leitura (import-created)
#include "components/TouchControls.h" // 1.1.0: attach com dependência
#include "components/Transform3D.h"
#include "components/UIRoot.h"
#include "components/WindTIC.h"

namespace vv {
namespace bridge {

namespace {

// o caminho de uma operação fs é o validRelPath do ProjectStorage (a
// MESMA regra que o editor C++ aplica — sem absolutos, sem '..')
bool validOpPathValidated(const std::string& rel) { return validRelPath(rel); }

// ---------------------------------------------------------------------------
// O estado interno da bridge. Tudo o que é partilhado entre a thread JNI e
// a thread da engine vive sob `mtx` — os críticos são curtos
// (deque/swap/copy de strings e maps pequenos).
// ---------------------------------------------------------------------------
struct Shared {
    std::mutex mtx;
    Host        host;
    bool        installed = false;
    bool        overlay   = false;   // o overlay Compose pediu os painéis C++ fora
    std::deque<std::string> queue;   // comandos JSON por executar
    // 1.2.4.4 — o ANEL dos últimos comandos (o dump do detector): 8 × 120
    // chars, escrito no enqueue sob o MESMO mutex curto; nunca cresce.
    std::deque<std::string> cmdRing;
    std::string snapshot;            // último JSON publicado ("" = nenhum)
    bool        snapshotDirty = true;
    f32         snapshotTimer = 0.0f;
    unsigned long long snapshotLineCount = 0;  // lineCount quando o tail foi lido
    std::vector<std::string> consoleTail;      // as últimas linhas (cache)
    std::vector<std::string> consoleTailIds;
    // blobs (miniaturas) — LRU pelo tick de uso
    std::map<std::string, std::vector<u8>> blobs;
    std::map<std::string, u64>             blobUse;
    std::deque<std::string>                thumbWanted;
    u64         useCounter = 0;
    // resultados assíncronos de fs (anel de 8, correlacionados por reqId)
    std::vector<Json> fsResults;
    // Ecos de attach separados de fs: operações de assets não os expulsam.
    std::deque<Json> attachResults;
    animation::State animationState;
    std::deque<Json> animationResults;
    // 1.1.0 — o DIRTY da cena (o «*» do título): mutação por comando OU
    // arrasto do gizmo (o transform do selecionado mudou sem comando da
    // bridge — o gizmo corre NA engine pelos toques injetados). O save bem
    // sucedido APAGA; o load de cena renasce limpo (install() repõe)
    bool        dirty = false;
    bool        lastSaveOk = false;   // o último saveScene (o resultado volta no snapshot)
    // o eco do transform do selecionado (deteção do arrasto do gizmo)
    bool        haveSelEcho = false;
    u32         selEchoHandle = 0;
    f32         selEcho[9] = {};
    // 1.2.0 — o RECT DO VIEWPORT COMPOSE publicado pela UI (px, superfície
    // da engine). O modelo de medida AUTORITÁRIO do espaço de trabalho:
    // a UI é quem SABE onde está o buraco (a engine desenhava o 3D no rect
    // LEGADO do editor C++ e o dono via uma cena recortada atrás dos
    // painéis — a regressão de landscape da 1.1.0). valid=false = a UI
    // nunca publicou (fallback panelsRect) OU publicou lixo (o pin aferra).
    bool        viewportValid = false;
    f32         viewport[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // x, y, w, h
    // 1.2.29 — o RECT DA JANELA DE PLAY publicado pela UI Compose (px,
    // coords da superfície) ENQUANTO o Play corre em janela sobreposta ao
    // editor. O canal é PRÓPRIO (o viewportRect do editor continua vivo
    // por baixo — os DOIS rects existem ao mesmo tempo, cada um no seu
    // comando). valid=false = sem janela publicada: o main segue no Play
    // clássico de ecrã inteiro (o harness c33_virtual e a UI C++ nunca
    // publicam — o comportamento deles é o de sempre byte a byte).
    bool        playWindowValid = false;
    f32         playWindow[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // x, y, w, h
    // 1.3.7 (AUDITORIA-UI §4-C1) — o PREVIEW do Canva: o PNG base64 do
    // último render (o comando uiPreview pede à engine; o snapshot publica
    // {v, png} SÓ quando a versão AVANÇA — o png viaja UMA vez por mudança,
    // a UI cacheia por v). b64 vazio = sem preview (árvore vazia honesta).
    std::string uiPreviewB64;
    u32         uiPreviewVersion = 0;
    u32         uiPreviewSent    = 0;   // a versão do ÚLTIMO png publicado
    // 1.2.4.3 — a JANELA DE PERF (o perfil do «colar» do dono no C33):
    // acumula entre publishes (100 ms): o dt de CADA frameTick em ms (o
    // último/a média/o máx — o frame do MOTOR), os uploads de geometria
    // drenados de drainMeshUploads() (o frame ANTERIOR ao tick desenha
    // depois — a janela apanha-o no tick seguinte) e a fila (comandos
    // drenados + o pico de backlog no drain). Zera a cada publish.
    u32         perfFrames = 0;
    f32         perfMsLast = 0.0f, perfMsSum = 0.0f, perfMsMax = 0.0f;
    u32         perfUploads = 0, perfQueueDrained = 0, perfQueueMax = 0;
    // o tick TOTAL (nunca zera — o Kotlin afere o MOTOR PARADO: um tick que
    // não avança com a bridge viva é o loop morto; o frames da janela
    // congelava com os últimos valores e nunca dizia nada)
    u64         perfTotalTicks = 0;
};

// 1.2.0 — o piso do rect publicado (um rect menor que Isto não é um
// viewport, é ruído de layout — o clamp devolve invalid e a engine segue
// o fallback; px CRUS, sem densidade: o rect já chega em px da superfície)
constexpr f32 kViewportMinPx = 8.0f;

Shared g;

// {index,generation} empacota num u64; a fronteira JSON usa texto decimal.
u64 handleRaw(const Handle& h) {
    return (static_cast<u64>(h.generation) << 32) | h.index;
}
Handle handleFromRaw(u64 v) {
    Handle h;
    h.index = static_cast<u32>(v & 0xFFFFFFFFull);
    h.generation = static_cast<u32>(v >> 32);
    return h;
}

// helpers JSON ---------------------------------------------------------------
Json jnum(double v) { Json j; j.type = Json::Type::Number; j.number = v; return j; }
Json jbool(bool v)  { Json j; j.type = Json::Type::Bool; j.boolean = v; return j; }
Json jstr(const std::string& v) { Json j; j.type = Json::Type::String; j.string = v; return j; }
Json jobj() { Json j; j.type = Json::Type::Object; return j; }
Json jarr() { Json j; j.type = Json::Type::Array; return j; }
void put(Json& o, const char* k, Json v) { o.members.emplace_back(k, std::move(v)); }

const Json* get(const Json& o, const char* k) {
    if (o.type != Json::Type::Object) return nullptr;
    for (const auto& m : o.members) {
        if (m.first == k) return &m.second;
    }
    return nullptr;
}
std::string jsonStr(const Json* j, const char* dflt = "") {
    return (j && j->type == Json::Type::String) ? j->string : dflt;
}
double jsonNum(const Json* j, double dflt = 0.0) {
    return (j && j->type == Json::Type::Number) ? j->number : dflt;
}

Json handleJson(Handle h) {
    // Json::dump formata Number com %.9g (para floats da cena). Por ex.,
    // os slots 3 e 4 da geração 1 viravam ambos 4.2949673e+09 (4294967300).
    // Nem mudar essa precisão resolveria o u64 completo num double.
    return jstr(h.valid() ? std::to_string(handleRaw(h)) : "0");
}

bool readHandle(const Json& cmd, const char* key, Handle& out,
                bool allowNull = false) {
    const Json* j = get(cmd, key);
    u64 raw = 0;
    bool ok = false;
    if (j && j->type == Json::Type::String) {
        const char* begin = j->string.data();
        const char* end = begin + j->string.size();
        const auto result = std::from_chars(begin, end, raw);
        ok = result.ec == std::errc{} && result.ptr == end;
    } else if (j && j->type == Json::Type::Number) {
        // Compatibilidade com clientes que ainda enviam inteiros JSON.
        constexpr double kMaxSafeInteger = 9007199254740991.0;
        const double n = j->number;
        if (n >= 0.0 && n <= kMaxSafeInteger && std::floor(n) == n) {
            raw = static_cast<u64>(n);
            ok = true;
        }
    }
    if (ok) {
        out = raw == 0 ? Handle::invalid() : handleFromRaw(raw);
        if (out.valid() || (allowNull && raw == 0)) return true;
    }
    elog::error("bridge: '%s' de TIC inválido", key);
    return false;
}

bool jsonBool(const Json* j, bool dflt = false) {
    return (j && j->type == Json::Type::Bool) ? j->boolean : dflt;
}

// ---------------------------------------------------------------------------
// o TIPO de um TIC para o ícone da hierarquia — derivado dos componentes
// que ELE tem (a mesma leitura que o hierIconFor do C++ faz, sem depender
// da camada ui/)
// ---------------------------------------------------------------------------
std::string ticKind(const Scene& s, const Tic& t) {
    const auto& cs = s.components();
    if (cs.uiRoots().find(t.handle))          return "uiroot";
    if (cs.controls().find(t.handle))         return "control";
    if (cs.winds().find(t.handle))            return "wind";
    if (cs.cameras().find(t.handle))          return "camera";
    if (cs.lights().find(t.handle))           return "light";
    if (cs.environments().find(t.handle))     return "world";
    if (cs.ambients().find(t.handle))         return "weather";
    if (cs.particleEmitters().find(t.handle)) return "particles";
    if (cs.audioPlayers().find(t.handle))     return "audio";
    if (cs.dialogs().find(t.handle))          return "dialog";
    if (cs.npcs().find(t.handle))             return "npc";
    if (cs.scripts().find(t.handle))          return "script";
    if (cs.animators().find(t.handle))        return "anim";
    if (cs.meshRenderers().find(t.handle))    return "mesh";
    if (cs.bodies().find(t.handle))           return "body";
    return "tic";
}

// ---------------------------------------------------------------------------
// A ÁRVORE da hierarquia: os TICs ativos enfiados pelo parent (o parent é o
// ÍNDICE do slot do pai — core/Tic.h; a mesma árvore que a Hierarchy C++
// desenha, ordem de slot, raízes primeiro).
// ---------------------------------------------------------------------------
void emitTic(const Scene& s, const std::map<i32, const Tic*>& byIndex,
             const Tic& t, Json& arr) {
    Json o = jobj();
    put(o, "h", handleJson(t.handle));
    put(o, "n", jstr(t.name));
    put(o, "k", jstr(ticKind(s, t)));
    put(o, "v", jbool(t.visible));
    Json kids = jarr();
    for (const auto& kv : byIndex) {
        if (kv.second->parent == static_cast<i32>(t.handle.index)) {
            emitTic(s, byIndex, *kv.second, kids);
        }
    }
    put(o, "c", std::move(kids));
    arr.items.push_back(std::move(o));
}

Json hierarchyJson(const Scene& s) {
    std::map<i32, const Tic*> byIndex;
    s.forEachActive([&](const Tic& t) {
        byIndex[static_cast<i32>(t.handle.index)] = &t;
    });
    Json roots = jarr();
    for (const auto& kv : byIndex) {
        if (kv.second->parent < 0) {
            emitTic(s, byIndex, *kv.second, roots);
        }
    }
    return roots;
}

// ---------------------------------------------------------------------------
// o INSPECTOR do TIC selecionado (1.1.0 — a EDIÇÃO REAL por componente):
// transform (YXZ graus — o MESMO par do Inspector C++) + TODOS os
// componentes com as SUAS propriedades. 1.2.13 (a fase de paridade do
// dono): as props nascem TODAS da TABELA DE REFLEXÃO (ComponentProps.h)
// — a MESMA tabela que a escrita usa; os metadados (id/tipo/w/limites/
// hex/linear/escolhas) viajam com o valor e o gate R-078 afere o trio
// publicação-escrita-serializer CONTRA a tabela. w=0 continua a leitura
// honesta — a UI marca «só leitura», nunca finge edição.
// ---------------------------------------------------------------------------
// o cabeçalho de UM componente no inspector (name = a chave do registo —
// o "name" É o contrato de attach/detach/setComponentProp)
void compHead(Json& list, const char* name, const char* label) {
    Json o = jobj();
    put(o, "name", jstr(name));
    put(o, "label", jstr(label));
    list.items.push_back(std::move(o));
}
// devolve o objeto do último compHead (ou nullptr — o chamador põe "props")
Json* compBody(Json& list) {
    if (list.items.empty()) return nullptr;
    return &list.items.back();
}

// publica UM componente pela TABELA: cada prop com os seus metadados —
// o valor (string do protocolo), o tipo (n/b/s/a/e/t), os limites e as
// escolhas; o `visible` da tabela decide SE a prop existe neste estado
void publishComp(Json& list, const char* name, const void* comp) {
    const CompDesc* d = compDescOf(name);
    if (d == nullptr || comp == nullptr) return;
    const char* label = d->labelFn ? d->labelFn(comp) : d->label;
    compHead(list, name, label);
    Json& o = *compBody(list);
    Json p = jarr();
    for (u16 i = 0; i < d->nProps; ++i) {
        const PropDesc& pd = d->props[i];
        if (pd.visible != nullptr && !pd.visible(comp)) continue;
        Json e = jobj();
        put(e, "id", jstr(pd.id));
        put(e, "k", jstr(pd.label));
        put(e, "v", pd.read(comp));
        put(e, "w", jbool(pd.writable));
        char tc[2] = {pTypeChar(pd.type), 0};
        put(e, "t", jstr(tc));
        if (pd.type == PType::Num || pd.type == PType::Vec) {
            put(e, "min", jnum(pd.minV));
            put(e, "max", jnum(pd.maxFn ? pd.maxFn(comp) : pd.maxV));
            put(e, "step", jnum(pd.step));
        }
        if (pd.hex) put(e, "hex", jbool(true));
        if (pd.linear) put(e, "linear", jbool(true));
        if (pd.type == PType::Choice && pd.choices != nullptr) {
            Json choices = jarr();
            for (const PChoice* c = pd.choices; c->id != nullptr; ++c) {
                Json entry = jobj();
                put(entry, "id", jstr(c->id));
                put(entry, "label", jstr(c->label));
                choices.items.push_back(std::move(entry));
            }
            put(e, "choices", std::move(choices));
        }
        p.items.push_back(std::move(e));
    }
    put(o, "props", std::move(p));
    if (d->hint != nullptr) put(o, "hint", jstr(d->hint));
}

Json componentsJson(Scene& s, const Tic& t, VoniSystem* voni) {
    const auto& cs = s.components();
    Json list = jarr();
    // A ORDEM é a ORDEM de sempre (a tabela kAllComps publica pela
    // MESMA sequência do Inspector da 1.2.12 — byte a byte)
    if (const MeshRenderer* mr = cs.meshRenderers().find(t.handle)) {
        publishComp(list, "MeshRenderer", mr);
    }
    if (const Light* l = cs.lights().find(t.handle)) {
        publishComp(list, "Light", l);
    }
    if (const CameraComp* c = cs.cameras().find(t.handle)) {
        publishComp(list, "Camera", c);
    }
    if (const BodyComp* b = cs.bodies().find(t.handle)) {
        publishComp(list, "BodyComp", b);
    }
    if (const ColliderComp* col = cs.colliders().find(t.handle)) {
        publishComp(list, "Collider", col);
    }
    if (const RopeComp* rc = cs.ropes().find(t.handle)) {
        publishComp(list, "RopeComp", rc);
    }
    if (const WaterComp* wc = cs.waters().find(t.handle)) {
        publishComp(list, "AguaComp", wc);
    }
    if (const VegetationComp* vc = cs.vegetations().find(t.handle)) {
        publishComp(list, "VegetationComp", vc);
    }
    if (const DialogComp* dc = cs.dialogs().find(t.handle)) {
        publishComp(list, "DialogComp", dc);
    }
    if (const NpcComp* nc = cs.npcs().find(t.handle)) {
        publishComp(list, "NpcComp", nc);
    }
    if (const HealthComp* hc = cs.healths().find(t.handle)) {
        publishComp(list, "HealthComp", hc);
    }
    if (const AnimationPlayer* a = cs.animators().find(t.handle)) {
        publishComp(list, "AnimationPlayer", a);
    }
    if (const ScriptComp* sc = cs.scripts().find(t.handle)) {
        publishComp(list, "Script", sc);
        // o extra do script de sempre (as V.ONI vivem no TIC — o describe)
        if (Json* o = compBody(list)) {
            script::describe(*o, voni, s, t.handle, *sc);
        }
    }
    if (const AudioPlayer* ap = cs.audioPlayers().find(t.handle)) {
        publishComp(list, "AudioPlayer", ap);
    }
    if (const ParticleEmitter* pe = cs.particleEmitters().find(t.handle)) {
        publishComp(list, "ParticleEmitter", pe);
    }
    if (const Environment* we = cs.environments().find(t.handle)) {
        publishComp(list, "Environment", we);
    }
    if (const WindTIC* w = cs.winds().find(t.handle)) {
        publishComp(list, "WindTIC", w);
    }
    if (const AmbientEnvironment* ae = cs.ambients().find(t.handle)) {
        publishComp(list, "AmbientEnvironment", ae);
    }
    if (const TerrainComp* ter = cs.terrains().find(t.handle)) {
        publishComp(list, "TerrenoComp", ter);
    }
    if (const InputMap* im = cs.inputMaps().find(t.handle)) {
        publishComp(list, "InputMap", im);
    }
    if (const TouchControls* tc = cs.touchControls().find(t.handle)) {
        publishComp(list, "TouchControls", tc);
    }
    if (const SkeletonComp* sk = cs.skeletons().find(t.handle)) {
        publishComp(list, "Skeleton", sk);
    }
    if (const Control* ct = cs.controls().find(t.handle)) {
        publishComp(list, "Control", ct);
    }
    if (cs.uiRoots().find(t.handle)) {
        // o marcador da raiz (sem payload — a tabela publica o papel)
        static const UIRoot kRootMarker{};
        publishComp(list, "UIRoot", &kRootMarker);
    }
    return list;
}

Json inspectorJson(Scene& s, Handle selected, VoniSystem* voni) {
    const Tic* t = s.get(selected);
    if (!t) return Json();   // Null = sem seleção
    const auto& cs = s.components();
    Json o = jobj();
    put(o, "h", handleJson(t->handle));
    put(o, "n", jstr(t->name));
    put(o, "v", jbool(t->visible));
    put(o, "kind", jstr(ticKind(s, *t)));
    Json tr = jobj();
    if (const Transform3D* tf = cs.transforms().find(t->handle)) {
        put(tr, "px", jnum(tf->pos.x));
        put(tr, "py", jnum(tf->pos.y));
        put(tr, "pz", jnum(tf->pos.z));
        f32 ex = 0.0f, ey = 0.0f, ez = 0.0f;
        Quat::toEuler(tf->rot, ex, ey, ez);   // YXZ radianos — o MESMO do Inspector
        constexpr f32 kR2D = 57.29577951308232f;
        put(tr, "rx", jnum(ex * kR2D));
        put(tr, "ry", jnum(ey * kR2D));
        put(tr, "rz", jnum(ez * kR2D));
        put(tr, "sx", jnum(tf->scale.x));
        put(tr, "sy", jnum(tf->scale.y));
        put(tr, "sz", jnum(tf->scale.z));
    }
    put(o, "t", std::move(tr));
    put(o, "components", componentsJson(s, *t, voni));
    return o;
}

// ---------------------------------------------------------------------------
// 1.1.0 — O CATÁLOGO (a DESCOBERTA REAL; a fonte única é a ENGINE):
//   · presets: os PresetKind do core/Presets.h + o especial «Camera»
//     (o caminho do main.cpp choice==5: TIC+Transform+CameraComp+
//     setOnlyActiveCamera — NÃO é um PresetKind e a 1.0.0 o mandava para
//     um preset inexistente: o bug «Câmara criado» silencioso);
//   · componentes: CADA entrada do ComponentRegistry com o
//     metadata de apresentação (rótulo/descrição/categoria) e as REGRAS
//     (attachable — os que a engine instancia com segurança pelo caminho
//     da factory; requires — a dependência real do TouchControls; o
//     motivo dos que ficam de fora). Uma entrada FUTURA do registo
//     aparece com o metadata genérico — a UI NUNCA hardcodifica contagem.
// ---------------------------------------------------------------------------
struct CompMeta {
    const char* name;      // == o nome no ComponentRegistry (a chave)
    const char* label;     // o rótulo PT da UI
    const char* desc;      // o que o componente FAZ (a UI mostra)
    const char* cat;       // a categoria do diálogo «Adicionar»
    bool        attachable;
    const char* requires;  // o nome do componente exigido no MESMO TIC
    const char* reason;    // porque NÃO é attachable (a UI explica)
};
static const CompMeta kCompMeta[] = {
    {"Transform3D", "Transform",
     "posição/rotação/escala no mundo (composição com o pai)",
     "essencial", true, nullptr, nullptr},
    {"MeshRenderer", "Malha 3D",
     "desenha a malha/primitiva com material, tint e textura",
     "render", true, nullptr, nullptr},
    {"Light", "Luz",
     "luz direcional, pontual ou spot na cena",
     "iluminação", true, "Transform3D", nullptr},
    {"InputMap", "Input",
     "o mapa de input do TIC — a fonte que os scripts e a física leem",
     "gameplay", true, nullptr, nullptr},
    {"BodyComp", "Corpo 3D",
     "colisão e movimento: estático, personagem ou rígido",
     "física", true, nullptr, nullptr},
    {"TouchControls", "Controlos de toque",
     "joystick + botão em ecrã (requer Input no MESMO TIC)",
     "gameplay", true, "InputMap", nullptr},
    {"UiCanvas", "UiCanvas (legado)",
     "o canvas único da 0.7.0",
     "ui", false, nullptr,
     "deprecado (0.12-B): migra para a árvore de UI no load"},
    {"Camera", "Câmara",
     "a perspetiva de render da cena (uma ativa por cena)",
     "cena", true, nullptr, nullptr},
    {"AnimationPlayer", "Animação",
     "toca os keyframes de posição/rotação/escala do TIC",
     "animação", true, nullptr, nullptr},
    {"Skeleton", "Esqueleto",
     "os joints do skinning glTF",
     "animação", false, nullptr,
     "criado pelo import glTF (.gm) — o attach manual é inerte sem malha skinada"},
    {"AudioPlayer", "Áudio",
     "toca um clip .gi com volume, pitch e loop",
     "áudio", true, nullptr, nullptr},
    {"Script", "Script (V.ONI)",
     "a lógica do TIC na linguagem da casa",
     "gameplay", true, nullptr, nullptr},
    {"Environment", "WorldEnvironment",
     "o céu/névoa/HDRI da cena (o 1.º ativo manda)",
     "ambiente", true, nullptr, nullptr},
    {"Control", "Elemento de UI",
     "a base 2D dos elementos da árvore de UI",
     "ui", false, nullptr,
     "criado pela árvore de UI (modo UI clássico) — invariante de pai/filhos"},
    {"UIRoot", "Raiz de UI",
     "o marcador da raiz da árvore de UI",
     "ui", false, nullptr,
     "criado pela árvore de UI (modo UI clássico)"},
    {"ParticleEmitter", "Emissor de partículas",
     "partículas GPU: contagem, vida, cores, velocidade, gravidade",
     "efeitos", true, nullptr, nullptr},
    {"WindTIC", "Vento global",
     "o vento da cena consumido pelo render das partículas (o 1.º ativo manda)",
     "ambiente", true, nullptr, nullptr},
    {"AmbientEnvironment", "Clima",
     "configura o emissor de partículas: chuva, neve ou trovoada",
     "ambiente", true, nullptr, nullptr},
    {"TerrenoComp", "Terreno",
     "o chão esculpível da cena — heightmap em chunks com LOD",
     "cena", true, nullptr, nullptr},
    {"AguaComp", "Água",
     "a água do nível simples — superfície ondulante com Fresnel e flutuação",
     "ambiente", true, nullptr, nullptr},
    {"VegetationComp", "Vegetação",
     "capim/arbusto/árvore plantados por semente — o vento abana pelo perfil",
     "ambiente", true, nullptr, nullptr},
    {"DialogComp", "Diálogo",
     "as falas do TIC com opções, condições e comandos V.ONI (a aba "
     "Diálogos edita)",
     "gameplay", true, nullptr, nullptr},
    {"NpcComp", "NPC",
     "o percurso por waypoints + a área de deteção (um Collider trigger "
     "do TIC) + o diálogo ligado",
     "gameplay", true, nullptr, nullptr},
    // 1.3.4 (a linha TPS — §10) — A VIDA: o HP do TIC (o dano chega pela
    // V.ONI — dano("alvo", q); morre a 0 e renasce ao fim dos segundos)
    {"HealthComp", "Vida",
     "o HP do TIC: o dano chega por script (dano), morre a 0 e renasce "
     "(os segundos decidem; 0 = morto fica)",
     "gameplay", true, nullptr, nullptr},
    // 1.3.2 (AUDITORIA-TPS §0 · PARTE C) — O CATÁLOGO COMPLETO: o Collider
    // e o RopeComp JÁ ERAM registados (core/ComponentStore.cpp:86/105) com
    // reflexão (kCollider 10 props · kRopeComp 3 — ComponentProps.cpp) e
    // wireframe no viewport (desde a 1.2.31) — faltava a ENTRA no kCompMeta
    // (o catálogo do diálogo «Adicionar componente» não os oferecia; o
    // «Colisores» só chegava a quem já o tinha do .goni).
    {"Collider", "Colisores",
     "as caixas/esferas do TIC: gatilhos, áreas de deteção e raycast "
     "(a física de CORPOS vive no «Corpo 3D»)",
     "física", true, nullptr, nullptr},
    {"RopeComp", "Corda",
     "a corda física com vértices e pêndulo (o vento lê ponto a ponto)",
     "física", true, nullptr, nullptr},
};
const CompMeta* compMetaOf(const char* name) {
    for (const CompMeta& m : kCompMeta) {
        if (std::strcmp(m.name, name) == 0) return &m;
    }
    return nullptr;
}

// o ícone por preset (o espelho dos kinds do ticKind — a UI escolhe o glifo)
const char* presetIconOf(PresetKind kind) {
    switch (kind) {
        case PresetKind::PlayerBody3D:    return "body";
        case PresetKind::CharacterBody3D: return "body";
        case PresetKind::StaticBody3D:    return "body";
        case PresetKind::RigidBody3D:     return "body";
        case PresetKind::Mesh:            return "mesh";
        case PresetKind::Audio:           return "audio";
        case PresetKind::WorldEnvironment: return "world";
        case PresetKind::ParticleEmitter: return "particles";
        case PresetKind::Wind:            return "wind";
        case PresetKind::Rain:            return "weather";
        case PresetKind::Snow:            return "weather";
        case PresetKind::Storm:           return "weather";
        case PresetKind::WeatherController: return "weather";
        case PresetKind::Terreno:           return "world";   // fase/terreno T1
        case PresetKind::DirectionalLight:
        case PresetKind::PointLight:
        case PresetKind::SpotLight:        return "light";   // c33-rendering-mobile
        case PresetKind::Rope:             return "body";    // 1.2.8 (ADR-011)
        case PresetKind::Agua:             return "world";   // 1.2.9 (ADR-006)
        case PresetKind::Vegetacao:        return "world";   // 1.2.9 (ADR-006)
        case PresetKind::Dialogo:          return "script";  // 1.2.12 (ADR-008): as falas
        case PresetKind::Npc:              return "body";    // 1.2.12 (ADR-008): o personagem
        case PresetKind::Count:           break;
    }
    return "tic";
}

Json catalogJson(const Scene& scene) {
    const ComponentRegistry& reg = scene.components().registry();
    // 1.2.4.3 — o GUARD do WorldEnvironment (o pedido do dono: «impede um
    // segundo, ou mostra aviso claro»): a MARCA vive no CATÁLOGO (o MESMO
    // padrão attachable/reason do «Adicionar componente» — a UI desativa a
    // linha com o motivo à vista); o createTicPreset RECUSA na engine (a
    // defesa em profundidade vive no main.cpp)
    const bool worldEnvExists =
        scene.components().environments().size() > 0;
    Json cat = jobj();
    // ---- os PRESETS (18 PresetKind REAIS + o Camera especial) ----------
    struct PMeta { const char* label; const char* desc; const char* cat; };
    static const PMeta kPresetMeta[static_cast<int>(PresetKind::Count)] = {
        {"Player", "corpo de personagem + input + malha (o jogador)",
         "física"},
        {"Corpo de personagem", "colisão capsule + malha (sem input)",
         "física"},
        {"Corpo estático", "colisão OBB — o cenário (plataformas/paredes)",
         "física"},
        {"Corpo rígido", "colisão esfera — a física empurra",
         "física"},
        {"Malha", "Transform + malha (esfera default, SEM física)",
         "render"},
        {"Áudio", "Transform + player de áudio (o clip atribui-se depois)",
         "áudio"},
        {"WorldEnvironment", "o céu/névoa/HDRI da cena",
         "ambiente"},
        {"Emissor de partículas", "o jorro de fábrica (fogo)",
         "efeitos"},
        {"Vento global", "o vento da cena (o 1.º ativo manda)",
         "ambiente"},
        {"Chuva", "emissor + clima chuva NO MESMO TIC",
         "clima"},
        {"Neve", "emissor + clima neve NO MESMO TIC",
         "clima"},
        {"Trovoada", "emissor + clima trovoada (o flash no céu)",
         "clima"},
        {"WeatherController", "o controlador do clima — o emissor é um TIC "
         "à parte (alvo por nome, default «RainEmitter»)",
         "clima"},
        {"Terreno", "o chão esculpível — heightmap em chunks com LOD "
         "(fase/terreno T1; a escultura vem na T2)",
         "cena"},
        {"Luz direcional", "Ilumina a cena numa direção, sem alcance limitado.",
         "iluminação"},
        {"Luz pontual", "Ilumina em todas as direções dentro de um alcance.",
         "iluminação"},
        {"Luz spot", "Ilumina um cone orientável com alcance limitado.",
         "iluminação"},
        {"Corda", "a corda verlet pendurada na origem do TIC (o prego) — "
         "o vento empurra, os colisores batem (1.2.8 · ADR-011)",
         "física"},
        {"Água", "a água do nível simples — a superfície ondulante na "
         "pegada do TIC com céu/sol no Fresnel; os corpos flutuam "
         "(1.2.9 · ADR-006)",
         "ambiente"},
        {"Vegetação", "capim, arbusto ou árvore plantados por semente "
         "no disco do TIC — o vento abana pelo perfil (1.2.9 · ADR-006)",
         "ambiente"},
        {"Diálogo", "as falas do TIC com opções, condições e comandos "
         "V.ONI — o painel abre em Play com dialog(\"nome\") ou pelo NPC "
         "ligado (1.2.12 · ADR-008)",
         "gameplay"},
        {"NPC", "o percurso por waypoints + a área de deteção (esfera "
         "trigger r=3) + o diálogo ligado — para quando o jogador entra "
         "e retoma quando sai (1.2.12 · ADR-008)",
         "gameplay"},
    };
    Json presets = jarr();
    for (u32 k = 0; k < static_cast<u32>(PresetKind::Count); ++k) {
        const PresetKind kind = static_cast<PresetKind>(k);
        // 1.2.28 (R-086 · AS CAMADAS ESTACIONADAS): Rope/Water/Vegetation
        // NÃO SE PUBLICAM no catálogo (o diálogo «Criar TIC» não os
        // lista — a ordem do dono no hotfix). O createTic pelo NOME
        // continua a FUNCIONAR (os projectos/scripts antigos criam; o TIC
        // nasce e o DrawDiag avisa «componente estacionado» no draw); o
        // PresetKind segue na enum (a ABI de sempre — nada é apagado).
        if ((kind == PresetKind::Rope && parked::kCorda) ||
            (kind == PresetKind::Agua && parked::kAgua) ||
            (kind == PresetKind::Vegetacao && parked::kVegetacao)) {
            continue;
        }
        const PMeta& m = kPresetMeta[k];
        Json o = jobj();
        put(o, "name", jstr(presetName(kind)));
        put(o, "label", jstr(m.label));
        put(o, "desc", jstr(m.desc));
        put(o, "cat", jstr(m.cat));
        put(o, "icon", jstr(presetIconOf(kind)));
        if (kind == PresetKind::WorldEnvironment && worldEnvExists) {
            // 1.2.4.3 — o aviso claro: é um singleton lógico da cena
            put(o, "reason", jstr("já existe um WorldEnvironment na cena — "
                                  "o 1.º ativo manda; remova-o primeiro"));
        }
        presets.items.push_back(std::move(o));
    }
    {   // o especial Camera (o main.cpp cria por conta própria — 1.1.0)
        Json o = jobj();
        put(o, "name", jstr("Camera"));
        put(o, "label", jstr("Câmara"));
        put(o, "desc", jstr("a perspetiva da cena (nasce a ativa)"));
        put(o, "cat", jstr("cena"));
        put(o, "icon", jstr("camera"));
        put(o, "special", jbool(true));
        presets.items.push_back(std::move(o));
    }
    put(cat, "presets", std::move(presets));

    // ---- os COMPONENTES (CADA entrada do registo REAL) -----------------
    Json comps = jarr();
    for (u32 i = 0; i < reg.count(); ++i) {
        const ComponentTypeRecord* rec = reg.at(i);
        if (!rec || !rec->name) continue;
        const CompMeta* m = compMetaOf(rec->name);
        Json o = jobj();
        put(o, "name", jstr(rec->name));
        put(o, "label", jstr(m ? m->label : rec->name));
        put(o, "desc", jstr(m ? m->desc : ""));
        put(o, "cat", jstr(m ? m->cat : "outros"));
        put(o, "attachable", jbool(m ? m->attachable : true));
        if (m && m->requires) put(o, "requires", jstr(m->requires));
        if (m && !m->attachable && m->reason) put(o, "reason", jstr(m->reason));
        comps.items.push_back(std::move(o));
    }
    put(cat, "components", std::move(comps));
    return cat;
}

// ---------------------------------------------------------------------------
// 1.1.0 — o DETACH pelo nome do registo (o dispatch é AQUI porque o
// ComponentRegistry só tem factory de CRIAÇÃO; o storage de cada tipo é o
// dono da remoção — o MESMO remove<T> que o Scene::destroy usa)
// ---------------------------------------------------------------------------
bool detachComponent(Scene& s, Handle h, const std::string& name) {
    if (name == "Transform3D") {
        return false;   // o TIC sem Transform perde a origem (drawTics) —
                        // o Inspector C++ também NÃO o oferece; bloqueado
    }
    auto& cs = s.components();
    if (name == "Camera") {
        // o invariante «uma ativa»: limpa o flag ANTES de remover
        clearActiveCamera(s, h);
    }
    if (name == "MeshRenderer")       return cs.meshRenderers().remove(h);
    if (name == "Light")              return cs.lights().remove(h);
    if (name == "InputMap")           return cs.inputMaps().remove(h);
    if (name == "BodyComp")           return cs.bodies().remove(h);
    if (name == "TouchControls")      return cs.touchControls().remove(h);
    if (name == "UiCanvas")           return cs.uiCanvases().remove(h);
    if (name == "Camera")             return cs.cameras().remove(h);
    if (name == "AnimationPlayer")    return cs.animators().remove(h);
    if (name == "Skeleton")           return cs.skeletons().remove(h);
    if (name == "AudioPlayer")        return cs.audioPlayers().remove(h);
    if (name == "Script")             return cs.scripts().remove(h);
    if (name == "Environment")        return cs.environments().remove(h);
    if (name == "Control")            return cs.controls().remove(h);
    if (name == "UIRoot")             return cs.uiRoots().remove(h);
    if (name == "ParticleEmitter")    return cs.particleEmitters().remove(h);
    if (name == "WindTIC")            return cs.winds().remove(h);
    if (name == "AmbientEnvironment") return cs.ambients().remove(h);
    if (name == "DialogComp")         return cs.dialogs().remove(h);   // 1.2.12
    if (name == "NpcComp")            return cs.npcs().remove(h);   // 1.2.12
    if (name == "HealthComp")        return cs.healths().remove(h);   // 1.3.4
    return false;
}

// ---------------------------------------------------------------------------
// fs helpers — TODAS as operações passam pelo ProjectStorage (SAF no device)
// ---------------------------------------------------------------------------
void fsOk(Json& result, u64 reqId, Json payload) {
    Json r = jobj();
    put(r, "reqId", jnum(static_cast<double>(reqId)));
    put(r, "ok", jbool(true));
    put(r, "data", std::move(payload));
    result = std::move(r);
}
void fsErr(Json& result, u64 reqId, const std::string& err) {
    Json r = jobj();
    put(r, "reqId", jnum(static_cast<double>(reqId)));
    put(r, "ok", jbool(false));
    put(r, "err", jstr(err));
    result = std::move(r);
}

// o tipo de UM nome de ficheiro para o ícone/filtro do browser (o kind do
// FileApi + os formatos próprios do projeto)
std::string assetKindOf(const std::string& name) {
    auto ends = [&](const char* s) {
        const size_t n = std::strlen(s);
        return name.size() >= n &&
               ::strcasecmp(name.c_str() + name.size() - n, s) == 0;
    };
    if (ends(".goni")) return "scene";
    if (ends(".gmesh")) return "mesh";
    if (ends(".gtex")) return "texture";
    if (ends(".gi")) return "audio";
    if (ends(".voni")) return "script";
    if (ends(".png") || ends(".jpg") || ends(".jpeg") || ends(".webp"))
        return "image";
    if (ends(".obj") || ends(".gltf") || ends(".glb")) return "mesh-src";
    if (ends(".zip") || ends(".rar")) return "archive";
    if (ends(".mp3") || ends(".ogg") || ends(".wav")) return "audio-src";
    if (ends(".json")) return "data";
    if (ends(".corrupt")) return "quarantine";
    return "file";
}

// As origens vêm de chamadas Compose; nunca imprimir um rótulo arbitrário.
const char* listSource(const Json& cmd) {
    const Json* source = get(cmd, "source");
    if (source && source->type == Json::Type::String) {
        if (source->string == "Assets") return "Assets";
        if (source->string == "V.ONI") return "V.ONI";   // 1.2.25: o nome antigo saiu (a ordem do dono)
    }
    return "não informada";
}

std::string logPath(const std::string& path, size_t limit) {
    std::string safe = path.substr(0, limit);
    for (char& c : safe) {
        if (static_cast<unsigned char>(c) < 0x20 || c == '\x7f' || c == '\'') c = '?';
    }
    if (path.size() > limit) safe += "...";
    return safe;
}

Json listDirJson(ProjectStorage& st, const std::string& relDir,
                 std::string& err) {
    Json entries = jarr();
    std::vector<ProjectDirEntry> children;
    if (!st.listDirEntries(relDir, children)) {
        err = relDir.empty() ? "Não foi possível abrir a pasta do projeto."
                             : "Não foi possível abrir esta pasta.";
        return entries;
    }
    // Preserva a ordem do contrato: pastas primeiro, depois ficheiros;
    // cada grupo por nome. Nenhum caminho vem do armazenamento global.
    for (const bool folders : {true, false}) {
        for (const auto& child : children) {
            const std::string& name = child.name;
            if (child.isDir != folders || !validRelPath(name) ||
                name.find('/') != std::string::npos) continue;
            const std::string rel = relDir.empty() ? name : (relDir + "/" + name);
            Json e = jobj();
            put(e, "name", jstr(name));
            put(e, "rel", jstr(rel));
            put(e, "dir", jbool(folders));
            put(e, "kind", jstr(folders ? "folder" : assetKindOf(name)));
            if (!folders) {
                u64 bytes = 0;
                if (st.statBytes(rel, bytes)) put(e, "bytes", jnum(static_cast<double>(bytes)));
                const f64 mt = st.modifiedTime(rel);
                if (mt >= 0.0) put(e, "mtime", jnum(mt));
            }
            entries.items.push_back(std::move(e));
        }
    }
    return entries;
}

// ---------------------------------------------------------------------------
// 1.2.13 (a fase de paridade do dono) — O SETCOMPONENTPROP PELA TABELA:
// a MESMA tabela de reflexão que publica é a que ESCREVE (o trio do
// R-078 nasce FECHADO por construção: publicar é percorrer a tabela,
// escrever é percorrer a MESMA tabela). O valor aceita número, booleano,
// texto OU array de números (as cores/vetores); a defesa vive no write
// de cada prop (tipos estritos, clamps, re-nascimentos) e o afterSet do
// componente aplica os efeitos do motor (clampFields/resetRuntime/o
// clima que RE-APLICA ao emissor alvo pela FONTE ÚNICA).
// ---------------------------------------------------------------------------
// o PONTEIRO do componente pelo nome do registo (o espelho do
// hasComponentNamed — o MESMO nome do attach/detach/setComponentProp)
// 1.2.25 (adendo V.ONI): o componentByName MUDOU-SE para o
// ComponentProps (a fonte única da reflexão — a bridge e a V.ONI
// chegam à instância pelo MESMO caminho); o include já o trás.

bool setComponentPropValue(Scene& s, Tic& t, const std::string& comp,
                           const std::string& prop, const Json& value) {
    const CompDesc* d = compDescOf(comp.c_str());
    if (d == nullptr) return false;   // fora da tabela = fora da lista branca
    void* target = componentByName(s.components(), t.handle, comp);
    if (target == nullptr) return false;
    for (u16 i = 0; i < d->nProps; ++i) {
        const PropDesc& pd = d->props[i];
        if (std::strcmp(pd.id, prop.c_str()) != 0) continue;
        // a prop existe na tabela: sem escrita ou só leitura = recusa
        // honesta (nunca mais um campo editável que não grava em silêncio)
        if (!pd.writable || pd.write == nullptr) return false;
        if (!pd.write(target, value)) return false;
        if (d->afterSet != nullptr) d->afterSet(s, t, target);
        return true;
    }
    return false;   // prop desconhecida — a recusa honesta de sempre
}

// a posse de UM componente pelo nome do registo (o espelho do attach: o
// nome de kCompMeta == o nome no ComponentRegistry == o storage do tipo)
bool hasComponentNamed(const Scene& s, Handle h, const std::string& name) {
    const auto& cs = s.components();
    if (name == "Transform3D")       return cs.transforms().find(h) != nullptr;
    if (name == "MeshRenderer")      return cs.meshRenderers().find(h) != nullptr;
    if (name == "Light")             return cs.lights().find(h) != nullptr;
    if (name == "InputMap")          return cs.inputMaps().find(h) != nullptr;
    if (name == "BodyComp")          return cs.bodies().find(h) != nullptr;
    if (name == "TouchControls")     return cs.touchControls().find(h) != nullptr;
    if (name == "UiCanvas")          return cs.uiCanvases().find(h) != nullptr;
    if (name == "Camera")            return cs.cameras().find(h) != nullptr;
    if (name == "AnimationPlayer")   return cs.animators().find(h) != nullptr;
    if (name == "Skeleton")          return cs.skeletons().find(h) != nullptr;
    if (name == "AudioPlayer")       return cs.audioPlayers().find(h) != nullptr;
    if (name == "Script")            return cs.scripts().find(h) != nullptr;
    if (name == "Environment")       return cs.environments().find(h) != nullptr;
    if (name == "Control")           return cs.controls().find(h) != nullptr;
    if (name == "UIRoot")            return cs.uiRoots().find(h) != nullptr;
    if (name == "ParticleEmitter")   return cs.particleEmitters().find(h) != nullptr;
    if (name == "WindTIC")           return cs.winds().find(h) != nullptr;
    if (name == "AmbientEnvironment") return cs.ambients().find(h) != nullptr;
    if (name == "DialogComp")         return cs.dialogs().find(h) != nullptr;
    if (name == "NpcComp")            return cs.npcs().find(h) != nullptr;
    if (name == "HealthComp")        return cs.healths().find(h) != nullptr;   // 1.3.4
    return false;
}

// A Scene (e não o snapshot anterior) decide se o attach é válido.
// (o NÚCLEO attachComponentToTic vive LÁ FORA do anonymous namespace —
// declarado no EditorBridge.h para o hook da V.ONI; o attachComponentError
// da bridge delega nele)
const char* attachComponentError(const Host& host, const Json& cmd, Handle& h,
                                 const std::string& comp, std::string& detail) {
    if (!readHandle(cmd, "handle", h)) return "Identificador do TIC inválido.";
    if (!host.scene) return "Não há uma cena ativa.";
    Tic* t = host.scene->get(h);
    if (!t) return "O TIC já não existe na cena.";
    return attachComponentToTic(*host.scene, *t, comp, detail);
}

void execAttachComponent(Shared& s, const Json& cmd) {
    const std::string req = jsonStr(get(cmd, "attachReqId"));
    const std::string comp = jsonStr(get(cmd, "component"));
    Handle h = Handle::invalid();
    std::string detail;
    const char* error = attachComponentError(s.host, cmd, h, comp, detail);
    const std::string wireHandle = std::to_string(h.valid() ? handleRaw(h) : 0);
    if (error) {
        elog::error("bridge: attachComponent req=%s handle=%s component=%s recusado: %s",
                    req.c_str(), wireHandle.c_str(), comp.c_str(), error);
    } else {
        elog::info("bridge: attachComponent req=%s handle=%s component=%s aplicado",
                   req.c_str(), wireHandle.c_str(), comp.c_str());
    }
    std::lock_guard<std::mutex> lk(s.mtx);
    if (!req.empty()) {
        Json r = jobj();
        put(r, "reqId", jstr(req));
        put(r, "handle", jstr(wireHandle));
        put(r, "component", jstr(comp));
        put(r, "ok", jbool(!error));
        if (error) put(r, "err", jstr(error));
        s.attachResults.push_back(std::move(r));
        if (s.attachResults.size() > 32) s.attachResults.pop_front();
    }
    if (!error) s.dirty = true;
    s.snapshotDirty = true;  // recusa também precisa voltar já no próximo snapshot
}

// ---------------------------------------------------------------------------
// executa UM comando (thread da engine, dentro do frameTick). Erros de
// SEMÂNTICA viram linha E/ na consola (a UI lê no próximo snapshot) e, nos
// fs, resultado assíncrono com a CAUSA.
// ---------------------------------------------------------------------------
void execCommand(const Json& cmd) {
    const std::string op = jsonStr(get(cmd, "op"));
    const u64 reqId = static_cast<u64>(jsonNum(get(cmd, "reqId")));
    Shared& S = g;
    const Host& H = S.host;

    // Phase 1 Script — same fs result envelope and engine-thread scheduling.
    if (script::isCommand(op)) {
        Handle target = Handle::invalid();
        if (get(cmd, "handle")) readHandle(cmd, "handle", target);
        Json data, result;
        bool changed = false;
        const std::string error = script::execute(H, op, cmd, target, data, changed);
        if (error.empty()) {
            fsOk(result, reqId, std::move(data));
            if (op == "scriptCreate" && H.refreshCatalog) H.refreshCatalog();
        } else {
            fsErr(result, reqId, error);
        }
        std::lock_guard<std::mutex> lk(S.mtx);
        S.fsResults.push_back(std::move(result));
        if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
        S.dirty = S.dirty || changed;
        S.snapshotDirty = true;
        return;
    }

    if (op == "ping") {
        return;   // o snapshot seguinte é a resposta
    }
    if (op == "animation") {
        Handle owner;
        auto result = readHandle(cmd, "handle", owner)
            ? animation::command(H, S.animationState, owner, cmd, S.overlay)
            : animation::Result{false, "Identificador do TIC inválido."};
        const std::string request = jsonStr(get(cmd, "animationReqId"));
        if (!request.empty()) {
            Json ack = jobj();
            put(ack, "reqId", jstr(request));
            put(ack, "ok", jbool(!result.error));
            if (result.error) put(ack, "error", jstr(result.error));
            S.animationResults.push_back(std::move(ack));
            if (S.animationResults.size() > 16) S.animationResults.pop_front();
        }
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        if (result.changed) S.dirty = true;
        return;
    }
    if (op == "setAuthoredLighting") {
        const Json* enabled = get(cmd, "enabled");
        if (!H.authoredLightingEnabled || !enabled || enabled->type != Json::Type::Bool) {
            elog::error("bridge: setAuthoredLighting indisponível ou valor inválido");
            return;
        }
        *H.authoredLightingEnabled = enabled->boolean;
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "setViewportRenderMode") {
        const Json* raw = get(cmd, "mode");
        if (H.viewportRenderMode && raw && raw->type == Json::Type::Number &&
            scene_scale::valid(raw->number)) {
            *H.viewportRenderMode = static_cast<int>(raw->number);
            // 1.2.28 (R-086): o anel de eventos da 1.2.26 SAIU (o loopdiag
            // foi revertido com o resto do caminho crítico do boot)
        }

        return;
    }
    if (op == "setOverlay") {
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            S.overlay = jsonBool(get(cmd, "on"));
            S.snapshotDirty = true;
        }
        elog::info("bridge: overlay Compose %s",
                   composeOverlayActive() ? "LIGADO (painéis C++ fora)" : "DESLIGADO");
        return;
    }
    if (op == "viewportRect") {
        // 1.2.0 — o rect do BURACO do viewport (px, coords da superfície
        // da engine). A UI publica a CADA mudança de layout (rotação,
        // painéis a abrir/fechar, pegas); a engine consome no frame
        // seguinte. Sanidade AQUI (finito, >=1px) — o clamp ao content-rect
        // é do main.cpp (quem conhece os insets); o eco volta no snapshot
        // p/ a UI confirmar que a engine ACEITOU (o par comando→eco do
        // contrato de sempre).
        const f32 rx = static_cast<f32>(jsonNum(get(cmd, "x")));
        const f32 ry = static_cast<f32>(jsonNum(get(cmd, "y")));
        const f32 rw = static_cast<f32>(jsonNum(get(cmd, "w")));
        const f32 rh = static_cast<f32>(jsonNum(get(cmd, "h")));
        const bool sane = std::isfinite(rx) && std::isfinite(ry) &&
                          std::isfinite(rw) && std::isfinite(rh) &&
                          rw >= 1.0f && rh >= 1.0f;
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            const bool changed =
                !S.viewportValid ||
                S.viewport[0] != rx || S.viewport[1] != ry ||
                S.viewport[2] != rw || S.viewport[3] != rh;
            S.viewportValid = sane;
            if (sane) {
                S.viewport[0] = rx; S.viewport[1] = ry;
                S.viewport[2] = rw; S.viewport[3] = rh;
            }
            if (changed) S.snapshotDirty = true;
        }
        if (sane) {
            // o log da casa: SÓ na mudança (nunca por frame — a UI pode
            // publicar o mesmo rect a cada recomposição)
            elog::info("bridge: viewport Compose %.0fx%.0f em (%.0f,%.0f) px",
                       (double)rw, (double)rh, (double)rx, (double)ry);
        } else {
            elog::error("bridge: viewportRect invalido (%.0f,%.0f %.0fx%.0f)",
                        (double)rx, (double)ry, (double)rw, (double)rh);
        }
        return;
    }
    if (op == "playWindowRect") {
        // 1.2.29 — o rect da JANELA DE PLAY (px, coords da superfície da
        // engine) — o MESMO contrato do viewportRect (sanidade AQUI, o
        // clamp ao content é do main.cpp; o eco volta no snapshot
        // "play.window" para a UI confirmar que a engine ACEITOU) num
        // canal PRÓPRIO: nunca se confunde com o buraco do editor.
        const f32 rx = static_cast<f32>(jsonNum(get(cmd, "x")));
        const f32 ry = static_cast<f32>(jsonNum(get(cmd, "y")));
        const f32 rw = static_cast<f32>(jsonNum(get(cmd, "w")));
        const f32 rh = static_cast<f32>(jsonNum(get(cmd, "h")));
        const bool okSane =
            std::isfinite(rx) && std::isfinite(ry) &&
            std::isfinite(rw) && std::isfinite(rh) &&
            rw >= 1.0f && rh >= 1.0f;
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            const bool changed =
                !S.playWindowValid ||
                S.playWindow[0] != rx || S.playWindow[1] != ry ||
                S.playWindow[2] != rw || S.playWindow[3] != rh;
            S.playWindowValid = okSane;
            if (okSane) {
                S.playWindow[0] = rx; S.playWindow[1] = ry;
                S.playWindow[2] = rw; S.playWindow[3] = rh;
            }
            if (changed) S.snapshotDirty = true;
        }
        if (okSane) {
            elog::info("bridge: playWindow Compose %.0fx%.0f em (%.0f,%.0f) px",
                       (double)rw, (double)rh, (double)rx, (double)ry);
        } else {
            elog::error("bridge: playWindowRect invalido (%.0f,%.0f %.0fx%.0f)",
                        (double)rx, (double)ry, (double)rw, (double)rh);
        }
        return;
    }
    if (op == "setPlayAspect") {
        // 1.2.29 — a PROPORÇÃO da janela de jogo (Definições do Projeto).
        // O Host valida + persiste no settings.goni + devolve o sucesso;
        // a bridge NUNCA aceita um rótulo que a engine não confirmou (o
        // snapshot publica o valor REAL — a UI realça o pill certo).
        const std::string label = jsonStr(get(cmd, "aspect"));
        if (!H.setPlayAspect) {
            elog::error("bridge: setPlayAspect indisponível");
            return;
        }
        const bool ok = H.setPlayAspect(label.c_str());
        elog::info("bridge: playAspect '%s' %s", label.c_str(),
                   ok ? "aplicado (settings.goni)" : "RECUSADO (fora da tabela)");
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "select") {
        Handle h;
        if (!readHandle(cmd, "handle", h, true)) return;
        if (H.selected && H.scene) {
            if (!h.valid() || H.scene->get(h)) {
                *H.selected = h;
                std::lock_guard<std::mutex> lk(S.mtx);
                S.snapshotDirty = true;
            }
        }
        return;
    }
    if (op == "setTransform") {
        if (!H.scene) return;
        Handle h;
        if (!readHandle(cmd, "handle", h)) return;
        Tic* t = H.scene->get(h);
        if (!t) {
            elog::error("bridge: setTransform em TIC inexistente");
            return;
        }
        Transform3D* tf = H.scene->components().transforms().find(h);
        if (!tf) return;
        const std::string field = jsonStr(get(cmd, "field"));
        const f32 v = static_cast<f32>(jsonNum(get(cmd, "value")));
        if (field == "px") tf->pos.x = v;
        else if (field == "py") tf->pos.y = v;
        else if (field == "pz") tf->pos.z = v;
        else if (field == "sx") tf->scale.x = v;
        else if (field == "sy") tf->scale.y = v;
        else if (field == "sz") tf->scale.z = v;
        else if (field == "rx" || field == "ry" || field == "rz") {
            // o MESMO par toEuler/fromEuler do Inspector C++ (YXZ, graus)
            f32 ex = 0.0f, ey = 0.0f, ez = 0.0f;
            Quat::toEuler(tf->rot, ex, ey, ez);
            constexpr f32 kD2R = 0.017453292519943295f;
            if (field == "rx") ex = v * kD2R;
            if (field == "ry") ey = v * kD2R;
            if (field == "rz") ez = v * kD2R;
            tf->rot = Quat::fromEuler(ex, ey, ez);
        } else {
            elog::error("bridge: campo de transform desconhecido '%s'",
                        field.c_str());
            return;
        }
        // o MESMO refresh do Inspector C++ (0.12-V: compõe COM O PAI pela
        // FONTE ÚNICA TransformSystem::composeWorld — nunca o local nu)
        const Transform3D* parentTr =
            TransformSystem::parentTransformOf(*H.scene, t->parent);
        TransformSystem::composeWorld(*tf, parentTr ? &parentTr->world : nullptr);
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            S.dirty = true;
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "renameTic") {
        Handle h;
        if (!readHandle(cmd, "handle", h)) return;
        const std::string name = jsonStr(get(cmd, "name"));
        if (H.renameTic) {
            if (!H.renameTic(h, name.c_str())) {
                elog::error("bridge: renomear falhou (TIC inexistente?)");
            }
            std::lock_guard<std::mutex> lk(S.mtx);
            S.dirty = true;
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "setTicVisible") {
        if (!H.scene) return;
        Handle h;
        if (!readHandle(cmd, "handle", h)) return;
        if (Tic* t = H.scene->get(h)) {
            const Json* vis = get(cmd, "visible");
            t->visible = vis ? jsonBool(vis, !t->visible) : !t->visible;
            std::lock_guard<std::mutex> lk(S.mtx);
            S.dirty = true;
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "createTic") {
        const std::string preset = jsonStr(get(cmd, "preset"));
        if (H.createTicPreset) {
            const Handle h = H.createTicPreset(preset.c_str());
            if (h.valid() && H.selected) *H.selected = h;
            std::lock_guard<std::mutex> lk(S.mtx);
            if (h.valid()) S.dirty = true;
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "deleteTic") {
        Handle h;
        if (!readHandle(cmd, "handle", h)) return;
        if (H.deleteTic) {
            if (!H.deleteTic(h)) {
                elog::error("bridge: apagar falhou (TIC inexistente?)");
            }
            std::lock_guard<std::mutex> lk(S.mtx);
            S.dirty = true;
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "play") {
        // 1.2.29: a janela da sessão ANTERIOR morre AQUI (um rect velho
        // nunca atravessa um Play novo — a UI publica o NOVO ao montar)
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            S.playWindowValid = false;
        }
        if (H.enterPlay) H.enterPlay();
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "stop") {
        composePlayWindowClear();   // 1.2.29: idem no fim do Play
        if (H.leavePlay) H.leavePlay();
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "pause") {
        if (H.setPaused && H.paused) H.setPaused(!*H.paused);
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "touchDown" || op == "touchMove" || op == "touchUp" ||
        op == "touchCancel") {
        const auto invalid = std::numeric_limits<double>::quiet_NaN();
        const double x = jsonNum(get(cmd, "x"), invalid);
        const double y = jsonNum(get(cmd, "y"), invalid);
        const double id = jsonNum(get(cmd, "pointerId"), invalid);
        const double maxCoord = std::numeric_limits<f32>::max();
        if (!std::isfinite(x) || !std::isfinite(y) ||
            std::abs(x) > maxCoord || std::abs(y) > maxCoord ||
            !std::isfinite(id) || id < 0 ||
            id > std::numeric_limits<i32>::max() || std::trunc(id) != id) {
            return;
        }
        auto handler = op == "touchDown" ? H.touchDown :
                       op == "touchMove" ? H.touchMove :
                       op == "touchUp" ? H.touchUp : H.touchCancel;
        if (handler) handler(static_cast<f32>(x), static_cast<f32>(y),
                             static_cast<i32>(id));
        return;
    }
    if (op == "setGizmoMode") {
        if (H.setGizmoMode) {
            H.setGizmoMode(static_cast<int>(jsonNum(get(cmd, "mode"))));
            std::lock_guard<std::mutex> lk(S.mtx);
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "resetCamera") {
        if (H.resetCamera) H.resetCamera();
        return;
    }
    // 1.2.10 (FASE 3.2) — AS CAMADAS DO VIEWPORT: {"op":"setViewportLayer",
    // "layer":"grid"|"gizmos","on":bool} (session-only; o snapshot
    // publica o estado em "viewportLayers" p/ o toggle refletir a engine)
    if (op == "setViewportLayer") {
        const std::string layer = jsonStr(get(cmd, "layer"));
        const Json* onV = get(cmd, "on");
        if (!H.setViewportLayer || layer.empty() || !onV ||
            onV->type != Json::Type::Bool) {
            elog::warn("bridge: setViewportLayer layer='%s' — recusado "
                       "(camada desconhecida ou valor ausente)",
                       layer.c_str());
            return;
        }
        if (!H.setViewportLayer(layer.c_str(), onV->boolean)) {
            elog::warn("bridge: setViewportLayer — camada '%s' desconhecida",
                       layer.c_str());
        }
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    // 1.2.11 (FASE 4 · o Canva): criar um elemento de UI pela bridge
    if (op == "uiAddElement") {
        const std::string kind = jsonStr(get(cmd, "kind"));
        if (!H.uiAddElement || kind.empty()) {
            elog::warn("bridge: uiAddElement kind='%s' — indisponível ou "
                       "vazio", kind.c_str());
            return;
        }
        const u64 raw = H.uiAddElement(kind.c_str());
        if (raw == 0) {
            elog::warn("bridge: uiAddElement — kind '%s' desconhecido ou "
                       "a cena recusou", kind.c_str());
        }
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    // 1.3.7 (AUDITORIA-UI §4-C1) — o PREVIEW do Canva: a ENGINE desenha a
    // árvore com o MESMO código do Play (drawUiTreePreview + os joysticks
    // do drawTouchControlsAt) e devolve PNG base64; o snapshot publica
    // {v, png}. A UI pede ao ABRIR o Canva, ao LARGAR o arrasto e a
    // aplicar estilo — nunca por frame (o peso é do momento).
    if (op == "uiPreview") {
        if (!H.uiPreviewRender) {
            elog::warn("bridge: uiPreview sem host de render");
            return;
        }
        const Json* mw = get(cmd, "maxW");
        const f32 maxW = (mw && mw->type == Json::Type::Number)
            ? static_cast<f32>(mw->number) : 480.0f;
        const char* b64 = H.uiPreviewRender(maxW);
        std::lock_guard<std::mutex> lk(S.mtx);
        S.uiPreviewB64 = (b64 != nullptr) ? b64 : "";
        ++S.uiPreviewVersion;
        S.snapshotDirty = true;
        return;
    }
    // 1.2.11 (FASE 4 · a aba Áudio): o MISTURADOR — o ganho por
    // barramento; o host PERSISTE no manifesto do projeto (o snapshot
    // publica o resultado — o eco é o próprio mixer)
    if (op == "audioBus") {
        const std::string bus = jsonStr(get(cmd, "bus"));
        if (!H.setAudioBusGain || bus.empty()) {
            elog::warn("bridge: audioBus bus='%s' — indisponível ou vazio",
                       bus.c_str());
            return;
        }
        const Json* g = get(cmd, "gain");
        const f32 gain = (g && g->type == Json::Type::Number)
            ? static_cast<f32>(g->number) : -1.0f;
        if (gain < 0.0f || gain > 1.0f) {
            elog::warn("bridge: audioBus — o ganho tem de ser 0..1 (veio %f)",
                       static_cast<double>(gain));
            return;
        }
        if (!H.setAudioBusGain(bus.c_str(), gain)) {
            elog::warn("bridge: audioBus — barramento '%s' desconhecido",
                       bus.c_str());
        }
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    // 1.2.11 — o PREVIEW da aba Áudio (o MESMO misturador do editor C++;
    // clip vazio/ausente = PARAR)
    if (op == "audioPreview") {
        if (!H.audioPreview) {
            elog::warn("bridge: audioPreview sem host de áudio");
            return;
        }
        const std::string clip = jsonStr(get(cmd, "clip"));
        if (!H.audioPreview(clip.c_str()) && !clip.empty()) {
            elog::warn("bridge: audioPreview — o clip '%s' não tocou "
                       "(existe? carrega?)", clip.c_str());
        }
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    // 1.2.12 (ADR-008 · FASE 5) — A ABA DIÁLOGOS escreve o CONTEÚDO do
    // diálogo selecionado: as falas COMPLETAS num comando (o snapshot
    // publica de volta — o eco é a própria lista). A defesa: o teto
    // kMaxFalas/kMaxTexto corta na clampFields do componente (o MESMO
    // caminho do load — nada de texto podre a crashar o painel)
    if (op == "dlgSetFalas") {
        Handle h;
        if (!readHandle(cmd, "handle", h) || !H.scene ||
            !H.scene->get(h)) {
            elog::warn("bridge: dlgSetFalas — TIC inválido");
            return;
        }
        DialogComp* dc = H.scene->components().dialogs().find(h);
        if (!dc) {
            elog::warn("bridge: dlgSetFalas — o TIC não tem DialogComp");
            return;
        }
        const Json* fl = get(cmd, "falas");
        if (!fl || fl->type != Json::Type::Array) {
            elog::warn("bridge: dlgSetFalas — 'falas' tem de ser uma lista");
            return;
        }
        dc->falas.clear();
        for (const Json& o : fl->items) {
            if (o.type != Json::Type::Object) {
                continue;
            }
            DialogComp::Fala f;
            f.who = jsonStr(get(o, "quem"));
            f.text = jsonStr(get(o, "txt"));
            f.optA = jsonStr(get(o, "optA"));
            f.optB = jsonStr(get(o, "optB"));
            f.condA = jsonStr(get(o, "condA"));
            f.condB = jsonStr(get(o, "condB"));
            f.cmdA = jsonStr(get(o, "cmdA"));
            f.cmdB = jsonStr(get(o, "cmdB"));
            if (const Json* p = get(o, "pA");
                p && p->type == Json::Type::Number) {
                f.nextA = static_cast<i32>(p->number);
            }
            if (const Json* p = get(o, "pB");
                p && p->type == Json::Type::Number) {
                f.nextB = static_cast<i32>(p->number);
            }
            dc->falas.push_back(std::move(f));
        }
        dc->clampFields();   // os tetos da casa (64 falas / 200 chars)
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    // 1.2.12 — A ABA DIÁLOGOS escreve os WAYPOINTS do NPC selecionado (a
    // lista completa num comando; os nomes podres SALTA no percurso — o
    // contrato do npc::tick — e o teto kMaxWp corta na clamp)
    if (op == "npcSetWaypoints") {
        Handle h;
        if (!readHandle(cmd, "handle", h) || !H.scene ||
            !H.scene->get(h)) {
            elog::warn("bridge: npcSetWaypoints — TIC inválido");
            return;
        }
        NpcComp* nc = H.scene->components().npcs().find(h);
        if (!nc) {
            elog::warn("bridge: npcSetWaypoints — o TIC não tem NpcComp");
            return;
        }
        const Json* wp = get(cmd, "wp");
        if (!wp || wp->type != Json::Type::Array) {
            elog::warn("bridge: npcSetWaypoints — 'wp' tem de ser uma lista");
            return;
        }
        nc->waypoints.clear();
        for (const Json& w : wp->items) {
            if (w.type == Json::Type::String && !w.string.empty()) {
                nc->waypoints.push_back(w.string);
            }
        }
        if (const Json* d = get(cmd, "dlg");
            d && d->type == Json::Type::String) {
            nc->dialog = d->string;   // o link ao diálogo (o picker da aba)
            if (nc->dialog.size() > 64) {
                nc->dialog.resize(64);
            }
        }
        nc->clampFields();   // o teto 16 + o wpIndex válido
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    // fase/terreno T2 — A ESCULTURA: os params da toolbar (o modo vive NA
    // ENGINE — o MESMO contrato do gizmoMode; os campos ausentes ficam como
    // estão: a toolbar manda SÓ o que mexeu)
    if (op == "sculptSet") {
        if (!H.sculpt) {
            elog::error("bridge: sculptSet sem host de escultura");
            return;
        }
        terrain::SculptParams& sp = *H.sculpt;
        bool changed = false;
        if (const Json* t = cmd.find("tool");
            t && t->type == Json::Type::Number) {
            const i32 tool = static_cast<i32>(t->number);
            if (tool >= 0 &&
                tool < static_cast<i32>(terrain::kSculptToolCount)) {
                sp.tool = static_cast<terrain::SculptTool>(tool);
                changed = true;
                elog::info("bridge: escultura ferramenta %s",
                           terrain::sculptToolName(sp.tool));
            }
        }
        if (const Json* v = cmd.find("radius");
            v && v->type == Json::Type::Number) {
            sp.radius = static_cast<f32>(v->number);
            changed = true;
        }
        if (const Json* v = cmd.find("strength");
            v && v->type == Json::Type::Number) {
            sp.strength = static_cast<f32>(v->number);
            changed = true;
        }
        if (const Json* v = cmd.find("falloff");
            v && v->type == Json::Type::Number) {
            sp.falloff = static_cast<f32>(v->number);
            changed = true;
        }
        // fase/terreno T3 — a CAMADA do pincel de pintar (0 = a base)
        if (const Json* v = cmd.find("layer");
            v && v->type == Json::Type::Number) {
            const i32 L = static_cast<i32>(v->number);
            if (L >= 0 && L < static_cast<i32>(TerrainComp::kTexLayers)) {
                sp.paintLayer = static_cast<u32>(L);
                changed = true;
            }
        }
        if (changed) {
            sp.clampFields();   // a defesa da casa (a MESMA do feed)
            std::lock_guard<std::mutex> lk(S.mtx);
            S.snapshotDirty = true;
        }
        return;
    }

    // ---- 1.1.0: os COMANDOS DO REDESIGN (a descoberta e a edição) -------
    if (op == "undo" || op == "redo") {
        const Handle touched = (op == "undo" && H.undo) ? H.undo()
                               : (op == "redo" && H.redo) ? H.redo()
                               : Handle::invalid();
        std::lock_guard<std::mutex> lk(S.mtx);
        if (touched.valid()) S.dirty = true;
        S.snapshotDirty = true;
        return;
    }
    if (op == "duplicateTic") {
        Handle h;
        if (!readHandle(cmd, "handle", h)) return;
        if (H.duplicateTic) {
            const Handle dup = H.duplicateTic(h);
            if (dup.valid() && H.selected) {
                *H.selected = dup;   // o MESMO comportamento do menu C++
            }
            if (dup.valid()) {
                std::lock_guard<std::mutex> lk(S.mtx);
                S.dirty = true;
            }
        }
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "saveScene") {
        bool ok = false;
        if (H.saveScene) ok = H.saveScene();
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            S.lastSaveOk = ok;
            if (ok) S.dirty = false;   // gravado = limpo (o MESMO contrato do autosave)
            S.snapshotDirty = true;
        }
        Json r;   // o resultado também viaja no anel fs (a UI correlaciona)
        if (ok) fsOk(r, reqId, jstr("guardado"));
        else    fsErr(r, reqId, "falha ao guardar (ver consola)");
        std::lock_guard<std::mutex> lk(S.mtx);
        S.fsResults.push_back(std::move(r));
        if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
        return;
    }
    // 1.3.0 (AUDITORIA-TPS §6/§15) — AS CENAS NO COMPOSE: os MESMOS
    // motores dos menus C++ pela Host (criar/renomear/duplicar/apagar/
    // trocar). O resultado viaja no anel fs (a UI faz o toast); o
    // switch GRAVA a cena atual antes (nada se perde — o contrato de
    // sempre); o delete recusa a ATIVA (a engine devolve false).
    if (op == "sceneCreate" || op == "sceneRename" || op == "sceneDuplicate" ||
        op == "sceneDelete" || op == "sceneSwitch") {
        bool ok = false;
        bool hooked = false;
        if (op == "sceneCreate") {
            const std::string name = jsonStr(get(cmd, "name"));
            if (name.empty() || name.size() > 48) {
                Json r; fsErr(r, reqId, "nome de cena invalido");
                std::lock_guard<std::mutex> lk(S.mtx);
                S.fsResults.push_back(std::move(r));
                if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
                S.snapshotDirty = true;
                return;
            }
            if (H.sceneCreate) { hooked = true; ok = H.sceneCreate(name.c_str()); }
        } else {
            // os restantes ops todos trabalham por ÍNDICE do manifesto
            const f64 rawIdx = jsonNum(get(cmd, "idx"));
            if (rawIdx < 0.0 || rawIdx > 65535.0 || rawIdx != std::floor(rawIdx)) {
                Json r; fsErr(r, reqId, "indice de cena invalido");
                std::lock_guard<std::mutex> lk(S.mtx);
                S.fsResults.push_back(std::move(r));
                if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
                S.snapshotDirty = true;
                return;
            }
            const u32 idx = static_cast<u32>(rawIdx);
            if (op == "sceneRename") {
                const std::string name = jsonStr(get(cmd, "name"));
                if (name.empty() || name.size() > 48) {
                    Json r; fsErr(r, reqId, "nome de cena invalido");
                    std::lock_guard<std::mutex> lk(S.mtx);
                    S.fsResults.push_back(std::move(r));
                    if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
                    S.snapshotDirty = true;
                    return;
                }
                if (H.sceneRename) { hooked = true; ok = H.sceneRename(idx, name.c_str()); }
            } else if (op == "sceneDuplicate") {
                if (H.sceneDuplicate) { hooked = true; ok = H.sceneDuplicate(idx); }
            } else if (op == "sceneDelete") {
                if (H.sceneDelete) { hooked = true; ok = H.sceneDelete(idx); }
            } else {   // sceneSwitch
                if (H.sceneSwitch) { hooked = true; ok = H.sceneSwitch(idx); }
            }
        }
        if (!hooked) return;   // host velho: a UI nunca devia pedir
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            // só o CREATE e o SWITCH gravam a cena ATIVA (o motor escreve
            // o ficheiro dela antes da troca) — o rename/delete/duplicate
            // tocam o MANIFESTO e não limpam o dirty das edições em curso
            if (ok && (op == "sceneCreate" || op == "sceneSwitch")) {
                S.dirty = false;
            }
            S.snapshotDirty = true;
        }
        Json r;
        if (ok) fsOk(r, reqId, jstr("ok"));
        else    fsErr(r, reqId, "a engine recusou (ver consola — cena ativa apagada? nome duplicado?)");
        std::lock_guard<std::mutex> lk(S.mtx);
        S.fsResults.push_back(std::move(r));
        if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
        return;
    }
    // 1.3.0 (AUDITORIA-TPS §0.3) — AS ESCOLHAS DO DIÁLOGO DO AUTO-SAVE
    // (o MESMO código do diálogo C++ pela Host; o ask nasce no snapshot)
    if (op == "autosaveRecover") {
        bool ok = false;
        if (H.autosaveRecover) ok = H.autosaveRecover();
        Json r;
        if (ok) fsOk(r, reqId, jstr("recuperado"));
        else    fsErr(r, reqId, "o auto-save está corrompido — descartado");
        std::lock_guard<std::mutex> lk(S.mtx);
        S.fsResults.push_back(std::move(r));
        if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
        S.snapshotDirty = true;
        return;
    }
    if (op == "autosaveDiscard") {
        if (H.autosaveDiscard) H.autosaveDiscard();
        Json r; fsOk(r, reqId, jstr("descartado"));
        std::lock_guard<std::mutex> lk(S.mtx);
        S.fsResults.push_back(std::move(r));
        if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
        S.snapshotDirty = true;
        return;
    }
    // 1.3.2 (AUDITORIA-TPS §0 · a PARTE C da linha TPS) — A PARIDADE
    // DO EDITOR C++ QUE FALTAVA (as 4 linhas FALTA da matriz §0):
    if (op == "setPanMode") {
        // «PAN de 1 dedo» (a MÃOZINHA · ui/ViewportChrome.cpp:355 do C++):
        // o g_editor.panMode da ENGINE — o MESMO gate que o
        // updateCameraOrbit consome (o toque do buraco JÁ chega lá; faltava
        // o interruptor). O eco «editor.panMode» no snapshot.
        const Json* onV = get(cmd, "on");
        if (!H.setPanMode || !onV || onV->type != Json::Type::Bool) {
            elog::warn("bridge: setPanMode — recusado (valor ausente)");
            return;
        }
        H.setPanMode(onV->boolean);
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "alignCamToView") {
        // «Alinhar câmara à vista» (o ch==5 do menu ⋮ do C++ —
        // camgizmo::alignToView): o TIC selecionado com Transform3D ganha
        // a POSE da orbit de edição. O toast é da Host (o MESMO do C++).
        if (!H.alignCamToView) return;   // host velho: a UI nunca devia pedir
        if (H.alignCamToView(nullptr, 0)) {
            std::lock_guard<std::mutex> lk(S.mtx);
            S.dirty = true;   // o transform mudou (o save/autosave vê)
        }
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "pasteTic") {
        // «Colar TIC» (o choice 11 do menu ≡ do C++ — pasteAsNew + o push
        // do undo DENTRO da Host): o clipboard arma-se no duplicateTic
        // (o MESMO contrato do menu C++ — duplicar E armazenar). O eco
        // «editor.clip» no snapshot (a UI liga o botão com ELE).
        if (!H.pasteTic) return;
        const Handle pasted = H.pasteTic();
        if (pasted.valid()) {
            std::lock_guard<std::mutex> lk(S.mtx);
            S.dirty = true;   // a cena ganhou um TIC (o autosave vê)
        }
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "reparentTic") {
        Handle child, parent;
        if (!readHandle(cmd, "handle", child) ||
            !readHandle(cmd, "parent", parent, true)) return;
        if (H.reparentTic) {
            if (H.reparentTic(child, parent)) {
                std::lock_guard<std::mutex> lk(S.mtx);
                S.dirty = true;
            } else {
                elog::error("bridge: reparent recusado (alvo inválido ou "
                            "ciclo — a MESMA regra do drag C++)");
            }
            std::lock_guard<std::mutex> lk(S.mtx);
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "setSnap") {
        const f32 v = static_cast<f32>(jsonNum(get(cmd, "value")));
        if (H.setSnapValue) H.setSnapValue(v);
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "attachComponent") {
        execAttachComponent(S, cmd);
        return;
    }
    if (op == "detachComponent") {
        if (!H.scene) return;
        Handle h;
        if (!readHandle(cmd, "handle", h)) return;
        const std::string comp = jsonStr(get(cmd, "component"));
        Tic* t = H.scene->get(h);
        if (!t) {
            elog::error("bridge: detach em TIC inexistente");
            return;
        }
        if (comp == "Transform3D") {
            elog::error("bridge: o Transform é o corpo do TIC "
                        "(remover não é suportado — apague o TIC)");
            return;
        }
        if (!detachComponent(*H.scene, h, comp)) {
            elog::error("bridge: detach de '%s' falhou (não tinha um?)",
                        comp.c_str());
            return;
        }
        // Phase 1 Script: a same-frame reattach must not inherit the old VM.
        if (comp == "Script" && H.voni) H.voni->invalidateSource(h);
        elog::info("bridge: '%s' removido de '%s'", comp.c_str(),
                   t->name.c_str());
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            S.dirty = true;
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "setComponentProp") {
        if (!H.scene) return;
        Handle h;
        if (!readHandle(cmd, "handle", h)) return;
        const std::string comp = jsonStr(get(cmd, "component"));
        const std::string prop = jsonStr(get(cmd, "prop"));
        const Json* value = get(cmd, "value");
        Tic* t = H.scene->get(h);
        if (!t || !value) {
            elog::error("bridge: setComponentProp sem TIC/valor");
            return;
        }
        if (!setComponentPropValue(*H.scene, *t, comp, prop, *value)) {
            elog::error("bridge: propriedade '%s.%s' recusada "
                        "(fora da lista branca de edição)",
                        comp.c_str(), prop.c_str());
            return;
        }
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            S.dirty = true;
            S.snapshotDirty = true;
        }
        return;
    }

    // ---- operações de ficheiro (resultado assíncrono por reqId) ----------
    ProjectStorage* stp = H.storage ? H.storage() : nullptr;
    if (!stp) {
        if (op == "fsList") {
            elog::warn("bridge: fsList source='%s' req=%llu dir='%s' — sem projeto aberto",
                       listSource(cmd), static_cast<unsigned long long>(reqId),
                       logPath(jsonStr(get(cmd, "dir"), "<ausente>"), 120).c_str());
        }
        Json r; fsErr(r, reqId, "Não há projeto aberto.");
        std::lock_guard<std::mutex> lk(S.mtx);
        S.fsResults.push_back(std::move(r));
        if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
        S.snapshotDirty = true;
        return;
    }
    ProjectStorage& st = *stp;
    Json result;

    if (op == "fsList") {
        const Json* value = get(cmd, "dir");
        const bool hasDir = value && value->type == Json::Type::String;
        const std::string dir = hasDir ? value->string : "";
        const char* loggedDir = hasDir ? (dir.empty() ? "<root>" : "relativo") : "<ausente/inválido>";
        const auto safeDir = logPath(dir, 120);
        const auto root = logPath(st.root(), 256);
        const char* source = listSource(cmd);
        const auto loggedReqId = static_cast<unsigned long long>(reqId);
        if (!hasDir || (!dir.empty() && !validRelPath(dir))) {
            elog::warn("bridge: fsList source='%s' req=%llu dir=%s '%s' storage=%s root='%s' — caminho recusado",
                       source, loggedReqId, loggedDir, safeDir.c_str(), st.storageKind(), root.c_str());
            fsErr(result, reqId, "Caminho fora da pasta do projeto ou inválido.");
        } else {
            std::string err;
            Json entries = listDirJson(st, dir, err);
            if (err.empty()) {
                elog::info("bridge: fsList source='%s' req=%llu dir=%s '%s' storage=%s root='%s' — list ok (%zu)",
                           source, loggedReqId, loggedDir, safeDir.c_str(), st.storageKind(), root.c_str(), entries.items.size());
                Json payload = jobj();
                put(payload, "dir", jstr(dir));
                put(payload, "entries", std::move(entries));
                fsOk(result, reqId, std::move(payload));
            } else {
                elog::warn("bridge: fsList source='%s' req=%llu dir=%s '%s' storage=%s root='%s' — list falhou",
                           source, loggedReqId, loggedDir, safeDir.c_str(), st.storageKind(), root.c_str());
                fsErr(result, reqId, err);
            }
        }
    } else if (op == "fsMkdir") {
        // 1.2.10 (FASE 3.1 · R-078): a falha do storage é fsErr com mensagem
        // honesta — nunca «ok:true, data:false» (o silêncio que o dono odeia)
        const std::string dir = jsonStr(get(cmd, "dir"));
        if (!validOpPathValidated(dir)) fsErr(result, reqId, "caminho invalido");
        else if (st.makeDirs(dir)) fsOk(result, reqId, jbool(true));
        else fsErr(result, reqId, "a pasta '" + dir + "' não foi criada (a causa está no engine.log — provider lento ou recusa?)");
        if (H.refreshCatalog) H.refreshCatalog();
    } else if (op == "fsDelete") {
        const std::string rel = jsonStr(get(cmd, "rel"));
        if (!validOpPathValidated(rel)) fsErr(result, reqId, "caminho invalido");
        else if (st.remove(rel)) fsOk(result, reqId, jbool(true));
        else fsErr(result, reqId, "'" + rel + "' não foi apagado (a causa está no engine.log)");
        if (H.refreshCatalog) H.refreshCatalog();
    } else if (op == "fsRename" || op == "fsMove") {
        const std::string from = jsonStr(get(cmd, "from"));
        const std::string to   = jsonStr(get(cmd, "to"));
        if (!validOpPathValidated(from) || !validOpPathValidated(to)) {
            fsErr(result, reqId, "caminho invalido");
        } else if (st.rename(from, to)) {
            fsOk(result, reqId, jbool(true));
        } else {
            fsErr(result, reqId, "'" + from + "' não foi renomeado p/ '" + to + "' (a causa está no engine.log)");
        }
        if (H.refreshCatalog) H.refreshCatalog();
    } else if (op == "fsCopy") {
        const std::string from = jsonStr(get(cmd, "from"));
        const std::string to   = jsonStr(get(cmd, "to"));
        if (!validOpPathValidated(from) || !validOpPathValidated(to)) {
            fsErr(result, reqId, "caminho invalido");
        } else {
            std::vector<u8> bytes;
            bool ok = st.readBytes(from, bytes);
            if (ok) ok = st.writeBytes(to, bytes.data(), bytes.size());
            if (ok) fsOk(result, reqId, jbool(true));
            else fsErr(result, reqId, "a cópia de '" + from + "' p/ '" + to + "' falhou (a causa está no engine.log)");
        }
        if (H.refreshCatalog) H.refreshCatalog();
    } else if (op == "fsThumb") {
        // pede a miniatura de UM asset — o frameTick materializa devagar
        const std::string rel = jsonStr(get(cmd, "rel"));
        if (!validOpPathValidated(rel)) {
            fsErr(result, reqId, "caminho invalido");
        } else {
            {
                std::lock_guard<std::mutex> lk(S.mtx);
                if (std::find(S.thumbWanted.begin(), S.thumbWanted.end(), rel)
                        == S.thumbWanted.end()) {
                    S.thumbWanted.push_back(rel);
                }
            }
            Json payload = jobj();
            put(payload, "rel", jstr(rel));
            put(payload, "blobKey", jstr("thumb:" + rel));
            fsOk(result, reqId, std::move(payload));
        }
    } else if (op == "fsListPublic") {
        // o browser de IMPORT: lista UMA pasta PÚBLICA (Download/Documents
        // — o MESMO FileApi do overlay IMPORT do editor C++; o All Files
        // Access da app cobre a leitura). As entradas vêm com o caminho
        // ABSOLUTO para o fsImport seguinte.
        const std::string dir = jsonStr(get(cmd, "dir"));
        if (dir.empty() || dir[0] != '/') {
            fsErr(result, reqId, "caminho absoluto esperado");
        } else {
            std::vector<fileapi::DirEntry> entries;
            if (!fileapi::listDirEntries(dir, entries)) {
                fsErr(result, reqId, "pasta inacessivel: " + dir);
            } else {
                Json arr = jarr();
                for (const fileapi::DirEntry& e : entries) {
                    Json je = jobj();
                    put(je, "name", jstr(e.name));
                    put(je, "abs", jstr(e.path));
                    put(je, "dir", jbool(e.isDir));
                    put(je, "kind", jstr(e.isDir ? "folder"
                        : (e.kind == 'm' ? "mesh-src"
                        : (e.kind == 't' ? "image" : "file"))));
                    arr.items.push_back(std::move(je));
                }
                Json payload = jobj();
                put(payload, "dir", jstr(dir));
                put(payload, "entries", std::move(arr));
                fsOk(result, reqId, std::move(payload));
            }
        }
    } else if (op == "animAttachGm") {
        // 1.2.16 (Bloco D · a fase de paridade): o IMPORT da animação
        // EXPLÍCITO pela ponte — o MESMO attachGAnim do caminho 'g' do
        // apply do C++ (o retargeting POR NOME de joint com a contagem
        // dos que não mapeiam; o AnimationPlayer nasce se faltar). O
        // botão «Importar…» da timeline manda o .gm DEPOIS de o fsImport
        // o converter (o .gm irmão do glb/fbx importado).
        Handle hAnim = Handle::invalid();
        if (!readHandle(cmd, "handle", hAnim)) {
            fsErr(result, reqId, "Identificador do TIC inválido.");
        } else {
            const std::string gm = jsonStr(get(cmd, "gm"));
            Tic* tAnim = H.scene ? H.scene->get(hAnim) : nullptr;
            if (tAnim == nullptr) {
                fsErr(result, reqId, "O TIC já não existe na cena.");
            } else if (!validOpPathValidated(gm) || !st.exists(gm)) {
                fsErr(result, reqId,
                      "O ficheiro '" + gm +
                          "' não existe no projeto (importe-o primeiro).");
            } else {
                std::vector<u8> gmb;
                GAnimFile anim;
                std::string aerr;
                if (!st.readBytes(gm, gmb) || gmb.empty() ||
                    !readGAnim(gmb.data(), gmb.size(), anim, aerr)) {
                    fsErr(result, reqId,
                          "O ficheiro '" + gm + "' não é uma animação válida" +
                              (aerr.empty() ? std::string(".")
                                            : " — " + aerr));
                } else {
                    u32 unmapped = 0;
                    const u32 nAtt = attachGAnim(*H.scene, hAnim, anim,
                                                 &unmapped);
                    if (nAtt == 0) {
                        // a DISTINÇÃO honesta: 0 clips utilizáveis vs os
                        // NOMES que JÁ vivem no TIC (a guarda de duplicados
                        // da F3 — o dono que RE-importa vê o porquê, nunca
                        // um «sem clips» mentiroso)
                        bool duplicados = false;
                        if (const AnimationPlayer* pl =
                                tAnim->getComponent<AnimationPlayer>()) {
                            for (const AnimClip& src : anim.clips) {
                                if (src.tracks.empty()) continue;
                                for (const AnimClip& c : pl->clips) {
                                    if (c.name == src.name) {
                                        duplicados = true;
                                        break;
                                    }
                                }
                                if (duplicados) break;
                            }
                        }
                        fsErr(result, reqId,
                              duplicados
                                  ? std::string("Os clips do ficheiro já "
                                        "estão no TIC (duplicados não "
                                        "entram duas vezes).")
                                  : std::string("O ficheiro não tem clips "
                                        "utilizáveis."));
                    } else {
                        elog::info("bridge: animAttachGm '%s' ao TIC '%s' — "
                                   "%u clip(s), %u joint(s) sem mapa",
                                   gm.c_str(), tAnim->name.c_str(),
                                   (unsigned)nAtt, (unsigned)unmapped);
                        Json d = jobj();
                        put(d, "clips", jnum(static_cast<f64>(nAtt)));
                        put(d, "unmapped",
                            jnum(static_cast<f64>(unmapped)));
                        fsOk(result, reqId, std::move(d));
                        {
                            // a cena MUDOU (o padrão do setComponentProp —
                            // o autosave vê o attach como edição)
                            std::lock_guard<std::mutex> lk(S.mtx);
                            S.dirty = true;
                        }
                    }
                }
            }
        }
    } else if (op == "assetAssign") {
        // 1.2.19 (Bloco G · a fase de paridade): O PICKER DE ASSETS do
        // Inspector — o print do dono «não consigo atribuir a malha
        // importada ao Player». O op é a PORTA FINA da FONTE ÚNICA: o
        // host (main.cpp) corre o MESMO applyAssetPick do seletor C++
        // (o bind REAL do mesh/textura + o fit 0.8.9 + os 5 slots GTB1
        // + o undo); a bridge SÓ valida o envelope e ecoa o resultado
        // (o molde do fsImport → startImport — a semântica vive no main).
        Handle hAsset = Handle::invalid();
        if (!readHandle(cmd, "handle", hAsset)) {
            fsErr(result, reqId, "Identificador do TIC inválido.");
        } else {
            const std::string kind = jsonStr(get(cmd, "kind"));
            const std::string rel = jsonStr(get(cmd, "rel"));
            u32 slot = 0;
            if (const Json* s = get(cmd, "slot");
                s != nullptr && s->type == Json::Type::Number &&
                s->number >= 0.0 && s->number <= 4.0) {
                slot = static_cast<u32>(s->number);
            }
            if (kind != "mesh" && kind != "texture") {
                fsErr(result, reqId,
                      "Tipo de asset desconhecido: '" + kind + "'.");
            } else if (rel.find('\0') != std::string::npos) {
                fsErr(result, reqId, "Caminho de asset inválido.");
            } else if (H.assignAsset == nullptr) {
                fsErr(result, reqId,
                      "A atribuição de assets não está disponível.");
            } else {
                char msg[160] = "";
                if (H.assignAsset(hAsset, kind.c_str(), slot, rel.c_str(),
                                  msg, sizeof(msg))) {
                    Json d = jobj();
                    put(d, "msg", jstr(msg));
                    fsOk(result, reqId, std::move(d));
                    {
                        // a cena MUDOU (o MESMO padrão do setComponentProp)
                        std::lock_guard<std::mutex> lk(S.mtx);
                        S.dirty = true;
                    }
                } else {
                    fsErr(result, reqId,
                          msg[0] != '\0' ? std::string(msg)
                                         : std::string(
                                               "A atribuição falhou (a causa "
                                               "está no engine.log)."));
                }
            }
        }
    } else if (op == "terrainHeightmap") {
        // 1.2.19 (Bloco G): o IMPORT do HEIGHTMAP PNG do terreno — o
        // print do dono «não dá para importar terreno». O PNG lê-se do
        // STAGED do picker SAF (o MESMO contrato do src do fsImport —
        // caminho absoluto no cache privado da app); o host decodifica e
        // aplica à grelha (applyHeightmap) com undo.
        Handle hTer = Handle::invalid();
        if (!readHandle(cmd, "handle", hTer)) {
            fsErr(result, reqId, "Identificador do TIC inválido.");
        } else {
            const std::string src = jsonStr(get(cmd, "src"));
            f32 amp = 8.0f;
            if (const Json* a = get(cmd, "amp");
                a != nullptr && a->type == Json::Type::Number &&
                a->number > 0.0 && a->number < 10000.0) {
                amp = static_cast<f32>(a->number);
            }
            if (src.empty() || src.front() != '/' ||
                src.find('\0') != std::string::npos) {
                fsErr(result, reqId, "Ficheiro de importação inválido.");
            } else if (H.terrainHeightmap == nullptr) {
                fsErr(result, reqId,
                      "A importação de heightmap não está disponível.");
            } else {
                char msg[160] = "";
                if (H.terrainHeightmap(hTer, src.c_str(), amp, msg,
                                       sizeof(msg))) {
                    Json d = jobj();
                    put(d, "msg", jstr(msg));
                    fsOk(result, reqId, std::move(d));
                    {
                        // o terreno MUDOU (o autosave vê o import como edição)
                        std::lock_guard<std::mutex> lk(S.mtx);
                        S.dirty = true;
                    }
                } else {
                    fsErr(result, reqId,
                          msg[0] != '\0' ? std::string(msg)
                                         : std::string(
                                               "A importação do heightmap "
                                               "falhou (a causa está no "
                                               "engine.log)."));
                }
            }
        }
    } else if (op == "envHdri") {
        // 1.3.2 (AUDITORIA-TPS §4 · «o gap real: o HDRI») — O IMPORT DO
        // HDRI pela bridge: na tabela de reflexão o prop «hdri» é SÓ de
        // LEITURA (o ComponentProps não tem escritores); o import vivia
        // SÓ no navegador do editor C++ (browserImportHdri). O op é a
        // PORTA da FONTE ÚNICA: o host corre o NÚCLEO PARTILHADO (o
        // MESMO código do browser C++; o PNG lê-se do STAGED do picker
        // SAF — o MESMO contrato do src do terrainHeightmap/fsImport).
        Handle hEnv = Handle::invalid();
        if (!readHandle(cmd, "handle", hEnv)) {
            fsErr(result, reqId, "Identificador do TIC inválido.");
        } else {
            const std::string src = jsonStr(get(cmd, "src"));
            if (src.empty() || src.front() != '/' ||
                src.find('\0') != std::string::npos) {
                fsErr(result, reqId, "Ficheiro de importação inválido.");
            } else if (H.envHdri == nullptr) {
                fsErr(result, reqId,
                      "A importação de HDRI não está disponível.");
            } else {
                char msg[160] = "";
                if (H.envHdri(hEnv, src.c_str(), msg, sizeof(msg))) {
                    Json d = jobj();
                    put(d, "msg", jstr(msg[0] != '\0' ? msg
                                                     : "HDRI aplicado"));
                    fsOk(result, reqId, std::move(d));
                    {
                        // o Environment MUDOU (o autosave vê o import)
                        std::lock_guard<std::mutex> lk(S.mtx);
                        S.dirty = true;
                    }
                } else {
                    fsErr(result, reqId,
                          msg[0] != '\0' ? std::string(msg)
                                         : std::string(
                                               "A importação do HDRI "
                                               "falhou (a causa está no "
                                               "engine.log)."));
                }
            }
        }
    } else if (op == "fsImport") {
        const std::string src = jsonStr(get(cmd, "src"));
        const std::string name = jsonStr(get(cmd, "name"));
        if (!H.startImport) {
            fsErr(result, reqId, "Importação indisponível.");
        } else if (src.empty() || src.front() != '/' || src.find('\0') != std::string::npos ||
                   !validRelPath(name) || name.find('/') != std::string::npos) {
            fsErr(result, reqId, "Ficheiro de importação inválido.");
        } else if (!H.startImport(src.c_str(), name.c_str())) {
            fsErr(result, reqId, "Não foi possível iniciar a importação deste ficheiro.");
        } else {
            fsOk(result, reqId, jbool(true));  // trabalho aceite, ainda não concluído
        }
    } else if (op == "fsWriteText") {
        const std::string rel = jsonStr(get(cmd, "rel"));
        const std::string text = jsonStr(get(cmd, "text"));
        if (!validOpPathValidated(rel)) fsErr(result, reqId, "caminho invalido");
        else if (st.writeText(rel, text)) fsOk(result, reqId, jbool(true));
        else fsErr(result, reqId, "a gravação de '" + rel + "' falhou (a causa está no engine.log — provider lento ou recusa?)");
    } else {
        elog::error("bridge: comando desconhecido '%s'", op.c_str());
        Json r; fsErr(r, reqId, "comando desconhecido: " + op);
        result = std::move(r);
    }

    {
        std::lock_guard<std::mutex> lk(S.mtx);
        S.fsResults.push_back(std::move(result));
        if (S.fsResults.size() > 8) S.fsResults.erase(S.fsResults.begin());
        S.snapshotDirty = true;
    }
}

} // namespace

// ---------------------------------------------------------------------------
// 1.2.25 (o adendo V.ONI · Bloco F): o NÚCLEO do attach FORA do anonymous
// namespace (declarado no EditorBridge.h — a V.ONI chega pelo hook que o
// main instala no VoniSystem). O MESMO caminho do op de sempre: o registo
// da engine decide · o attachable/requires do CompMeta · a recusa honesta.
// ---------------------------------------------------------------------------
void markSnapshotDirty() {
    std::lock_guard<std::mutex> lk(g.mtx);
    g.snapshotDirty = true;
}

const char* attachComponentToTic(Scene& scene, Tic& t,
                                 const std::string& comp,
                                 std::string& detail) {
    auto& store = scene.components();
    const i32 typeId = store.registry().find(comp.c_str());
    if (typeId < 0) return "O componente não faz parte do registo da engine.";
    const CompMeta* meta = compMetaOf(comp.c_str());
    if (meta && !meta->attachable) {
        return meta->reason ? meta->reason
                            : "O componente não pode ser adicionado "
                              "manualmente.";
    }
    if (hasComponentNamed(scene, t.handle, comp)) {
        return "O TIC já tem este componente.";
    }
    if (meta && meta->requires &&
        !hasComponentNamed(scene, t.handle, meta->requires)) {
        const CompMeta* dep = compMetaOf(meta->requires);
        detail = "Requer ";
        detail += dep ? dep->label : meta->requires;
        detail += " neste mesmo TIC. Adicione-o primeiro.";
        return detail.c_str();
    }
    if (!store.registry().create(static_cast<u32>(typeId), store, t.handle)) {
        return "A engine não conseguiu criar o componente.";
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// API pública (o contrato vive no header)
// ---------------------------------------------------------------------------
void install(const Host& host) {
    {
        std::lock_guard<std::mutex> lk(g.mtx);
        g.host = host;
        g.installed = true;
        g.snapshotDirty = true;
        g.snapshot.clear();
        g.consoleTail.clear();
        g.consoleTailIds.clear();
        g.attachResults.clear();
        g.animationState = {};
        g.animationResults.clear();
        g.snapshotLineCount = 0;
        g.dirty = false;          // 1.1.0: o boot é limpo (o baseline do autosave)
        g.lastSaveOk = false;
        g.haveSelEcho = false;
        // 1.2.0: o rect do viewport NÃO sobrevive a um re-install (o layout
        // da UI recomeça — a engine segue o fallback até a UI publicar)
        g.viewportValid = false;
        g.viewport[0] = g.viewport[1] = g.viewport[2] = g.viewport[3] = 0.0f;
    }
    // 1.2.28 (R-086 · O BOOT PASSIVO): o poll passa a construir o snapshot
    // MÍNIMO do boot enquanto o arranque não completa (o 1.º frameTick
    // completo desliga — ver o publish do snapshot completo)
    boottrace::setPollBoot(true);
    elog::info("bridge: instalada (protocolo %u)", kProtocol);
}

void shutdown() {
    std::lock_guard<std::mutex> lk(g.mtx);
    g.installed = false;
    g.host = Host{};
    g.queue.clear();
    g.snapshot.clear();
    g.blobs.clear();
    g.blobUse.clear();
    g.thumbWanted.clear();
    g.fsResults.clear();
    g.attachResults.clear();
    g.animationState = {};
    g.animationResults.clear();
    g.overlay = false;
}

bool installed() {
    std::lock_guard<std::mutex> lk(g.mtx);
    return g.installed;
}

bool enqueueCommand(const char* json, size_t len) {
    std::lock_guard<std::mutex> lk(g.mtx);
    if (!g.installed || !json || !len) return false;
    if (g.queue.size() >= 512) {   // defesa: a UI doente não afoga a engine
        elog::error("bridge: fila de comandos cheia (512) — comando descartado");
        return false;
    }
    g.queue.emplace_back(json, len);
    // 1.2.4.4 — o ANEL dos últimos comandos (o dump do detector mostra o
    // «último comando enviado» mesmo depois da fila esvaziar): 8 entradas,
    // cada uma capada a 120 chars (o op + os argumentos essenciais chegam).
    {
        std::string last(json, std::min<size_t>(len, 120));
        if (len > 120) last += "…";
        g.cmdRing.push_back(std::move(last));
        while (g.cmdRing.size() > 8) g.cmdRing.pop_front();
    }
    return true;
}

// 1.2.4.4 — a SONDA (o contrato no EditorBridge.h): try_lock NUNCA espera —
// o dump do detector chama-a da thread do poll com a engine possivelmente
// presa DENTRO do mutex; uma espera aqui transformava o diagnóstico em
// vítima (o congelamento capturado morria no congelamento da captura).
std::string probe() {
    if (!g.mtx.try_lock()) {
        return "held=true — o mutex da bridge está PRESO neste instante\n"
               "(quem o segura é a pista: o dump das stacks nameia o suspeito)";
    }
    // tomamos o lock SEM esperar — largamos no fim (o RAII de uma linha)
    struct Rel {
        std::mutex& m;
        ~Rel() { m.unlock(); }
    } rel{g.mtx};
    std::string out = "held=false";
    out += "\nqueue=" + std::to_string(g.queue.size());
    out += "\ninstalled=" + std::string(g.installed ? "1" : "0");
    // 1.2.10 (FASE 3.1) — o retrato do I/O SAF no instante do travamento:
    // timeouts/failFast > 0 com a fila parada = o provider content:// é o
    // suspeito (a linha completa do detector, com o URI, está no engine.log
    // — "saf-io: TIMEOUT op=...")
    out += "\n" + storage::safIoStatsText();
    // 1.2.28 (R-086): o bloco «o estado do loop da engine» (o hook
    // engineLoopDiag da 1.2.26) SAIU do probe — o anel EngineLoopDiag foi
    // revertido; o estado do arranque vive nos ATÓMICOS do BootTrace e
    // chega à UI pelo campo "boot" do snapshot (o mínimo do poll)
    out += "\nultimos_comandos(" + std::to_string(g.cmdRing.size()) + "):";
    for (const std::string& c : g.cmdRing) {
        out += "\n  " + c;
    }
    return out;
}

// 1.2.4.4 — a PROFUNDIDADE atual da fila (o stress + o dump do detector);
// o MESMO mutex curto (a leitura é consistente com o enqueue).
size_t pendingCount() {
    std::lock_guard<std::mutex> lk(g.mtx);
    return g.queue.size();
}

// 1.2.28 (R-086 · O BOOT PASSIVO) — O SNAPSHOT MÍNIMO DO BOOT, construído
// na THREAD DO POLL (o snapshotCopy chama-o enquanto o arranque está
// pendente). O formato é o do publishBootState da 1.2.27 (a UI não muda:
// protocol + project + boot{ready, step, fail, retries, frames} + o TAIL
// do engine.log — os marcadores BOOT n/N chegam ao separador Consola
// MESMO com o motor parado); a diferença é a THREAD e a FONTE: os
// ATÓMICOS do BootTrace em vez da memória da engine (que NÃO toma um
// único mutex da bridge durante o arranque).
static std::string buildBootSnapshot(Shared& S) {
    const Host H = S.host;   // imutável pós-install (o padrão da casa)
    Json root = jobj();
    put(root, "protocol", jnum(kProtocol));
    put(root, "ok", jbool(false));   // sem snapshot de cena: o boot não
                                      // completou (honesto — nunca podre)
    {
        Json p = jobj();
        put(p, "name", jstr(H.projectName ? H.projectName() : ""));
        put(p, "scene", jstr(H.activeScene ? H.activeScene() : ""));
        put(root, "project", std::move(p));
    }
    {
        Json b = jobj();
        put(b, "ready", jbool(boottrace::g_ready.load(std::memory_order_relaxed)));
        put(b, "step", jstr(boottrace::stepName(
                 boottrace::g_step.load(std::memory_order_relaxed))));
        put(b, "fail", jstr(boottrace::failName(
                 boottrace::g_fail.load(std::memory_order_relaxed))));
        put(b, "retries", jnum(static_cast<double>(
                 boottrace::g_retries.load(std::memory_order_relaxed))));
        put(b, "frames", jnum(static_cast<double>(
                 boottrace::g_frames.load(std::memory_order_relaxed))));
        put(root, "boot", std::move(b));
    }
    {   // o MESMO tail do snapshot completo (o separador Consola lê-o);
        // o cache do tail vive sob S.mtx — o POLL é quem paga o lock agora
        std::vector<std::string> tail, tailIds;
        unsigned long long lineCount = 0;
        unsigned long long errCount = 0;
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            lineCount = elog::lineCount();
            errCount = elog::errCount();
            if (lineCount != S.snapshotLineCount) {
                S.snapshotLineCount = lineCount;
                S.consoleTail.clear();
                elog::readTail(S.consoleTail, 200, &S.consoleTailIds);
            }
            tail = S.consoleTail;
            tailIds = S.consoleTailIds;
        }
        Json con = jobj();
        put(con, "lines", jnum(static_cast<double>(lineCount)));
        put(con, "errors", jnum(static_cast<double>(errCount)));
        Json arr = jarr();
        for (const std::string& l : tail) arr.items.push_back(jstr(l));
        put(con, "tail", std::move(arr));
        Json ids = jarr();
        for (const std::string& id : tailIds) ids.items.push_back(jstr(id));
        put(con, "tailIds", std::move(ids));
        put(root, "console", std::move(con));
    }
    return root.dump();
}

std::string snapshotCopy() {
    // 1.2.28 (R-086 · O BOOT PASSIVO): enquanto o arranque está PENDENTE
    // (instalado e ainda sem o 1.º snapshot completo), o snapshot MÍNIMO
    // do boot nasce AQUI — na THREAD DO POLL (a JNI/Compose), NUNCA na
    // thread da engine: os ATÓMICOS do BootTrace (zero lock na engine) +
    // o tail do engine.log + o nome do projeto. O publishBootState da
    // 1.2.27 (a ENGINE a tomar o MUTEX da bridge a cada passo do arranque
    // — a única instrução NOVA entre o «áudio ATIVO» e o 6/6 no print do
    // C33 1.2.27) SAIU; a UI mantém o boot visível pelo MESMO campo
    // "boot" de sempre.
    if (g.installed && boottrace::bootPending()) {
        std::string s = buildBootSnapshot(g);
        std::lock_guard<std::mutex> lk(g.mtx);
        g.snapshot = s;
        return s;
    }
    std::lock_guard<std::mutex> lk(g.mtx);
    return g.snapshot;
}

bool blobCopy(const std::string& key, std::vector<u8>& out) {
    std::lock_guard<std::mutex> lk(g.mtx);
    const auto it = g.blobs.find(key);
    if (it == g.blobs.end()) return false;
    out = it->second;
    g.blobUse[key] = ++g.useCounter;
    return true;
}

std::string ping() {
    std::lock_guard<std::mutex> lk(g.mtx);
    if (!g.installed) return "nok";
    std::string s = "ok ";
    s += std::to_string(kProtocol);
    s += " ";
    s += (g.host.projectName ? g.host.projectName() : "");
    return s;
}

bool composeOverlayActive() {
    std::lock_guard<std::mutex> lk(g.mtx);
    return g.overlay;
}

bool composeViewportRect(f32 out[4]) {
    std::lock_guard<std::mutex> lk(g.mtx);
    if (!g.viewportValid) return false;
    out[0] = g.viewport[0]; out[1] = g.viewport[1];
    out[2] = g.viewport[2]; out[3] = g.viewport[3];
    return true;
}

// 1.2.29 — a JANELA DE PLAY (o molde do composeViewportRect; o main
// chama por frame enquanto o Play corre — o clamp ao content é DELE)
bool composePlayWindowRect(f32 out[4]) {
    std::lock_guard<std::mutex> lk(g.mtx);
    if (!g.playWindowValid) return false;
    out[0] = g.playWindow[0]; out[1] = g.playWindow[1];
    out[2] = g.playWindow[2]; out[3] = g.playWindow[3];
    return true;
}

void composePlayWindowClear() {
    std::lock_guard<std::mutex> lk(g.mtx);
    g.playWindowValid = false;
}

bool clampViewportToContent(f32 x, f32 y, f32 w, f32 h,
                            f32 cw, f32 ch, f32 out[4]) {
    // a interseção com o content-rect (a engine não desenha fora da
    // superfície dela; um rect que nasceu de um layout ROTACIONADO pode
    // passar do bordo por um frame)
    if (!(w >= 1.0f) || !(h >= 1.0f) || !(cw >= kViewportMinPx) ||
        !(ch >= kViewportMinPx)) {
        return false;
    }
    f32 x0 = x < 0.0f ? 0.0f : x;
    f32 y0 = y < 0.0f ? 0.0f : y;
    f32 x1 = x + w; if (x1 > cw) x1 = cw;
    f32 y1 = y + h; if (y1 > ch) y1 = ch;
    if (x1 - x0 < kViewportMinPx || y1 - y0 < kViewportMinPx) return false;
    out[0] = std::floor(x0); out[1] = std::floor(y0);
    out[2] = std::floor(x1) - out[0];
    out[3] = std::floor(y1) - out[1];
    return out[2] >= kViewportMinPx && out[3] >= kViewportMinPx;
}

void frameTick(f32 dt) {
    Shared& S = g;
    // 1.2.4.3 — a VIGIA acumula ANTES de tudo (o dt deste frame + os
    // uploads do draw do frame anterior + a fila que vai drenar)
    ++S.perfFrames;
    ++S.perfTotalTicks;
    S.perfMsLast = dt * 1000.0f;
    S.perfMsSum += S.perfMsLast;
    if (S.perfMsLast > S.perfMsMax) S.perfMsMax = S.perfMsLast;
    S.perfUploads += drainMeshUploads();
    // 1) drena os comandos (cópia da fila sob mutex curto; executa fora)
    std::deque<std::string> pending;
    {
        std::lock_guard<std::mutex> lk(S.mtx);
        if (!S.installed) return;
        pending.swap(S.queue);
    }
    S.perfQueueDrained += static_cast<u32>(pending.size());
    if (pending.size() > S.perfQueueMax) {
        S.perfQueueMax = static_cast<u32>(pending.size());
    }
    for (const std::string& c : pending) {
        Json cmd;
        if (Json::parse(c.c_str(), c.size(), cmd)) {
            execCommand(cmd);
        } else {
            elog::error("bridge: comando com JSON invalido (%zu bytes)",
                        c.size());
        }
    }
    animation::tick(S.host, S.animationState, dt, S.overlay);

    // 2) miniaturas: materializa até kThumbBudget por frame (o MESMO
    //    ThumbIndex do browser C++ — render sob demanda, pico de RAM =
    //    UM bloco; nunca bloqueia a listagem)
    {
        std::vector<std::string> want;
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            for (int i = 0; i < kThumbBudget && !S.thumbWanted.empty(); ++i) {
                want.push_back(S.thumbWanted.front());
                S.thumbWanted.pop_front();
            }
        }
        for (const std::string& rel : want) {
            ProjectStorage* stp = S.host.storage ? S.host.storage() : nullptr;
            if (!stp) continue;
            const std::string key = "thumb:" + rel;
            {
                std::lock_guard<std::mutex> lk(S.mtx);
                if (S.blobs.find(key) != S.blobs.end()) continue;
            }
            std::string err;
            if (!ThumbIndex::ensureThumb(*stp, rel, false, err)) {
                elog::info("bridge: thumb pendente '%s' (%s)",
                           rel.c_str(), err.c_str());
                continue;
            }
            const std::string thumbRel = ThumbIndex::relFor(rel);
            std::vector<u8> png;
            if (stp->readBytes(thumbRel, png) && !png.empty() &&
                png.size() <= kBlobMaxBytes) {
                std::lock_guard<std::mutex> lk(S.mtx);
                S.blobs[key] = std::move(png);
                S.blobUse[key] = ++S.useCounter;
                while (static_cast<int>(S.blobs.size()) > kBlobMaxEntries) {
                    // LRU: evict o menos usado recentemente
                    std::string oldest;
                    u64 best = ~0ull;
                    for (const auto& kv : S.blobUse) {
                        if (kv.second < best) { best = kv.second; oldest = kv.first; }
                    }
                    if (oldest.empty()) break;
                    S.blobs.erase(oldest);
                    S.blobUse.erase(oldest);
                }
                S.snapshotDirty = true;
            }
        }
    }

    // 3) publica o snapshot (sujo OU a cada 100 ms — consola/status vivem)
    {
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotTimer += dt;
        const bool due = S.snapshotDirty || S.snapshotTimer >= 0.1f;
        if (!due) return;
        S.snapshotTimer = 0.0f;
        S.snapshotDirty = false;
    }

    const Host H = S.host;
    Json root = jobj();
    put(root, "protocol", jnum(kProtocol));
    put(root, "ok", jbool(H.scene != nullptr));
    {
        Json p = jobj();
        put(p, "name", jstr(H.projectName ? H.projectName() : ""));
        put(p, "scene", jstr(H.activeScene ? H.activeScene() : ""));
        put(root, "project", std::move(p));
    }
    // 1.3.0 (AUDITORIA-TPS §6) — A LISTA DE CENAS (o menu «Cenas» da UI
    // Compose: o manifesto é a FONTE ÚNICA). Os nomes publicados são os
    // de EXIBIÇÃO (basename do rel sem extensão — o MESMO rótulo do menu
    // C++); os ops trocam por ÍNDICE (o manifesto pode ter nomes com
    // pontos — «main.001» — e o índice nunca ambigua).
    if (H.sceneCount && H.sceneAt && H.activeSceneIndex) {
        Json sc = jobj();
        put(sc, "active", jnum(H.activeSceneIndex()));
        Json arr = jarr();
        const u32 n = H.sceneCount();
        for (u32 i = 0; i < n; ++i) {
            const char* rel = nullptr;
            if (H.sceneAt(i, &rel) && rel && rel[0]) {
                // basename sem extensão (apresentação — o MESMO filtro do
                // sceneDisplayName; o rel cru nunca sai da bridge)
                const char* slash = std::strrchr(rel, '/');
                const char* base = slash ? slash + 1 : rel;
                const char* dot = std::strrchr(base, '.');
                const size_t len = dot && dot > base
                    ? static_cast<size_t>(dot - base) : std::strlen(base);
                arr.addItem(jstr(std::string(base, len)));
            }
        }
        put(sc, "list", std::move(arr));
        put(root, "scenes", std::move(sc));
    }
    // 1.3.0 (AUDITORIA-TPS §0.3) — O PEDIDO DE RECUPERAÇÃO DO AUTO-SAVE
    // (o diálogo C++ não corre com o overlay; a UI Compose pergunta pelo
    // MESMO g_editor.autoAsk — o campo SÓ existe quando há pedido)
    if (H.autosaveAskActive && H.autosaveAskActive()) {
        Json au = jobj();
        put(au, "ask", jbool(true));
        put(root, "autosave", std::move(au));
    }
    // 1.2.28 (R-086 · O BOOT PASSIVO): o estado do arranque no snapshot
    // COMPLETO — o MESMO campo "boot" do snapshot mínimo do poll (a UI lê
    // UM formato). Nasce dos ATÓMICOS do BootTrace (o hook bootState da
    // 1.2.27 SAIU — zero hooks, zero mutex no caminho do boot).
    {
        Json b = jobj();
        put(b, "ready", jbool(boottrace::g_ready.load(std::memory_order_relaxed)));
        put(b, "step", jstr(boottrace::stepName(
                 boottrace::g_step.load(std::memory_order_relaxed))));
        put(b, "fail", jstr(boottrace::failName(
                 boottrace::g_fail.load(std::memory_order_relaxed))));
        put(b, "retries", jnum(static_cast<double>(
                 boottrace::g_retries.load(std::memory_order_relaxed))));
        put(b, "frames", jnum(static_cast<double>(
                 boottrace::g_frames.load(std::memory_order_relaxed))));
        put(root, "boot", std::move(b));
    }
    {
        // 1.2.29: o eco da janela lê o estado PARTILHADO — o MESMO lock
        // do eco do viewport (o builder corre SEM o mtx; cada bloco que
        // lê S pega o seu)
        std::lock_guard<std::mutex> lk(S.mtx);
        Json p = jobj();
        put(p, "mode", jbool(H.playMode && *H.playMode));
        put(p, "paused", jbool(H.paused && *H.paused));
        // 1.2.29 — A JANELA DE PLAY: o eco do rect aceito (o par
        // comando→eco do contrato de sempre) + a PROPORÇÃO REAL da
        // engine (a UI realça o pill das Definições pelo valor que a
        // ENGINE tem — nunca pelo que ela própria mandou)
        Json w = jobj();
        put(w, "ok", jbool(S.playWindowValid));
        put(w, "x", jnum(S.playWindow[0]));
        put(w, "y", jnum(S.playWindow[1]));
        put(w, "w", jnum(S.playWindow[2]));
        put(w, "h", jnum(S.playWindow[3]));
        put(p, "window", std::move(w));
        put(p, "aspect",
            jstr(H.playAspectLabel ? H.playAspectLabel() : "auto"));
        // 1.3.5 — A CÂMARA DE JOGO (o aviso «sem câmara» da janela de
        // Play: true = a cena TEM câmara ATIVA; false cai na câmara do
        // EDITOR — o dono via o enquadramento estranho sem saber a causa)
        put(p, "camera", jbool(H.playHasCamera && H.playHasCamera()));
        put(root, "play", std::move(p));
    }
    put(root, "overlay", jbool(composeOverlayActive()));
    put(root, "animation", animation::snapshot(H, S.animationState));
    if (!S.animationResults.empty()) {
        Json results = jarr();
        for (const auto& result : S.animationResults) results.addItem(result);
        put(root, "animationResults", std::move(results));
    }
    if (H.viewportRenderMode && H.viewportRenderMeter) {
        const auto& m = *H.viewportRenderMeter;
        const auto& f = m.presented;
        Json render = jobj();
        put(render, "requested", jnum(*H.viewportRenderMode));
        put(render, "mode", jnum(f.mode));
        put(render, "width", jnum(f.rendered.width));
        put(render, "height", jnum(f.rendered.height));
        put(render, "viewportW", jnum(f.viewport.width));
        put(render, "viewportH", jnum(f.viewport.height));
        put(render, "offscreen", jbool(f.offscreen));
        put(render, "limited", jbool(f.limited));
        put(render, "fallback", jbool(f.fallback));
        put(render, "fps", jnum(m.fps));
        put(render, "baseline", jnum(m.baseline));
        put(root, "viewportRender", std::move(render));

    }
    if (H.authoredLightingEnabled && H.authoredLightingCpuMs && H.authoredLightingSubmitted) {
        Json lighting = jobj();
        const bool enabled = *H.authoredLightingEnabled;
        const f32 cpuMs = *H.authoredLightingCpuMs;
        put(lighting, "enabled", jbool(enabled));
        if (enabled && std::isfinite(cpuMs) && cpuMs >= 0.0f) {
            put(lighting, "cpuMs", jnum(cpuMs));
        }
        put(lighting, "submitted", jnum(enabled ? *H.authoredLightingSubmitted : 0u));
        put(root, "authoredLighting", std::move(lighting));
    }
    // 1.2.0 — o ECO do rect do viewport (o par comando→eco: a UI confirma
    // que a engine ACEITOU o rect dela; o decode 1.1.0 ignora o campo —
    // aditivo, o protocolo segue 2). ok=false = ainda nenhum rect válido
    // (a engine segue o fallback panelsRect e a UI SABE disso).
    {
        std::lock_guard<std::mutex> lk(S.mtx);
        Json vp = jobj();
        put(vp, "ok", jbool(S.viewportValid));
        put(vp, "x", jnum(S.viewport[0]));
        put(vp, "y", jnum(S.viewport[1]));
        put(vp, "w", jnum(S.viewport[2]));
        put(vp, "h", jnum(S.viewport[3]));
        put(root, "viewport", std::move(vp));
    }
    if (H.gizmoMode) {
        put(root, "gizmoMode", jnum(H.gizmoMode()));
    }
    // 1.2.10 (FASE 3.2) — o estado das CAMADAS do viewport (os toggles da
    // toolbar lêem A ENGINE — a fonte única; session-only)
    if (H.viewportLayer) {
        Json layers = jobj();
        bool on = false;
        if (H.viewportLayer("grid", &on)) put(layers, "grid", jbool(on));
        if (H.viewportLayer("gizmos", &on)) put(layers, "gizmos", jbool(on));
        // 1.2.31: a camada dos COLISORES visíveis (o toggle da barra do
        // viewport lê A ENGINE — a fonte única de sempre)
        if (H.viewportLayer("colliders", &on)) {
            put(layers, "colliders", jbool(on));
        }
        // 1.3.0: a camada dos GLIFOS DE ÍCONES (o altifalante do Som +
        // o losango dos TICs de campo — o MESMO modelo do colliders)
        if (H.viewportLayer("icons", &on)) {
            put(layers, "icons", jbool(on));
        }
        // 1.3.5: a camada da GRELHA EM PLAY (o toggle explícito do chrome
        // da janela; default OFF — o jogo é o dono do ecrã)
        if (H.viewportLayer("playGrid", &on)) {
            put(layers, "playGrid", jbool(on));
        }
        put(root, "viewportLayers", std::move(layers));
    }
    // 1.2.11 (FASE 4 · o Canva do dono): a ÁRVORE DE UI com os rects
    // RESOLVIDOS (o MESMO colecta+resolve do drawUiViewport do editor C++
    // — âncoras + safe-area + containers; o Kotlin desenha o canvas POR
    // ESTES rects, NUNCA replica as fórmulas). O joystick e os botões
    // acao/acao2 vêm como itens do tipo "joystick"/"botao" com os rects
    // do layoutFor do TouchControls (aparecem no canvas E NÃO SÓ em Play)
    if (H.uiStage) {
        f32 sw = 0.0f, sh = 0.0f, ins[4] = {0, 0, 0, 0};
        H.uiStage(&sw, &sh, ins);
        if (sw > 0.0f && sh > 0.0f && H.scene) {
            ui::UiTreeView tv;
            const safe::Insets insets{ins[0], ins[1], ins[2], ins[3]};
            if (ui::collectUiTree(*H.scene, sw, sh, insets, tv, false)) {
                Json uiT = jobj();
                put(uiT, "w", jnum(sw));
                put(uiT, "h", jnum(sh));
                put(uiT, "root", jnum(static_cast<double>(
                    (static_cast<u64>(tv.root.generation) << 32) |
                    tv.root.index)));
                // o resolver (o MESMO do editor C++; o teto de 32 do draw)
                ui::CanvasLayout lay[32];
                const u32 nLay = tv.canvas.elements.size() < 32
                    ? static_cast<u32>(tv.canvas.elements.size()) : 32;
                ui::resolveCanvasLayout(tv.canvas, sw, sh, insets, lay, nLay);
                Json items = jarr();
                for (size_t i = 0; i < tv.tics.size() && i < nLay; ++i) {
                    const Tic* t = H.scene->get(tv.tics[i]);
                    if (!t) continue;
                    const UiElement& e = tv.canvas.elements[i];
                    Json it = jobj();
                    put(it, "h", jnum(static_cast<double>(
                        (static_cast<u64>(t->handle.generation) << 32) |
                        t->handle.index)));
                    put(it, "n", jstr(t->name));
                    put(it, "kind", jstr(uiElementKindName(e.kind)));
                    const ui::CanvasLayout& L = lay[i];
                    put(it, "x", jnum(L.rect.x));
                    put(it, "y", jnum(L.rect.y));
                    put(it, "w", jnum(L.rect.w));
                    // a altura é "ht" — o "h" JÁ é o HANDLE (duas chaves
                    // "h" no mesmo objeto: o org.json lê a 1.ª para as
                    // duas — apanhado na FASE 1.2.11 do c33_virtual)
                    put(it, "ht", jnum(L.rect.h));
                    put(it, "rot", jnum(e.rot));
                    put(it, "vis", jbool(L.shown));
                    put(it, "op", jnum(t->visible ? 1.0 : 0.0));
                    put(it, "parent", jnum(L.parentIdx >= 0
                        ? static_cast<double>(L.parentIdx) : -1.0));
                    // 1.3.7 (AUDITORIA-UI §4-C4) — o PONTO DE ÂNCORA no
                    // palco (o MESMO sítio do elementRect; o gizmo do
                    // Canva desenha a cruz AQUILO — a engine calcula, o
                    // Kotlin desenha por estes números)
                    {
                        f32 ax = ins[0];
                        if (e.anchorH == UiElement::AnchorH::Center) {
                            ax = sw * 0.5f;
                        } else if (e.anchorH == UiElement::AnchorH::Right) {
                            ax = sw - ins[2];
                        }
                        f32 ay = ins[1];
                        if (e.anchorV == UiElement::AnchorV::Middle) {
                            ay = sh * 0.5f;
                        } else if (e.anchorV == UiElement::AnchorV::Bottom) {
                            ay = sh - ins[3];
                        }
                        put(it, "ax", jnum(ax));
                        put(it, "ay", jnum(ay));
                    }
                    items.items.push_back(std::move(it));
                }
                // o joystick + os botões de acção (acao/acao2) de CADA TIC
                // com TouchControls — os rects do layoutFor (aparecem no
                // canvas do EDITOR, não só em Play — o pedido do dono)
                {
                    const auto& tcs = H.scene->components().touchControls();
                    for (u32 i = 0; i < tcs.size(); ++i) {
                        const Tic* t = H.scene->get(tcs.owner(i));
                        if (!t || !t->active) continue;
                        const TouchControls& tc = tcs.at(i);
                        const TouchControls::Layout lo = tc.layoutFor(sw, sh);
                        auto putCtl = [&](const char* kind, const char* name,
                                          f32 x, f32 y, f32 w, f32 h) {
                            Json it = jobj();
                            put(it, "h", jnum(static_cast<double>(
                                (static_cast<u64>(t->handle.generation) << 32) |
                                t->handle.index)));
                            put(it, "n", jstr(name));
                            put(it, "kind", jstr(kind));
                            put(it, "x", jnum(x));
                            put(it, "y", jnum(y));
                            put(it, "w", jnum(w));
                            put(it, "ht", jnum(h));   // "ht" — o "h" é o handle
                            put(it, "rot", jnum(0.0));
                            put(it, "vis", jbool(true));
                            put(it, "op", jnum(1.0));
                            put(it, "parent", jnum(-1.0));
                            items.items.push_back(std::move(it));
                        };
                        putCtl("joystick", t->name.c_str(),
                               lo.joyCX - lo.joyR, lo.joyCY - lo.joyR,
                               lo.joyR * 2.0f, lo.joyR * 2.0f);
                        putCtl("botao", "acao",
                               lo.btnX, lo.btnY, lo.btnW, lo.btnH);
                        putCtl("botao", "acao2",
                               lo.btn2X, lo.btn2Y, lo.btn2W, lo.btn2H);
                    }
                }
                put(uiT, "items", std::move(items));
                put(root, "uiTree", std::move(uiT));
            }
        }
    }
    {   // 1.3.7 (AUDITORIA-UI §4-C1) — o PREVIEW do Canva: {v, png?}. O
        // png (base64 do render da ENGINE pelo MESMO código do Play) viaja
        // SÓ quando a versão AVANÇA (a UI cacheia por v — nunca por poll);
        // sem render pedido = o v de sempre sem png (o Canva desenha o que
        // tem em cache).
        std::lock_guard<std::mutex> lk(S.mtx);
        Json pv = jobj();
        put(pv, "v", jnum(static_cast<double>(S.uiPreviewVersion)));
        if (S.uiPreviewVersion != S.uiPreviewSent &&
            !S.uiPreviewB64.empty()) {
            put(pv, "png", jstr(S.uiPreviewB64));
            S.uiPreviewSent = S.uiPreviewVersion;
        }
        put(root, "uiPreview", std::move(pv));
    }
    {   // 1.2.11 (FASE 4 · a aba Áudio do dono): os CLIPES do projeto, o
        // MISTURADOR por barramento e o PREVIEW — objeto ADITIVO (a
        // bridge velha não publica; a UI mostra o vazio honesto)
        Json au = jobj();
        if (H.audioClipCount) {
            Json clips = jarr();
            const u32 n = H.audioClipCount();
            for (u32 i = 0; i < n && i < 256; ++i) {
                const char* rel = nullptr;
                f32 secs = 0.0f;
                const char* codec = nullptr;
                if (H.audioClipInfo && H.audioClipInfo(i, &rel, &secs, &codec)
                    && rel) {
                    Json c = jobj();
                    put(c, "n", jstr(rel));
                    put(c, "secs", jnum(secs));
                    put(c, "codec", jstr(codec ? codec : "?"));
                    clips.items.push_back(std::move(c));
                }
            }
            put(au, "clips", std::move(clips));
        }
        {   // o misturador (os 3 barramentos canónicos; default 1)
            Json mix = jobj();
            const char* const buses[3] = {"efeitos", "musica", "interface"};
            for (const char* bus : buses) {
                f32 g = 1.0f;
                if (H.audioBusGain) {
                    H.audioBusGain(bus, &g);
                }
                put(mix, bus, jnum(g));
            }
            put(au, "mixer", std::move(mix));
        }
        if (H.audioPreviewClip) {   // o preview (clip vazio = parado)
            Json pv = jobj();
            const char* rel = H.audioPreviewClip();
            put(pv, "clip", jstr(rel ? rel : ""));
            f32 pos = H.audioPreviewPos ? H.audioPreviewPos() : -1.0f;
            put(pv, "pos", jnum(pos));
            put(au, "preview", std::move(pv));
        }
        put(root, "audio", std::move(au));
    }
    {   // 1.2.19 (Bloco G · a fase de paridade) — o CATÁLOGO DE ASSETS do
        // picker do Inspector: a MESMA lista do seletor C++ (o
        // refreshCatalog do main é a FONTE ÚNICA — assets/*.gmesh +
        // meshes/ legado; assets/*.gtext + textures/ legado). Objeto
        // ADITIVO (a bridge velha não publica; o picker mostra o vazio
        // honesto «importe na aba Assets»).
        if (H.assetCount) {
            Json as = jobj();
            static const char* const kAssetKinds[2] = {"mesh", "texture"};
            static const char* const kAssetKeys[2] = {"meshes", "textures"};
            for (int k = 0; k < 2; ++k) {
                Json arr = jarr();
                const u32 n = H.assetCount(kAssetKinds[k]);
                for (u32 i = 0; i < n && i < 256; ++i) {
                    const char* rel =
                        H.assetAt ? H.assetAt(kAssetKinds[k], i) : nullptr;
                    if (rel != nullptr) {
                        arr.items.push_back(jstr(rel));
                    }
                }
                put(as, kAssetKeys[k], std::move(arr));
            }
            put(root, "assets", std::move(as));
        }
    }
    {   // 1.2.12 (ADR-008 · FASE 5) — a ABA DIÁLOGOS: o conteúdo do TIC
        // SELECIONADO com DialogComp (as falas completas — a aba edita
        // por dlgSetFalas) e o do TIC com NpcComp (waypoints + link),
        // mais a LISTA dos TICs de diálogo da cena (os pickers). ADITIVO
        // (o decode velho ignora; a aba mostra o vazio honesto)
        if (H.scene) {
            Json dg = jobj();
            Json dlgTics = jarr();   // todos os TICs com DialogComp (pickers)
            H.scene->forEachActive([&](const Tic& t) {
                if (H.scene->components().dialogs().find(t.handle)) {
                    dlgTics.items.push_back(jstr(t.name));
                }
            });
            put(dg, "tics", std::move(dlgTics));
            if (H.selected && H.scene->get(*H.selected)) {
                const Tic* st = H.scene->get(*H.selected);
                if (const DialogComp* dc =
                        H.scene->components().dialogs().find(st->handle)) {
                    Json falas = jarr();
                    for (const DialogComp::Fala& f : dc->falas) {
                        Json o = jobj();
                        put(o, "quem", jstr(f.who));
                        put(o, "txt", jstr(f.text));
                        put(o, "optA", jstr(f.optA));
                        put(o, "optB", jstr(f.optB));
                        put(o, "pA", jnum(static_cast<f64>(f.nextA)));
                        put(o, "pB", jnum(static_cast<f64>(f.nextB)));
                        put(o, "condA", jstr(f.condA));
                        put(o, "condB", jstr(f.condB));
                        put(o, "cmdA", jstr(f.cmdA));
                        put(o, "cmdB", jstr(f.cmdB));
                        falas.items.push_back(std::move(o));
                    }
                    Json sel = jobj();
                    put(sel, "nome", jstr(st->name));
                    put(sel, "falas", std::move(falas));
                    put(dg, "selecionado", std::move(sel));
                }
                if (const NpcComp* nc =
                        H.scene->components().npcs().find(st->handle)) {
                    Json sel = jobj();
                    put(sel, "nome", jstr(st->name));
                    Json wps = jarr();
                    for (const std::string& w : nc->waypoints) {
                        wps.items.push_back(jstr(w));
                    }
                    put(sel, "wp", std::move(wps));
                    put(sel, "spd", jnum(nc->speed));
                    put(sel, "loop", jbool(nc->loop));
                    put(sel, "dlg", jstr(nc->dialog));
                    put(dg, "npc", std::move(sel));
                }
            }
            put(root, "dialogs", std::move(dg));
        }
    }
    {   // 1.1.0 — o estado do EDITOR que faltava à toolbar (undo/redo/snap)
        Json ed = jobj();
        put(ed, "canUndo", jbool(H.canUndo && *H.canUndo));
        put(ed, "canRedo", jbool(H.canRedo && *H.canRedo));
        // 1.2.4.4 — a PROFUNDIDADE do undo (aditiva; null = não publicada)
        if (H.undoDepth) put(ed, "undoDepth", jnum(H.undoDepth()));
        if (H.snapValue) put(ed, "snap", jnum(*H.snapValue));
        // 1.3.2 — O ECO DO PARITY §0 (ADITIVO — o decode antigo ignora):
        // o PAN de 1 dedo (o toggle da mãozinha lê AQUI) e o clipboard do
        // Colar (o duplicateTic arma; o pasteTic consome)
        if (H.panMode) put(ed, "panMode", jbool(*H.panMode));
        if (H.clipArmed) put(ed, "clip", jbool(*H.clipArmed));
        put(ed, "lastSaveOk", jbool(S.lastSaveOk));
        put(root, "editor", std::move(ed));
        // fase/terreno T2 — o estado da ESCULTURA (a toolbar lê AQUI: os
        // params vivem NA ENGINE; o grupo só se mostra com um TerrenoComp
        // selecionado — o inspector publica o componente). ADITIVO: o
        // decode antigo ignora a chave sem mentir (o padrão viewportRect)
        if (H.sculpt) {
            Json sc = jobj();
            put(sc, "tool", jnum(static_cast<f64>(
                                 static_cast<u8>(H.sculpt->tool))));
            put(sc, "radius", jnum(H.sculpt->radius));
            put(sc, "strength", jnum(H.sculpt->strength));
            put(sc, "falloff", jnum(H.sculpt->falloff));
            put(sc, "layer", jnum(H.sculpt->paintLayer));   // T3
            put(root, "sculpt", std::move(sc));
        }
        // o DIRTY (mutação por comando OU arrasto do gizmo — o eco do
        // transform do selecionado muda sem comando quando o gizmo age)
        bool gizmoDirty = false;
        if (H.scene && H.selected && H.scene->get(*H.selected)) {
            const Tic* t = H.scene->get(*H.selected);
            const Transform3D* tf =
                H.scene->components().transforms().find(t->handle);
            if (tf) {
                f32 ex = 0.0f, ey = 0.0f, ez = 0.0f;
                Quat::toEuler(tf->rot, ex, ey, ez);
                const f32 cur[9] = {tf->pos.x, tf->pos.y, tf->pos.z,
                                    ex, ey, ez,
                                    tf->scale.x, tf->scale.y, tf->scale.z};
                // a troca de seleção REPOE o eco (comparar o transform de
                // OUTRO TIC contra o eco velho seria um falso positivo)
                const bool sameTic =
                    S.haveSelEcho && S.selEchoHandle == t->handle.index;
                if (sameTic) {
                    for (int i = 0; i < 9; ++i) {
                        if (std::abs(cur[i] - S.selEcho[i]) > 1e-6f) {
                            gizmoDirty = true;
                            break;
                        }
                    }
                }
                std::memcpy(S.selEcho, cur, sizeof(cur));
                S.selEchoHandle = t->handle.index;
                S.haveSelEcho = true;
            } else {
                S.haveSelEcho = false;
            }
        } else {
            S.haveSelEcho = false;
        }
        put(root, "dirty", jbool(S.dirty || gizmoDirty));
    }
    if (H.scene) {
        // 1.1.0 — O CATÁLOGO (a descoberta real; o custo é o rebuild do
        // JSON de alguns presets/componentes a cada publicação suja,
        // e o throttle de 100ms já limita a frequência)
        put(root, "catalog", catalogJson(*H.scene));
    }
    {
        Json st = jobj();
        if (H.fps) put(st, "fps", jnum(*H.fps));
        if (H.drawStats) {
            put(st, "verts", jnum(H.drawStats->vertices));
            put(st, "drawCalls", jnum(H.drawStats->drawCalls));
            put(st, "instances", jnum(H.drawStats->instancesMerged));
        }
        if (H.scene) put(st, "tics", jnum(H.scene->count()));
        put(root, "stats", std::move(st));
    }
    {   // 1.2.4.3 — a JANELA DE PERF (aditiva: a bridge velha não a
        // publica e o decode 1.2.4.2 ignora-a sem mentir). O frame do MOTOR
        // (o dt de cada frameTick), os uploads de geometria drenados e a
        // fila da bridge — a vigia do «colar» do dono no C33. ZERA aqui.
        Json perf = jobj();
        put(perf, "frames", jnum(static_cast<f64>(S.perfFrames)));
        put(perf, "tick", jnum(static_cast<f64>(S.perfTotalTicks)));
        put(perf, "frameMs", jnum(static_cast<f64>(S.perfMsLast)));
        put(perf, "frameAvgMs", jnum(S.perfFrames
                                         ? static_cast<f64>(S.perfMsSum /
                                                            S.perfFrames)
                                         : 0.0));
        put(perf, "frameMaxMs", jnum(static_cast<f64>(S.perfMsMax)));
        put(perf, "uploads", jnum(static_cast<f64>(S.perfUploads)));
        put(perf, "queueDrained",
            jnum(static_cast<f64>(S.perfQueueDrained)));
        put(perf, "queueMax", jnum(static_cast<f64>(S.perfQueueMax)));
        put(root, "perf", std::move(perf));
        S.perfFrames = 0;
        S.perfMsSum = 0.0f;
        S.perfMsMax = 0.0f;
        S.perfUploads = 0;
        S.perfQueueDrained = 0;
        S.perfQueueMax = 0;
    }
    if (H.scene) {
        const Handle sel = H.selected ? *H.selected : Handle::invalid();
        put(root, "selection", handleJson(sel));
        put(root, "hierarchy", hierarchyJson(*H.scene));
        Json insp = inspectorJson(*H.scene, sel, H.voni);
        if (insp.type != Json::Type::Null) {
            put(root, "inspector", std::move(insp));
        }
    }
    {   // consola: o tail só relê quando a contagem de linhas MUDOU
        std::vector<std::string> tail, tailIds;
        unsigned long long lineCount = 0;
        unsigned long long errCount = 0;
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            lineCount = elog::lineCount();
            errCount = elog::errCount();
            if (lineCount != S.snapshotLineCount) {
                S.snapshotLineCount = lineCount;
                S.consoleTail.clear();
                elog::readTail(S.consoleTail, 200, &S.consoleTailIds);
            }
            tail = S.consoleTail;
            tailIds = S.consoleTailIds;
        }
        Json con = jobj();
        put(con, "lines", jnum(static_cast<double>(lineCount)));
        put(con, "errors", jnum(static_cast<double>(errCount)));
        Json arr = jarr();
        for (const std::string& l : tail) arr.items.push_back(jstr(l));
        put(con, "tail", std::move(arr));
        Json ids = jarr();
        for (const std::string& id : tailIds) ids.items.push_back(jstr(id));
        put(con, "tailIds", std::move(ids));
        put(root, "console", std::move(con));
    }
    {   // fs results (anel de 8)
        std::vector<Json> fsr;
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            fsr = S.fsResults;
        }
        Json arr = jarr();
        for (const Json& r : fsr) arr.items.push_back(r);
        put(root, "fsResults", std::move(arr));
    }
    {   // ecos de attach (anel de 32; strings para IDs sem arredondamento)
        Json arr = jarr();
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            arr.items.assign(S.attachResults.begin(), S.attachResults.end());
        }
        put(root, "attachResults", std::move(arr));
    }
    {   // import job (atómicos — leitura segura da thread da engine)
        Json imp = jobj();
        if (H.importActive) {
            put(imp, "active", jbool(H.importActive->load()));
            put(imp, "bytesDone", jnum(static_cast<double>(
                H.importBytesDone ? H.importBytesDone->load() : 0)));
            put(imp, "bytesTotal", jnum(static_cast<double>(
                H.importBytesTotal ? H.importBytesTotal->load() : 0)));
        }
        put(root, "import", std::move(imp));
    }

    const std::string json = root.dump();
    std::lock_guard<std::mutex> lk(S.mtx);
    S.snapshot = json;
    // 1.2.28 (R-086 · O BOOT PASSIVO): o snapshot COMPLETO acabou de ser
    // publicado — o poll do boot DESLIGA (a partir daqui o snapshotCopy
    // devolve o publicado; o arranque completou e a engine tem frames)
    boottrace::setPollBoot(false);
}

animation::DrawPose animationPreviewDraw() {
    return animation::DrawPose(g.host, g.animationState);
}

} // namespace bridge
} // namespace vv
