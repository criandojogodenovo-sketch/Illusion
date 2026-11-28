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

#include <algorithm>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <strings.h>

#include "assets/ThumbIndex.h"
#include "core/ComponentStore.h"
#include "core/Json.h"
#include "core/Scene.h"
#include "core/TransformSystem.h"
#include "platform/EngineLog.h"
#include "platform/FileApi.h"   // ILLUSION 1.0.0: o fsListPublic (o import)

// componentes lidos pelo inspector da bridge (os MESMOS campos do C++)
#include "components/AmbientEnvironment.h"
#include "components/AnimationPlayer.h"
#include "components/AudioPlayer.h"
#include "components/BodyComp.h"
#include "components/CameraComp.h"
#include "components/Control.h"
#include "components/Environment.h"
#include "components/MeshRenderer.h"
#include "components/ParticleEmitter.h"
#include "components/ScriptComp.h"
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
    std::string snapshot;            // último JSON publicado ("" = nenhum)
    bool        snapshotDirty = true;
    f32         snapshotTimer = 0.0f;
    unsigned long long snapshotLineCount = 0;  // lineCount quando o tail foi lido
    std::vector<std::string> consoleTail;      // as últimas linhas (cache)
    // blobs (miniaturas) — LRU pelo tick de uso
    std::map<std::string, std::vector<u8>> blobs;
    std::map<std::string, u64>             blobUse;
    std::deque<std::string>                thumbWanted;
    u64         useCounter = 0;
    // resultados assíncronos de fs (anel de 8, correlacionados por reqId)
    std::vector<Json> fsResults;
};

Shared g;

// handle ↔ u64 (JSON não tem pares; {index,generation} empacota num u64)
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
    if (cs.environments().find(t.handle))     return "world";
    if (cs.ambients().find(t.handle))         return "weather";
    if (cs.particleEmitters().find(t.handle)) return "particles";
    if (cs.audioPlayers().find(t.handle))     return "audio";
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
    put(o, "h", jnum(static_cast<double>(handleRaw(t.handle))));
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
// o INSPECTOR do TIC selecionado: transform REAL (Transform3D — os MESMOS
// graus YXZ do Inspector C++: toEuler→rad2deg ao ler, deg2rad→fromEuler ao
// escrever) + os componentes com as SUAS propriedades (leitura honesta; a
// edição por bridge 1.0.0 é transform/visibilidade/nome — o resto segue
// nas próximas etapas do ROADMAP, sem botões fingidos)
// ---------------------------------------------------------------------------
void prop(Json& arr, const char* k, const std::string& v) {
    Json p = jobj(); put(p, "k", jstr(k)); put(p, "v", jstr(v));
    arr.items.push_back(std::move(p));
}
void propNum(Json& arr, const char* k, double v) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.4g", v);
    prop(arr, k, std::string(buf));
}

Json componentsJson(const Scene& s, const Tic& t) {
    const auto& cs = s.components();
    Json list = jarr();

    if (const MeshRenderer* mr = cs.meshRenderers().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("MeshRenderer"));
        Json p = jarr();
        prop(p, "mesh", mr->meshPath.empty() ? "(primitiva)" : mr->meshPath);
        prop(p, "tex", mr->texPath.empty() ? "(sem)" : mr->texPath);
        char hex[16];
        std::snprintf(hex, sizeof(hex), "#%02X%02X%02X",
                      static_cast<int>(mr->tint[0] * 255.0f) & 0xFF,
                      static_cast<int>(mr->tint[1] * 255.0f) & 0xFF,
                      static_cast<int>(mr->tint[2] * 255.0f) & 0xFF);
        prop(p, "tint", hex);
        propNum(p, "lod", mr->lodDistance);
        prop(p, "instancing", mr->instancing ? "sim" : "não");
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const CameraComp* c = cs.cameras().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("Camera"));
        Json p = jarr();
        propNum(p, "fov", c->fovY);
        propNum(p, "near", c->nearZ);
        propNum(p, "far", c->farZ);
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const BodyComp* b = cs.bodies().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("Body3D"));
        Json p = jarr();
        propNum(p, "vel x", b->velocity.x);
        propNum(p, "vel y", b->velocity.y);
        prop(p, "no chão", b->grounded ? "sim" : "não");
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const AnimationPlayer* a = cs.animators().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("AnimationPlayer"));
        Json p = jarr();
        prop(p, "a tocar", a->playing ? "sim" : "não");
        propNum(p, "tempo", a->time);
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const ScriptComp* sc = cs.scripts().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("Script (Elegen Script)"));
        Json p = jarr();
        prop(p, "autoPlay", sc->autoPlay ? "sim" : "não");
        propNum(p, "linhas",
                 1.0 + static_cast<double>(std::count(
                     sc->source.begin(), sc->source.end(), '\n')));
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const AudioPlayer* ap = cs.audioPlayers().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("AudioPlayer"));
        Json p = jarr();
        propNum(p, "volume", ap->volume);
        prop(p, "loop", ap->loop ? "sim" : "não");
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const ParticleEmitter* pe = cs.particleEmitters().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("ParticleEmitter"));
        Json p = jarr();
        propNum(p, "lifetime", pe->lifetime);
        prop(p, "tex", pe->texturePath.empty() ? "(procedural)" : pe->texturePath);
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const Environment* we = cs.environments().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("WorldEnvironment"));
        Json p = jarr();
        propNum(p, "cobertura", we->cloudCoverage);
        propNum(p, "tod", we->timeOfDay);
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const WindTIC* w = cs.winds().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("Wind"));
        Json p = jarr();
        propNum(p, "forca", w->windStrength);
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const AmbientEnvironment* ae = cs.ambients().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("Ambient (clima)"));
        Json p = jarr();
        prop(p, "alvo", ae->targetEmitter);
        propNum(p, "intensidade", ae->intensity);
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (const Control* ct = cs.controls().find(t.handle)) {
        Json o = jobj();
        put(o, "type", jstr(controlKindName(ct->kind())));
        Json p = jarr();
        propNum(p, "largura", ct->elem.w);
        propNum(p, "altura", ct->elem.h);
        put(o, "props", std::move(p));
        list.items.push_back(std::move(o));
    }
    if (cs.uiRoots().find(t.handle)) {
        Json o = jobj(); put(o, "type", jstr("UIRoot"));
        list.items.push_back(std::move(o));
    }
    return list;
}

Json inspectorJson(const Scene& s, Handle selected) {
    const Tic* t = s.get(selected);
    if (!t) return Json();   // Null = sem seleção
    const auto& cs = s.components();
    Json o = jobj();
    put(o, "h", jnum(static_cast<double>(handleRaw(t->handle))));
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
    put(o, "components", componentsJson(s, *t));
    return o;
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

// as pastas CANÓNICAS do projeto (convenção do Project/openOrCreate) + as
// subpastas de assets/ — o SAF não enumera diretórios pela interface do
// ProjectStorage; o listDir de cada pasta candidata decide o que é REAL
// (uma pasta que lista = existe; ausente = não aparece — honesto)
void probeKnownDirs(ProjectStorage& st, const std::string& relDir,
                    std::vector<std::string>& out) {
    static const char* kRootDirs[] = {
        "scenes", "meshes", "textures", "audio", "thumbs", "source",
        "extracted", "assets",
    };
    const bool root = relDir.empty();
    const bool assets = relDir == "assets";
    std::vector<std::string> candidates;
    if (root) {
        for (const char* d : kRootDirs) candidates.push_back(d);
    } else if (assets) {
        // as subpastas do import glTF (assets/<stem>/textures/) não são
        // enumeráveis por convenção — o browser mostra os FICHEIROS de
        // assets/ e os thumbs de cada um
        return;
    }
    for (const std::string& c : candidates) {
        std::vector<std::string> probeFiles;
        if (st.listDir(c, probeFiles)) {
            out.push_back(c);
        }
    }
    std::sort(out.begin(), out.end());
}

Json listDirJson(ProjectStorage& st, const std::string& relDir,
                 std::string& err) {
    Json entries = jarr();
    std::vector<std::string> files;
    if (!st.listDir(relDir, files)) {
        err = "pasta inacessivel: " + (relDir.empty() ? std::string("/") : relDir);
        return entries;
    }
    // pastas (probe das canónicas — ver nota da probeKnownDirs)
    std::vector<std::string> dirs;
    probeKnownDirs(st, relDir, dirs);
    for (const std::string& d : dirs) {
        Json e = jobj();
        put(e, "name", jstr(d));
        put(e, "rel", jstr(d));
        put(e, "dir", jbool(true));
        put(e, "kind", jstr("folder"));
        entries.items.push_back(std::move(e));
    }
    // ficheiros (o listDir do storage devolve SÓ nomes; rel completo)
    std::sort(files.begin(), files.end());
    for (const std::string& f : files) {
        const std::string rel = relDir.empty() ? f : (relDir + "/" + f);
        Json e = jobj();
        put(e, "name", jstr(f));
        put(e, "rel", jstr(rel));
        put(e, "dir", jbool(false));
        put(e, "kind", jstr(assetKindOf(f)));
        u64 bytes = 0;
        if (st.statBytes(rel, bytes)) {
            put(e, "bytes", jnum(static_cast<double>(bytes)));
        }
        const f64 mt = st.modifiedTime(rel);
        if (mt >= 0.0) put(e, "mtime", jnum(mt));
        entries.items.push_back(std::move(e));
    }
    return entries;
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

    if (op == "ping") {
        return;   // o snapshot seguinte é a resposta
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
    if (op == "select") {
        const Handle h = handleFromRaw(
            static_cast<u64>(jsonNum(get(cmd, "handle"))));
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
        const Handle h = handleFromRaw(
            static_cast<u64>(jsonNum(get(cmd, "handle"))));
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
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "renameTic") {
        const Handle h = handleFromRaw(
            static_cast<u64>(jsonNum(get(cmd, "handle"))));
        const std::string name = jsonStr(get(cmd, "name"));
        if (H.renameTic) {
            if (!H.renameTic(h, name.c_str())) {
                elog::error("bridge: renomear falhou (TIC inexistente?)");
            }
            std::lock_guard<std::mutex> lk(S.mtx);
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "setTicVisible") {
        if (!H.scene) return;
        const Handle h = handleFromRaw(
            static_cast<u64>(jsonNum(get(cmd, "handle"))));
        if (Tic* t = H.scene->get(h)) {
            const Json* vis = get(cmd, "visible");
            t->visible = vis ? jsonBool(vis, !t->visible) : !t->visible;
            std::lock_guard<std::mutex> lk(S.mtx);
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
            S.snapshotDirty = true;
        }
        return;
    }
    if (op == "deleteTic") {
        const Handle h = handleFromRaw(
            static_cast<u64>(jsonNum(get(cmd, "handle"))));
        if (H.deleteTic) {
            if (!H.deleteTic(h)) {
                elog::error("bridge: apagar falhou (TIC inexistente?)");
            }
            std::lock_guard<std::mutex> lk(S.mtx);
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
    if (op == "touchDown" || op == "touchMove" || op == "touchUp") {
        const f32 x = static_cast<f32>(jsonNum(get(cmd, "x")));
        const f32 y = static_cast<f32>(jsonNum(get(cmd, "y")));
        const i32 pid = static_cast<i32>(jsonNum(get(cmd, "pointerId")));
        if      (op == "touchDown" && H.touchDown) H.touchDown(x, y, pid);
        else if (op == "touchMove" && H.touchMove) H.touchMove(x, y, pid);
        else if (op == "touchUp"   && H.touchUp)   H.touchUp(x, y, pid);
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

    // ---- operações de ficheiro (resultado assíncrono por reqId) ----------
    ProjectStorage* stp = H.storage ? H.storage() : nullptr;
    if (!stp) {
        Json r; fsErr(r, reqId, "sem projeto aberto");
        std::lock_guard<std::mutex> lk(S.mtx);
        S.fsResults.push_back(std::move(r));
        S.snapshotDirty = true;
        return;
    }
    ProjectStorage& st = *stp;
    Json result;

    if (op == "fsList") {
        const std::string dir = jsonStr(get(cmd, "dir"));
        if (!dir.empty() && !validRelPath(dir)) {
            fsErr(result, reqId, "caminho invalido");
        } else {
            std::string err;
            Json entries = listDirJson(st, dir, err);
            if (err.empty()) {
                Json payload = jobj();
                put(payload, "dir", jstr(dir));
                put(payload, "entries", std::move(entries));
                fsOk(result, reqId, std::move(payload));
            } else {
                fsErr(result, reqId, err);
            }
        }
    } else if (op == "fsMkdir") {
        const std::string dir = jsonStr(get(cmd, "dir"));
        if (!validOpPathValidated(dir)) fsErr(result, reqId, "caminho invalido");
        else fsOk(result, reqId, jbool(st.makeDirs(dir)));
        if (H.refreshCatalog) H.refreshCatalog();
    } else if (op == "fsDelete") {
        const std::string rel = jsonStr(get(cmd, "rel"));
        if (!validOpPathValidated(rel)) fsErr(result, reqId, "caminho invalido");
        else fsOk(result, reqId, jbool(st.remove(rel)));
        if (H.refreshCatalog) H.refreshCatalog();
    } else if (op == "fsRename" || op == "fsMove") {
        const std::string from = jsonStr(get(cmd, "from"));
        const std::string to   = jsonStr(get(cmd, "to"));
        if (!validOpPathValidated(from) || !validOpPathValidated(to)) {
            fsErr(result, reqId, "caminho invalido");
        } else {
            fsOk(result, reqId, jbool(st.rename(from, to)));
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
            fsOk(result, reqId, jbool(ok));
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
        if (H.startImport) {
            fsOk(result, reqId, jbool(H.startImport(src.c_str(), name.c_str())));
        } else {
            fsErr(result, reqId, "import indisponivel");
        }
    } else if (op == "fsWriteText") {
        const std::string rel = jsonStr(get(cmd, "rel"));
        const std::string text = jsonStr(get(cmd, "text"));
        if (!validOpPathValidated(rel)) fsErr(result, reqId, "caminho invalido");
        else fsOk(result, reqId, jbool(st.writeText(rel, text)));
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
        g.snapshotLineCount = 0;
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
    return true;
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

void frameTick(f32 dt) {
    Shared& S = g;
    // 1) drena os comandos (cópia da fila sob mutex curto; executa fora)
    std::deque<std::string> pending;
    {
        std::lock_guard<std::mutex> lk(S.mtx);
        if (!S.installed) return;
        pending.swap(S.queue);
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
    if (H.gizmoMode) {
        put(root, "gizmoMode", jnum(H.gizmoMode()));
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
    if (H.scene) {
        const Handle sel = H.selected ? *H.selected : Handle::invalid();
        put(root, "selection", jnum(static_cast<double>(handleRaw(sel))));
        put(root, "hierarchy", hierarchyJson(*H.scene));
        Json insp = inspectorJson(*H.scene, sel);
        if (insp.type != Json::Type::Null) {
            put(root, "inspector", std::move(insp));
        }
    }
    {   // consola: o tail só relê quando a contagem de linhas MUDOU
        std::vector<std::string> tail;
        unsigned long long lineCount = 0;
        unsigned long long errCount = 0;
        {
            std::lock_guard<std::mutex> lk(S.mtx);
            lineCount = elog::lineCount();
            errCount = elog::errCount();
            if (lineCount != S.snapshotLineCount) {
                S.snapshotLineCount = lineCount;
                S.consoleTail.clear();
                elog::readTail(S.consoleTail, 200);
            }
            tail = S.consoleTail;
        }
        Json con = jobj();
        put(con, "lines", jnum(static_cast<double>(lineCount)));
        put(con, "errors", jnum(static_cast<double>(errCount)));
        Json arr = jarr();
        for (const std::string& l : tail) arr.items.push_back(jstr(l));
        put(con, "tail", std::move(arr));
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

} // namespace bridge
} // namespace vv
