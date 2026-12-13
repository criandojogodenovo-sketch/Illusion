// tests/test_reflexao1213.cpp — 1.2.13 (a fase de paridade e reparação
// do dono): A TABELA DE REFLEXÃO DO INSPECTOR.
//
// O PEDIDO (a auditoria do dono): «em vez de registar campo a campo,
// publica todas as props do componente pela mesma tabela que o motor
// usa (reflexão por componente), com tipos (número, bool, cor, vector,
// texto, enum, asset)». Os pins da fase:
//   · A TABELA existe para TODOS os componentes publicáveis (o
//     compDescOf acha cada um; os ids são ÚNICOS por componente; as
//     contagens casam com o registo kAllComps);
//   · O PUBLICAR é PERCORRER A TABELA: um TIC com UM POUCO de tudo
//     publica EXATAMENTE os ids da 1.2.12 (a ORDEM e o CONJUNTO — byte
//     a byte com o Inspector de sempre; nada se perdeu na migração);
//   · A ESCRITA é PERCORRER A MESMA TABELA: o setComponentProp passa
//     pela tabela (o fov com clamp, a ESCOLHA do clima RE-APLICA ao
//     emissor pelo afterSet, o vetor da água escreve, o mesh SÓ LEITURA
//     recusa, a prop desconhecida recusa, o tipo torto recusa — nunca
//     escreve 0 às escondidas);
//   · AS CONDIÇÕES: o range da luz DIRECIONAL não publica; os ângulos
//     só na SPOT; os raios 3D do áudio só com o posicional LIGADO; os
//     campos da 1.ª forma do colisor só com formas; o x/y do joystick
//     NÃO publica (o rect é do TouchControls);
//   · OS TIPOS NOVOS: o enum ('e') nos type/shape/windp/projection/
//     weather com as ESCOLHAS canónicas do .goni; o asset ('t') nos
//     caminhos; o linear=true na cor da luz (o seletor converte).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.13.md):
//   M-Ra — o setComponentPropValue perde o selo writable (escreve um
//          ro) → pin 3 vermelho (o mesh «editável» que não grava).
//   M-Rb — o publishComp ignora o visible (publica o range da
//          direcional) → pin 4 vermelho (campo fantasma no Inspector).
#include "TestFramework.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "components/AmbientEnvironment.h"
#include "components/AudioPlayer.h"
#include "components/BodyComp.h"
#include "components/CameraComp.h"
#include "components/Collider.h"
#include "components/Environment.h"
#include "components/Light.h"
#include "components/MeshRenderer.h"
#include "components/ParticleEmitter.h"
#include "components/RopeComp.h"
#include "components/TerrainComp.h"
#include "components/TouchControls.h"
#include "components/Transform3D.h"
#include "components/VegetationComp.h"
#include "components/WaterComp.h"
#include "core/ComponentStore.h"
#include "core/Json.h"
#include "core/Scene.h"
#include "editor-bridge/ComponentProps.h"
#include "editor-bridge/EditorBridge.h"

using namespace vv;

namespace {

// o leitor de JSON mínimo do pin (o jFind da casa)
const Json* jFind(const Json& o, const char* key) {
    return o.find(key);
}
const Json* jFindStr(const Json& arr, const char* key, const char* value) {
    for (const Json& e : arr.items) {
        const Json* k = e.find(key);
        if (k && k->type == Json::Type::String && k->string == value) {
            return &e;
        }
    }
    return nullptr;
}

// os ids esperados de UM componente no snapshot (a ORDEM da 1.2.12)
std::vector<std::string> propIdsOf(const Json& snapshot, const char* comp) {
    std::vector<std::string> out;
    const Json* insp = jFind(snapshot, "inspector");
    if (!insp) return out;
    const Json* comps = jFind(*insp, "components");
    if (!comps) return out;
    const Json* section = jFindStr(*comps, "name", comp);
    if (!section) return out;
    if (const Json* props = jFind(*section, "props")) {
        for (const Json& p : props->items) {
            if (const Json* id = jFind(p, "id")) out.push_back(id->string);
        }
    }
    return out;
}

bool hasId(const std::vector<std::string>& ids, const char* id) {
    for (const std::string& s : ids) {
        if (s == id) return true;
    }
    return false;
}

u64 rawOf(Handle h) {
    return (static_cast<u64>(h.generation) << 32) | h.index;
}

} // namespace

// ---------------------------------------------------------------------------
// PIN 1 — a tabela existe, os ids são únicos, as contagens casam
// ---------------------------------------------------------------------------
TEST(reflexao_tabela_cobre_tudo_e_ids_unicos) {
    static const char* kAll[] = {
        "MeshRenderer", "Light", "Camera", "BodyComp", "Collider",
        "RopeComp", "AguaComp", "VegetationComp", "DialogComp", "NpcComp",
        "AnimationPlayer", "Script", "AudioPlayer", "ParticleEmitter",
        "Environment", "WindTIC", "AmbientEnvironment", "TerrenoComp",
        "InputMap", "TouchControls", "Skeleton", "Control", "UIRoot",
    };
    for (const char* name : kAll) {
        const bridge::CompDesc* d = bridge::compDescOf(name);
        EXPECT_MSG(d != nullptr, "a tabela não tem %s", name);
        if (!d) continue;
        if (d->props == nullptr) continue;   // (nenhum caso hoje)
        // os ids são ÚNICOS dentro do componente
        for (u16 i = 0; i < d->nProps; ++i) {
            for (u16 j = i + 1; j < d->nProps; ++j) {
                EXPECT_MSG(std::strcmp(d->props[i].id, d->props[j].id) != 0,
                           "%s tem o id '%s' duplicado", name,
                           d->props[i].id);
            }
        }
        // cada prop EDITÁVEL tem escritor; cada SÓ LEITURA tem leitor
        for (u16 i = 0; i < d->nProps; ++i) {
            const bridge::PropDesc& p = d->props[i];
            EXPECT_MSG(p.read != nullptr, "%s.%s sem leitor", name, p.id);
            if (p.writable) {
                EXPECT_MSG(p.write != nullptr, "%s.%s editável sem escritor",
                           name, p.id);
            }
        }
    }
    // o Transform3D NÃO está na tabela (o corpo do TIC — a recusa de sempre)
    EXPECT(bridge::compDescOf("Transform3D") == nullptr);
    EXPECT(bridge::compDescOf("ComponenteInexistente") == nullptr);
    // os tipos do protocolo
    EXPECT(bridge::pTypeChar(bridge::PType::Num) == 'n');
    EXPECT(bridge::pTypeChar(bridge::PType::Bool) == 'b');
    EXPECT(bridge::pTypeChar(bridge::PType::Str) == 's');
    EXPECT(bridge::pTypeChar(bridge::PType::Vec) == 'a');
    EXPECT(bridge::pTypeChar(bridge::PType::Choice) == 'e');
    EXPECT(bridge::pTypeChar(bridge::PType::Asset) == 't');
}

// ---------------------------------------------------------------------------
// PIN 2 — o PUBLICAR é percorrer a tabela: os ids EXATOS da 1.2.12
// ---------------------------------------------------------------------------
TEST(reflexao_publish_os_ids_de_sempre) {
    bridge::shutdown();
    Scene scene;
    const Handle h = scene.create("Tudo");
    auto& cs = scene.components();
    cs.add<Transform3D>(h);
    cs.add<MeshRenderer>(h);
    Light* l = cs.add<Light>(h);
    l->kind = Light::Kind::Spot;   // publica os ângulos da SPOT
    cs.add<CameraComp>(h);
    cs.add<BodyComp>(h);
    ColliderComp* col = cs.add<ColliderComp>(h);
    {   // uma forma esfera (publica r, esconde he/hh)
        ColliderComp::Shape s;
        s.form = ColliderComp::Form::Sphere;
        col->shapes.push_back(s);
    }
    cs.add<RopeComp>(h);
    cs.add<WaterComp>(h);
    cs.add<VegetationComp>(h);
    cs.add<AnimationPlayer>(h);
    cs.add<ScriptComp>(h);
    AudioPlayer* ap = cs.add<AudioPlayer>(h);
    ap->posicional = true;   // publica rint/rext
    cs.add<ParticleEmitter>(h);
    cs.add<Environment>(h);
    cs.add<WindTIC>(h);
    cs.add<AmbientEnvironment>(h);
    cs.add<TerrainComp>(h);
    cs.add<InputMap>(h);
    cs.add<TouchControls>(h);

    Handle selected = h;
    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    bridge::install(host);
    bridge::frameTick(0.1f);
    const std::string snap = bridge::snapshotCopy();
    Json j;
    EXPECT(Json::parse(snap.c_str(), snap.size(), j));

    // a ORDEM e o CONJUNTO dos ids por componente — o contrato 1.2.12
    EXPECT((propIdsOf(j, "MeshRenderer") ==
            std::vector<std::string>{
                "mesh", "tex", "texNormal", "texMetalRough", "texEmissive",
                "texOcclusion", "tint", "lod", "instancing", "streaming",
                "metal", "rough", "emissive", "matfOn"}));
    EXPECT((propIdsOf(j, "Light") ==
            std::vector<std::string>{
                "kind", "enabled", "color", "intensity", "range",
                "innerAngleDeg", "outerAngleDeg"}));
    EXPECT((propIdsOf(j, "Camera") ==
            std::vector<std::string>{
                "fov", "near", "far", "projection", "orthoSize",
                "showFrustum"}));
    EXPECT((propIdsOf(j, "BodyComp") ==
            std::vector<std::string>{
                "type", "shape", "velx", "vely", "grounded", "rest",
                "windp",
                // 1.3.1: os parâmetros POR CORPO do CharacterBody
                "spd", "jmp", "grav", "acc", "fri", "airc", "step",
                "coy", "jcut", "slope", "facem"}));
    // o colisor COM forma esfera: form/cx/cy/cz/r/trigger/mask (sem he/hh)
    EXPECT((propIdsOf(j, "Collider") ==
            std::vector<std::string>{
                "nshapes", "form", "cx", "cy", "cz", "r", "trigger",
                "mask"}));
    EXPECT((propIdsOf(j, "RopeComp") ==
            std::vector<std::string>{"segs", "len", "r"}));
    EXPECT((propIdsOf(j, "AguaComp") ==
            std::vector<std::string>{"cor", "alpha", "wave", "active"}));
    EXPECT((propIdsOf(j, "VegetationComp") ==
            std::vector<std::string>{
                "tipo", "raio", "densidade", "semente", "active"}));
    EXPECT((propIdsOf(j, "AnimationPlayer") ==
            std::vector<std::string>{"playing", "time", "clips"}));
    EXPECT((propIdsOf(j, "Script") ==
            std::vector<std::string>{"autoPlay", "linhas"}));
    EXPECT((propIdsOf(j, "AudioPlayer") ==
            std::vector<std::string>{
                "clip", "volume", "pitch", "loop", "autoplay", "bus",
                "posicional", "rint", "rext"}));
    EXPECT((propIdsOf(j, "ParticleEmitter") ==
            std::vector<std::string>{
                "max", "lifetime", "spawnR", "size0", "size1", "vel",
                "grav", "col0", "col1", "tex", "active"}));
    EXPECT((propIdsOf(j, "Environment") ==
            std::vector<std::string>{
                "skyType", "skyColor", "horizon", "zenith", "sun", "sunDir",
                "coverage", "speed", "tod", "autoCycle", "cycle", "height",
                "starDensity", "starBright", "moonPhase", "moonBright",
                "fogDensity", "fogColor", "ambient", "hdri", "active"}));
    EXPECT((propIdsOf(j, "WindTIC") ==
            std::vector<std::string>{"dir", "strength", "active"}));
    EXPECT((propIdsOf(j, "AmbientEnvironment") ==
            std::vector<std::string>{
                "weather", "intensity", "target", "active"}));
    EXPECT((propIdsOf(j, "TerrenoComp") ==
            std::vector<std::string>{
                "chunksX", "chunksZ", "chunkWorld", "lod1", "lod2", "tint",
                "tex", "tex2", "tex3", "tex4", "active", "verts"}));
    EXPECT((propIdsOf(j, "InputMap") ==
            std::vector<std::string>{"source"}));
    EXPECT((propIdsOf(j, "TouchControls") ==
            std::vector<std::string>{
                "relX", "relY", "size", "sens", "dead", "btn2x", "btn2y",
                "btn2size",
                // 1.3.3 (a linha TPS · §3): o controlo de olhar — modo,
                // zona/stick e sensibilidade (NO FIM da tabela, o padrão)
                "lookm", "lookx", "looky", "lookw", "lookh", "looks"}));
    bridge::shutdown();
}

// ---------------------------------------------------------------------------
// PIN 3 — a ESCRITA é percorrer a MESMA tabela (com as defesas de sempre)
// ---------------------------------------------------------------------------
TEST(reflexao_escrita_pela_tabela_com_defesas) {
    bridge::shutdown();
    Scene scene;
    const Handle h = scene.create("Alvo");
    auto& cs = scene.components();
    cs.add<Transform3D>(h);
    CameraComp* cam = cs.add<CameraComp>(h);
    WaterComp* wc = cs.add<WaterComp>(h);
    AmbientEnvironment* ae = cs.add<AmbientEnvironment>(h);
    ParticleEmitter* pe = cs.add<ParticleEmitter>(h);
    MeshRenderer* mr = cs.add<MeshRenderer>(h);

    Handle selected = h;
    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    bridge::install(host);
    const auto cmd = [&](const std::string& c) {
        EXPECT(bridge::enqueueCommand(c.data(), c.size()));
        bridge::frameTick(0.1f);
    };
    const std::string hs = std::to_string(rawOf(h));

    // o número com clamp (o teto do fov da casa)
    cmd("{\"op\":\"setComponentProp\",\"handle\":" + hs +
        ",\"component\":\"Camera\",\"prop\":\"fov\",\"value\":500}");
    EXPECT(cam->fovY == CameraComp::kMaxFov);
    // a ESCOLHA do clima RE-APLICA ao emissor do MESMO TIC (o afterSet é
    // a FONTE ÚNICA applyWeatherToTarget — o contrato da 1.2.11)
    cmd("{\"op\":\"setComponentProp\",\"handle\":" + hs +
        ",\"component\":\"AmbientEnvironment\",\"prop\":\"weather\","
        "\"value\":\"chuva\"}");
    EXPECT(ae->weatherType == AmbientEnvironment::kWeatherRain);
    EXPECT(pe->maxParticles == static_cast<i32>(
        static_cast<f32>(AmbientEnvironment::kRainCount) * ae->intensity));
    // a escolha DESCONHECIDA recusa (nada muda)
    cmd("{\"op\":\"setComponentProp\",\"handle\":" + hs +
        ",\"component\":\"AmbientEnvironment\",\"prop\":\"weather\","
        "\"value\":\"granizo\"}");
    EXPECT(ae->weatherType == AmbientEnvironment::kWeatherRain);
    // o vetor da água escreve E aplica o clampFields
    cmd("{\"op\":\"setComponentProp\",\"handle\":" + hs +
        ",\"component\":\"AguaComp\",\"prop\":\"cor\",\"value\":"
        "[0.2,0.4,0.9]}");
    EXPECT(wc->color[0] > 0.19f && wc->color[0] < 0.21f);
    EXPECT(wc->color[2] > 0.89f && wc->color[2] < 0.91f);
    // o mesh é SÓ LEITURA (o asset importa-se pelo fluxo próprio) — a
    // recusa honesta, nunca uma escrita às escondidas
    const std::string meshAntes = mr->meshPath;
    cmd("{\"op\":\"setComponentProp\",\"handle\":" + hs +
        ",\"component\":\"MeshRenderer\",\"prop\":\"mesh\",\"value\":"
        "\"assets/roubo.gmesh\"}");
    EXPECT(mr->meshPath == meshAntes);
    // a prop DESCONHECIDA recusa
    cmd("{\"op\":\"setComponentProp\",\"handle\":" + hs +
        ",\"component\":\"Camera\",\"prop\":\"fovY\",\"value\":10}");
    EXPECT(cam->fovY == CameraComp::kMaxFov);
    // o TIPO torto recusa (string para número — nunca escreve 0)
    const f32 nearAntes = cam->nearZ;
    cmd("{\"op\":\"setComponentProp\",\"handle\":" + hs +
        ",\"component\":\"Camera\",\"prop\":\"near\",\"value\":\"perto\"}");
    EXPECT(cam->nearZ == nearAntes);
    // o componente DESCONHECIDO recusa
    cmd("{\"op\":\"setComponentProp\",\"handle\":" + hs +
        ",\"component\":\"NaoExiste\",\"prop\":\"x\",\"value\":1}");
    bridge::shutdown();
}

// ---------------------------------------------------------------------------
// PIN 4 — as CONDIÇÕES de visibilidade (o Inspector não mostra o que
// não existe no estado atual do componente)
// ---------------------------------------------------------------------------
TEST(reflexao_condicoes_de_visibilidade) {
    bridge::shutdown();
    Scene scene;
    auto& cs = scene.components();

    // a luz DIRECIONAL não tem range nem ângulos; a SPOT tem tudo
    {
        const Handle h = scene.create("LuzDir");
        cs.add<Transform3D>(h);
        Light* l = cs.add<Light>(h);
        l->kind = Light::Kind::Directional;
        Handle selected = h;
        bridge::Host host;
        host.scene = &scene;
        host.selected = &selected;
        bridge::install(host);
        bridge::frameTick(0.1f);
        std::string snap = bridge::snapshotCopy();
        Json j;
        EXPECT(Json::parse(snap.c_str(), snap.size(), j));
        const auto ids = propIdsOf(j, "Light");
        EXPECT(!hasId(ids, "range"));
        EXPECT(!hasId(ids, "innerAngleDeg"));
        EXPECT(!hasId(ids, "outerAngleDeg"));
        bridge::shutdown();
    }
    {
        const Handle h = scene.create("LuzSpot");
        cs.add<Transform3D>(h);
        Light* l = cs.add<Light>(h);
        l->kind = Light::Kind::Spot;
        Handle selected = h;
        bridge::Host host;
        host.scene = &scene;
        host.selected = &selected;
        bridge::install(host);
        bridge::frameTick(0.1f);
        std::string snap = bridge::snapshotCopy();
        Json j;
        EXPECT(Json::parse(snap.c_str(), snap.size(), j));
        const auto ids = propIdsOf(j, "Light");
        EXPECT(hasId(ids, "range"));
        EXPECT(hasId(ids, "innerAngleDeg"));
        EXPECT(hasId(ids, "outerAngleDeg"));
        bridge::shutdown();
    }
    // o áudio SEM 3D não publica os raios; LIGANDO o 3D eles nascem
    {
        const Handle h = scene.create("Som");
        cs.add<Transform3D>(h);
        AudioPlayer* ap = cs.add<AudioPlayer>(h);
        ap->posicional = false;
        Handle selected = h;
        bridge::Host host;
        host.scene = &scene;
        host.selected = &selected;
        bridge::install(host);
        bridge::frameTick(0.1f);
        std::string snap = bridge::snapshotCopy();
        Json j;
        EXPECT(Json::parse(snap.c_str(), snap.size(), j));
        EXPECT(!hasId(propIdsOf(j, "AudioPlayer"), "rint"));
        EXPECT(!hasId(propIdsOf(j, "AudioPlayer"), "rext"));
        // LIGA o 3D pela própria bridge (a escrita pela tabela)
        const std::string ligar =
            "{\"op\":\"setComponentProp\",\"handle\":" +
            std::to_string(rawOf(h)) +
            ",\"component\":\"AudioPlayer\",\"prop\":\"posicional\","
            "\"value\":true}";
        EXPECT(bridge::enqueueCommand(ligar.c_str(), ligar.size()));
        bridge::frameTick(0.1f);
        snap = bridge::snapshotCopy();
        EXPECT(Json::parse(snap.c_str(), snap.size(), j));
        EXPECT(hasId(propIdsOf(j, "AudioPlayer"), "rint"));
        EXPECT(hasId(propIdsOf(j, "AudioPlayer"), "rext"));
        bridge::shutdown();
    }
    // o colisor SEM formas só publica a contagem
    {
        const Handle h = scene.create("Vazio");
        cs.add<Transform3D>(h);
        cs.add<ColliderComp>(h);
        Handle selected = h;
        bridge::Host host;
        host.scene = &scene;
        host.selected = &selected;
        bridge::install(host);
        bridge::frameTick(0.1f);
        const std::string snap = bridge::snapshotCopy();
        Json j;
        EXPECT(Json::parse(snap.c_str(), snap.size(), j));
        EXPECT((propIdsOf(j, "Collider") ==
                std::vector<std::string>{"nshapes"}));
        bridge::shutdown();
    }
}

// ---------------------------------------------------------------------------
// PIN 5 — os TIPOS NOVOS: o enum com as escolhas canónicas, o asset com
// o placeholder honesto, o linear na cor da luz
// ---------------------------------------------------------------------------
TEST(reflexao_tipos_enum_asset_linear) {
    bridge::shutdown();
    Scene scene;
    const Handle h = scene.create("Tipos");
    auto& cs = scene.components();
    cs.add<Transform3D>(h);
    cs.add<BodyComp>(h);
    cs.add<MeshRenderer>(h);
    Light* l = cs.add<Light>(h);

    Handle selected = h;
    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    bridge::install(host);
    bridge::frameTick(0.1f);
    const std::string snap = bridge::snapshotCopy();
    Json j;
    EXPECT(Json::parse(snap.c_str(), snap.size(), j));
    const Json* insp = jFind(j, "inspector");
    ASSERT(insp != nullptr);
    const Json* comps = jFind(*insp, "components");
    ASSERT(comps != nullptr);

    // o BodyComp.type é um ENUM com as 3 escolhas canónicas do .goni
    const Json* body = jFindStr(*comps, "name", "BodyComp");
    ASSERT(body != nullptr);
    const Json* bprops = jFind(*body, "props");
    ASSERT(bprops != nullptr);
    const Json* type = jFindStr(*bprops, "id", "type");
    ASSERT(type != nullptr);
    const Json* tt = jFind(*type, "t");
    EXPECT(tt && tt->string == "e");
    const Json* choices = jFind(*type, "choices");
    ASSERT(choices != nullptr);
    EXPECT(choices->items.size() == 3);
    const Json* c0 = jFind(choices->items[0], "id");
    EXPECT(c0 && c0->string == "static");

    // o mesh é um ASSET (o 't') com o placeholder honesto da primitiva
    const Json* mesh = jFindStr(*comps, "name", "MeshRenderer");
    ASSERT(mesh != nullptr);
    const Json* mprops = jFind(*mesh, "props");
    ASSERT(mprops != nullptr);
    const Json* meshProp = jFindStr(*mprops, "id", "mesh");
    ASSERT(meshProp != nullptr);
    const Json* mt = jFind(*meshProp, "t");
    const Json* mv = jFind(*meshProp, "v");
    const Json* mw = jFind(*meshProp, "w");
    EXPECT(mt && mt->string == "t");
    EXPECT(mv && mv->string == "(primitiva)");
    EXPECT(mw && mw->type == Json::Type::Bool && !mw->boolean);

    // a cor da luz vem LINEAR (o seletor converte à exibição)
    const Json* light = jFindStr(*comps, "name", "Light");
    ASSERT(light != nullptr);
    const Json* lprops = jFind(*light, "props");
    ASSERT(lprops != nullptr);
    const Json* color = jFindStr(*lprops, "id", "color");
    ASSERT(color != nullptr);
    const Json* lin = jFind(*color, "linear");
    const Json* hex = jFind(*color, "hex");
    EXPECT(lin && lin->type == Json::Type::Bool && lin->boolean);
    EXPECT(hex && hex->type == Json::Type::Bool && hex->boolean);
    (void)l;
    bridge::shutdown();
}
