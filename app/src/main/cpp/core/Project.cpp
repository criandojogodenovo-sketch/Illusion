// core/Project.cpp — manifesto do projeto .goni (F5-A).
#include "core/Project.h"
#include "core/AutoSave.h"
#include "core/Scene.h"
#include "components/BodyComp.h"
#include "components/CameraComp.h"
#include "components/Environment.h"
#include "components/MeshRenderer.h"
#include "components/ScriptComp.h"
#include "components/Transform3D.h"

namespace vv {

namespace {

Json manifestToJson(const Project& p) {
    Json root = Json::makeObject();
    root.addMember("version", Json::makeNumber(p.version));
    root.addMember("name", Json::makeString(p.name));
    root.addMember("activeScene", Json::makeNumber(p.activeScene));
    Json sc = Json::makeArray();
    for (const std::string& s : p.scenes) {
        sc.addItem(Json::makeString(s));
    }
    root.addMember("scenes", std::move(sc));
    root.addMember("settings",
                   p.settings.type == Json::Type::Object ? p.settings : Json::makeObject());
    return root;
}

bool manifestFromJson(const Json& root, Project& out) {
    if (root.type != Json::Type::Object) {
        return false;
    }
    Project p;
    if (const Json* v = root.find("version"); v && v->type == Json::Type::Number) {
        p.version = static_cast<u32>(v->number);
    }
    if (const Json* n = root.find("name"); n && n->type == Json::Type::String) {
        p.name = n->string;
    }
    if (const Json* a = root.find("activeScene"); a && a->type == Json::Type::Number) {
        p.activeScene = static_cast<u32>(a->number);
    }
    if (const Json* sc = root.find("scenes"); sc && sc->type == Json::Type::Array) {
        for (const Json& s : sc->items) {
            if (s.type != Json::Type::String || !validRelPath(s.string)) {
                return false;   // ref inválido = manifesto corrompido
            }
            p.scenes.push_back(s.string);
        }
    }
    if (const Json* st = root.find("settings");
        st && st->type == Json::Type::Object) {
        p.settings = *st;
    } else {
        p.settings = Json::makeObject();
    }
    out = std::move(p);
    return true;
}

Tic& starterTic(Scene& scene, const char* name, Vec3 pos, Vec3 scale = {1, 1, 1}) {
    Tic& tic = *scene.get(scene.create(name));
    Transform3D& transform = *tic.addComponent<Transform3D>();
    transform.pos = pos;
    transform.scale = scale;
    return tic;
}

Tic& starterMesh(Scene& scene, const char* name, PrimKind kind, Vec3 pos, Vec3 scale,
                 Vec3 tint) {
    Tic& tic = starterTic(scene, name, pos, scale);
    MeshRenderer& mesh = *tic.addComponent<MeshRenderer>();
    // Store a primitive recipe, not a GPU handle or external asset dependency.
    mesh.primOn = true;
    mesh.prim = primDefaults(kind);
    mesh.tint[0] = tint.x;
    mesh.tint[1] = tint.y;
    mesh.tint[2] = tint.z;
    return tic;
}

// Adapted from the 0.12-U platformer exercise. Here the actors already exist
// in the editor, so Play animates the same TICs rather than spawning duplicates.
constexpr const char* kPlatformScript = R"VONI(
v#jogador:TIC=Jogador
v#moeda:TIC=Moeda
v#porta:TIC=Porta
v#tempo:Num=0
central main {
  on moment {
    View P "Plataforma: demonstração em curso"
  }
  allmoments {
    Deltatime.Increment(tempo, 1)
    jogador.pos.z = 1 - clamp(tempo * 2, 0, 8)
    jogador.pos.y = 0.4 + max(0, sin((1 - jogador.pos.z) * 72))
    moeda.pos.y = 1.1 + sin(tempo * 180) * 0.2
    when(distance(jogador, moeda) < 0.85) {
      View P "Moeda apanhada"
      moeda.pos.x = -2
    }
    after(2.8) {
      porta.pos.y = 3.5
      View P "Porta aberta"
    }
  }
}
)VONI";

void populateStarter(Scene& scene, ProjectStarter starter) {
    const bool platform = starter == ProjectStarter::Platform;
    // 1.2.10 (FASE 3.3 · o dono): o WorldEnvironment é IMPLÍCITO EDITÁVEL —
    // QUALQUER projeto novo nasce com o TIC "Ambiente" (o céu/skybox visível
    // e editável no Inspector desde o 1.º frame; o vazio de antes era o
    // céu da casa SEM dono). Os projetos ANTIGOS não mudam um byte (o
    // populate corre SÓ no createNew — a compat é do .goni, não do starter).
    //
    // 1.3.2 (a linha TPS · §4 da AUDITORIA-TPS) — O CÉU EXISTE DESDE O 1.º
    // FRAME: a 1.2.10 nasceu o TIC mas o skyType ficou no DEFAULT DO CAMPO
    // (SÓLIDO) — o gate do main (env!=nullptr && skyType==PROCEDURAL)
    // NUNCA dispara e o quad do céu NEM EXISTE (a tela é o clear navy).
    // Era o sintoma do dono «não vejo as nuvens procedurais». A CORTE:
    // o TIC nasce PROCEDURAL com a COBERTURA SEM DONO (kNoEnvCoverage —
    // o valor da casa do W-1) — o céu de um projeto NOVO é PÍXEL A PÍXEL
    // o da era C++ (o default da casa quando env==nullptr), agora com
    // dono editável. As cenas ANTIGAS gravadas não mudam (o skyType delas
    // vem do .goni — a compat é do ficheiro, não do starter).
    if (starter != ProjectStarter::Basic && !platform) {
        Environment& empty = *starterTic(scene, "Ambiente", {0, 0, 0})
                                  .addComponent<Environment>();
        empty.skyType = Environment::kSkyTypeProcedural;
        empty.cloudCoverage = Environment::kNoEnvCoverage;
        empty.ambient = 1.15f;
        return;
    }
    Tic& camera = starterTic(scene, "Camera", platform ? Vec3{0, 4, 8} : Vec3{0, 2, 4});
    camera.getComponent<Transform3D>()->rot = Quat::fromEuler(platform ? -0.28f : -0.35f, 0, 0);
    camera.addComponent<CameraComp>();
    // 1.3.2: o MESMO corte do ramo de cima — o TIC nasce PROCEDURAL com a
    // cobertura sem dono (o céu da era C++ píxel a píxel, com dono editável)
    Environment& environment = *starterTic(scene, "Ambiente", {0, 0, 0})
                                    .addComponent<Environment>();
    environment.skyType = Environment::kSkyTypeProcedural;
    environment.cloudCoverage = Environment::kNoEnvCoverage;
    environment.ambient = 1.15f;

    if (!platform) {
        starterMesh(scene, "Cubo", PrimKind::Box, {0, 0.5f, 0}, {1, 1, 1},
                    {0.30f, 0.64f, 0.95f});
        return;
    }
    starterMesh(scene, "Jogador", PrimKind::Box, {0, 0.4f, 1}, {0.8f, 0.8f, 0.8f},
                {0.30f, 0.64f, 0.95f}).addComponent<ScriptComp>()->source = kPlatformScript;
    starterMesh(scene, "Partida", PrimKind::Box, {0, -0.25f, 0.8f}, {3, 0.5f, 3.4f},
                {0.30f, 0.54f, 0.43f}).addComponent<BodyComp>()->shape = phys::OBB{};
    starterMesh(scene, "Plataforma", PrimKind::Box, {0, -0.25f, -4.7f}, {3, 0.5f, 6.3f},
                {0.30f, 0.54f, 0.43f}).addComponent<BodyComp>()->shape = phys::OBB{};
    starterMesh(scene, "Moeda", PrimKind::Sphere, {0, 1.1f, -3.3f}, {0.6f, 0.6f, 0.3f},
                {1.0f, 0.70f, 0.20f});
    starterMesh(scene, "Porta", PrimKind::Box, {0, 0.95f, -6.1f}, {1.5f, 1.9f, 0.35f},
                {0.62f, 0.38f, 0.82f});
}

} // namespace

bool Project::createNew(ProjectStorage& st, const std::string& name, Project& out,
                        ProjectStarter starter) {
    // F5.4-hotfix: só criar com AUSÊNCIA CONFIRMADA (probe). Com um bool,
    // "verificação falhou" e "não existe" eram a mesma resposta — o boot
    // criava o projeto POR CIMA de ficheiros que estavam lá (o SAF nunca
    // sobrescreve por nome → "project.goni (2)", "main.goni (1).json"…).
    // Unknown = existência indecidida → NUNCA criar (falha honesta).
    if (st.probe(kManifestFile) != Presence::Absent) {
        return false;   // existe OU indecidível — nunca destruir/duplicar
    }
    if (!st.makeDirs(kDirScenes) || !st.makeDirs(kDirMeshes) || !st.makeDirs(kDirTextures)) {
        return false;
    }
    // 0.10.7 SELEÇÃO-ÚNICA (cura 5): o audio/ nasce COM o projeto — o
    // catálogo lista-o desde o 1.º dia sem E fantasma no SAF (os projects
    // antigos, sem a pasta, ficam com o listDir em I — nunca E)
    if (!st.makeDirs(kDirAudio)) {
        return false;
    }
    Project p;
    p.name = name.empty() ? "projeto" : name;
    p.scenes.push_back(std::string(kDirScenes) + "/main.goni");
    p.activeScene = 0;
    p.settings = Json::makeObject();

    // Só escreve o modelo numa cena ausente. Uma cena sem manifesto pode
    // pertencer a um projeto antigo/incompleto; nunca a substituir pelo modelo.
    if (starter != ProjectStarter::Empty &&
        st.probe(p.scenes.front()) != Presence::Absent) {
        return false;
    }
    Scene scene;
    populateStarter(scene, starter);
    if (!p.saveActiveScene(st, scene) || !p.saveManifest(st)) {
        return false;
    }
    out = std::move(p);
    return true;
}

bool Project::open(ProjectStorage& st, Project& out) {
    std::string text;
    if (!st.readText(kManifestFile, text)) {
        return false;
    }
    Json root;
    if (!Json::parse(text.data(), text.size(), root)) {
        return false;
    }
    // migração mínima: manifesto sem "version" (rascunho) → v1
    if (root.find("version") == nullptr) {
        root.addMember("version", Json::makeNumber(kVersion));
    }
    Project p;
    if (!manifestFromJson(root, p) || p.version > kVersion) {
        return false;   // corrompido ou escrito por versão futura
    }
    if (p.activeScene >= p.scenes.size()) {
        p.activeScene = 0;   // defensivo: clamp (scenes vazio → sem cena ativa)
    }
    out = std::move(p);
    return true;
}

bool Project::openOrCreate(ProjectStorage& st, const std::string& name, Project& out,
                           ProjectStarter starter) {
    Project p;
    if (open(st, p)) {
        out = std::move(p);
        return true;
    }
    return createNew(st, name, out, starter);
}

bool Project::saveManifest(ProjectStorage& st) const {
    const Json root = manifestToJson(*this);
    return st.writeText(kManifestFile, root.dump());
}

bool Project::addScene(const std::string& sceneName) {
    std::string clean;
    for (const char c : sceneName) {
        if (c == '/' || c == '\\' || c == ':' || c == '.') {
            return false;   // nome simples: só o stem, sem caminho
        }
        clean.push_back(c);
    }
    if (clean.empty()) {
        return false;
    }
    const std::string rel = std::string(kDirScenes) + "/" + clean + ".goni";
    for (const std::string& s : scenes) {
        if (s == rel) {
            activeScene = static_cast<u32>(&s - scenes.data());
            return true;   // já existe — só ativa
        }
    }
    scenes.push_back(rel);
    activeScene = static_cast<u32>(scenes.size() - 1);
    return true;
}

const std::string* Project::activeScenePath() const {
    if (activeScene >= scenes.size()) {
        return nullptr;
    }
    return &scenes[activeScene];
}

bool Project::saveActiveScene(ProjectStorage& st, const Scene& scene) const {
    const std::string* rel = activeScenePath();
    if (!rel) {
        return false;
    }
    return st.writeText(*rel, SceneSerializer::dump(scene));
}

bool Project::saveAutosave(ProjectStorage& st, const Scene& scene) const {
    // 0.12-QoL D: o MESMO dump do serializer no ficheiro próprio (a raiz
    // do projeto — ao lado do project.goni; o .goni principal INTACTO)
    return st.writeText(autosave::kAutosaveFile,
                        SceneSerializer::dump(scene));
}

bool Project::loadAutosave(ProjectStorage& st, Scene& scene,
                           const SceneSerializer::LoadCtx& ctx) const {
    std::string text;
    if (!st.readText(autosave::kAutosaveFile, text)) {
        return false;
    }
    return SceneSerializer::loadText(scene, text, ctx);
}

bool Project::loadActiveScene(ProjectStorage& st, Scene& scene,
                              const SceneSerializer::LoadCtx& ctx) const {
    const std::string* rel = activeScenePath();
    if (!rel) {
        return false;
    }
    std::string text;
    if (!st.readText(*rel, text)) {
        return false;
    }
    return SceneSerializer::loadText(scene, text, ctx);
}

} // namespace vv
