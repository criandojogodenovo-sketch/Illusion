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
// componentes com as SUAS propriedades. Cada propriedade traz os METADADOS
// de edição: o "id" (o contrato do setComponentProp), "w" (editável), o
// tipo (n=número, b=booleano, s=texto, a=array de números, e=escolha) e os limites
// (min/max/step — os limites dos componentes; o setComponentProp
// RE-aplica clampFields na escrita: a defesa vive nos DOIS lados).
// w=0 é a leitura honesta — a UI marca «só leitura», nunca finge edição.
// ---------------------------------------------------------------------------
void prop(Json& arr, const char* id, const char* k, const std::string& v,
          bool w = false, const char* t = "s",
          double mn = 0.0, double mx = 0.0, double st = 0.0,
          bool hex = false) {
    Json p = jobj();
    put(p, "id", jstr(id));
    put(p, "k", jstr(k));
    put(p, "v", jstr(v));
    put(p, "w", jbool(w));
    put(p, "t", jstr(t));
    if (t[0] == 'n' || t[0] == 'a') {
        put(p, "min", jnum(mn));
        put(p, "max", jnum(mx));
        put(p, "step", jnum(st));
    }
    if (hex) put(p, "hex", jbool(true));   // a UI desenha o chip de cor
    arr.items.push_back(std::move(p));
}
void propNum(Json& arr, const char* id, const char* k, double v, bool w,
             double mn, double mx, double st) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.4g", v);
    prop(arr, id, k, std::string(buf), w, "n", mn, mx, st);
}
void propBool(Json& arr, const char* id, const char* k, bool v, bool w) {
    prop(arr, id, k, v ? "sim" : "não", w, "b");
}
// um array de f32 como "a,b,…" (a UI parte por vírgula; cores com hex=true)
void propVec(Json& arr, const char* id, const char* k, const f32* v, int n,
             bool w, double mn, double mx, double st, bool hex = false) {
    std::string s;
    char buf[32];
    for (int i = 0; i < n; ++i) {
        if (i) s += ",";
        std::snprintf(buf, sizeof(buf), "%.4g", static_cast<double>(v[i]));
        s += buf;
    }
    prop(arr, id, k, s, w, "a", mn, mx, st, hex);
}

struct LightKindChoice {
    Light::Kind kind;
    const char* id;
    const char* label;
};
constexpr LightKindChoice kLightKinds[] = {
    {Light::Kind::Directional, "directional", "Direcional"},
    {Light::Kind::Point, "point", "Pontual"},
    {Light::Kind::Spot, "spot", "Spot"},
};

void lightKindProp(Json& arr, Light::Kind kind) {
    const char* selected = kLightKinds[0].id;
    Json choices = jarr();
    for (const auto& k : kLightKinds) {
        if (k.kind == kind) selected = k.id;
        Json entry = jobj();
        put(entry, "id", jstr(k.id));
        put(entry, "label", jstr(k.label));
        choices.items.push_back(std::move(entry));
    }
    prop(arr, "kind", "Tipo", selected, true, "e");
    put(arr.items.back(), "choices", std::move(choices));
}

// 1.2.11 (FASE 4 · o Canva): as ESCOLHAS do Control — o MESMO vocabulário
// canónico do .goni (uiActionName/uiAlignName/uiTextStyleName e as
// âncoras left|center|right / top|middle|bottom do serializer); a UI nunca
// inventa ids — o parse da whitelist lê por ESTAS strings
void controlChoiceProp(Json& arr, const char* id, const char* k,
                       const char* selected, std::initializer_list<std::pair<const char*, const char*>> options) {
    Json choices = jarr();
    for (const auto& opt : options) {
        Json entry = jobj();
        put(entry, "id", jstr(opt.first));
        put(entry, "label", jstr(opt.second));
        choices.items.push_back(std::move(entry));
    }
    prop(arr, id, k, selected, true, "e");
    put(arr.items.back(), "choices", std::move(choices));
}
void controlAnchorProp(Json& arr, const char* id, const char* k, int v,
                       bool vertical) {
    if (vertical) {
        controlChoiceProp(arr, id, k,
                          v == 0 ? "top" : v == 1 ? "middle" : "bottom",
                          {{"top", "Topo"}, {"middle", "Meio"}, {"bottom", "Fundo"}});
    } else {
        controlChoiceProp(arr, id, k,
                          v == 0 ? "left" : v == 1 ? "center" : "right",
                          {{"left", "Esquerda"}, {"center", "Centro"}, {"right", "Direita"}});
    }
}
void controlTextStyleProp(Json& arr, UiElement::TextStyle s) {
    const char* id = uiTextStyleName(s);
    controlChoiceProp(arr, "estilo", "estilo", id,
                      {{"normal", "Normal"}, {"negrito", "Negrito"},
                       {"italico", "Itálico"}});
}
void controlAlignProp(Json& arr, UiElement::Align a) {
    const char* id = uiAlignName(a);
    controlChoiceProp(arr, "align", "alinhamento", id,
                      {{"start", "Início"}, {"center", "Centro"}, {"end", "Fim"}});
}
void controlActionProp(Json& arr, UiElement::Action a) {
    const char* id = uiActionName(a);
    controlChoiceProp(arr, "acao", "ação", id,
                      {{"none", "Nenhuma"}, {"show", "Mostrar painel"},
                       {"hide", "Esconder painel"}, {"toggle", "Alternar painel"},
                       {"scene", "Carregar cena"}, {"spawn", "Spawn de preset"},
                       {"trans", "Transição de cena"}});
}

// 1.2.9 (ADR-006) — o TIPO de vegetação (o MESMO molde do Light: a
// escolha pelo id canónico SEM acento — o vocabulário do .goni)
struct VegKindChoice {
    VegKind kind;
    const char* id;
    const char* label;
};
constexpr VegKindChoice kVegKinds[] = {
    {VegKind::Capim, "capim", "Capim"},
    {VegKind::Arbusto, "arbusto", "Arbusto"},
    {VegKind::Arvore, "arvore", "Árvore"},
};

void vegKindProp(Json& arr, VegKind kind) {
    const char* selected = kVegKinds[0].id;
    Json choices = jarr();
    for (const auto& k : kVegKinds) {
        if (k.kind == kind) selected = k.id;
        Json entry = jobj();
        put(entry, "id", jstr(k.id));
        put(entry, "label", jstr(k.label));
        choices.items.push_back(std::move(entry));
    }
    prop(arr, "tipo", "Tipo", selected, true, "e");
    put(arr.items.back(), "choices", std::move(choices));
}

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

Json componentsJson(Scene& s, const Tic& t, VoniSystem* voni) {
    const auto& cs = s.components();
    Json list = jarr();

    if (const MeshRenderer* mr = cs.meshRenderers().find(t.handle)) {
        compHead(list, "MeshRenderer", "Malha 3D");
        Json& o = *compBody(list);
        Json p = jarr();
        prop(p, "mesh", "malha",
             mr->meshPath.empty() ? "(primitiva)" : mr->meshPath);
        // 1.2.4.3 — A SECÇÃO MATERIAL (os 5 SLOTS do C++ antigo, EDITÁVEIS:
        // o caminho escreve-se como o tex do Terreno — o draw resolve a ref
        // e a viewport muda no frame seguinte)
        prop(p, "tex", "albedo",
             mr->texPath.empty() ? "(sem)" : mr->texPath, true, "s");
        prop(p, "texNormal", "normal map",
             mr->texNormal.empty() ? "(sem)" : mr->texNormal, true, "s");
        prop(p, "texMetalRough", "rugosidade/metálico",
             mr->texMetalRough.empty() ? "(sem)" : mr->texMetalRough, true, "s");
        prop(p, "texEmissive", "emissivo",
             mr->texEmissive.empty() ? "(sem)" : mr->texEmissive, true, "s");
        prop(p, "texOcclusion", "oclusão",
             mr->texOcclusion.empty() ? "(sem)" : mr->texOcclusion, true, "s");
        propVec(p, "tint", "tint", mr->tint, 3, true, 0.0, 1.0, 0.05, true);
        propNum(p, "lod", "dist. LOD", mr->lodDistance, true, 0.0, 1000.0, 0.5);
        propBool(p, "instancing", "instancing", mr->instancing, true);
        propBool(p, "streaming", "streaming", mr->streaming, true);
        // 1.2.6 (FASE A · A.6) — os FACTORES DE MATERIAL POR TIC (-1 =
        // mantém o do .gmesh; o gate `matfOn` liga o bloco inteiro)
        propNum(p, "metal", "metálico", mr->metalFactor, true, -1.0, 1.0, 0.05);
        propNum(p, "rough", "rugosidade", mr->roughFactor, true, -1.0, 1.0, 0.05);
        propNum(p, "emissive", "emissivo", mr->emissFactor[0], true, 0.0, 1.0, 0.05);
        propBool(p, "matfOn", "factores ligados", mr->matFactorsOn, true);
        put(o, "props", std::move(p));
    }
    if (const Light* stored = cs.lights().find(t.handle)) {
        Light light = *stored;
        light.clampFields();
        compHead(list, "Light", "Luz");
        Json p = jarr();
        lightKindProp(p, light.kind);
        propBool(p, "enabled", "Ativa", light.enabled, true);
        propVec(p, "color", "Cor (RGB linear)", light.color, 3, true, 0, 1, 0.01, true);
        propNum(p, "intensity", "Intensidade", light.intensity, true,
                0, Light::kMaxIntensity, 0.1);
        if (light.kind != Light::Kind::Directional) {
            propNum(p, "range", "Alcance (unid. do mundo)", light.range, true,
                    Light::kMinRange, Light::kMaxRange, 0.1);
        }
        if (light.kind == Light::Kind::Spot) {
            propNum(p, "innerAngleDeg", "Meio-ângulo interno (°)", light.innerAngleDeg, true,
                    0, light.outerAngleDeg, 1);
            propNum(p, "outerAngleDeg", "Meio-ângulo externo (°)", light.outerAngleDeg, true,
                    Light::kMinOuterAngleDeg, Light::kMaxOuterAngleDeg, 1);
        }
        put(*compBody(list), "props", std::move(p));
    }
    if (const CameraComp* c = cs.cameras().find(t.handle)) {
        compHead(list, "Camera", "Câmara");
        Json& o = *compBody(list);
        Json p = jarr();
        propNum(p, "fov", "fov °", c->fovY, true, 1.0, 170.0, 1.0);
        propNum(p, "near", "near", c->nearZ, true, 0.05, 10.0, 0.05);
        propNum(p, "far", "far", c->farZ, true, 0.2, 2000.0, 1.0);
        prop(p, "projection", "projeção", c->projectionName(c->projection),
             true, "s");
        propNum(p, "orthoSize", "ortho", c->orthoSize, true, 0.1, 100.0, 0.1);
        propBool(p, "showFrustum", "frustum", c->showFrustum, true);
        put(o, "props", std::move(p));
    }
    if (const BodyComp* b = cs.bodies().find(t.handle)) {
        compHead(list, "BodyComp", "Corpo 3D");
        Json& o = *compBody(list);
        Json p = jarr();
        prop(p, "type", "tipo", b->typeName(b->type), true, "s");
        prop(p, "shape", "forma", b->shapeName(b->shape), true, "s");
        propNum(p, "velx", "vel x", b->velocity.x, false, -100.0, 100.0, 0.1);
        propNum(p, "vely", "vel y", b->velocity.y, false, -100.0, 100.0, 0.1);
        propBool(p, "grounded", "no chão", b->grounded, false);
        // 1.2.6 (A.2): a restituição 0..1 (0 = assenta, o de sempre)
        propNum(p, "rest", "restituição", b->restitution, true, 0.0, 1.0, 0.05);
        // 1.2.8 (ADR-011): o PERFIL DE VENTO (nenhum = o de sempre; folha/
        // árvore abanam, bola deriva — os parâmetros vivem na TABELA
        // kWindProfiles, aferrada por pins)
        prop(p, "windp", "perfil vento",
             windProfileName(b->windProfile), true, "s");
        put(o, "props", std::move(p));
    }
    if (const ColliderComp* col = cs.colliders().find(t.handle)) {
        compHead(list, "Collider", "Colisores");
        Json& o = *compBody(list);
        Json p = jarr();
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d",
                     static_cast<int>(col->shapes.size()));
        prop(p, "nshapes", "formas", buf);
        // 1.2.6 (A.1): a edição é da 1.ª forma (as extra são da cena por
        // código/serializer — o gizmo por forma é fase futura, ADR-001)
        if (!col->shapes.empty()) {
            const ColliderComp::Shape& s = col->shapes.front();
            prop(p, "form", "forma", ColliderComp::formName(s.form), true, "s");
            propNum(p, "cx", "centro x", s.center.x, true, -10.0, 10.0, 0.1);
            propNum(p, "cy", "centro y", s.center.y, true, -10.0, 10.0, 0.1);
            propNum(p, "cz", "centro z", s.center.z, true, -10.0, 10.0, 0.1);
            if (s.form == ColliderComp::Form::Box ||
                s.form == ColliderComp::Form::OBB) {
                propNum(p, "he", "meia-extensão", s.halfExtents.x, true,
                        0.05, 20.0, 0.1);
            } else if (s.form == ColliderComp::Form::Sphere) {
                propNum(p, "r", "raio", s.radius, true, 0.05, 20.0, 0.1);
            } else {
                propNum(p, "r", "raio", s.radius, true, 0.05, 20.0, 0.1);
                propNum(p, "hh", "meia-altura", s.halfHeight, true, 0.05,
                        20.0, 0.1);
            }
            propBool(p, "trigger", "trigger", s.trigger, true);
            propNum(p, "mask", "camadas", s.mask, true, 0.0, 255.0, 1.0);
        }
        put(o, "props", std::move(p));
    }
    if (const RopeComp* rc = cs.ropes().find(t.handle)) {
        compHead(list, "RopeComp", "Corda");
        Json& o = *compBody(list);
        Json p = jarr();
        propNum(p, "segs", "elos", static_cast<f64>(rc->segments), true,
                2.0, 24.0, 1.0);
        propNum(p, "len", "comprimento", rc->length, true, 0.1, 20.0, 0.1);
        propNum(p, "r", "raio", rc->radius, true, 0.01, 0.5, 0.01);
        put(o, "props", std::move(p));
    }
    // 1.2.9 (ADR-006) — A ÁGUA: cor/transparência/altura de onda no
    // Inspector (o pedido do dono: «cor, transparência e altura de onda
    // editáveis no Inspector»; a PEGADA é a escala do Transform — o
    // contrato do nível SIMPLES)
    if (const WaterComp* wc = cs.waters().find(t.handle)) {
        compHead(list, "AguaComp", "Água");
        Json& o = *compBody(list);
        Json p = jarr();
        propVec(p, "cor", "cor", wc->color, 3, true, 0.0, 1.0, 0.05, true);
        propNum(p, "alpha", "transparência", wc->alpha, true, 0.05, 1.0,
                0.05);
        propNum(p, "wave", "altura de onda", wc->waveHeight, true, 0.0,
                1.0, 0.01);
        propBool(p, "active", "ativa", wc->active, true);
        put(o, "props", std::move(p));
    }
    // 1.2.9 (ADR-006) — A VEGETAÇÃO: tipo/raio/densidade/semente (a
    // plantação por Inspector do pedido do dono)
    if (const VegetationComp* vc = cs.vegetations().find(t.handle)) {
        compHead(list, "VegetationComp", "Vegetação");
        Json& o = *compBody(list);
        Json p = jarr();
        vegKindProp(p, vc->kind);
        propNum(p, "raio", "raio", vc->radius, true, 0.5, 20.0, 0.5);
        propNum(p, "densidade", "densidade", vc->density, true, 0.1,
                20.0, 0.5);
        propNum(p, "semente", "semente", static_cast<f64>(vc->seed), true,
                1.0, 9999.0, 1.0);
        propBool(p, "active", "ativa", vc->active, true);
        put(o, "props", std::move(p));
    }
    // 1.2.12 (ADR-008 · FASE 5) — O DIÁLOGO: o CONTEÚDO (falas/opções/
    // condições/comandos) edita-se na ABA Diálogos do dock (o MESMO
    // contrato do Canva: UM editor por domínio); o Inspector mostra a
    // CONTAGEM (só leitura — w=0 NÃO entra no R-078: não há edição a
    // perder) com a dica honesta de onde editar
    if (const DialogComp* dc = cs.dialogs().find(t.handle)) {
        compHead(list, "DialogComp", "Diálogo");
        Json& o = *compBody(list);
        Json p = jarr();
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%d",
                      static_cast<int>(dc->falas.size()));
        prop(p, "falas", "falas", buf);
        put(o, "props", std::move(p));
        put(o, "hint", jstr("as falas e as opções editam-se na aba "
                             "Diálogos do painel inferior"));
    }
    // 1.2.12 (ADR-008 · FASE 5) — O NPC: os escalares no Inspector (a
    // LISTA de waypoints e a ligação são da ABA Diálogos — o picker de
    // TICs vive lá; o caminho R-078 completo: publish + whitelist +
    // serializer "wp"/"spd"/"loop"/"dlg")
    if (const NpcComp* nc = cs.npcs().find(t.handle)) {
        compHead(list, "NpcComp", "NPC");
        Json& o = *compBody(list);
        Json p = jarr();
        propNum(p, "spd", "velocidade", nc->speed, true,
                static_cast<double>(NpcComp::kSpeedMin),
                static_cast<double>(NpcComp::kSpeedMax), 0.1);
        propBool(p, "loop", "percurso fechado", nc->loop, true);
        char wpBuf[32];
        std::snprintf(wpBuf, sizeof(wpBuf), "%d",
                      static_cast<int>(nc->waypoints.size()));
        prop(p, "wps", "waypoints", wpBuf);
        put(o, "props", std::move(p));
        put(o, "hint", jstr("os waypoints e o diálogo ligado editam-se na "
                             "aba Diálogos do painel inferior"));
    }
    if (const AnimationPlayer* a = cs.animators().find(t.handle)) {
        compHead(list, "AnimationPlayer", "Animação");
        Json& o = *compBody(list);
        Json p = jarr();
        propBool(p, "playing", "a tocar", a->playing, true);
        propNum(p, "time", "tempo s", a->time, false, 0.0, 3600.0, 0.1);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d",
                      static_cast<int>(a->clips.size()));
        prop(p, "clips", "clips", buf);
        put(o, "props", std::move(p));
    }
    if (const ScriptComp* sc = cs.scripts().find(t.handle)) {
        compHead(list, "Script", "Script (Elegen Script)");
        Json& o = *compBody(list);
        Json p = jarr();
        propBool(p, "autoPlay", "autoPlay", sc->autoPlay, true);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d", 1 + static_cast<int>(
            std::count(sc->source.begin(), sc->source.end(), '\n')));
        prop(p, "linhas", "linhas", buf);
        put(o, "props", std::move(p));
        script::describe(o, voni, s, t.handle, *sc);
    }
    if (const AudioPlayer* ap = cs.audioPlayers().find(t.handle)) {
        compHead(list, "AudioPlayer", "Áudio");
        Json& o = *compBody(list);
        Json p = jarr();
        prop(p, "clip", "clip", ap->clipPath.empty() ? "(sem)" : ap->clipPath,
             true, "s");
        propNum(p, "volume", "volume", ap->volume, true, 0.0, 1.0, 0.05);
        propNum(p, "pitch", "pitch", ap->pitch, true, 0.5, 2.0, 0.05);
        propBool(p, "loop", "loop", ap->loop, true);
        propBool(p, "autoplay", "autoplay", ap->autoplay, true);
        // 1.2.11 (FASE 4): o BARRAMENTO do misturador (a ESCOLHA pelo id
        // canónico — o vocabulário do .goni e da aba Áudio)
        {
            const char* sel = audioPlayerBusName(ap->bus);
            controlChoiceProp(p, "bus", "barramento", sel,
                              {{"efeitos", "Efeitos"}, {"musica", "Música"},
                               {"interface", "Interface"}});
        }
        // 1.2.11: o 3D — o posicional + os raios min/máx (a atenuação pela
        // distância; o wireframe do editor desenha EXATAMENTE estes raios)
        propBool(p, "posicional", "3D", ap->posicional, true);
        if (ap->posicional) {
            propNum(p, "rint", "dist. mín", ap->raioInterno, true,
                    0.1, 200.0, 0.5);
            propNum(p, "rext", "dist. máx", ap->raioExterno, true,
                    0.2, 500.0, 0.5);
        }
        put(o, "props", std::move(p));
    }
    if (const ParticleEmitter* pe = cs.particleEmitters().find(t.handle)) {
        compHead(list, "ParticleEmitter", "Emissor de partículas");
        Json& o = *compBody(list);
        Json p = jarr();
        propNum(p, "max", "máx. part.", pe->maxParticles, true, 1, 2000, 10);
        propNum(p, "lifetime", "vida s", pe->lifetime, true, 0.1, 20.0, 0.1);
        propNum(p, "spawnR", "raio spawn", pe->spawnRadius, true,
                0.15, 60.0, 0.05);
        propNum(p, "size0", "tamanho in.", pe->startSize, true, 0.0, 4.0, 0.05);
        propNum(p, "size1", "tamanho fin.", pe->endSize, true, 0.0, 4.0, 0.05);
        propVec(p, "vel", "velocidade", pe->velocity, 3, true, -20.0, 20.0, 0.1);
        propVec(p, "grav", "gravidade", pe->gravity, 3, true, -20.0, 20.0, 0.1);
        propVec(p, "col0", "cor inicial", pe->startColor, 4, true,
                0.0, 1.0, 0.05, true);
        propVec(p, "col1", "cor final", pe->endColor, 4, true,
                0.0, 1.0, 0.05, true);
        prop(p, "tex", "textura",
             pe->texturePath.empty() ? "(procedural)" : pe->texturePath);
        propBool(p, "active", "ativo", pe->active, true);
        put(o, "props", std::move(p));
    }
    if (const Environment* we = cs.environments().find(t.handle)) {
        compHead(list, "Environment", "WorldEnvironment");
        Json& o = *compBody(list);
        Json p = jarr();
        {   // 1.2.4.3 — o tipo do céu como ESCOLHA (era texto e a lista
            // branca lia NÚMERO — qualquer edição gravava 0 às escondidas)
            const char* sel =
                we->skyType == Environment::kSkyTypeProcedural
                    ? "procedural" : "solida";
            prop(p, "skyType", "céu", sel, true, "e");
            Json skyChoices = jarr();
            const char* const ids[] = {"solida", "procedural"};
            const char* const labels[] = {"cor sólida", "procedural"};
            for (int i = 0; i < 2; ++i) {
                Json entry = jobj();
                put(entry, "id", jstr(ids[i]));
                put(entry, "label", jstr(labels[i]));
                skyChoices.items.push_back(std::move(entry));
            }
            put(p.items.back(), "choices", std::move(skyChoices));
        }
        propVec(p, "skyColor", "cor do céu", we->skyColor, 4, true,
                0.0, 1.0, 0.05, true);
        propVec(p, "horizon", "horizonte", we->skyColorHorizon, 3, true,
                0.0, 1.0, 0.05, true);
        propVec(p, "zenith", "zénite", we->skyColorZenith, 3, true,
                0.0, 1.0, 0.05, true);
        propVec(p, "sun", "cor do sol", we->sunColor, 3, true,
                0.0, 1.0, 0.05, true);
        propVec(p, "sunDir", "dir. do sol", we->sunDirection, 3, true,
                -1.0, 1.0, 0.05);
        propNum(p, "coverage", "cobertura", we->cloudCoverage, true,
                0.0, 1.0, 0.05);
        propNum(p, "speed", "vel. nuvens", we->cloudSpeed, true,
                0.0, 0.2, 0.005);
        propNum(p, "tod", "hora do dia", we->timeOfDay, true, 0.0, 24.0, 0.25);
        propBool(p, "autoCycle", "ciclo auto", we->autoCycle, true);
        propNum(p, "cycle", "vel. ciclo", we->dayCycleSpeed, true,
                0.0, 1.0, 0.05);
        propNum(p, "height", "altura nuvens", we->cloudHeight, true,
                0.25, 4.0, 0.05);
        propNum(p, "starDensity", "dens. estrelas", we->starDensity,
                true, 0.0, 1.0, 0.05);
        propNum(p, "starBright", "brilho estrelas", we->starBrightness,
                true, 0.0, 1.0, 0.05);
        propNum(p, "moonPhase", "fase da lua", we->moonPhase, true,
                0.0, 1.0, 0.05);
        propNum(p, "moonBright", "brilho da lua", we->moonBrightness,
                true, 0.0, 1.0, 0.05);
        propNum(p, "fogDensity", "névoa", we->fogDensity, true, 0.0, 1.0, 0.05);
        propVec(p, "fogColor", "cor da névoa", we->fogColor, 4, true,
                0.0, 1.0, 0.05, true);
        propNum(p, "ambient", "ambiente", we->ambient, true, 0.0, 4.0, 0.05);
        prop(p, "hdri", "HDRI", we->hdriPath.empty() ? "(sem)" : we->hdriPath);
        propBool(p, "active", "ativo", we->active, true);
        put(o, "props", std::move(p));
    }
    if (const WindTIC* w = cs.winds().find(t.handle)) {
        compHead(list, "WindTIC", "Vento global");
        Json& o = *compBody(list);
        Json p = jarr();
        propVec(p, "dir", "direção", w->windDirection, 3, true, -1.0, 1.0, 0.05);
        propNum(p, "strength", "força", w->windStrength, true, 0.0, 10.0, 0.1);
        propBool(p, "active", "ativo", w->active, true);
        put(o, "props", std::move(p));
    }
    if (const AmbientEnvironment* ae = cs.ambients().find(t.handle)) {
        compHead(list, "AmbientEnvironment", "Clima");
        Json& o = *compBody(list);
        Json p = jarr();
        prop(p, "weather", "clima",
             ae->weatherType == AmbientEnvironment::kWeatherRain ? "chuva"
             : ae->weatherType == AmbientEnvironment::kWeatherSnow ? "neve"
             : ae->weatherType == AmbientEnvironment::kWeatherStorm ? "trovoada"
             : "nenhum", true, "s");
        propNum(p, "intensity", "intensidade", ae->intensity, true,
                0.0, 1.0, 0.05);
        prop(p, "target", "alvo (nome)", ae->targetEmitter, true, "s");
        propBool(p, "active", "ativo", ae->active, true);
        put(o, "props", std::move(p));
    }
    if (const TerrainComp* ter = cs.terrains().find(t.handle)) {
        compHead(list, "TerrenoComp", "Terreno");
        Json& o = *compBody(list);
        Json p = jarr();
        propNum(p, "chunksX", "chunks X", ter->chunksX, true,
                TerrainComp::kChunksMin, TerrainComp::kChunksMax, 1);
        propNum(p, "chunksZ", "chunks Z", ter->chunksZ, true,
                TerrainComp::kChunksMin, TerrainComp::kChunksMax, 1);
        propNum(p, "chunkWorld", "lado chunk", ter->chunkWorld, true,
                TerrainComp::kChunkWorldMin, TerrainComp::kChunkWorldMax, 1);
        propNum(p, "lod1", "LOD 1 dist.", ter->lod1, true, 0.0,
                TerrainComp::kLodMax, 1);
        propNum(p, "lod2", "LOD 2 dist.", ter->lod2, true, 0.0,
                TerrainComp::kLodMax, 1);
        propVec(p, "tint", "tint", ter->tint, 3, true, 0.0, 1.0, 0.05, true);
        prop(p, "tex", "textura base",
             ter->texPath.empty() ? "(tint)" : ter->texPath, true, "s");
        // fase/terreno T3 — as camadas pintáveis 1..3 (o caminho entra por
        // AQUI; o PESO entra pelo PINCEL — «pintar» na toolbar do viewport)
        for (u32 k = 1; k < TerrainComp::kTexLayers; ++k) {
            char label[24];
            std::snprintf(label, sizeof(label), "textura camada %u", k);
            char propKey[8];
            std::snprintf(propKey, sizeof(propKey), "tex%u", k + 1u);
            prop(p, propKey, label,
                 ter->texLayer[k - 1].empty() ? "(base)" : ter->texLayer[k - 1],
                 true, "s");
        }
        propBool(p, "active", "ativo", ter->active, true);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d",
                      static_cast<int>(ter->gridX() * ter->gridZ()));
        prop(p, "verts", "vértices", buf);
        put(o, "props", std::move(p));
    }
    if (const InputMap* im = cs.inputMaps().find(t.handle)) {
        compHead(list, "InputMap", "Input");
        Json& o = *compBody(list);
        Json p = jarr();
        prop(p, "source", "fonte", im->source ? "ligada" : "—");
        put(o, "props", std::move(p));
    }
    if (const TouchControls* tc = cs.touchControls().find(t.handle)) {
        compHead(list, "TouchControls", "Controlos de toque");
        Json& o = *compBody(list);
        Json p = jarr();
        propNum(p, "relX", "pos x", tc->relX, true, 0.0, 1.0, 0.01);
        propNum(p, "relY", "pos y", tc->relY, true, 0.0, 1.0, 0.01);
        propNum(p, "size", "tamanho", tc->size, true, 0.2, 4.0, 0.1);
        propNum(p, "sens", "sensibilidade", tc->sens, true, 0.1, 4.0, 0.1);
        propNum(p, "dead", "zona morta", tc->dead, true, 0.0, 0.5, 0.05);
        // 1.2.6 (B.8): o 2.º botão (acao2) — -1 = o default derivado
        propNum(p, "btn2x", "ação2 x", tc->btn2RelX, true, -1.0, 1.0, 0.01);
        propNum(p, "btn2y", "ação2 y", tc->btn2RelY, true, -1.0, 1.0, 0.01);
        propNum(p, "btn2size", "ação2 tamanho", tc->btn2Size, true, 0.2, 4.0, 0.1);
        put(o, "props", std::move(p));
    }
    if (const SkeletonComp* sk = cs.skeletons().find(t.handle)) {
        compHead(list, "Skeleton", "Esqueleto (import)");
        Json& o = *compBody(list);
        Json p = jarr();
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d",
                      static_cast<int>(sk->joints.size()));
        prop(p, "joints", "joints", buf);
        put(o, "props", std::move(p));
    }
    if (const Control* ct = cs.controls().find(t.handle)) {
        compHead(list, "Control", controlKindName(ct->kind()));
        Json& o = *compBody(list);
        Json p = jarr();
        // 1.2.11 (FASE 4 · o Canva do dono): o Control é PUBLICADO EDITÁVEL
        // pela bridge — o MESMO contrato do uiInspectorPlanControl do
        // editor C++ (as clamps e os campos por tipo andam JUNTOS; a
        // whitelist do setComponentProp espelha ISTO — a tabela R-078 é a
        // auditoria). O joystick: o rect deriva do TouchControls do MESMO
        // TIC (publicado à parte, como sempre)
        const UiElement& e = ct->elem;
        const bool texto = e.kind == UiElement::Kind::Label ||
                           e.kind == UiElement::Kind::Button ||
                           e.kind == UiElement::Kind::Menu ||
                           e.kind == UiElement::Kind::Card ||
                           e.kind == UiElement::Kind::Article ||
                           e.kind == UiElement::Kind::InputText;
        const bool textura = e.kind == UiElement::Kind::Panel ||
                             e.kind == UiElement::Kind::Button ||
                             e.kind == UiElement::Kind::Image;
        const bool layout = e.kind == UiElement::Kind::Menu ||
                            e.kind == UiElement::Kind::VBox ||
                            e.kind == UiElement::Kind::HBox;
        const bool ancoras = ct->kind() != Control::Kind::Joystick;
        // ---- transform 2D (o x/y é o OFFSET da âncora — px de design)
        if (ancoras) {
            propNum(p, "x", "x", e.ox, true, -4096.0, 4096.0, 1.0);
            propNum(p, "y", "y", e.oy, true, -4096.0, 4096.0, 1.0);
        }
        propNum(p, "w", "largura", e.w, true, 1.0, 4096.0, 1.0);
        propNum(p, "h", "altura", e.h, true, 1.0, 4096.0, 1.0);
        if (ancoras) {
            controlAnchorProp(p, "ah", "âncora H",
                              static_cast<int>(e.anchorH), false);
            controlAnchorProp(p, "av", "âncora V",
                              static_cast<int>(e.anchorV), true);
            propBool(p, "stretch", "esticar", ct->stretch, true);
            if (ct->stretch) {
                propNum(p, "ml", "margem esq", ct->marginL, true, 0.0, 4096.0, 1.0);
                propNum(p, "mt", "margem topo", ct->marginT, true, 0.0, 4096.0, 1.0);
                propNum(p, "mr", "margem dir", ct->marginR, true, 0.0, 4096.0, 1.0);
                propNum(p, "mb", "margem fundo", ct->marginB, true, 0.0, 4096.0, 1.0);
            }
        }
        propNum(p, "rot", "rotação °", e.rot, true, 0.0, 360.0, 1.0);
        propNum(p, "px", "pivô X", ct->pivotX, true, 0.0, 1.0, 0.05);
        propNum(p, "py", "pivô Y", ct->pivotY, true, 0.0, 1.0, 0.05);
        // ---- aparência
        propVec(p, "cor", "cor", e.color, 4, true, 0.0, 1.0, 0.05, true);
        propNum(p, "op", "opacidade", ct->opacity, true, 0.0, 1.0, 0.05);
        if (texto) {
            prop(p, "texto", "texto", e.text, true, "s");
            propNum(p, "letra", "escala letra", e.fontScale, true, 0.5, 3.0, 0.1);
            controlTextStyleProp(p, e.textStyle);
        }
        if (textura) {
            prop(p, "tex", "textura", e.image.empty() ? "(sem)" : e.image,
                 true, "s");
        }
        if (layout) {
            propNum(p, "spacing", "vão", e.spacing, true, 0.0, 256.0, 1.0);
            propNum(p, "pad", "pad", e.pad, true, 0.0, 128.0, 1.0);
            controlAlignProp(p, e.align);
        }
        // ---- comportamento
        propBool(p, "visivel", "visível", e.visible, true);
        if (e.kind == UiElement::Kind::Button) {
            controlActionProp(p, e.action);
            prop(p, "alvo", "alvo", e.target, true, "s");
            prop(p, "param", "param", e.param, true, "s");
        }
        if (e.kind == UiElement::Kind::ScrollVert) {
            propNum(p, "scroll", "scroll", e.scroll, true, 0.0, 100000.0, 4.0);
        }
        put(o, "props", std::move(p));
    }
    if (cs.uiRoots().find(t.handle)) {
        compHead(list, "UIRoot", "Raiz de UI");
        Json& o = *compBody(list);
        Json p = jarr();
        prop(p, "role", "papel", "a raiz da árvore de UI");
        put(o, "props", std::move(p));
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
    {"Script", "Script (Elegen Script)",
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
        if (source->string == "Elegen Script") return "Elegen Script";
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
// 1.1.0 — o SETCOMPONENTPROP: a escrita por propriedade com a LISTA BRANCA
// por componente (os campos publicados para edição) e os seus limites
// (clampFields na escrita; a defesa vive no componente). O valor aceita
// número, booleano, texto OU
// array de números (as cores/vetores). O clima RE-APLICA ao alvo (a FONTE
// ÚNICA applyWeatherToTarget — o MESMO caminho do Inspector C++).
// ---------------------------------------------------------------------------
bool setLightProp(Light& light, const std::string& prop, const Json& value) {
    const auto bounded = [](const Json& from, f32 lo, f32 hi, f32& out) {
        if (from.type != Json::Type::Number || !std::isfinite(from.number)) return false;
        // Clamp in double before narrowing, even for finite oversized JSON numbers.
        out = static_cast<f32>(std::clamp(from.number, double(lo), double(hi)));
        return true;
    };
    if (prop == "kind" && value.type == Json::Type::String) {
        const auto choice = std::find_if(std::begin(kLightKinds), std::end(kLightKinds),
            [&](const LightKindChoice& c) { return value.string == c.id; });
        if (choice == std::end(kLightKinds)) return false;
        light.kind = choice->kind;
    } else if (prop == "enabled" && value.type == Json::Type::Bool) {
        light.enabled = value.boolean;
    } else if (prop == "color" && value.type == Json::Type::Array && value.items.size() == 3) {
        f32 rgb[3];
        for (size_t i = 0; i < 3; ++i) {
            if (!bounded(value.items[i], 0, 1, rgb[i])) return false;
        }
        std::copy(std::begin(rgb), std::end(rgb), light.color);
    } else if (prop == "intensity") {
        if (!bounded(value, 0, Light::kMaxIntensity, light.intensity)) return false;
    } else if (prop == "range" && light.kind != Light::Kind::Directional) {
        if (!bounded(value, Light::kMinRange, Light::kMaxRange, light.range)) return false;
    } else if (prop == "innerAngleDeg" && light.kind == Light::Kind::Spot) {
        if (!bounded(value, 0, Light::kMaxOuterAngleDeg, light.innerAngleDeg)) return false;
    } else if (prop == "outerAngleDeg" && light.kind == Light::Kind::Spot) {
        if (!bounded(value, Light::kMinOuterAngleDeg, Light::kMaxOuterAngleDeg,
                     light.outerAngleDeg)) return false;
    } else return false;
    light.clampFields();
    return true;
}

bool setComponentPropValue(Scene& s, Tic& t, const std::string& comp,
                           const std::string& prop, const Json& value) {
    auto& cs = s.components();
    const Handle h = t.handle;
    if (comp == "Light") {
        Light* light = cs.lights().find(h);
        return light && setLightProp(*light, prop, value);
    }
    const bool isNum = value.type == Json::Type::Number;
    const bool isBool = value.type == Json::Type::Bool;
    const bool isStr = value.type == Json::Type::String;
    const f32 v = isNum ? static_cast<f32>(value.number) : 0.0f;
    const bool b = isBool ? value.boolean : false;
    const std::string sv = isStr ? value.string : "";

    if (comp == "MeshRenderer") {
        MeshRenderer* mr = cs.meshRenderers().find(h);
        if (!mr) return false;
        if (prop == "tint" && value.type == Json::Type::Array &&
            value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i) {
                if (value.items[i].type == Json::Type::Number) {
                    mr->tint[i] = static_cast<f32>(value.items[i].number);
                }
            }
        } else if (prop == "lod")   mr->lodDistance = v;
        else if (prop == "instancing") mr->instancing = b;
        else if (prop == "streaming")  mr->streaming = b;
        // 1.2.4.3 — A SECÇÃO MATERIAL (os 5 SLOTS do Inspector C++ antigo,
        // o HOTFIX TEXTURAS-VINCULA: cada slot grava/liga por conta própria
        // e o serializer faz o round-trip de TODOS)
        else if (prop == "tex")           mr->texPath = sv;
        else if (prop == "texNormal")     mr->texNormal = sv;
        else if (prop == "texMetalRough") mr->texMetalRough = sv;
        else if (prop == "texEmissive")   mr->texEmissive = sv;
        else if (prop == "texOcclusion")  mr->texOcclusion = sv;
        // 1.2.6 (A.6): os factores de material POR TIC (o gate matfOn liga o
        // bloco; -1 = mantém o do .gmesh)
        else if (prop == "metal")  mr->metalFactor = v;
        else if (prop == "rough")  mr->roughFactor = v;
        else if (prop == "emissive") {
            mr->emissFactor[0] = mr->emissFactor[1] = mr->emissFactor[2] = v;
        }
        else if (prop == "matfOn") mr->matFactorsOn = b;
        else return false;
        return true;
    }
    if (comp == "Camera") {
        CameraComp* c = cs.cameras().find(h);
        if (!c) return false;
        if      (prop == "fov")   c->fovY = v;
        else if (prop == "near")  c->nearZ = v;
        else if (prop == "far")   c->farZ = v;
        else if (prop == "orthoSize") c->orthoSize = v;
        else if (prop == "showFrustum") c->showFrustum = b;
        else if (prop == "projection" && isStr) {
            c->projection = sv == "ortografica"
                ? CameraComp::Projection::Orthographic
                : CameraComp::Projection::Perspective;
        } else return false;
        // as MESMAS clamps de edição do Inspector (nunca degenera)
        if (c->fovY < CameraComp::kMinFov) c->fovY = CameraComp::kMinFov;
        if (c->fovY > CameraComp::kMaxFov) c->fovY = CameraComp::kMaxFov;
        if (c->nearZ < CameraComp::kMinNear) c->nearZ = CameraComp::kMinNear;
        if (c->farZ < CameraComp::kMinFar) c->farZ = CameraComp::kMinFar;
        return true;
    }
    if (comp == "BodyComp") {
        BodyComp* bc = cs.bodies().find(h);
        if (!bc) return false;
        if (prop == "type" && isStr) {
            if      (sv == "static")    bc->type = BodyType::Static;
            else if (sv == "character") bc->type = BodyType::Character;
            else if (sv == "rigid")     bc->type = BodyType::Rigid;
            else return false;
        } else if (prop == "shape" && isStr) {
            // o switch de forma ASSUME os defaults da casa (os MESMOS dos
            // presets: sphere r0.5 · aabb 0.5³ · obb 0.5³ · capsule 0.3/0.25)
            if      (sv == "sphere")  bc->shape = phys::Sphere{};
            else if (sv == "aabb")    bc->shape = phys::AABB{};
            else if (sv == "obb")     bc->shape = phys::OBB{};
            else if (sv == "capsule") bc->shape = phys::Capsule{};
            else return false;
        } else if (prop == "rest") {
            // 1.2.6 (A.2): a restituição 0..1 (0 = assenta, o de sempre)
            bc->restitution = v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
        } else if (prop == "windp" && isStr) {
            // 1.2.8 (ADR-011): o perfil de vento (o nome canónico)
            if      (sv == "folha")  bc->windProfile = WindProfile::Folha;
            else if (sv == "arvore") bc->windProfile = WindProfile::Arvore;
            else if (sv == "corda")  bc->windProfile = WindProfile::Corda;
            else if (sv == "bola")   bc->windProfile = WindProfile::Bola;
            else                     bc->windProfile = WindProfile::Nenhum;
        } else return false;
        return true;
    }
    if (comp == "Collider") {
        // 1.2.6 (A.1): a edição é da 1.ª forma do TIC (as extra são da cena
        // — o gizmo por forma é fase futura, ADR-001)
        ColliderComp* col = cs.colliders().find(h);
        if (!col) return false;
        if (col->shapes.empty()) {
            return false;
        }
        ColliderComp::Shape& s = col->shapes.front();
        if (prop == "form" && isStr) {
            if      (sv == "caixa")   s.form = ColliderComp::Form::Box;
            else if (sv == "esfera")  s.form = ColliderComp::Form::Sphere;
            else if (sv == "capsula") s.form = ColliderComp::Form::Capsule;
            else if (sv == "obb")     s.form = ColliderComp::Form::OBB;
            else return false;
        }
        else if (prop == "cx") s.center.x = v;
        else if (prop == "cy") s.center.y = v;
        else if (prop == "cz") s.center.z = v;
        else if (prop == "he") {
            s.halfExtents = Vec3{v, v, v};   // cúbico (o OBB fino é no .goni)
        }
        else if (prop == "r")  s.radius = v < 0.05f ? 0.05f : v;
        else if (prop == "hh") s.halfHeight = v < 0.0f ? 0.0f : v;
        else if (prop == "trigger") s.trigger = b;
        else if (prop == "mask") {
            s.mask = v < 0.0 ? 0 : (v > 255.0 ? 255 : static_cast<u8>(v));
        }
        else return false;
        return true;
    }
    if (comp == "RopeComp") {
        // 1.2.8 (ADR-011): a corda — a edição re-nasce no próximo tick
        // (o resetRuntime mata os pontos; o tick re-inicializa com o
        // segments/length NOVOS — sem estado pendurado)
        RopeComp* rc = cs.ropes().find(h);
        if (!rc) return false;
        if (prop == "segs") {
            rc->segments = static_cast<i32>(v);
            rc->clampFields();
            rc->resetRuntime();
        }
        else if (prop == "len") {
            rc->length = static_cast<f32>(v);
            rc->clampFields();
            rc->resetRuntime();
        }
        else if (prop == "r") {
            rc->radius = static_cast<f32>(v);
            rc->clampFields();
        }
        else return false;
        return true;
    }
    // 1.2.9 (ADR-006) — A ÁGUA: a edição aplica a clampFields (a defesa
    // vive nos DOIS lados — o contrato do R-078)
    if (comp == "AguaComp") {
        const bool isArr = value.type == Json::Type::Array;
        WaterComp* wc = cs.waters().find(h);
        if (!wc) return false;
        if (prop == "wave") {
            wc->waveHeight = static_cast<f32>(v);
        }
        else if (prop == "alpha") {
            wc->alpha = static_cast<f32>(v);
        }
        else if (prop == "cor" && isArr && value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i)
                if (value.items[i].type == Json::Type::Number)
                    wc->color[i] = static_cast<f32>(value.items[i].number);
        }
        else if (prop == "active") {
            wc->active = b;
        }
        else return false;
        wc->clampFields();
        return true;
    }
    // 1.2.9 (ADR-006) — A VEGETAÇÃO: o plantio é PURO — a edição muda o
    // campo e o draw re-planta NO PRÓXIMO FRAME (sem estado pendurado)
    if (comp == "VegetationComp") {
        VegetationComp* vc = cs.vegetations().find(h);
        if (!vc) return false;
        if (prop == "tipo" && isStr) {
            vc->kind = vegKindFromName(sv.c_str());
        }
        else if (prop == "raio") {
            vc->radius = static_cast<f32>(v);
        }
        else if (prop == "densidade") {
            vc->density = static_cast<f32>(v);
        }
        else if (prop == "semente") {
            vc->seed = static_cast<i32>(v);
        }
        else if (prop == "active") {
            vc->active = b;
        }
        else return false;
        vc->clampFields();
        return true;
    }
    // 1.2.12 (ADR-008 · FASE 5): o NPC — os escalares pela bridge (o
    // caminho R-078 completo: publish acima + AQUI + o serializer
    // "spd"/"loop"; a LISTA de waypoints é da aba Diálogos pelo comando
    // npcSetWaypoints — o MESMO domínio do Canva)
    if (comp == "NpcComp") {
        NpcComp* nc = cs.npcs().find(h);
        if (!nc) return false;
        if      (prop == "spd")  nc->speed = static_cast<f32>(v);
        else if (prop == "loop") nc->loop = b;
        else return false;
        nc->clampFields();
        return true;
    }
    if (comp == "TerrenoComp") {
        TerrainComp* ter = cs.terrains().find(h);
        if (!ter) return false;
        const bool isArr = value.type == Json::Type::Array;
        // o redimensionamento PRESERVA o rect comum (a grelha é global — o
        // que sobrevive fica; a área nova nasce flat) e suja os chunks TODOS
        if      (prop == "chunksX" && isNum)
            ter->resize(static_cast<u32>(v), ter->chunksZ);
        else if (prop == "chunksZ" && isNum)
            ter->resize(ter->chunksX, static_cast<u32>(v));
        else if (prop == "chunkWorld") ter->chunkWorld = v;
        else if (prop == "lod1")       ter->lod1 = v;
        else if (prop == "lod2")       ter->lod2 = v;
        else if (prop == "active")     ter->active = b;
        else if (prop == "tex" && isStr) ter->texPath = sv;
        else if (prop == "tex2" && isStr) ter->texLayer[0] = sv;   // T3
        else if (prop == "tex3" && isStr) ter->texLayer[1] = sv;   // T3
        else if (prop == "tex4" && isStr) ter->texLayer[2] = sv;   // T3
        else if (prop == "tint" && isArr && value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i)
                if (value.items[i].type == Json::Type::Number)
                    ter->tint[i] = static_cast<f32>(value.items[i].number);
        } else return false;
        ter->clampFields();   // a defesa do componente (a MESMA do Inspector)
        return true;
    }
    if (comp == "AnimationPlayer") {
        AnimationPlayer* a = cs.animators().find(h);
        if (!a) return false;
        if (prop == "playing") a->playing = b;
        else return false;
        return true;
    }
    if (comp == "Script") {
        ScriptComp* sc = cs.scripts().find(h);
        if (!sc) return false;
        if (prop == "autoPlay") sc->autoPlay = b;
        else return false;
        return true;
    }
    if (comp == "AudioPlayer") {
        AudioPlayer* ap = cs.audioPlayers().find(h);
        if (!ap) return false;
        // 1.2.11 (FASE 4): o barramento pela STRING canónica + o 3D
        // (posicional + os raios min/máx — o MESMO contrato publicado)
        if      (prop == "clip")     ap->clipPath = sv;
        else if (prop == "volume")   ap->volume = v;
        else if (prop == "pitch")    ap->pitch = v;
        else if (prop == "loop")     ap->loop = b;
        else if (prop == "autoplay") ap->autoplay = b;
        else if (prop == "posicional") ap->posicional = b;
        else if (prop == "rint")     ap->raioInterno = v;
        else if (prop == "rext")     ap->raioExterno = v;
        else if (prop == "bus" && isStr) {
            u8 busId = 0;
            if (!audioPlayerBusFromName(sv, busId)) return false;
            ap->bus = busId;
        }
        else return false;
        ap->clampFields();   // a defesa do componente (a MESMA do Inspector)
        return true;
    }
    if (comp == "ParticleEmitter") {
        ParticleEmitter* pe = cs.particleEmitters().find(h);
        if (!pe) return false;
        const bool isArr = value.type == Json::Type::Array;
        if      (prop == "max")      pe->maxParticles = static_cast<i32>(v);
        else if (prop == "lifetime") pe->lifetime = v;
        else if (prop == "spawnR")   pe->spawnRadius = v;
        else if (prop == "size0")    pe->startSize = v;
        else if (prop == "size1")    pe->endSize = v;
        else if (prop == "active")   pe->active = b;
        else if (prop == "vel" && isArr && value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i)
                if (value.items[i].type == Json::Type::Number)
                    pe->velocity[i] = static_cast<f32>(value.items[i].number);
        } else if (prop == "grav" && isArr && value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i)
                if (value.items[i].type == Json::Type::Number)
                    pe->gravity[i] = static_cast<f32>(value.items[i].number);
        } else if (prop == "col0" && isArr && value.items.size() >= 4) {
            for (int i = 0; i < 4; ++i)
                if (value.items[i].type == Json::Type::Number)
                    pe->startColor[i] = static_cast<f32>(value.items[i].number);
        } else if (prop == "col1" && isArr && value.items.size() >= 4) {
            for (int i = 0; i < 4; ++i)
                if (value.items[i].type == Json::Type::Number)
                    pe->endColor[i] = static_cast<f32>(value.items[i].number);
        } else return false;
        pe->clampFields();
        return true;
    }
    if (comp == "Environment") {
        Environment* we = cs.environments().find(h);
        if (!we) return false;
        const bool isArr = value.type == Json::Type::Array;
        // 1.2.4.3 — o skyType lê-se por STRING (era lido como NÚMERO: o
        // campo era publicado como TEXTO e QUALQUER edição gravava 0 —
        // cor sólida às escondidas; agora é uma ESCOLHA honesta)
        if      (prop == "skyType" && isStr)
            we->skyType = sv == "procedural"
                              ? Environment::kSkyTypeProcedural
                              : Environment::kSkyTypeSolid;
        else if (prop == "coverage")  we->cloudCoverage = v;
        else if (prop == "speed")     we->cloudSpeed = v;
        else if (prop == "tod")       we->timeOfDay = v;
        else if (prop == "autoCycle") we->autoCycle = b;
        else if (prop == "cycle")     we->dayCycleSpeed = v;
        else if (prop == "height")    we->cloudHeight = v;
        else if (prop == "starDensity") we->starDensity = v;
        else if (prop == "starBright")  we->starBrightness = v;
        else if (prop == "moonPhase")   we->moonPhase = v;
        else if (prop == "moonBright")  we->moonBrightness = v;
        else if (prop == "fogDensity")  we->fogDensity = v;
        else if (prop == "ambient")     we->ambient = v;
        else if (prop == "active")      we->active = b;
        else if (prop == "skyColor" && isArr && value.items.size() >= 4) {
            for (int i = 0; i < 4; ++i)
                if (value.items[i].type == Json::Type::Number)
                    we->skyColor[i] = static_cast<f32>(value.items[i].number);
        } else if (prop == "horizon" && isArr && value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i)
                if (value.items[i].type == Json::Type::Number)
                    we->skyColorHorizon[i] =
                        static_cast<f32>(value.items[i].number);
        } else if (prop == "zenith" && isArr && value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i)
                if (value.items[i].type == Json::Type::Number)
                    we->skyColorZenith[i] =
                        static_cast<f32>(value.items[i].number);
        } else if (prop == "sun" && isArr && value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i)
                if (value.items[i].type == Json::Type::Number)
                    we->sunColor[i] = static_cast<f32>(value.items[i].number);
        } else if (prop == "sunDir" && isArr && value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i)
                if (value.items[i].type == Json::Type::Number)
                    we->sunDirection[i] =
                        static_cast<f32>(value.items[i].number);
        } else if (prop == "fogColor" && isArr && value.items.size() >= 4) {
            for (int i = 0; i < 4; ++i)
                if (value.items[i].type == Json::Type::Number)
                    we->fogColor[i] = static_cast<f32>(value.items[i].number);
        } else return false;
        we->clampFields();   // a normalização do sunDir + os tetos da casa
        return true;
    }
    if (comp == "WindTIC") {
        WindTIC* w = cs.winds().find(h);
        if (!w) return false;
        if      (prop == "strength") w->windStrength = v;
        else if (prop == "active")   w->active = b;
        else if (prop == "dir" && value.type == Json::Type::Array &&
                 value.items.size() >= 3) {
            for (int i = 0; i < 3; ++i)
                if (value.items[i].type == Json::Type::Number)
                    w->windDirection[i] =
                        static_cast<f32>(value.items[i].number);
        } else return false;
        w->clampFields();   // normaliza a direção
        return true;
    }
    if (comp == "AmbientEnvironment") {
        AmbientEnvironment* ae = cs.ambients().find(h);
        if (!ae) return false;
        if      (prop == "weather") {
            if      (sv == "nenhum")   ae->weatherType = AmbientEnvironment::kWeatherNone;
            else if (sv == "chuva")    ae->weatherType = AmbientEnvironment::kWeatherRain;
            else if (sv == "neve")     ae->weatherType = AmbientEnvironment::kWeatherSnow;
            else if (sv == "trovoada") ae->weatherType = AmbientEnvironment::kWeatherStorm;
            else return false;
        }
        else if (prop == "intensity") ae->intensity = v;
        else if (prop == "target")    ae->targetEmitter = sv;
        else if (prop == "active")    ae->active = b;
        else return false;
        // A FONTE ÚNICA do clima (o MESMO caminho do Inspector C++): o
        // preset aplica-se ao emissor resolvido por nome/posse — o warn
        // edge-triggered 1× vive lá (nada de spam por frame)
        applyWeatherToTarget(s, t, *ae);
        return true;
    }
    if (comp == "TouchControls") {
        TouchControls* tc = cs.touchControls().find(h);
        if (!tc) return false;
        if      (prop == "relX") tc->relX = v;
        else if (prop == "relY") tc->relY = v;
        else if (prop == "size") tc->size = v;
        else if (prop == "sens") tc->sens = v;
        else if (prop == "dead") tc->dead = v;
        // 1.2.6 (B.8): o 2.º botão (acao2) — -1 = o default derivado
        else if (prop == "btn2x") tc->btn2RelX = v < -1.0 ? -1.0 : v;
        else if (prop == "btn2y") tc->btn2RelY = v < -1.0 ? -1.0 : v;
        else if (prop == "btn2size") tc->btn2Size = v < 0.2 ? 0.2 : v;
        else return false;
        return true;
    }
    // 1.2.11 (FASE 4 · o Canva do dono): o CONTROL editável pela bridge —
    // o espelho EXACTO da publicação (os MESMOS ids; as escolhas lidas
    // pelas strings canónicas do .goni; as clamps da publicação
    // RE-aplicadas na escrita — a defesa vive nos DOIS lados, o padrão
    // R-078). O serializer já gravava/carregava TUDO (appendUiElementJson
    // + fillControl) — o caminho COMPLETO nasce FECHADO
    if (comp == "Control") {
        Control* ct = cs.controls().find(h);
        if (!ct) return false;
        UiElement& e = ct->elem;
        auto clamp = [](f32 x, f32 mn, f32 mx) {
            return x < mn ? mn : (x > mx ? mx : x);
        };
        // ---- transform 2D
        if      (prop == "x")  e.ox = clamp(v, -4096.0f, 4096.0f);
        else if (prop == "y")  e.oy = clamp(v, -4096.0f, 4096.0f);
        else if (prop == "w")  e.w = clamp(v, 1.0f, 4096.0f);
        else if (prop == "h")  e.h = clamp(v, 1.0f, 4096.0f);
        else if (prop == "ah" && isStr) {
            if (sv == "left") e.anchorH = UiElement::AnchorH::Left;
            else if (sv == "center") e.anchorH = UiElement::AnchorH::Center;
            else if (sv == "right") e.anchorH = UiElement::AnchorH::Right;
            else return false;
        }
        else if (prop == "av" && isStr) {
            if (sv == "top") e.anchorV = UiElement::AnchorV::Top;
            else if (sv == "middle") e.anchorV = UiElement::AnchorV::Middle;
            else if (sv == "bottom") e.anchorV = UiElement::AnchorV::Bottom;
            else return false;
        }
        else if (prop == "stretch") ct->stretch = b;
        else if (prop == "ml") ct->marginL = clamp(v, 0.0f, 4096.0f);
        else if (prop == "mt") ct->marginT = clamp(v, 0.0f, 4096.0f);
        else if (prop == "mr") ct->marginR = clamp(v, 0.0f, 4096.0f);
        else if (prop == "mb") ct->marginB = clamp(v, 0.0f, 4096.0f);
        else if (prop == "rot") e.rot = clamp(v, 0.0f, 360.0f);
        else if (prop == "px") ct->pivotX = clamp(v, 0.0f, 1.0f);
        else if (prop == "py") ct->pivotY = clamp(v, 0.0f, 1.0f);
        // ---- aparência
        else if (prop == "cor" && value.type == Json::Type::Array) {
            for (size_t i = 0; i < value.items.size() && i < 4; ++i) {
                if (value.items[i].type == Json::Type::Number) {
                    e.color[i] = clamp(static_cast<f32>(value.items[i].number),
                                       0.0f, 1.0f);
                }
            }
        }
        else if (prop == "op") ct->opacity = clamp(v, 0.0f, 1.0f);
        else if (prop == "texto" && isStr) e.text = sv;
        else if (prop == "letra") e.fontScale = clamp(v, 0.5f, 3.0f);
        else if (prop == "estilo" && isStr) {
            if (sv == "normal") e.textStyle = UiElement::TextStyle::Normal;
            else if (sv == "negrito") e.textStyle = UiElement::TextStyle::Bold;
            else if (sv == "italico") e.textStyle = UiElement::TextStyle::Italic;
            else return false;
        }
        else if (prop == "tex" && isStr) e.image = sv;
        else if (prop == "spacing") e.spacing = clamp(v, 0.0f, 256.0f);
        else if (prop == "pad") e.pad = clamp(v, 0.0f, 128.0f);
        else if (prop == "align" && isStr) {
            if (sv == "start") e.align = UiElement::Align::Start;
            else if (sv == "center") e.align = UiElement::Align::Center;
            else if (sv == "end") e.align = UiElement::Align::End;
            else return false;
        }
        // ---- comportamento
        else if (prop == "visivel") e.visible = b;
        else if (prop == "acao" && isStr) {
            if (sv == "none") e.action = UiElement::Action::None;
            else if (sv == "show") e.action = UiElement::Action::ShowPanel;
            else if (sv == "hide") e.action = UiElement::Action::HidePanel;
            else if (sv == "toggle") e.action = UiElement::Action::TogglePanel;
            else if (sv == "scene") e.action = UiElement::Action::LoadScene;
            else if (sv == "spawn") e.action = UiElement::Action::Spawn;
            else if (sv == "trans") e.action = UiElement::Action::TransitionScene;
            else return false;
        }
        else if (prop == "alvo" && isStr) e.target = sv;
        else if (prop == "param" && isStr) e.param = sv;
        else if (prop == "scroll") e.scroll = v < 0.0f ? 0.0f : v;
        else return false;
        return true;
    }
    return false;   // componente/prop fora da lista branca — recusa honesta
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
    return false;
}

// A Scene (e não o snapshot anterior) decide se o attach é válido.
const char* attachComponentError(const Host& host, const Json& cmd, Handle& h,
                                 const std::string& comp, std::string& detail) {
    if (!readHandle(cmd, "handle", h)) return "Identificador do TIC inválido.";
    if (!host.scene) return "Não há uma cena ativa.";
    if (!host.scene->get(h)) return "O TIC já não existe na cena.";

    auto& store = host.scene->components();
    const i32 typeId = store.registry().find(comp.c_str());
    if (typeId < 0) return "O componente não faz parte do registo da engine.";
    const CompMeta* meta = compMetaOf(comp.c_str());
    if (meta && !meta->attachable) {
        return meta->reason ? meta->reason : "O componente não pode ser adicionado manualmente.";
    }
    if (hasComponentNamed(*host.scene, h, comp)) return "O TIC já tem este componente.";
    if (meta && meta->requires && !hasComponentNamed(*host.scene, h, meta->requires)) {
        const CompMeta* dep = compMetaOf(meta->requires);
        detail = "Requer ";
        detail += dep ? dep->label : meta->requires;
        detail += " neste mesmo TIC. Adicione-o primeiro.";
        return detail.c_str();
    }
    if (!store.registry().create(static_cast<u32>(typeId), store, h)) {
        return "A engine não conseguiu criar o componente.";
    }
    return nullptr;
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
        if (H.enterPlay) H.enterPlay();
        std::lock_guard<std::mutex> lk(S.mtx);
        S.snapshotDirty = true;
        return;
    }
    if (op == "stop") {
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

std::string snapshotCopy() {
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
    {
        Json p = jobj();
        put(p, "mode", jbool(H.playMode && *H.playMode));
        put(p, "paused", jbool(H.paused && *H.paused));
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
}

animation::DrawPose animationPreviewDraw() {
    return animation::DrawPose(g.host, g.animationState);
}

} // namespace bridge
} // namespace vv
