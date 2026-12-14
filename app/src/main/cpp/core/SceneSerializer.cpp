#include "core/SceneSerializer.h"
#include "components/BodyComp.h"
#include "components/Collider.h"   // 1.2.6 (ADR-001): os colisores do TIC
#include "components/RopeComp.h"    // 1.2.8 (ADR-011): a corda do TIC
#include "components/WaterComp.h"     // 1.2.9 (ADR-006): a água do TIC
#include "components/VegetationComp.h" // 1.2.9 (ADR-006): a vegetação do TIC
#include "components/DialogComp.h"   // 1.2.12 (ADR-008 P3): o diálogo
#include "components/NpcComp.h"      // 1.2.12 (ADR-008 P1): o NPC
#include "components/InputMap.h"
#include "components/MeshRenderer.h"
#include "components/TouchControls.h"
#include "components/Transform3D.h"
#include "components/UiCanvas.h"
#include "components/Control.h"   // 0.12-B: a árvore de UI (UIRoot + filhos)
#include "components/UIRoot.h"
#include "components/CameraComp.h"   // 0.7.7: câmara de cena
#include "components/AnimationPlayer.h"   // 0.8.0: animação (F7)
#include "components/AudioPlayer.h"      // 0.8.11: áudio
#include "components/Environment.h"     // 0.12-Y: WorldEnvironment
#include "components/ParticleEmitter.h"  // 0.12-Y-F1: partículas GPU
#include "components/WindTIC.h"          // 0.12-Y-F2: vento global
#include "components/AmbientEnvironment.h" // 0.12-Y-F2: clima
#include "components/Light.h"
#include "components/SkeletonComp.h"  // 0.8.2: esqueleto (F7)
#include "components/TerrainComp.h"    // fase/terreno T1: o heightmap
#include "core/CameraUtil.h"          // 0.7.7: uma ativa por cena
#include "core/ComponentStore.h"
#include "core/Scene.h"
#include "platform/EngineLog.h"      // 0.8.9: cura de ciclos com erro legível
#include <cmath>   // F4: isfinite na dura das transições
#include <cstdio>
#include <cstring>
#include <limits>
#include <variant>
#include <vector>

namespace vv {
namespace SceneSerializer {

namespace {

// comparação de Vec3 com tolerância (0.8.3: detecta bind ≠ TRS atual)
inline bool serVecNearF(const Vec3& a, const Vec3& b, f32 eps = 1e-5f) {
    const f32 dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx < eps && dx > -eps && dy < eps && dy > -eps &&
           dz < eps && dz > -eps;
}

Json vec3ToJson(const Vec3& v) {
    Json a = Json::makeArray();
    a.addItem(Json::makeNumber(v.x));
    a.addItem(Json::makeNumber(v.y));
    a.addItem(Json::makeNumber(v.z));
    return a;
}

bool readVec3(const Json* j, Vec3& out) {
    if (!j || j->type != Json::Type::Array || j->items.size() != 3) {
        return false;
    }
    out = Vec3{static_cast<f32>(j->items[0].number),
               static_cast<f32>(j->items[1].number),
               static_cast<f32>(j->items[2].number)};
    return true;
}

void appendComponentJson(Json& arr, const Light* value) {
    if (!value) {
        return;
    }
    Light light = *value;
    light.clampFields();
    const char* kind = light.kind == Light::Kind::Directional ? "directional"
                     : light.kind == Light::Kind::Spot ? "spot" : "point";
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("Light"));
    c.addMember("kind", Json::makeString(kind));
    c.addMember("enabled", Json::makeBool(light.enabled));
    c.addMember("color", vec3ToJson(Vec3{light.color[0], light.color[1], light.color[2]}));
    c.addMember("intensity", Json::makeNumber(light.intensity));
    c.addMember("range", Json::makeNumber(light.range));
    c.addMember("innerAngleDeg", Json::makeNumber(light.innerAngleDeg));
    c.addMember("outerAngleDeg", Json::makeNumber(light.outerAngleDeg));
    arr.addItem(std::move(c));
}

void fillLight(Light& light, const Json& comp) {
    if (const Json* j = comp.find("enabled"); j && j->type == Json::Type::Bool) {
        light.enabled = j->boolean;
    }
    if (const Json* j = comp.find("kind")) {
        if (j->type == Json::Type::String && j->string == "directional") {
            light.kind = Light::Kind::Directional;
        } else if (j->type == Json::Type::String && j->string == "point") {
            light.kind = Light::Kind::Point;
        } else if (j->type == Json::Type::String && j->string == "spot") {
            light.kind = Light::Kind::Spot;
        } else {
            // Uma variante desconhecida não pode acender uma luz de outro tipo.
            light.enabled = false;
        }
    }
    const auto read = [](const Json* j, f32& v) {
        if (j && j->type == Json::Type::Number && std::isfinite(j->number)) {
            constexpr f64 max = std::numeric_limits<f32>::max();
            v = static_cast<f32>(std::clamp(j->number, -max, max));
        }
    };
    if (const Json* j = comp.find("color"); j && j->type == Json::Type::Array &&
        j->items.size() == 3) {
        for (size_t i = 0; i < 3; ++i) {
            read(&j->items[i], light.color[i]);
        }
    }
    read(comp.find("intensity"), light.intensity);
    read(comp.find("range"), light.range);
    read(comp.find("innerAngleDeg"), light.innerAngleDeg);
    read(comp.find("outerAngleDeg"), light.outerAngleDeg);
    light.clampFields();
}

// 0.9.2 — Script: o fonte .voni viaja como string JSON (escapes do Json)
void appendComponentJson(Json& arr, const ScriptComp* sc) {
    if (!sc) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("Script"));
    if (sc->sourceSaved || !sc->source.empty() || !sc->sourceFile.empty()) {
        c.addMember("source", Json::makeString(sc->source));
    }
    if (!sc->sourceFile.empty()) {
        c.addMember("file", Json::makeString(sc->sourceFile));
    }
    if (!sc->autoPlay) {
        c.addMember("auto", Json::makeNumber(0));
    }
    arr.addItem(std::move(c));
}

void appendComponentJson(Json& arr, const Transform3D* tr) {
    if (!tr) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("Transform3D"));
    c.addMember("pos", vec3ToJson(tr->pos));
    Json q = Json::makeArray();   // quat: [x,y,z,w]
    q.addItem(Json::makeNumber(tr->rot.x));
    q.addItem(Json::makeNumber(tr->rot.y));
    q.addItem(Json::makeNumber(tr->rot.z));
    q.addItem(Json::makeNumber(tr->rot.w));
    c.addMember("rot", std::move(q));
    c.addMember("scale", vec3ToJson(tr->scale));
    arr.addItem(std::move(c));
}

void appendComponentJson(Json& arr, const MeshRenderer* mr) {
    if (!mr) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("MeshRenderer"));
    // 0.8.0 (F7): PRIMITIVA PROCEDURAL — "mesh":"prim" + o bloco
    // "prim" (tipo + parâmetros). Só gravado quando ATIVA (escolher
    // cube/asset limpa o prim — uma fonte de mesh de cada vez).
    if (mr->primOn) {
        c.addMember("mesh", Json::makeString("prim"));
        Json jp = Json::makeObject();
        jp.addMember("type", Json::makeString(primName(mr->prim.kind)));
        jp.addMember("r", Json::makeNumber(mr->prim.radius));
        jp.addMember("h", Json::makeNumber(mr->prim.height));
        jp.addMember("r2", Json::makeNumber(mr->prim.radius2));
        jp.addMember("seg", Json::makeNumber(static_cast<f64>(mr->prim.segments)));
        jp.addMember("rings", Json::makeNumber(static_cast<f64>(mr->prim.rings)));
        jp.addMember("size", Json::makeNumber(mr->prim.size));
        c.addMember("prim", std::move(jp));
    } else if (!mr->meshPath.empty()) {
        // F5: asset importado — a REF relativa é a verdade; "mesh":"file" é
        // a tag de compat (v1 antiga tinha só "cube"/"none")
        c.addMember("mesh", Json::makeString("file"));
        c.addMember("meshPath", Json::makeString(mr->meshPath));
    } else {
        c.addMember("mesh", Json::makeString(mr->mesh ? "cube" : "none"));
    }
    if (!mr->texPath.empty()) {
        c.addMember("texPath", Json::makeString(mr->texPath));
    }
    // 0.10-M HOTFIX TEXTURAS-VINCULA: os SLOTS 1-4 do material (o 0 é o
    // texPath; ausente = vazio — os ficheiros antigos abrem sem os campos)
    if (!mr->texNormal.empty()) {
        c.addMember("texNormal", Json::makeString(mr->texNormal));
    }
    if (!mr->texMetalRough.empty()) {
        c.addMember("texMetalRough", Json::makeString(mr->texMetalRough));
    }
    if (!mr->texEmissive.empty()) {
        c.addMember("texEmissive", Json::makeString(mr->texEmissive));
    }
    if (!mr->texOcclusion.empty()) {
        c.addMember("texOcclusion", Json::makeString(mr->texOcclusion));
    }
    // 0.10-M HOTFIX TEXTURAS-MULTIMAT: os SLOTS dos MATERIAIS 1..N-1 (a
    // grade achatada (N-1)*5 na ordem kBind*; VAZIOS incluídos — o
    // round-trip é byte a byte; ausente = mesh de 1 material, o de sempre)
    if (!mr->matExtraTex.empty()) {
        Json me = Json::makeArray();
        for (const std::string& s : mr->matExtraTex) {
            me.addItem(Json::makeString(s));
        }
        c.addMember("matExtraTex", std::move(me));
    }
    // 0.7.0 — cor por TIC: tint R/G/B só é gravado quando NÃO é o branco
    // default (ficheiros 0.6.x abrem sem o campo → branco)
    if (mr->tint[0] != 1.0f || mr->tint[1] != 1.0f || mr->tint[2] != 1.0f) {
        Json tint = Json::makeArray();
        tint.addItem(Json::makeNumber(mr->tint[0]));
        tint.addItem(Json::makeNumber(mr->tint[1]));
        tint.addItem(Json::makeNumber(mr->tint[2]));
        c.addMember("tint", std::move(tint));
    }
    // 0.11-T (FASE 3.5a) — LOD por distância: SÓ quando != 0 (o default
    // OFF fica fora do ficheiro — os .goni da 0.11-S ficam byte a byte;
    // ausente = 0 = OFF no loader)
    if (mr->lodDistance != 0.0f) {
        c.addMember("lodDist", Json::makeNumber(mr->lodDistance));
    }
    // 0.11-W (3.5b) — instancing: SÓ quando false (o default ON fica fora
    // do ficheiro — os .goni da 0.11-T ficam byte a byte; ausente = ON no
    // loader)
    if (!mr->instancing) {
        c.addMember("instancing", Json::makeBool(false));
    }
    // 0.11-W (3.75a) — streaming: o MESMO contrato do instancing (só o
    // false nasce; ausente = ON no loader — os .goni antigos intocados)
    if (!mr->streaming) {
        c.addMember("streaming", Json::makeBool(false));
    }
    // 0.11-W (3.75b) — impostores: SÓ quando != 0 (o MESMO contrato do
    // lodDist — ausente = 0 = OFF no loader; os .goni antigos intocados)
    if (mr->impostorDistance != 0.0f) {
        c.addMember("impostorDist", Json::makeNumber(mr->impostorDistance));
    }
    // 1.2.6 (FASE A · A.6) — os factores de material POR TIC: "matf" SÓ
    // quando ligado (o gate bool + 5 números [metal, rough, emissive rgb];
    // ausente = o material do .gmesh manda — os .goni ficam byte a byte)
    if (mr->matFactorsOn) {
        Json matf = Json::makeArray();
        matf.addItem(Json::makeNumber(mr->metalFactor));
        matf.addItem(Json::makeNumber(mr->roughFactor));
        matf.addItem(Json::makeNumber(mr->emissFactor[0]));
        matf.addItem(Json::makeNumber(mr->emissFactor[1]));
        matf.addItem(Json::makeNumber(mr->emissFactor[2]));
        c.addMember("matf", std::move(matf));
    }
    arr.addItem(std::move(c));
}

void appendComponentJson(Json& arr, const InputMap* im) {
    if (!im) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("InputMap"));
    arr.addItem(std::move(c));
}

// F4: TouchControls — presença + campos EDITÁVEIS (0.7.3: pos/tamanho/
// sensibilidade/cor do joystick; só gravados quando NÃO-default — os
// .goni da 0.6.x continuam a abrir com o layout fixo de sempre)
void appendComponentJson(Json& arr, const TouchControls* tc) {
    if (!tc) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("TouchControls"));
    const bool defPos = tc->relX == 0.09375f && tc->relY == 0.7361f;
    const bool defRest = tc->size == 1.0f && tc->sens == 1.0f &&
                         tc->colR == 0.1804f && tc->colG == 0.1804f &&
                         tc->colB == 0.1804f;
    if (!defPos) {
        Json pos = Json::makeArray();
        pos.addItem(Json::makeNumber(tc->relX));
        pos.addItem(Json::makeNumber(tc->relY));
        c.addMember("pos", std::move(pos));
    }
    if (tc->size != 1.0f) {
        c.addMember("size", Json::makeNumber(tc->size));
    }
    if (tc->sens != 1.0f) {
        c.addMember("sens", Json::makeNumber(tc->sens));
    }
    if (tc->dead != 0.0f) {
        c.addMember("dead", Json::makeNumber(tc->dead));   // 0.12-B: a zona morta
    }
    // 1.2.6 (ADR-004 P1) — o 2.º botão (acao2): SÓ quando != default (os
    // .goni de sempre ficam byte a byte; ausente = default derivado)
    if (tc->btn2RelX >= 0.0f || tc->btn2RelY >= 0.0f) {
        Json b2p = Json::makeArray();
        b2p.addItem(Json::makeNumber(tc->btn2RelX));
        b2p.addItem(Json::makeNumber(tc->btn2RelY));
        c.addMember("btn2pos", std::move(b2p));
    }
    if (tc->btn2Size != 1.0f) {
        c.addMember("btn2size", Json::makeNumber(tc->btn2Size));
    }
    if (tc->btn2R != 0.1804f || tc->btn2G != 0.4078f ||
        tc->btn2B != 0.1804f) {
        Json b2c = Json::makeArray();
        b2c.addItem(Json::makeNumber(tc->btn2R));
        b2c.addItem(Json::makeNumber(tc->btn2G));
        b2c.addItem(Json::makeNumber(tc->btn2B));
        c.addMember("btn2color", std::move(b2c));
    }
    // 1.3.3 (a linha TPS — AUDITORIA-TPS §3) — o CONTROLO DE OLHAR: SÓ
    // quando != default (o .goni de sempre fica byte a byte; lookMode 0
    // = o LIVRE de sempre)
    if (tc->lookMode != 0) {
        c.addMember("lookm", Json::makeNumber((f64)tc->lookMode));
    }
    if (tc->lookX != 0.875f || tc->lookY != 0.55f) {
        Json lp = Json::makeArray();
        lp.addItem(Json::makeNumber(tc->lookX));
        lp.addItem(Json::makeNumber(tc->lookY));
        c.addMember("lookpos", std::move(lp));
    }
    if (tc->lookW != 0.25f) {
        c.addMember("lookw", Json::makeNumber(tc->lookW));
    }
    if (tc->lookH != 0.80f) {
        c.addMember("lookh", Json::makeNumber(tc->lookH));
    }
    if (tc->lookSens != 1.0f) {
        c.addMember("looksens", Json::makeNumber(tc->lookSens));
    }
    if (!defRest || tc->colR != 0.1804f) {
        Json col = Json::makeArray();
        col.addItem(Json::makeNumber(tc->colR));
        col.addItem(Json::makeNumber(tc->colG));
        col.addItem(Json::makeNumber(tc->colB));
        c.addMember("color", std::move(col));
    }
    arr.addItem(std::move(c));
}

// 0.12-B — o GERADOR de JSON de UM elemento de UI: a FONTE ÚNICA partilhada
// pelo UiCanvas (compat 0.7.0) e pelo Control (a árvore nova) — o MESMO
// vocabulário byte a byte (kind/name/text/image/x/y/w/h/color/visible/
// spacing/pad/align/parent/ah/av/act/target/param/fscale/tstyle/rot).
// Texto multilinha (Menu/Article) via '\n' nativo do JSON (string com escape).
void appendUiElementJson(Json& je, const UiElement& e) {
    je.addMember("kind", Json::makeString(uiElementKindName(e.kind)));
    je.addMember("name", Json::makeString(e.name));
    if (!e.text.empty()) {
        je.addMember("text", Json::makeString(e.text));
    }
    if (!e.image.empty()) {
        je.addMember("image", Json::makeString(e.image));
    }
    je.addMember("x", Json::makeNumber(e.ox));
    je.addMember("y", Json::makeNumber(e.oy));
    je.addMember("w", Json::makeNumber(e.w));
    je.addMember("h", Json::makeNumber(e.h));
    Json col = Json::makeArray();
    for (int i = 0; i < 4; ++i) {
        col.addItem(Json::makeNumber(e.color[i]));
    }
    je.addMember("color", std::move(col));
    je.addMember("visible", Json::makeBool(e.visible));
    // 0.7.4 — layout de containers/compostos: espaçamento, resguardo,
    // alinhamento transversal e o CONTAINER pai (filhos por nome).
    // Ausentes = defaults (0.7.3-compat: spacing 0, pad 8, start, topo)
    if (e.spacing != 0.0f) {
        je.addMember("spacing", Json::makeNumber(e.spacing));
    }
    if (e.pad != 8.0f) {
        je.addMember("pad", Json::makeNumber(e.pad));
    }
    if (e.align != UiElement::Align::Start) {
        je.addMember("align", Json::makeString(uiAlignName(e.align)));
    }
    if (!e.parent.empty()) {
        je.addMember("parent", Json::makeString(e.parent));
    }
    // âncoras: "ah"/"av" = left|center|right / top|middle|bottom
    const char* ah = e.anchorH == UiElement::AnchorH::Left ? "left"
                   : e.anchorH == UiElement::AnchorH::Center ? "center" : "right";
    const char* av = e.anchorV == UiElement::AnchorV::Top ? "top"
                   : e.anchorV == UiElement::AnchorV::Middle ? "middle" : "bottom";
    je.addMember("ah", Json::makeString(ah));
    je.addMember("av", Json::makeString(av));
    if (e.action != UiElement::Action::None) {
        je.addMember("act", Json::makeString(uiActionName(e.action)));
        je.addMember("target", Json::makeString(e.target));
        // 0.7.1 — estilo da transição (Scene.Transition): fade|slide
        if (e.action == UiElement::Action::TransitionScene &&
            !e.param.empty()) {
            je.addMember("param", Json::makeString(e.param));
        }
    }
    // 0.8.6 — tipografia + rotação: ausentes = defaults (ficheiros 0.8.x
    // abrem limpos; política forward-compat de sempre)
    if (e.fontScale != 1.0f) {
        je.addMember("fscale", Json::makeNumber(e.fontScale));
    }
    if (e.textStyle != UiElement::TextStyle::Normal) {
        je.addMember("tstyle", Json::makeString(uiTextStyleName(e.textStyle)));
    }
    if (e.rot != 0.0f) {
        je.addMember("rot", Json::makeNumber(e.rot));
    }
    // 1.2.7 (ADR-005 P2): a posição de scroll do ScrollVert — SÓ quando
    // != 0 (o default; os .goni de sempre ficam byte a byte). O Play
    // escreve-a no drag (o mesmo precedente do elem.visible das ações
    // 0.7.0 — o .goni gravado em Play transporta o estado do jogo)
    if (e.scroll != 0.0f) {
        je.addMember("scroll", Json::makeNumber(e.scroll));
    }
    // 1.2.22 (Bloco C · os widgets de valor): o payload do
    // Slider/Toggle/BarraDeVida — SÓ quando != default (a política de
    // sempre; os .goni antigos ficam byte a byte)
    if (e.vmin != 0.0f) {
        je.addMember("vmin", Json::makeNumber(e.vmin));
    }
    if (e.vmax != 1.0f) {
        je.addMember("vmax", Json::makeNumber(e.vmax));
    }
    if (e.value != 0.0f) {
        je.addMember("valor", Json::makeNumber(e.value));
    }
    // 1.3.7 (AUDITORIA-UI §4-C3) — os ESTILOS REAIS: raio/sombra/inset SÓ
    // quando != default (a política de sempre — os .goni antigos byte a
    // byte; o elemento NOVO nasce com raio e GRAVA-o, o antigo continua
    // QUADRADO como nasceu)
    if (e.radius != 0.0f) {
        je.addMember("raio", Json::makeNumber(e.radius));
    }
    if (e.shadow != 0.0f) {
        je.addMember("sombra", Json::makeNumber(e.shadow));
    }
    if (e.inset != 10.0f) {
        je.addMember("inset", Json::makeNumber(e.inset));
    }
}

// 0.7.0 — UiCanvas: elementos de UI criável (kind/nome/texto/rect/cor/
// visível/âncoras/ação on-click). COMPAT (0.12-B): DEPRECATED — o gerador
// do JSON do elemento vive em appendUiElementJson (partilhado com o
// Control); o leitor converte a árvore (migrateUiCanvasToTree).
void appendComponentJson(Json& arr, const UiCanvas* canvas) {
    if (!canvas) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("UiCanvas"));
    Json elems = Json::makeArray();
    for (const UiElement& e : canvas->elements) {
        Json je = Json::makeObject();
        appendUiElementJson(je, e);   // a fonte única (byte a byte)
        elems.addItem(std::move(je));
    }
    c.addMember("elements", std::move(elems));
    arr.addItem(std::move(c));
}

// 0.12-B — UIRoot: o marcador da raiz da árvore de UI (presença basta).
// ⚠ SÓ grava com componente REAL (o null check é OBRIGATÓRIO — sem ele cada
// TIC nascia com um UIRoot fantasma no .goni e a migração de compat morria)
void appendComponentJson(Json& arr, const UIRoot* root) {
    if (!root) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("UIRoot"));
    arr.addItem(std::move(c));
}

// 0.12-B — Control: UM elemento de UI como TIC (a base 2D + o payload). Os
// campos do elem usam O MESMO vocabulário do UiCanvas (o gerador partilhado);
// os campos da base só viajam quando NÃO-default (a política de sempre):
// stretch/ml/mt/mr/mb (esticar+margens), px/py (pivô), op (opacidade).
void appendComponentJson(Json& arr, const Control* ctl) {
    if (!ctl) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("Control"));
    c.addMember("kind", Json::makeString(controlKindName(ctl->kind())));
    appendUiElementJson(c, ctl->elem);
    if (ctl->stretch) {
        c.addMember("stretch", Json::makeBool(true));
    }
    if (ctl->marginL != 0.0f) {
        c.addMember("ml", Json::makeNumber(ctl->marginL));
    }
    if (ctl->marginT != 0.0f) {
        c.addMember("mt", Json::makeNumber(ctl->marginT));
    }
    if (ctl->marginR != 0.0f) {
        c.addMember("mr", Json::makeNumber(ctl->marginR));
    }
    if (ctl->marginB != 0.0f) {
        c.addMember("mb", Json::makeNumber(ctl->marginB));
    }
    if (ctl->pivotX != 0.5f) {
        c.addMember("px", Json::makeNumber(ctl->pivotX));
    }
    if (ctl->pivotY != 0.5f) {
        c.addMember("py", Json::makeNumber(ctl->pivotY));
    }
    if (ctl->opacity != 1.0f) {
        c.addMember("op", Json::makeNumber(ctl->opacity));
    }
    arr.addItem(std::move(c));
}

// 0.7.7 — Camera: perspetiva da cena. Defaults omitidos (ficheiros 0.7.6
// abrem limpos); "active" gravado quando NÃO-default true? NÃO — grava-se
// SEMPRE que é true para o invariante ser visível no .goni (o loader
// enforce "uma ativa"; false/ausente = inativa).
void appendComponentJson(Json& arr, const CameraComp* cam) {
    if (!cam) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("Camera"));
    if (cam->fovY != CameraComp::kDefaultFov) {
        c.addMember("fov", Json::makeNumber(cam->fovY));
    }
    if (cam->nearZ != CameraComp::kDefaultNear) {
        c.addMember("near", Json::makeNumber(cam->nearZ));
    }
    if (cam->farZ != CameraComp::kDefaultFar) {
        c.addMember("far", Json::makeNumber(cam->farZ));
    }
    if (cam->projection == CameraComp::Projection::Orthographic) {
        c.addMember("proj", Json::makeString("ortho"));
        if (cam->orthoSize != CameraComp::kDefaultOrthoSize) {
            c.addMember("orthoSize", Json::makeNumber(cam->orthoSize));
        }
    }
    c.addMember("active", Json::makeBool(cam->active));
    // 0.7.10: toggle de visibilidade do GIZMO (default true omitido —
    // ficheiros 0.7.9 abrem limpos com o frustum visível)
    if (!cam->showFrustum) {
        c.addMember("frustum", Json::makeBool(false));
    }
    arr.addItem(std::move(c));
}

// F4: BodyComp — tipo do corpo + parâmetros LOCAIS da forma. velocity e
// grounded são runtime (não persistidos: corpo novo nasce em repouso).
void appendComponentJson(Json& arr, const BodyComp* b) {
    if (!b) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("BodyComp"));
    c.addMember("body", Json::makeString(BodyComp::typeName(b->type)));
    c.addMember("shape", Json::makeString(BodyComp::shapeName(b->shape)));
    if (const phys::Sphere* sp = std::get_if<phys::Sphere>(&b->shape)) {
        c.addMember("r", Json::makeNumber(sp->r));
        c.addMember("center", vec3ToJson(sp->center));
    } else if (const phys::AABB* bx = std::get_if<phys::AABB>(&b->shape)) {
        c.addMember("min", vec3ToJson(bx->min));
        c.addMember("max", vec3ToJson(bx->max));
    } else if (const phys::OBB* ob = std::get_if<phys::OBB>(&b->shape)) {
        Json he = Json::makeArray();
        he.addItem(Json::makeNumber(ob->halfExtents.x));
        he.addItem(Json::makeNumber(ob->halfExtents.y));
        he.addItem(Json::makeNumber(ob->halfExtents.z));
        c.addMember("he", std::move(he));
        Json q = Json::makeArray();
        q.addItem(Json::makeNumber(ob->rot.x));
        q.addItem(Json::makeNumber(ob->rot.y));
        q.addItem(Json::makeNumber(ob->rot.z));
        q.addItem(Json::makeNumber(ob->rot.w));
        c.addMember("rot", std::move(q));
    } else if (const phys::Capsule* cp = std::get_if<phys::Capsule>(&b->shape)) {
        c.addMember("r", Json::makeNumber(cp->radius));
        c.addMember("hh", Json::makeNumber(cp->halfHeight));
        c.addMember("center", vec3ToJson(cp->center));
    }
    // 1.2.6 (ADR-001 P2): a restituição SÓ quando != 0 (byte-compat — os
    // .goni de sempre ficam exatamente iguais)
    if (b->restitution != 0.0f) {
        c.addMember("rest", Json::makeNumber(b->restitution));
    }
    // 1.2.8 (ADR-011): o PERFIL DE VENTO só quando != Nenhum (o default =
    // o vento NUNCA afeta — o .goni antigo fica byte a byte)
    if (b->windProfile != WindProfile::Nenhum) {
        c.addMember("windp", Json::makeNumber(
                             static_cast<f64>(static_cast<u8>(b->windProfile))));
    }
    // 1.3.1 (a linha TPS): os PARÂMETROS POR CORPO do CharacterBody —
    // SÓ os != default (o .goni de sempre fica byte a byte; o default
    // reproduz o comportamento dos globais de sempre)
    if (b->speed != 5.0f) {
        c.addMember("spd", Json::makeNumber(b->speed));
    }
    if (b->jumpSpeed != 7.0f) {
        c.addMember("jmp", Json::makeNumber(b->jumpSpeed));
    }
    if (b->gravity != 18.0f) {
        c.addMember("grav", Json::makeNumber(b->gravity));
    }
    if (b->accel != 0.0f) {
        c.addMember("acc", Json::makeNumber(b->accel));
    }
    if (b->friction != 0.0f) {
        c.addMember("fri", Json::makeNumber(b->friction));
    }
    if (b->airControl != 1.0f) {
        c.addMember("airc", Json::makeNumber(b->airControl));
    }
    if (b->stepOffset != 0.0f) {
        c.addMember("step", Json::makeNumber(b->stepOffset));
    }
    if (b->coyoteTime != 0.0f) {
        c.addMember("coy", Json::makeNumber(b->coyoteTime));
    }
    if (b->jumpCut != 0.0f) {
        c.addMember("jcut", Json::makeNumber(b->jumpCut));
    }
    if (b->slopeLimit != 90.0f) {
        c.addMember("slope", Json::makeNumber(b->slopeLimit));
    }
    if (b->faceMove) {
        c.addMember("facem", Json::makeBool(true));
    }
    arr.addItem(std::move(c));
}

// 1.2.6 (ADR-001 P1) — o Collider: a LISTA de formas ("cols"); cada forma
// grava SÓ o que não é default (o round-trip dump = dump(load(dump)) é o
// contrato; um Collider de UMA forma caixa default grava "cols":[{}] — o
// componente SÓ é gravado quando EXISTE no TIC).
// 1.2.8 (ADR-011) — a CORDA: os parâmetros gravam SÓ o não-default (o
// round-trip dump = dump(load(dump)) é o contrato; o runtime (pts/prev/
// init) NUNCA viaja — corda nova nasce esticada ao alto no 1.º tick).
void appendComponentJson(Json& arr, const RopeComp* rc) {
    if (!rc) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("RopeComp"));
    if (rc->segments != RopeComp::kSegsDefault) {
        c.addMember("segs", Json::makeNumber(static_cast<f64>(
                                                 rc->segments)));
    }
    if (rc->length != RopeComp::kLenDefault) {
        c.addMember("len", Json::makeNumber(rc->length));
    }
    if (rc->radius != RopeComp::kRadDefault) {
        c.addMember("r", Json::makeNumber(rc->radius));
    }
    arr.addItem(std::move(c));
}

// 1.2.9 (ADR-006) — A ÁGUA: os campos gravam SÓ o não-default (o
// round-trip dump = dump(load(dump)) é o contrato; um TIC de água com
// os valores de fábrica grava "type" só — o .goni antigo fica byte a
// byte porque o componente NEM EXISTIA lá)
void appendComponentJson(Json& arr, const WaterComp* wc) {
    if (!wc) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("AguaComp"));
    if (wc->waveHeight != WaterComp::kWaveDefault) {
        c.addMember("wave", Json::makeNumber(wc->waveHeight));
    }
    if (wc->alpha != WaterComp::kAlphaDefault) {
        c.addMember("alpha", Json::makeNumber(wc->alpha));
    }
    if (wc->color[0] != WaterComp::kColorDefault[0] ||
        wc->color[1] != WaterComp::kColorDefault[1] ||
        wc->color[2] != WaterComp::kColorDefault[2]) {
        c.addMember("cor", vec3ToJson(Vec3{wc->color[0], wc->color[1],
                                           wc->color[2]}));
    }
    if (!wc->active) {
        c.addMember("active", Json::makeNumber(0.0));
    }
    arr.addItem(std::move(c));
}

// 1.2.9 (ADR-006) — A VEGETAÇÃO: idem (o tipo por NOME canónico — o
// vocabulário sem acentos do .goni; o RUNTIME do plantio NUNCA viaja:
// o plantio é PURO e re-nasce por frame)
void appendComponentJson(Json& arr, const VegetationComp* vc) {
    if (!vc) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("VegetationComp"));
    if (vc->kind != VegKind::Capim) {
        c.addMember("tipo", Json::makeString(vegKindName(vc->kind)));
    }
    if (vc->radius != VegetationComp::kRadiusDefault) {
        c.addMember("raio", Json::makeNumber(vc->radius));
    }
    if (vc->density != VegetationComp::kDensityDefault) {
        c.addMember("dens", Json::makeNumber(vc->density));
    }
    if (vc->seed != VegetationComp::kSeedDefault) {
        c.addMember("seed", Json::makeNumber(static_cast<f64>(vc->seed)));
    }
    if (!vc->active) {
        c.addMember("active", Json::makeNumber(0.0));
    }
    arr.addItem(std::move(c));
}

// 1.2.12 (ADR-008 P3) — O DIÁLOGO: as FALAS viajam no "dlg" (a lista
// completa; cada fala SÓ com o que MUDA do default — a conversa linear
// fica {"quem","txt"} e os RAMOS acrescentam as chaves deles). O TIC sem
// falas grava "type" só (o .goni antigo nem isso tinha — byte a byte).
void appendComponentJson(Json& arr, const DialogComp* dc) {
    if (!dc) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("DialogComp"));
    if (!dc->falas.empty()) {
        Json fl = Json::makeArray();
        for (const DialogComp::Fala& f : dc->falas) {
            Json o = Json::makeObject();
            if (!f.who.empty()) {
                o.addMember("quem", Json::makeString(f.who));
            }
            if (!f.text.empty()) {
                o.addMember("txt", Json::makeString(f.text));
            }
            if (!f.optA.empty()) {
                o.addMember("optA", Json::makeString(f.optA));
                if (f.nextA >= 0) {
                    o.addMember("pA",
                                Json::makeNumber(static_cast<f64>(f.nextA)));
                }
                if (!f.condA.empty()) {
                    o.addMember("condA", Json::makeString(f.condA));
                }
                if (!f.cmdA.empty()) {
                    o.addMember("cmdA", Json::makeString(f.cmdA));
                }
            }
            if (!f.optB.empty()) {
                o.addMember("optB", Json::makeString(f.optB));
                if (f.nextB >= 0) {
                    o.addMember("pB",
                                Json::makeNumber(static_cast<f64>(f.nextB)));
                }
                if (!f.condB.empty()) {
                    o.addMember("condB", Json::makeString(f.condB));
                }
                if (!f.cmdB.empty()) {
                    o.addMember("cmdB", Json::makeString(f.cmdB));
                }
            }
            fl.addItem(std::move(o));
        }
        c.addMember("dlg", std::move(fl));
    }
    arr.addItem(std::move(c));
}

// 1.2.12 (ADR-008 P1) — O NPC: os waypoints por NOME no "wp" (só quando
// há percurso), a velocidade/loop/link só quando mudam do default (o NPC
// de fábrica grava "type" só). O RUNTIME (wpIndex/inside/dlgShown/done)
// NUNCA viaja — nasce com o Play e morre com ele.
void appendComponentJson(Json& arr, const NpcComp* nc) {
    if (!nc) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("NpcComp"));
    if (!nc->waypoints.empty()) {
        Json wp = Json::makeArray();
        for (const std::string& w : nc->waypoints) {
            wp.addItem(Json::makeString(w));
        }
        c.addMember("wp", std::move(wp));
    }
    if (nc->speed != NpcComp::kSpeedDefault) {
        c.addMember("spd", Json::makeNumber(nc->speed));
    }
    if (!nc->loop) {
        c.addMember("loop", Json::makeNumber(0.0));
    }
    if (!nc->dialog.empty()) {
        c.addMember("dlg", Json::makeString(nc->dialog));
    }
    arr.addItem(std::move(c));
}

// 1.3.4 (a linha TPS — §10) — A VIDA: hpmax/resp/respawnbirth SÓ quando
// != default (o .goni de sempre não ganha um byte; o RUNTIME hp/dead/
// birthPos NUNCA viaja — o TIC novo nasce CHEIO e o PlaySnapshot repõe o
// de editor ao sair)
void appendComponentJson(Json& arr, const HealthComp* hc) {
    if (!hc) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("HealthComp"));
    if (hc->hpMax != 100.0f) {
        c.addMember("hpmax", Json::makeNumber(hc->hpMax));
    }
    if (hc->respawnDelay != 2.0f) {
        c.addMember("resp", Json::makeNumber(hc->respawnDelay));
    }
    if (!hc->respawnAtBirth) {
        c.addMember("respawnbirth", Json::makeNumber(0.0));
    }
    arr.addItem(std::move(c));
}

void appendComponentJson(Json& arr, const ColliderComp* col) {
    if (!col) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("Collider"));
    Json cols = Json::makeArray();
    for (const ColliderComp::Shape& s : col->shapes) {
        Json o = Json::makeObject();
        if (s.form != ColliderComp::Form::Box) {
            o.addMember("form", Json::makeString(ColliderComp::formName(s.form)));
        }
        if (s.center.x != 0.0f || s.center.y != 0.0f || s.center.z != 0.0f) {
            o.addMember("center", vec3ToJson(s.center));
        }
        if (s.form == ColliderComp::Form::Box ||
            s.form == ColliderComp::Form::OBB) {
            if (s.halfExtents.x != 0.5f || s.halfExtents.y != 0.5f ||
                s.halfExtents.z != 0.5f) {
                Json he = Json::makeArray();
                he.addItem(Json::makeNumber(s.halfExtents.x));
                he.addItem(Json::makeNumber(s.halfExtents.y));
                he.addItem(Json::makeNumber(s.halfExtents.z));
                o.addMember("he", std::move(he));
            }
        } else if (s.form == ColliderComp::Form::Sphere) {
            if (s.radius != 0.5f) {
                o.addMember("r", Json::makeNumber(s.radius));
            }
        } else {   // capsule (r default do struct: 0.5)
            if (s.radius != 0.5f) {
                o.addMember("r", Json::makeNumber(s.radius));
            }
            if (s.halfHeight != 0.25f) {
                o.addMember("hh", Json::makeNumber(s.halfHeight));
            }
        }
        if (s.form == ColliderComp::Form::OBB &&
            !(s.rot.x == 0.0f && s.rot.y == 0.0f && s.rot.z == 0.0f &&
              s.rot.w == 1.0f)) {
            Json q = Json::makeArray();
            q.addItem(Json::makeNumber(s.rot.x));
            q.addItem(Json::makeNumber(s.rot.y));
            q.addItem(Json::makeNumber(s.rot.z));
            q.addItem(Json::makeNumber(s.rot.w));
            o.addMember("rot", std::move(q));
        }
        if (s.trigger) {
            o.addMember("trigger", Json::makeBool(true));
        }
        if (s.mask != 0xFF) {
            o.addMember("mask", Json::makeNumber(s.mask));
        }
        cols.addItem(std::move(o));
    }
    c.addMember("cols", std::move(cols));
    arr.addItem(std::move(c));
}

void fillColliderComp(ColliderComp* col, const Json& comp) {
    if (!col) {
        return;
    }
    const Json* cols = comp.find("cols");
    if (!cols || cols->type != Json::Type::Array) {
        return;
    }
    col->shapes.clear();
    for (const Json& o : cols->items) {
        ColliderComp::Shape s;   // os defaults de sempre (caixa 1×1×1)
        if (const Json* j = o.find("form");
            j && j->type == Json::Type::String) {
            if (j->string == "esfera") s.form = ColliderComp::Form::Sphere;
            else if (j->string == "capsula") s.form = ColliderComp::Form::Capsule;
            else if (j->string == "obb") s.form = ColliderComp::Form::OBB;
            else s.form = ColliderComp::Form::Box;
        }
        readVec3(o.find("center"), s.center);
        if (const Json* j = o.find("he");
            j && j->type == Json::Type::Array && j->items.size() == 3) {
            s.halfExtents = Vec3{static_cast<f32>(j->items[0].number),
                                 static_cast<f32>(j->items[1].number),
                                 static_cast<f32>(j->items[2].number)};
        }
        if (const Json* j = o.find("r"); j && j->type == Json::Type::Number) {
            s.radius = static_cast<f32>(j->number);
        }
        if (const Json* j = o.find("hh"); j && j->type == Json::Type::Number) {
            s.halfHeight = static_cast<f32>(j->number);
        }
        if (const Json* j = o.find("rot");
            j && j->type == Json::Type::Array && j->items.size() == 4) {
            s.rot = Quat{static_cast<f32>(j->items[0].number),
                         static_cast<f32>(j->items[1].number),
                         static_cast<f32>(j->items[2].number),
                         static_cast<f32>(j->items[3].number)};
        }
        if (const Json* j = o.find("trigger");
            j && j->type == Json::Type::Bool) {
            s.trigger = j->boolean;
        }
        if (const Json* j = o.find("mask"); j && j->type == Json::Type::Number) {
            const f64 m = j->number;
            s.mask = m < 0.0 ? 0 : (m > 255.0 ? 255 : static_cast<u8>(m));
        }
        col->shapes.push_back(s);
    }
    if (col->shapes.empty()) {
        // "cols":[] — volta ao default de sempre (1 caixa) para nunca
        // existir um Collider SEM formas (o PhysicsSystem ignorá-lo-ia)
        col->shapes.push_back(ColliderComp::Shape{});
    }
}

void fillBodyComp(BodyComp* b, const Json& comp) {
    if (!b) {
        return;
    }
    if (const Json* j = comp.find("body"); j && j->type == Json::Type::String) {
        if (j->string == "character") b->type = BodyType::Character;
        else if (j->string == "rigid") b->type = BodyType::Rigid;
        else b->type = BodyType::Static;
    }
    // 1.2.6 (P2): a restituição (ausente = 0 = o comportamento de sempre)
    if (const Json* j = comp.find("rest");
        j && j->type == Json::Type::Number) {
        const f32 r = static_cast<f32>(j->number);
        b->restitution = r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
    }
    // 1.2.8 (ADR-011): o perfil de vento (ausente = Nenhum = o de sempre;
    // valores fora da tabela caem no Nenhum — a defesa do loader)
    if (const Json* j = comp.find("windp");
        j && j->type == Json::Type::Number) {
        const int wp = static_cast<int>(j->number);
        b->windProfile = (wp >= 1 && wp <= 4)
                             ? static_cast<WindProfile>(wp)
                             : WindProfile::Nenhum;
    }
    // 1.3.1 (a linha TPS): os parâmetros POR CORPO (ausentes = os
    // defaults = o comportamento de sempre; a defesa nega o lixo)
    if (const Json* j = comp.find("spd");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->speed = static_cast<f32>(j->number > 0.0 ? j->number : 5.0);
    }
    if (const Json* j = comp.find("jmp");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->jumpSpeed = static_cast<f32>(j->number > 0.0 ? j->number : 7.0);
    }
    if (const Json* j = comp.find("grav");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->gravity = static_cast<f32>(j->number > 0.0 ? j->number : 18.0);
    }
    if (const Json* j = comp.find("acc");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->accel = static_cast<f32>(j->number > 0.0 ? j->number : 0.0);
    }
    if (const Json* j = comp.find("fri");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->friction = static_cast<f32>(j->number > 0.0 ? j->number : 0.0);
    }
    if (const Json* j = comp.find("airc");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->airControl = static_cast<f32>(
            j->number < 0.0 ? 0.0 : (j->number > 1.0 ? 1.0 : j->number));
    }
    if (const Json* j = comp.find("step");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->stepOffset = static_cast<f32>(j->number > 0.0 ? j->number : 0.0);
    }
    if (const Json* j = comp.find("coy");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->coyoteTime = static_cast<f32>(j->number > 0.0 ? j->number : 0.0);
    }
    if (const Json* j = comp.find("jcut");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->jumpCut = static_cast<f32>(
            j->number < 0.0 ? 0.0 : (j->number > 1.0 ? 1.0 : j->number));
    }
    if (const Json* j = comp.find("slope");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        b->slopeLimit = static_cast<f32>(
            j->number < 0.0 ? 0.0 : (j->number > 90.0 ? 90.0 : j->number));
    }
    if (const Json* j = comp.find("facem");
        j && j->type == Json::Type::Bool) {
        b->faceMove = j->boolean;
    }
    const Json* js = comp.find("shape");
    const char* shape = (js && js->type == Json::Type::String) ? js->string.c_str() : "";
    if (std::strcmp(shape, "sphere") == 0) {
        phys::Sphere sp{};
        if (const Json* j = comp.find("r"); j && j->type == Json::Type::Number) {
            sp.r = static_cast<f32>(j->number);
        }
        readVec3(comp.find("center"), sp.center);
        b->shape = sp;
    } else if (std::strcmp(shape, "aabb") == 0) {
        phys::AABB bx{};
        readVec3(comp.find("min"), bx.min);
        readVec3(comp.find("max"), bx.max);
        b->shape = bx;
    } else if (std::strcmp(shape, "obb") == 0) {
        phys::OBB ob{};
        if (const Json* j = comp.find("he");
            j && j->type == Json::Type::Array && j->items.size() == 3) {
            ob.halfExtents = Vec3{static_cast<f32>(j->items[0].number),
                                  static_cast<f32>(j->items[1].number),
                                  static_cast<f32>(j->items[2].number)};
        }
        if (const Json* j = comp.find("rot");
            j && j->type == Json::Type::Array && j->items.size() == 4) {
            ob.rot = Quat{static_cast<f32>(j->items[0].number),
                          static_cast<f32>(j->items[1].number),
                          static_cast<f32>(j->items[2].number),
                          static_cast<f32>(j->items[3].number)};
        }
        b->shape = ob;
    } else if (std::strcmp(shape, "capsule") == 0) {
        phys::Capsule cp{};
        if (const Json* j = comp.find("r"); j && j->type == Json::Type::Number) {
            cp.radius = static_cast<f32>(j->number);
        }
        if (const Json* j = comp.find("hh"); j && j->type == Json::Type::Number) {
            cp.halfHeight = static_cast<f32>(j->number);
        }
        readVec3(comp.find("center"), cp.center);
        b->shape = cp;
    }
    // shape ausente/desconhecida → default do componente (capsule)
}

void fillTransform3D(Transform3D* tr, const Json& comp) {
    if (!tr) {
        return;
    }
    readVec3(comp.find("pos"), tr->pos);
    readVec3(comp.find("scale"), tr->scale);
    if (const Json* q = comp.find("rot");
        q && q->type == Json::Type::Array && q->items.size() == 4) {
        tr->rot = Quat{static_cast<f32>(q->items[0].number),
                       static_cast<f32>(q->items[1].number),
                       static_cast<f32>(q->items[2].number),
                       static_cast<f32>(q->items[3].number)};
    }
    tr->updateWorld();
}

void fillMeshRenderer(MeshRenderer* mr, const Json& comp, const LoadCtx& ctx) {
    if (!mr) {
        return;
    }
    const Json* m = comp.find("mesh");
    const Json* mp = comp.find("meshPath");
    const bool hasPath = mp && mp->type == Json::Type::String && !mp->string.empty();
    const bool isPrim = m && m->type == Json::Type::String && m->string == "prim";
    if (isPrim) {
        // 0.8.10 — SÓ CUBO E ESFERA + MIGRAÇÃO: um .goni antigo com
        // "cilindro"/"cone"/"plano"/"triangulo"/"torus"/"capsula" carrega
        // como BOX (cube) com o callback onPrimMigrated (o main faz log +
        // toast 1× por load). NUNCA crash — a cena abre sempre.
        // O mesh NÃO é resolvido aqui: primOn+params ficam e mesh null =
        // PEDIDO PENDENTE — o main sobe no ponto seguro do frame (troca
        // determinística sem cache, um só caminho).
        PrimKind kind = PrimKind::Sphere;
        const Json* jp = comp.find("prim");
        if (jp && jp->type == Json::Type::Object) {
            if (const Json* j = jp->find("type");
                j && j->type == Json::Type::String) {
                if (primRemoved(j->string)) {
                    kind = PrimKind::Box;   // migração: prim removida → cube
                    if (ctx.onPrimMigrated) {
                        ctx.onPrimMigrated(j->string.c_str());
                    }
                } else {
                    kind = primFromName(j->string);
                }
            }
        }
        PrimParams p = primDefaults(kind);
        if (jp && jp->type == Json::Type::Object) {
            auto readF = [jp](const char* key, f32 def) -> f32 {
                const Json* j = jp->find(key);
                return (j && j->type == Json::Type::Number)
                           ? static_cast<f32>(j->number) : def;
            };
            p.radius  = readF("r", p.radius);
            p.size    = readF("size", p.size);
            if (const Json* j = jp->find("seg");
                j && j->type == Json::Type::Number) {
                p.segments = static_cast<i32>(j->number);
            }
            if (const Json* j = jp->find("rings");
                j && j->type == Json::Type::Number) {
                p.rings = static_cast<i32>(j->number);
            }
            // height/radius2: campos de prims REMOVIDAS — lidos e ignorados
            // (compatibilidade; o clamp mantém-nos sanos sem efeito)
            (void)readF("h", p.height);
            (void)readF("r2", p.radius2);
        }
        primClamp(p);
        mr->primOn = true;
        mr->prim = p;
        mr->primPending = true;   // PEDIDO — sobe no ponto seguro do frame
        mr->primNeg = false;      // load = pedido NOVO (nova tentativa)
        mr->mesh = nullptr;       // cena nova: nada para manter
        mr->material = nullptr;
        mr->primRetire = nullptr;
        mr->meshPath.clear();
    } else if (hasPath) {
        // F5-E: ref relativa → resolver do device (cache de GPU); sem
        // resolver, o TIC entra sem mesh mas mantém a ref p/ rebind
        mr->primOn = false;
        mr->primPending = false;
        mr->primRetire = nullptr;
        mr->meshPath = mp->string;
        mr->mesh = ctx.resolveMesh ? ctx.resolveMesh(mr->meshPath) : nullptr;
        mr->material = mr->mesh ? ctx.material : nullptr;
    } else {
        const bool wantsCube = m && m->type == Json::Type::String && m->string == "cube";
        mr->primOn = false;
        mr->primPending = false;
        mr->primRetire = nullptr;
        mr->mesh = wantsCube ? ctx.cubeMesh : nullptr;
        mr->material = wantsCube ? ctx.material : nullptr;
        mr->meshPath.clear();
    }
    // F5-E: textura do material (opcional)
    const Json* tp = comp.find("texPath");
    if (tp && tp->type == Json::Type::String && !tp->string.empty()) {
        mr->texPath = tp->string;
        mr->texture = ctx.resolveTex ? ctx.resolveTex(mr->texPath) : nullptr;
    } else {
        mr->texPath.clear();
        mr->texture = nullptr;
    }
    // 0.10-M HOTFIX TEXTURAS-VINCULA: os slots 1-4 (ausentes = vazios)
    struct SlotKey { const char* key; u32 slot; };
    for (const SlotKey& sk :
         {SlotKey{"texNormal", 1}, SlotKey{"texMetalRough", 2},
          SlotKey{"texEmissive", 3}, SlotKey{"texOcclusion", 4}}) {
        if (const Json* j = comp.find(sk.key);
            j && j->type == Json::Type::String) {
            mr->texSlotRef(sk.slot) = j->string;   // vazio limpa — honesto
        }
    }
    // 0.10-M HOTFIX TEXTURAS-MULTIMAT: a grade dos materiais extra
    // ("matExtraTex":[...]; ausente = 1 material; a largura floors para
    // múltiplo de 5 — ficheiro cortado não cria material fantasma)
    mr->matExtraTex.clear();
    if (const Json* jm = comp.find("matExtraTex");
        jm && jm->type == Json::Type::Array) {
        for (const Json& it : jm->items) {
            if (it.type == Json::Type::String) {
                mr->matExtraTex.push_back(it.string);
            }
        }
        mr->matExtraTex.resize(mr->matExtraTex.size() -
                               mr->matExtraTex.size() %
                                   MeshRenderer::kMeshTexSlots);
    }
    // 0.7.0 — cor por TIC: "tint":[r,g,b] opcional (ausente = branco)
    mr->tint[0] = mr->tint[1] = mr->tint[2] = 1.0f;
    if (const Json* jt = comp.find("tint");
        jt && jt->type == Json::Type::Array && jt->items.size() == 3) {
        for (int i = 0; i < 3; ++i) {
            mr->tint[i] = static_cast<f32>(jt->items[static_cast<size_t>(i)].number);
        }
    }
    // 0.11-T (FASE 3.5a): "lodDist" opcional (ausente = 0 = OFF — o
    // default jogável; negativo/zero não liga nunca)
    mr->lodDistance = 0.0f;
    if (const Json* jl = comp.find("lodDist");
        jl && jl->type == Json::Type::Number) {
        const f32 v = static_cast<f32>(jl->number);
        if (v > 0.0f) {
            mr->lodDistance = v;
        }
    }
    // 0.11-W (3.5b): "instancing" opcional (ausente = ON — o default;
    // false é o único valor escrito)
    mr->instancing = true;
    if (const Json* ji = comp.find("instancing");
        ji && ji->type == Json::Type::Bool) {
        mr->instancing = ji->boolean;
    }
    // 0.11-W (3.75a): "streaming" opcional (o MESMO contrato — ausente =
    // ON; false é o único valor escrito)
    mr->streaming = true;
    if (const Json* js = comp.find("streaming");
        js && js->type == Json::Type::Bool) {
        mr->streaming = js->boolean;
    }
    // 0.11-W (3.75b): "impostorDist" opcional (o MESMO contrato do
    // lodDist — ausente = 0 = OFF; negativo/zero não liga nunca)
    mr->impostorDistance = 0.0f;
    if (const Json* jimp = comp.find("impostorDist");
        jimp && jimp->type == Json::Type::Number) {
        const f32 vimp = static_cast<f32>(jimp->number);
        if (vimp > 0.0f) {
            mr->impostorDistance = vimp;
        }
    }
    // 1.2.6 (FASE A · A.6): "matf" opcional (ausente = OFF — o material do
    // .gmesh manda; os .goni antigos ficam byte a byte)
    mr->matFactorsOn = false;
    mr->metalFactor = -1.0f;
    mr->roughFactor = -1.0f;
    mr->emissFactor[0] = mr->emissFactor[1] = mr->emissFactor[2] = 0.0f;
    if (const Json* jm = comp.find("matf");
        jm && jm->type == Json::Type::Array && jm->items.size() == 5) {
        mr->matFactorsOn = true;
        mr->metalFactor = static_cast<f32>(jm->items[0].number);
        mr->roughFactor = static_cast<f32>(jm->items[1].number);
        mr->emissFactor[0] = static_cast<f32>(jm->items[2].number);
        mr->emissFactor[1] = static_cast<f32>(jm->items[3].number);
        mr->emissFactor[2] = static_cast<f32>(jm->items[4].number);
    }
}

// 0.12-B — o LEITOR de UM elemento de UI SEM o "kind" (o chamador consome o
// kind primeiro — o UiCanvas ignora kinds desconhecidos; o Control mapeia
// pelo vocabulário próprio). A fonte única partilhada por fillUiCanvas e
// fillControl: os MESMOS campos do gerador appendUiElementJson.
void fillUiElementJson(UiElement& e, const Json& je) {
    if (const Json* j = je.find("name"); j && j->type == Json::Type::String) {
        e.name = j->string;
    }
    if (const Json* j = je.find("text"); j && j->type == Json::Type::String) {
        e.text = j->string;
    }
    if (const Json* j = je.find("image"); j && j->type == Json::Type::String) {
        e.image = j->string;
    }
    auto readF = [&je](const char* key, f32 def) -> f32 {
        const Json* j = je.find(key);
        return (j && j->type == Json::Type::Number) ? static_cast<f32>(j->number) : def;
    };
    e.ox = readF("x", 0.0f);
    e.oy = readF("y", 0.0f);
    e.w  = readF("w", 200.0f);
    e.h  = readF("h", 80.0f);
    if (const Json* jc = je.find("color");
        jc && jc->type == Json::Type::Array && jc->items.size() == 4) {
        for (int i = 0; i < 4; ++i) {
            e.color[i] = static_cast<f32>(jc->items[static_cast<size_t>(i)].number);
        }
    }
    if (const Json* j = je.find("visible"); j && j->type == Json::Type::Bool) {
        e.visible = j->boolean;
    }
    // 0.7.4 — layout de containers/compostos (ausentes = defaults)
    if (const Json* j = je.find("spacing");
        j && j->type == Json::Type::Number) {
        e.spacing = static_cast<f32>(j->number);
    }
    if (const Json* j = je.find("pad"); j && j->type == Json::Type::Number) {
        e.pad = static_cast<f32>(j->number);
    }
    if (const Json* j = je.find("align"); j && j->type == Json::Type::String) {
        if (j->string == "center")     e.align = UiElement::Align::Center;
        else if (j->string == "end")   e.align = UiElement::Align::End;
        else                            e.align = UiElement::Align::Start;
    }
    if (const Json* j = je.find("parent"); j && j->type == Json::Type::String) {
        e.parent = j->string;
        // 0.8.9 (CRASH-PROOF): CURA de auto-parent ao CARREGAR. Ficheiros
        // gravados pelas versões 0.7.4–0.8.8 podem ter parent == o PRÓPRIO
        // nome (o seletor "colocar em" incluía o próprio) — o ciclo
        // crashava o placeAt com stack exhaustion. Ao carregar: o ciclo
        // é removido com ERRO LEGÍVEL no log (o próximo save grava são).
        // Ciclos MÚTUOS (A→B→A) não são curados aqui (custo); o guard do
        // placeAt aborta-nos sem crash — ver UiRuntime.cpp 0.8.9.
        if (!e.parent.empty() && e.parent == e.name) {
            elog::error("load: elemento '%s' era pai de SI MESMO no .goni "
                        "(ciclo da UI 0.7.4-0.8.8) — parent removido",
                        e.name.c_str());
            e.parent.clear();
        }
    }
    auto readStr = [&je](const char* key) -> const char* {
        const Json* j = je.find(key);
        return (j && j->type == Json::Type::String) ? j->string.c_str() : "";
    };
    const char* ah = readStr("ah");
    if (std::strcmp(ah, "center") == 0)      e.anchorH = UiElement::AnchorH::Center;
    else if (std::strcmp(ah, "right") == 0)  e.anchorH = UiElement::AnchorH::Right;
    else                                     e.anchorH = UiElement::AnchorH::Left;
    const char* av = readStr("av");
    if (std::strcmp(av, "middle") == 0)      e.anchorV = UiElement::AnchorV::Middle;
    else if (std::strcmp(av, "bottom") == 0) e.anchorV = UiElement::AnchorV::Bottom;
    else                                     e.anchorV = UiElement::AnchorV::Top;
    const char* act = readStr("act");
    if (std::strcmp(act, "show") == 0)       e.action = UiElement::Action::ShowPanel;
    else if (std::strcmp(act, "hide") == 0)  e.action = UiElement::Action::HidePanel;
    else if (std::strcmp(act, "toggle") == 0) e.action = UiElement::Action::TogglePanel;
    else if (std::strcmp(act, "scene") == 0) e.action = UiElement::Action::LoadScene;
    else if (std::strcmp(act, "spawn") == 0) e.action = UiElement::Action::Spawn;
    else if (std::strcmp(act, "trans") == 0) e.action = UiElement::Action::TransitionScene;
    else                                     e.action = UiElement::Action::None;
    if (e.action != UiElement::Action::None) {
        e.target = readStr("target");
        if (const Json* j = je.find("param");
            j && j->type == Json::Type::String) {
            e.param = j->string;   // 0.7.1: fade|slide (ausente = fade)
        }
    }
    // 0.8.6 — tipografia + rotação (ausentes = defaults; mig. amigável)
    if (const Json* j = je.find("fscale");
        j && j->type == Json::Type::Number) {
        e.fontScale = static_cast<f32>(j->number);
    }
    if (const char* ts = readStr("tstyle"); ts[0] != '\0') {
        e.textStyle = uiTextStyleFromName(ts);
    }
    if (const Json* j = je.find("rot"); j && j->type == Json::Type::Number) {
        e.rot = static_cast<f32>(j->number);
    }
    // 1.2.7 (ADR-005 P2): a posição de scroll do ScrollVert (ausente = 0)
    if (const Json* j = je.find("scroll");
        j && j->type == Json::Type::Number) {
        e.scroll = static_cast<f32>(j->number);
    }
    // 1.2.22 (Bloco C · os widgets de valor): o payload do
    // Slider/Toggle/BarraDeVida — ausentes = defaults (os .goni de sempre
    // ficam byte a byte; os campos só viajam quando != default)
    e.vmin  = readF("vmin", 0.0f);
    e.vmax  = readF("vmax", 1.0f);
    e.value = readF("valor", 0.0f);
    // 1.3.7 (AUDITORIA-UI §4-C3) — os ESTILOS REAIS: ausentes = defaults
    // (os .goni antigos abrem byte a byte — quadrados como sempre)
    e.radius = readF("raio", 0.0f);
    e.shadow = readF("sombra", 0.0f);
    e.inset  = readF("inset", 10.0f);
}

// 0.7.0 — UiCanvas: reconstrói os elementos do .goni. Campos ausentes =
// defaults do componente (forward-compat: elementos de versões futuras com
// kinds desconhecidos são IGNORADOS — a política do serializer).
// 0.12-B: o corpo partilha fillUiElementJson com o fillControl (a árvore).
void fillUiCanvas(UiCanvas* canvas, const Json& comp) {
    if (!canvas) {
        return;
    }
    canvas->elements.clear();
    const Json* elems = comp.find("elements");
    if (!elems || elems->type != Json::Type::Array) {
        return;
    }
    for (const Json& je : elems->items) {
        UiElement e;
        if (const Json* j = je.find("kind"); j && j->type == Json::Type::String) {
            const std::string& kind = j->string;
            if      (kind == "panel")        e.kind = UiElement::Kind::Panel;
            else if (kind == "label")       e.kind = UiElement::Kind::Label;
            else if (kind == "button")      e.kind = UiElement::Kind::Button;
            else if (kind == "image")       e.kind = UiElement::Kind::Image;
            else if (kind == "menu")        e.kind = UiElement::Kind::Menu;
            else if (kind == "card")        e.kind = UiElement::Kind::Card;
            else if (kind == "article")     e.kind = UiElement::Kind::Article;
            else if (kind == "vbox")        e.kind = UiElement::Kind::VBox;
            else if (kind == "hbox")        e.kind = UiElement::Kind::HBox;
            // 1.2.7 (ADR-005 P1/P2): os widgets de jogo (na PRÁTICA só o
            // Control da árvore os usa — o leitor partilhado é o MESMO)
            else if (kind == "inputtext")   e.kind = UiElement::Kind::InputText;
            else if (kind == "scrollv")     e.kind = UiElement::Kind::ScrollVert;
            // 1.2.22 (Bloco C): os widgets de valor
            else if (kind == "slider")      e.kind = UiElement::Kind::Slider;
            else if (kind == "toggle")      e.kind = UiElement::Kind::Toggle;
            else if (kind == "healthbar")   e.kind = UiElement::Kind::HealthBar;
            else {
                continue;   // kind desconhecido — ignora (forward-compat)
            }
        } else {
            continue;
        }
        fillUiElementJson(e, je);   // a fonte única (o MESMO leitor do Control)
        canvas->elements.push_back(std::move(e));
    }
}

// 0.12-B — Control: reconstrói UM elemento-TIC da árvore. O kind usa o
// vocabulário do Control (uiElementKindName + "joystick"); o payload do elem
// partilha fillUiElementJson; os campos da base são opcionais (ausentes =
// defaults — a política de compat de sempre).
void fillControl(Control* ctl, const Json& comp) {
    if (!ctl) {
        return;
    }
    if (const Json* j = comp.find("kind"); j && j->type == Json::Type::String) {
        ctl->setKind(controlKindFromName(j->string));
    }
    fillUiElementJson(ctl->elem, comp);
    if (const Json* j = comp.find("stretch"); j && j->type == Json::Type::Bool) {
        ctl->stretch = j->boolean;
    }
    auto readF = [&comp](const char* key, f32 def) -> f32 {
        const Json* j = comp.find(key);
        return (j && j->type == Json::Type::Number) ? static_cast<f32>(j->number) : def;
    };
    ctl->marginL = readF("ml", 0.0f);
    ctl->marginT = readF("mt", 0.0f);
    ctl->marginR = readF("mr", 0.0f);
    ctl->marginB = readF("mb", 0.0f);
    ctl->pivotX = readF("px", 0.5f);
    ctl->pivotY = readF("py", 0.5f);
    ctl->opacity = readF("op", 1.0f);
}

// 0.7.3 — TouchControls: campos editáveis (ausentes = defaults que
// reproduzem o layout fixo da 0.6.x)
void fillTouchControls(TouchControls* tc, const Json& comp) {
    if (!tc) {
        return;
    }
    if (const Json* jp = comp.find("pos");
        jp && jp->type == Json::Type::Array && jp->items.size() == 2) {
        tc->relX = static_cast<f32>(jp->items[0].number);
        tc->relY = static_cast<f32>(jp->items[1].number);
    }
    if (const Json* j = comp.find("size"); j && j->type == Json::Type::Number) {
        tc->size = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("sens"); j && j->type == Json::Type::Number) {
        tc->sens = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("dead"); j && j->type == Json::Type::Number) {
        tc->dead = static_cast<f32>(j->number);   // 0.12-B: a zona morta
    }
    // 1.2.6 (ADR-004 P1): o 2.º botão (ausente = default derivado)
    if (const Json* jb = comp.find("btn2pos");
        jb && jb->type == Json::Type::Array && jb->items.size() == 2) {
        tc->btn2RelX = static_cast<f32>(jb->items[0].number);
        tc->btn2RelY = static_cast<f32>(jb->items[1].number);
    }
    if (const Json* j = comp.find("btn2size");
        j && j->type == Json::Type::Number) {
        tc->btn2Size = static_cast<f32>(j->number);
    }
    if (const Json* jc2 = comp.find("btn2color");
        jc2 && jc2->type == Json::Type::Array && jc2->items.size() == 3) {
        tc->btn2R = static_cast<f32>(jc2->items[0].number);
        tc->btn2G = static_cast<f32>(jc2->items[1].number);
        tc->btn2B = static_cast<f32>(jc2->items[2].number);
    }
    // 1.3.3 (a linha TPS) — o controlo de OLHAR (ausente = default: o
    // LIVRE de sempre; a defesa nega o lixo — mode 0..2, frações 0..1)
    if (const Json* j = comp.find("lookm");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        const f64 lm = std::floor(j->number);
        tc->lookMode = lm >= 0.0 && lm <= 2.0
                           ? static_cast<i32>(lm)
                           : 0;
    }
    if (const Json* jl = comp.find("lookpos");
        jl && jl->type == Json::Type::Array && jl->items.size() == 2) {
        tc->lookX = static_cast<f32>(
            std::clamp(jl->items[0].number, 0.0, 1.0));
        tc->lookY = static_cast<f32>(
            std::clamp(jl->items[1].number, 0.0, 1.0));
    }
    if (const Json* j = comp.find("lookw");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        tc->lookW = static_cast<f32>(std::clamp(j->number, 0.02, 1.0));
    }
    if (const Json* j = comp.find("lookh");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        tc->lookH = static_cast<f32>(std::clamp(j->number, 0.02, 1.0));
    }
    if (const Json* j = comp.find("looksens");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        tc->lookSens = j->number > 0.0 && j->number < 10.0
                           ? static_cast<f32>(j->number)
                           : 1.0f;
    }
    if (const Json* jc = comp.find("color");
        jc && jc->type == Json::Type::Array && jc->items.size() == 3) {
        tc->colR = static_cast<f32>(jc->items[0].number);
        tc->colG = static_cast<f32>(jc->items[1].number);
        tc->colB = static_cast<f32>(jc->items[2].number);
    }
}

// 0.7.7 — Camera: reconstrói os parâmetros (ausentes = defaults)
void fillCameraComp(CameraComp* cam, const Json& comp) {
    if (!cam) {
        return;
    }
    if (const Json* j = comp.find("fov"); j && j->type == Json::Type::Number) {
        cam->fovY = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("near"); j && j->type == Json::Type::Number) {
        cam->nearZ = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("far"); j && j->type == Json::Type::Number) {
        cam->farZ = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("proj");
        j && j->type == Json::Type::String && j->string == "ortho") {
        cam->projection = CameraComp::Projection::Orthographic;
    }
    if (const Json* j = comp.find("orthoSize");
        j && j->type == Json::Type::Number) {
        cam->orthoSize = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("active"); j && j->type == Json::Type::Bool) {
        cam->active = j->boolean;
    }
    if (const Json* j = comp.find("frustum");
        j && j->type == Json::Type::Bool) {
        cam->showFrustum = j->boolean;   // 0.7.10: toggle do gizmo
    }
}

// 0.8.11 — AudioPlayer: reconstrói os campos (defaults ausentes =
// valores do componente — forward-compat como o resto do serializer).
// 0.9.2 — Script: {"type":"Script","source":"…","auto":0|1(octal não: número)}
void fillScriptComp(ScriptComp* sc, const Json& comp) {
    if (!sc) {
        return;
    }
    const Json* src = comp.find("source");
    if (src && src->type == Json::Type::String) {
        sc->source = src->string;   // escapes resolvidos pelo parser do Json
        sc->sourceSaved = true;
    }
    const Json* file = comp.find("file");
    if (file && file->type == Json::Type::String) {
        sc->sourceFile = file->string;
    }
    const Json* autoJ = comp.find("auto");
    sc->autoPlay = !(autoJ && autoJ->type == Json::Type::Number &&
                     autoJ->number == 0.0);
}

void fillAudioPlayer(AudioPlayer* au, const Json& comp) {
    if (!au) {
        return;
    }
    if (const Json* j = comp.find("clip");
        j && j->type == Json::Type::String) {
        au->clipPath = j->string;
    }
    auto readFlag = [&comp](const char* key) -> bool {
        const Json* j = comp.find(key);
        return j && j->type == Json::Type::Number && j->number != 0.0;
    };
    au->autoplay = readFlag("autoplay");
    au->loop = readFlag("loop");
    auto readF = [&comp](const char* key, f32 def) -> f32 {
        const Json* j = comp.find(key);
        return (j && j->type == Json::Type::Number)
                   ? static_cast<f32>(j->number) : def;
    };
    au->volume = readF("volume", 1.0f);
    au->pitch = readF("pitch", 1.0f);
    au->posicional = readFlag("posicional");
    au->raioInterno = readF("rint", 1.0f);
    au->raioExterno = readF("rext", 8.0f);
    // 1.2.11 — o BARRAMENTO do mixer ("efeitos" default ausente = o .goni
    // antigo carrega IGUAL; nome inválido = Efeitos + o load segue)
    if (const Json* j = comp.find("bus");
        j && j->type == Json::Type::String) {
        if (!audioPlayerBusFromName(j->string, au->bus)) {
            au->bus = 0;
        }
    }
    au->clampFields();
    // runtime reset (cena carregada nasce calada)
    au->voiceId = -1;
    au->previewing = false;
}

// 0.8.0 (F7) — AnimationPlayer: reconstrói clips/tracks/keys + playback.
// Alvos/tipos de curva desconhecidos são IGNORADOS (forward-compat, a
// política do serializer); keys ficam ORDENADAS por t (sortKeys).
void fillAnimationPlayer(AnimationPlayer* ap, const Json& comp) {
    if (!ap) {
        return;
    }
    ap->clips.clear();
    ap->playing = false;   // runtime: nasce PARADO
    ap->time = 0.0f;
    ap->speed = 1.0f;
    ap->activeClip = 0;
    ap->mode = AnimationPlayer::Mode::Loop;
    if (const Json* j = comp.find("mode");
        j && j->type == Json::Type::String) {
        if (j->string == "once")          ap->mode = AnimationPlayer::Mode::Once;
        else if (j->string == "pingpong") ap->mode = AnimationPlayer::Mode::PingPong;
        else                              ap->mode = AnimationPlayer::Mode::Loop;
    }
    if (const Json* j = comp.find("speed");
        j && j->type == Json::Type::Number) {
        ap->speed = static_cast<f32>(j->number);
        if (ap->speed < 0.05f) {
            ap->speed = 0.05f;   // defesa (speed 0 = congelado inútil)
        }
    }
    if (const Json* j = comp.find("active");
        j && j->type == Json::Type::Number) {
        ap->activeClip = static_cast<i32>(j->number);
    }
    const Json* clips = comp.find("clips");
    if (!clips || clips->type != Json::Type::Array) {
        return;
    }
    for (const Json& jc : clips->items) {
        AnimClip clip;
        if (const Json* j = jc.find("name");
            j && j->type == Json::Type::String) {
            clip.name = j->string;
        }
        if (clip.name.empty()) {
            clip.name = "edit";
        }
        const Json* tracks = jc.find("tracks");
        if (tracks && tracks->type == Json::Type::Array) {
            for (const Json& jt : tracks->items) {
                AnimTrack tr;
                const Json* jtarget = jt.find("target");
                const std::string& tg =
                    (jtarget && jtarget->type == Json::Type::String)
                        ? jtarget->string : std::string();
                if      (tg == "pos")   tr.target = AnimTarget::TicPos;
                else if (tg == "rot")   tr.target = AnimTarget::TicRot;
                else if (tg == "escala") tr.target = AnimTarget::TicScale;
                else if (tg == "uipos")  tr.target = AnimTarget::UiPos;
                else if (tg == "uicor")  tr.target = AnimTarget::UiColor;
                else if (tg == "uialpha") tr.target = AnimTarget::UiAlpha;
                else if (tg == "jpos")    tr.target = AnimTarget::JointPos;    // 0.8.2
                else if (tg == "jrot")    tr.target = AnimTarget::JointRot;    // 0.8.2
                else if (tg == "jescala") tr.target = AnimTarget::JointScale; // 0.8.2
                else {
                    continue;   // alvo desconhecido — ignora (forward-compat)
                }
                if (const Json* j = jt.find("element");
                    j && j->type == Json::Type::String) {
                    tr.element = j->string;
                }
                if (const Json* j = jt.find("curve");
                    j && j->type == Json::Type::String) {
                    // 0.11-S: as 4 curvas viajam por nome (lin/bez/step/slerp);
                    // nome desconhecido → Linear (o default honesto de sempre —
                    // ficheiros antigos sem "curve" nem entram aqui)
                    if (j->string == "bez") {
                        tr.curve = AnimCurve::Bezier;
                    } else if (j->string == "step") {
                        tr.curve = AnimCurve::Step;
                    } else if (j->string == "slerp") {
                        tr.curve = AnimCurve::Slerp;
                    }
                }
                const Json* keys = jt.find("keys");
                if (keys && keys->type == Json::Type::Array) {
                    for (const Json& jk : keys->items) {
                        AnimKey k;
                        if (const Json* j = jk.find("t");
                            j && j->type == Json::Type::Number) {
                            k.t = static_cast<f32>(j->number);
                            if (k.t < 0.0f) {
                                k.t = 0.0f;   // defesa
                            }
                        }
                        if (const Json* j = jk.find("v");
                            j && j->type == Json::Type::Array) {
                            const size_t n = j->items.size() < 4 ? j->items.size() : 4;
                            for (size_t i = 0; i < n; ++i) {
                                k.v[i] = static_cast<f32>(j->items[i].number);
                            }
                        }
                        if (const Json* j = jk.find("in");
                            j && j->type == Json::Type::Array) {
                            const size_t n = j->items.size() < 4 ? j->items.size() : 4;
                            for (size_t i = 0; i < n; ++i) {
                                k.tanIn[i] = static_cast<f32>(j->items[i].number);
                            }
                        }
                        if (const Json* j = jk.find("out");
                            j && j->type == Json::Type::Array) {
                            const size_t n = j->items.size() < 4 ? j->items.size() : 4;
                            for (size_t i = 0; i < n; ++i) {
                                k.tanOut[i] = static_cast<f32>(j->items[i].number);
                            }
                        }
                        tr.keys.push_back(k);
                    }
                }
                tr.sortKeys();
                clip.tracks.push_back(std::move(tr));
            }
        }
        ap->clips.push_back(std::move(clip));
    }
    if (ap->activeClip >= static_cast<i32>(ap->clips.size())) {
        ap->activeClip = ap->clips.empty() ? 0 : 0;   // fora do intervalo → 0
    }
    // F4 (1.2.2): a MÁQUINA DE ESTADOS básica — as transições do fim de
    // clip («once» → crossfade ao destino). Depois dos CLIPS (os índices
    // só fazem sentido com a lista completa); fora do intervalo → IGNORA
    // (forward-compat, a política de sempre); dur inválida → 0.4 (o
    // default do crossfade).
    if (const Json* jtrans = comp.find("transitions");
        jtrans && jtrans->type == Json::Type::Array) {
        for (const Json& jt : jtrans->items) {
            const Json* jfrom = jt.find("from");
            const Json* jto = jt.find("to");
            if (!jfrom || jfrom->type != Json::Type::Number ||
                !jto || jto->type != Json::Type::Number) {
                continue;
            }
            AnimTransition tr;
            tr.from = static_cast<i32>(jfrom->number);
            tr.to = static_cast<i32>(jto->number);
            if (tr.from < 0 || tr.from >= static_cast<i32>(ap->clips.size()) ||
                tr.to < 0 || tr.to >= static_cast<i32>(ap->clips.size())) {
                continue;   // alvo fora da lista — ignora (forward-compat)
            }
            if (const Json* j = jt.find("dur");
                j && j->type == Json::Type::Number && std::isfinite(j->number) &&
                j->number > 0.0 && j->number <= 600.0) {
                tr.dur = static_cast<f32>(j->number);
            }
            ap->transitions.push_back(tr);
        }
    }
}

// 0.8.2 (F7) — Skeleton: reconstrói os joints (ausentes = defaults)
void fillSkeleton(SkeletonComp* sk, const Json& comp) {
    if (!sk) {
        return;
    }
    sk->joints.clear();
    const Json* jjoints = comp.find("joints");
    if (!jjoints || jjoints->type != Json::Type::Array) {
        return;
    }
    for (const Json& jj : jjoints->items) {
        SkeletonComp::Joint j;
        if (const Json* n = jj.find("name"); n && n->type == Json::Type::String) {
            j.name = n->string;
        }
        if (const Json* p = jj.find("parent");
            p && p->type == Json::Type::Number) {
            j.parent = static_cast<i32>(p->number);
        }
        readVec3(jj.find("pos"), j.pos);
        if (const Json* q = jj.find("rot");
            q && q->type == Json::Type::Array && q->items.size() == 4) {
            j.rot = Quat{static_cast<f32>(q->items[0].number),
                         static_cast<f32>(q->items[1].number),
                         static_cast<f32>(q->items[2].number),
                         static_cast<f32>(q->items[3].number)};
        }
        readVec3(jj.find("scale"), j.scale);
        // 0.8.3: bind — ausente = o TRS carregado (bind pose de 0.8.2)
        j.bindPos = j.pos;
        j.bindRot = j.rot;
        j.bindScale = j.scale;
        readVec3(jj.find("bpos"), j.bindPos);
        if (const Json* q = jj.find("brot");
            q && q->type == Json::Type::Array && q->items.size() == 4) {
            j.bindRot = Quat{static_cast<f32>(q->items[0].number),
                             static_cast<f32>(q->items[1].number),
                             static_cast<f32>(q->items[2].number),
                             static_cast<f32>(q->items[3].number)};
        }
        readVec3(jj.find("bscale"), j.bindScale);
        if (const Json* ibm = jj.find("ibm");
            ibm && ibm->type == Json::Type::Array && ibm->items.size() == 16) {
            for (int i = 0; i < 16; ++i) {
                j.inverseBind.m[i] = static_cast<f32>(ibm->items[static_cast<size_t>(i)].number);
            }
        }
        sk->joints.push_back(std::move(j));
    }
}

} // namespace

// ---- 0.8.0 (F7): AnimationPlayer — dump (clip → tracks → keys; estrutura
// recursiva; o mesmo anon ns funde com o de cima) -------------------------
namespace {

// 0.8.2 (F7) — Skeleton: joints por valor (nome/pai/TRS/ibm). IBM identidade
// omitida (skins de bind direto gravam limpas); TRS default omitido idem.
void appendComponentJson(Json& arr, const SkeletonComp* sk) {
    if (!sk) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("Skeleton"));
    Json joints = Json::makeArray();
    for (const SkeletonComp::Joint& j : sk->joints) {
        Json jj = Json::makeObject();
        jj.addMember("name", Json::makeString(j.name));
        if (j.parent >= 0) {
            jj.addMember("parent", Json::makeNumber(static_cast<f64>(j.parent)));
        }
        jj.addMember("pos", vec3ToJson(j.pos));
        Json q = Json::makeArray();
        q.addItem(Json::makeNumber(j.rot.x));
        q.addItem(Json::makeNumber(j.rot.y));
        q.addItem(Json::makeNumber(j.rot.z));
        q.addItem(Json::makeNumber(j.rot.w));
        jj.addMember("rot", std::move(q));
        jj.addMember("scale", vec3ToJson(j.scale));
        // 0.8.3: TRS de BIND (alvo do fade do blend); gravado quando
        // DIFERE do TRS atual (bind pose = omitido — 0.8.2 abre limpo)
        const bool bindDiff = !serVecNearF(j.bindPos, j.pos) ||
                              j.bindRot.x != j.rot.x || j.bindRot.y != j.rot.y ||
                              j.bindRot.z != j.rot.z || j.bindRot.w != j.rot.w ||
                              !serVecNearF(j.bindScale, j.scale);
        if (bindDiff) {
            jj.addMember("bpos", vec3ToJson(j.bindPos));
            Json bq = Json::makeArray();
            bq.addItem(Json::makeNumber(j.bindRot.x));
            bq.addItem(Json::makeNumber(j.bindRot.y));
            bq.addItem(Json::makeNumber(j.bindRot.z));
            bq.addItem(Json::makeNumber(j.bindRot.w));
            jj.addMember("brot", std::move(bq));
            jj.addMember("bscale", vec3ToJson(j.bindScale));
        }
        // ibm ≠ identidade → gravada (a identidade é o default)
        const Mat4 id = Mat4::identity();
        bool ident = true;
        for (int i = 0; i < 16; ++i) {
            if (j.inverseBind.m[i] != id.m[i]) {
                ident = false;
            }
        }
        if (!ident) {
            Json ibm = Json::makeArray();
            for (int i = 0; i < 16; ++i) {
                ibm.addItem(Json::makeNumber(j.inverseBind.m[i]));
            }
            jj.addMember("ibm", std::move(ibm));
        }
        joints.addItem(std::move(jj));
    }
    c.addMember("joints", std::move(joints));
    arr.addItem(std::move(c));
}

// 0.8.0 (F7): AnimationPlayer — dump (clip → tracks → keys; estrutura
// recursiva; o mesmo anon ns funde com o de cima)

void appendAnimKey(Json& arr, const AnimKey& k) {
    Json jk = Json::makeObject();
    jk.addMember("t", Json::makeNumber(k.t));
    Json v = Json::makeArray();
    for (int i = 0; i < 4; ++i) {
        v.addItem(Json::makeNumber(k.v[i]));
    }
    jk.addMember("v", std::move(v));
    // tangentes só quando NÃO-zero (zero = ease suave — o default de um
    // track bez recém-criado; linear é outro enum e não as grava)
    bool inZ = true, outZ = true;
    for (int i = 0; i < 4; ++i) {
        if (k.tanIn[i] != 0.0f)  inZ = false;
        if (k.tanOut[i] != 0.0f) outZ = false;
    }
    if (!inZ) {
        Json tin = Json::makeArray();
        for (int i = 0; i < 4; ++i) {
            tin.addItem(Json::makeNumber(k.tanIn[i]));
        }
        jk.addMember("in", std::move(tin));
    }
    if (!outZ) {
        Json tout = Json::makeArray();
        for (int i = 0; i < 4; ++i) {
            tout.addItem(Json::makeNumber(k.tanOut[i]));
        }
        jk.addMember("out", std::move(tout));
    }
    arr.addItem(std::move(jk));
}

// 0.8.11 — AudioPlayer: clip/autoplay/loop/volume/pitch/posicional+raios.
// Defaults omitidos (autoplay/loop false, volume 1, pitch 1, global).
void appendComponentJson(Json& arr, const AudioPlayer* au) {
    if (!au) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("AudioPlayer"));
    if (!au->clipPath.empty()) {
        c.addMember("clip", Json::makeString(au->clipPath));
    }
    if (au->autoplay) {
        c.addMember("autoplay", Json::makeNumber(1));
    }
    if (au->loop) {
        c.addMember("loop", Json::makeNumber(1));
    }
    if (au->volume != 1.0f) {
        c.addMember("volume", Json::makeNumber(au->volume));
    }
    if (au->pitch != 1.0f) {
        c.addMember("pitch", Json::makeNumber(au->pitch));
    }
    if (au->posicional) {
        c.addMember("posicional", Json::makeNumber(1));
        c.addMember("rint", Json::makeNumber(au->raioInterno));
        c.addMember("rext", Json::makeNumber(au->raioExterno));
    }
    // 1.2.11 — o barramento SÓ VIAJA quando != Efeitos (o default; os
    // .goni antigos ficam byte a byte e os novos carregam em builds velhas
    // como "campo desconhecido ignorado" — a forward-compat da casa)
    if (au->bus != 0) {
        c.addMember("bus", Json::makeString(audioPlayerBusName(au->bus)));
    }
    arr.addItem(std::move(c));
}

// 0.12-Y (3.Y-C) — Environment: sky/fog/density/ambient/hdri/active.
// Defaults omitidos (o lit de sempre: névoa morta, ambient 1, sem HDRI).
// 3.Y-D: os campos do CÉU PROCEDURAL (skyType + cores + sol + nuvens)
// entram pela MESMA lei — default omitido, o .goni antigo carrega igual.
void appendComponentJson(Json& arr, const Environment* env) {
    if (!env) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("Environment"));
    auto putCol = [&](const char* key, const f32 v[4]) {
        Json a = Json::makeArray();
        for (int i = 0; i < 3; ++i) {
            a.addItem(Json::makeNumber(v[i]));
        }
        c.addMember(key, std::move(a));
    };
    // o putCol3 (3.Y-D): o array 3 só sai quando DIVERGE do default (o
    // M-Yd2 da serialização é o if morto — o roundtrip do pin vê)
    auto putCol3 = [&](const char* key, const f32 v[3], const f32 def[3]) {
        if (v[0] != def[0] || v[1] != def[1] || v[2] != def[2]) {
            Json a = Json::makeArray();
            for (int i = 0; i < 3; ++i) {
                a.addItem(Json::makeNumber(v[i]));
            }
            c.addMember(key, std::move(a));
        }
    };
    putCol("sky", env->skyColor);
    putCol("fog", env->fogColor);
    if (env->fogDensity != 0.0f) {
        c.addMember("fogDensity", Json::makeNumber(env->fogDensity));
    }
    if (env->ambient != 1.0f) {
        c.addMember("ambient", Json::makeNumber(env->ambient));
    }
    if (!env->hdriPath.empty()) {
        c.addMember("hdri", Json::makeString(env->hdriPath));
    }
    if (!env->active) {
        c.addMember("active", Json::makeNumber(0));
    }
    // ---- 3.Y-D: o CÉU PROCEDURAL (defaults omitidos = forward-compat) ----
    if (env->skyType != Environment::kSkyTypeSolid) {
        c.addMember("skyType", Json::makeNumber(env->skyType));
    }
    putCol3("skyHor", env->skyColorHorizon, Environment::kHorizonDefault);
    putCol3("skyZen", env->skyColorZenith, Environment::kZenithDefault);
    putCol3("sunCol", env->sunColor, Environment::kSunColDefault);
    putCol3("sunDir", env->sunDirection, Environment::kSunDirDefault);
    if (env->cloudCoverage != Environment::kCoverageDefault) {
        c.addMember("cloudCov", Json::makeNumber(env->cloudCoverage));
    }
    if (env->cloudSpeed != Environment::kSpeedDefault) {
        c.addMember("cloudSpd", Json::makeNumber(env->cloudSpeed));
    }
    // ---- 0.12-Y-E: O CICLO DIA/NOITE (defaults omitidos = o meio-dia da
    // identidade — o .goni da D carrega byte a byte) -----------------------
    if (env->timeOfDay != Environment::kTodDefault) {
        c.addMember("tod", Json::makeNumber(env->timeOfDay));
    }
    if (env->dayCycleSpeed != 0.0f) {
        c.addMember("cycSpd", Json::makeNumber(env->dayCycleSpeed));
    }
    if (env->autoCycle) {
        c.addMember("cycOn", Json::makeNumber(1));
    }
    if (env->cloudHeight != Environment::kHeightDefault) {
        c.addMember("cloudH", Json::makeNumber(env->cloudHeight));
    }
    // ---- 0.12-W-1: AS ESTRELAS E A LUA (defaults omitidos = os do dono —
    // o .goni da Y-E carrega byte a byte; o starDensity 0.5 reproduz o
    // campo de sempre, o starBrightness 0.8 é o valor novo do dono) ------
    if (env->starDensity != Environment::kStarDensityDefault) {
        c.addMember("starD", Json::makeNumber(env->starDensity));
    }
    if (env->starBrightness != Environment::kStarBrightDefault) {
        c.addMember("starB", Json::makeNumber(env->starBrightness));
    }
    if (env->moonPhase != Environment::kMoonPhaseDefault) {
        c.addMember("moonP", Json::makeNumber(env->moonPhase));
    }
    if (env->moonBrightness != Environment::kMoonBrightDefault) {
        c.addMember("moonB", Json::makeNumber(env->moonBrightness));
    }
    arr.addItem(std::move(c));
}

// 0.12-Y (3.Y-C): reconstrói o Environment (defaults ausentes = o
// componente — forward-compat como o resto do serializer).
void fillEnvironment(Environment* env, const Json& comp) {
    if (!env) {
        return;
    }
    auto readCol = [&comp](const char* key, f32 out[4]) {
        const Json* j = comp.find(key);
        if (j && j->type == Json::Type::Array && j->items.size() >= 3) {
            for (int i = 0; i < 3; ++i) {
                if (j->items[static_cast<size_t>(i)].type ==
                    Json::Type::Number) {
                    out[i] = static_cast<f32>(
                        j->items[static_cast<size_t>(i)].number);
                }
            }
        }
    };
    readCol("sky", env->skyColor);
    readCol("fog", env->fogColor);
    if (const Json* j = comp.find("fogDensity");
        j && j->type == Json::Type::Number) {
        env->fogDensity = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("ambient");
        j && j->type == Json::Type::Number) {
        env->ambient = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("hdri");
        j && j->type == Json::Type::String) {
        env->hdriPath = j->string;
    }
    if (const Json* j = comp.find("active");
        j && j->type == Json::Type::Number) {
        env->active = j->number != 0.0;
    }
    // ---- 3.Y-D: o CÉU PROCEDURAL (os campos ausentes = os defaults) -----
    if (const Json* j = comp.find("skyType");
        j && j->type == Json::Type::Number) {
        env->skyType = j->number != 0.0 ? Environment::kSkyTypeProcedural
                                        : Environment::kSkyTypeSolid;
    }
    auto readCol3 = [&comp](const char* key, f32 out[3]) {
        const Json* j = comp.find(key);
        if (j && j->type == Json::Type::Array && j->items.size() >= 3) {
            for (int i = 0; i < 3; ++i) {
                if (j->items[static_cast<size_t>(i)].type ==
                    Json::Type::Number) {
                    out[i] = static_cast<f32>(
                        j->items[static_cast<size_t>(i)].number);
                }
            }
        }
    };
    readCol3("skyHor", env->skyColorHorizon);
    readCol3("skyZen", env->skyColorZenith);
    readCol3("sunCol", env->sunColor);
    readCol3("sunDir", env->sunDirection);
    if (const Json* j = comp.find("cloudCov");
        j && j->type == Json::Type::Number) {
        env->cloudCoverage = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("cloudSpd");
        j && j->type == Json::Type::Number) {
        env->cloudSpeed = static_cast<f32>(j->number);
    }
    // ---- 0.12-Y-E: O CICLO DIA/NOITE (os campos ausentes = o meio-dia) ---
    if (const Json* j = comp.find("tod");
        j && j->type == Json::Type::Number) {
        env->timeOfDay = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("cycSpd");
        j && j->type == Json::Type::Number) {
        env->dayCycleSpeed = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("cycOn");
        j && j->type == Json::Type::Number) {
        env->autoCycle = j->number != 0.0;
    }
    if (const Json* j = comp.find("cloudH");
        j && j->type == Json::Type::Number) {
        env->cloudHeight = static_cast<f32>(j->number);
    }
    // ---- 0.12-W-1: AS ESTRELAS E A LUA (os campos ausentes = os defaults)
    if (const Json* j = comp.find("starD");
        j && j->type == Json::Type::Number) {
        env->starDensity = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("starB");
        j && j->type == Json::Type::Number) {
        env->starBrightness = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("moonP");
        j && j->type == Json::Type::Number) {
        env->moonPhase = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("moonB");
        j && j->type == Json::Type::Number) {
        env->moonBrightness = static_cast<f32>(j->number);
    }
    env->clampFields();
}

// ---- 0.12-Y-F1 — ParticleEmitter: a FÁBRICA do jorro (os defaults
// omitidos = o .goni antigo carrega byte a byte; o forward-compat da casa)
void appendComponentJson(Json& arr, const ParticleEmitter* pe) {
    if (!pe) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("ParticleEmitter"));
    if (pe->maxParticles != ParticleEmitter::kMaxParticlesDefault) {
        c.addMember("maxP", Json::makeNumber(pe->maxParticles));
    }
    if (pe->lifetime != ParticleEmitter::kLifetimeDefault) {
        c.addMember("life", Json::makeNumber(pe->lifetime));
    }
    static constexpr f32 kStartDef[4] = {1.0f, 0.72f, 0.25f, 1.0f};
    static constexpr f32 kEndDef[4]   = {0.90f, 0.15f, 0.05f, 1.0f};
    bool sDef = true, eDef = true;
    for (int i = 0; i < 4; ++i) {
        sDef = sDef && pe->startColor[i] == kStartDef[i];
        eDef = eDef && pe->endColor[i] == kEndDef[i];
    }
    if (!sDef) {
        Json col = Json::makeArray();
        for (int i = 0; i < 4; ++i) {
            col.addItem(Json::makeNumber(pe->startColor[i]));
        }
        c.addMember("colA", std::move(col));
    }
    if (!eDef) {
        Json col = Json::makeArray();
        for (int i = 0; i < 4; ++i) {
            col.addItem(Json::makeNumber(pe->endColor[i]));
        }
        c.addMember("colB", std::move(col));
    }
    if (pe->startSize != ParticleEmitter::kSizeStartDefault) {
        c.addMember("szA", Json::makeNumber(pe->startSize));
    }
    if (pe->endSize != ParticleEmitter::kSizeEndDefault) {
        c.addMember("szB", Json::makeNumber(pe->endSize));
    }
    static constexpr f32 kVelDef[3] = {0.0f, ParticleEmitter::kVelYDefault,
                                       0.0f};
    static constexpr f32 kGravDef[3] = {0.0f,
                                        ParticleEmitter::kGravYDefault,
                                        0.0f};
    bool vDef = true, gDef = true;
    for (int i = 0; i < 3; ++i) {
        vDef = vDef && pe->velocity[i] == kVelDef[i];
        gDef = gDef && pe->gravity[i] == kGravDef[i];
    }
    if (!vDef) {
        Json v = Json::makeArray();
        for (int i = 0; i < 3; ++i) {
            v.addItem(Json::makeNumber(pe->velocity[i]));
        }
        c.addMember("vel", std::move(v));
    }
    if (!gDef) {
        Json g = Json::makeArray();
        for (int i = 0; i < 3; ++i) {
            g.addItem(Json::makeNumber(pe->gravity[i]));
        }
        c.addMember("grav", std::move(g));
    }
    if (!pe->texturePath.empty()) {
        c.addMember("tex", Json::makeString(pe->texturePath));
    }
    // 0.12-Z2 F3 — o volume de spawn (o default é o jorro da F1: o .goni
    // antigo carrega byte a byte)
    if (pe->spawnRadius != ParticleEmitter::kSpawnRadiusDefault) {
        c.addMember("rad", Json::makeNumber(pe->spawnRadius));
    }
    // 1.2.4.3 — o ACTIVE grava (a auditoria do dono: campo editável que não
    // gravava era silêncio sujo; o default true fica omitido como a casa)
    if (!pe->active) {
        c.addMember("active", Json::makeNumber(0));
    }
    arr.addItem(std::move(c));
}

// a reconstrução (os campos ausentes = a fábrica do jorro)
void fillParticleEmitter(ParticleEmitter* pe, const Json& comp) {
    if (const Json* j = comp.find("maxP");
        j && j->type == Json::Type::Number) {
        pe->maxParticles = static_cast<i32>(j->number);
    }
    if (const Json* j = comp.find("life");
        j && j->type == Json::Type::Number) {
        pe->lifetime = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("colA");
        j && j->type == Json::Type::Array && j->items.size() == 4) {
        for (int i = 0; i < 4; ++i) {
            pe->startColor[i] = static_cast<f32>(j->items[i].number);
        }
    }
    if (const Json* j = comp.find("colB");
        j && j->type == Json::Type::Array && j->items.size() == 4) {
        for (int i = 0; i < 4; ++i) {
            pe->endColor[i] = static_cast<f32>(j->items[i].number);
        }
    }
    if (const Json* j = comp.find("szA");
        j && j->type == Json::Type::Number) {
        pe->startSize = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("szB");
        j && j->type == Json::Type::Number) {
        pe->endSize = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("vel");
        j && j->type == Json::Type::Array && j->items.size() == 3) {
        for (int i = 0; i < 3; ++i) {
            pe->velocity[i] = static_cast<f32>(j->items[i].number);
        }
    }
    if (const Json* j = comp.find("grav");
        j && j->type == Json::Type::Array && j->items.size() == 3) {
        for (int i = 0; i < 3; ++i) {
            pe->gravity[i] = static_cast<f32>(j->items[i].number);
        }
    }
    if (const Json* j = comp.find("tex");
        j && j->type == Json::Type::String) {
        pe->texturePath = j->string;
    }
    if (const Json* j = comp.find("rad");
        j && j->type == Json::Type::Number) {
        pe->spawnRadius = static_cast<f32>(j->number);
    }
    // 1.2.4.3 — o ACTIVE lê de volta (ausente = o default true da casa)
    if (const Json* j = comp.find("active");
        j && j->type == Json::Type::Number) {
        pe->active = j->number != 0.0;
    }
    pe->clampFields();
}

// ---- fase/terreno T1 — TerrenoComp: a grelha de alturas --------------------
// A grelha SÓ entra no dump quando há escultura (anyHeightNonZero) — o
// terreno de fábrica (flat) e os .goni de sempre ficam byte a byte. As
// alturas gravam QUANTIZADAS a 3 decimais (milímetro de mundo — o round-
// trip aferrado por pin: |h - h'| <= 5e-4), row-major [z*gridX + x].
// Aviso de tamanho (honesto, documentado no RELATORIO): o pior caso
// 8×8 chunks totalmente esculpido ≈ 66k números ≈ ~500 KB de texto — o
// autosave (3 min) grava uma vez; cenários típicos (escultura local)
// gravam muito menos porque só as grelhas tocadas saem do zero.
void appendComponentJson(Json& arr, const TerrainComp* tc) {
    if (!tc) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("TerrenoComp"));
    if (tc->chunksX != 2) {
        c.addMember("cx", Json::makeNumber(tc->chunksX));
    }
    if (tc->chunksZ != 2) {
        c.addMember("cz", Json::makeNumber(tc->chunksZ));
    }
    if (tc->chunkWorld != TerrainComp::kChunkWorldDefault) {
        c.addMember("cw", Json::makeNumber(tc->chunkWorld));
    }
    if (tc->lod1 != TerrainComp::kLod1Default) {
        c.addMember("lod1", Json::makeNumber(tc->lod1));
    }
    if (tc->lod2 != TerrainComp::kLod2Default) {
        c.addMember("lod2", Json::makeNumber(tc->lod2));
    }
    if (!tc->active) {
        c.addMember("active", Json::makeBool(false));
    }
    bool tintDef = true;
    for (int i = 0; i < 3; ++i) {
        tintDef = tintDef && tc->tint[i] == TerrainComp::kTintDefault[i];
    }
    if (!tintDef) {
        Json col = Json::makeArray();
        for (int i = 0; i < 3; ++i) {
            col.addItem(Json::makeNumber(tc->tint[i]));
        }
        c.addMember("tint", std::move(col));
    }
    if (!tc->texPath.empty()) {
        c.addMember("tex", Json::makeString(tc->texPath));
    }
    // fase/terreno T3 — as camadas 1..3 (o caminho SÓ quando definido) e
    // os PESOS por vértice quantizados a 2 decimais (SÓ quando a camada
    // tem peso — os .goni de sempre ficam byte a byte)
    for (u32 k = 1; k < TerrainComp::kTexLayers; ++k) {
        if (!tc->texLayer[k - 1].empty()) {
            char key[8];
            std::snprintf(key, sizeof(key), "tex%u", k + 1u);
            c.addMember(key, Json::makeString(tc->texLayer[k - 1]));
        }
        if (tc->anyWeightNonZero(k)) {
            char key[8];
            std::snprintf(key, sizeof(key), "w%u", k);
            Json ws = Json::makeArray();
            for (f32 v : tc->w[k - 1]) {
                const f32 q = std::round(v * 100.0f) / 100.0f;
                ws.addItem(Json::makeNumber(static_cast<double>(q)));
            }
            c.addMember(key, std::move(ws));
        }
    }
    if (tc->anyHeightNonZero()) {
        Json hs = Json::makeArray();
        for (f32 h : tc->heights) {
            // quantizado a 3 decimais (o round-trip é aferrado por pin)
            const f32 q = std::round(h * 1000.0f) / 1000.0f;
            hs.addItem(Json::makeNumber(static_cast<double>(q)));
        }
        c.addMember("h", std::move(hs));
    }
    arr.addItem(std::move(c));
}

// a reconstrução (os campos ausentes = a fábrica: 2×2 chunks de 8, flat)
void fillTerreno(TerrainComp* tc, const Json& comp) {
    if (!tc) {
        return;
    }
    u32 cx = 2, cz = 2;
    if (const Json* j = comp.find("cx");
        j && j->type == Json::Type::Number) {
        cx = static_cast<u32>(j->number);
    }
    if (const Json* j = comp.find("cz");
        j && j->type == Json::Type::Number) {
        cz = static_cast<u32>(j->number);
    }
    tc->resize(cx, cz);   // clampa + a grelha do tamanho certo
    if (const Json* j = comp.find("cw");
        j && j->type == Json::Type::Number) {
        tc->chunkWorld = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("lod1");
        j && j->type == Json::Type::Number) {
        tc->lod1 = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("lod2");
        j && j->type == Json::Type::Number) {
        tc->lod2 = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("active");
        j && j->type == Json::Type::Bool) {
        tc->active = j->boolean;
    }
    if (const Json* j = comp.find("tint");
        j && j->type == Json::Type::Array && j->items.size() == 3) {
        for (int i = 0; i < 3; ++i) {
            if (j->items[i].type == Json::Type::Number) {
                tc->tint[i] = static_cast<f32>(j->items[i].number);
            }
        }
    }
    if (const Json* j = comp.find("tex");
        j && j->type == Json::Type::String) {
        tc->texPath = j->string;
    }
    // fase/terreno T3 — as camadas 1..3 (os pesos com comprimento EXATO da
    // grelha — um "w" estranho é IGNORADO, nunca lê fora; a defesa do "h")
    for (u32 k = 1; k < TerrainComp::kTexLayers; ++k) {
        char key[8];
        std::snprintf(key, sizeof(key), "tex%u", k + 1u);
        if (const Json* j = comp.find(key);
            j && j->type == Json::Type::String) {
            tc->texLayer[k - 1] = j->string;
        }
        std::snprintf(key, sizeof(key), "w%u", k);
        if (const Json* j = comp.find(key);
            j && j->type == Json::Type::Array &&
            j->items.size() == tc->w[k - 1].size()) {
            for (size_t i = 0; i < j->items.size(); ++i) {
                if (j->items[i].type == Json::Type::Number) {
                    tc->w[k - 1][i] =
                        static_cast<f32>(j->items[i].number);
                }
            }
        }
    }
    // a grelha (comprimento exato da grelha corrente — defesa: um "h"
    // estranho é IGNORADO, nunca lê fora)
    if (const Json* j = comp.find("h");
        j && j->type == Json::Type::Array &&
        j->items.size() == tc->heights.size()) {
        for (size_t i = 0; i < j->items.size(); ++i) {
            if (j->items[i].type == Json::Type::Number) {
                tc->heights[i] = static_cast<f32>(j->items[i].number);
            }
        }
    }
    tc->clampFields();
    tc->markAllDirty();   // os chunks sobem frescos na 1.ª frame
}

// ---- 0.12-Y-F2 — WindTIC: a brisa da fábrica é silêncio (o default
// (1,0,0)·1.0 fica FORA do dump — o .goni antigo carrega byte a byte)
void appendComponentJson(Json& arr, const WindTIC* w) {
    if (!w) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("WindTIC"));
    static constexpr f32 kDirDef[3] = {WindTIC::kDirDefault[0],
                                       WindTIC::kDirDefault[1],
                                       WindTIC::kDirDefault[2]};
    bool dDef = true;
    for (int i = 0; i < 3; ++i) {
        dDef = dDef && w->windDirection[i] == kDirDef[i];
    }
    if (!dDef) {
        Json d = Json::makeArray();
        for (int i = 0; i < 3; ++i) {
            d.addItem(Json::makeNumber(w->windDirection[i]));
        }
        c.addMember("dir", std::move(d));
    }
    if (w->windStrength != WindTIC::kStrengthDefault) {
        c.addMember("strength", Json::makeNumber(w->windStrength));
    }
    // 1.2.8 (ADR-011) — o CAMPO: rajada/ruído gravam SÓ quando != 0 (o
    // default = o vento global de sempre; o .goni antigo fica byte a byte)
    if (w->gustStrength != 0.0f) {
        c.addMember("gust", Json::makeNumber(w->gustStrength));
    }
    if (w->gustFreq != 0.0f) {
        c.addMember("gfreq", Json::makeNumber(w->gustFreq));
    }
    if (w->noiseScale != 0.0f) {
        c.addMember("nscale", Json::makeNumber(w->noiseScale));
    }
    if (w->noiseSpeed != 0.0f) {
        c.addMember("nspeed", Json::makeNumber(w->noiseSpeed));
    }
    // 1.2.4.3 — o ACTIVE grava (a auditoria do dono: o campo editável que
    // não gravava era silêncio sujo; o default true fica omitido como a casa)
    if (!w->active) {
        c.addMember("active", Json::makeNumber(0));
    }
    arr.addItem(std::move(c));
}

void fillWindTIC(WindTIC* w, const Json& comp) {
    if (const Json* j = comp.find("dir");
        j && j->type == Json::Type::Array && j->items.size() == 3) {
        for (int i = 0; i < 3; ++i) {
            w->windDirection[i] = static_cast<f32>(j->items[i].number);
        }
    }
    if (const Json* j = comp.find("strength");
        j && j->type == Json::Type::Number) {
        w->windStrength = static_cast<f32>(j->number);
    }
    // 1.2.8 (ADR-011) — o CAMPO lê de volta (ausente = 0 = o de sempre)
    if (const Json* j = comp.find("gust");
        j && j->type == Json::Type::Number) {
        w->gustStrength = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("gfreq");
        j && j->type == Json::Type::Number) {
        w->gustFreq = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("nscale");
        j && j->type == Json::Type::Number) {
        w->noiseScale = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("nspeed");
        j && j->type == Json::Type::Number) {
        w->noiseSpeed = static_cast<f32>(j->number);
    }
    // 1.2.4.3 — o ACTIVE lê de volta (ausente = o default true da casa)
    if (const Json* j = comp.find("active");
        j && j->type == Json::Type::Number) {
        w->active = j->number != 0.0;
    }
    w->clampFields();   // a direção NORMALIZA ao carregar (o contrato)
}

// 1.2.8 (ADR-011) — a CORDA lê de volta (ausente = o default da fábrica;
// o clamp de defesa + o runtime morre — a corda re-nasce no próximo tick)
void fillRopeComp(RopeComp* rc, const Json& comp) {
    if (const Json* j = comp.find("segs");
        j && j->type == Json::Type::Number) {
        rc->segments = static_cast<i32>(j->number);
    }
    if (const Json* j = comp.find("len");
        j && j->type == Json::Type::Number) {
        rc->length = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("r");
        j && j->type == Json::Type::Number) {
        rc->radius = static_cast<f32>(j->number);
    }
    rc->clampFields();
    rc->resetRuntime();
}

// 1.2.9 (ADR-006) — A ÁGUA no load: os campos ausentes ficam nos
// DEFAULTS (a defesa do loader: valores fora do intervalo caem na
// clampFields do componente — a MESMA defesa do Inspector)
void fillWaterComp(WaterComp* wc, const Json& comp) {
    if (const Json* j = comp.find("wave");
        j && j->type == Json::Type::Number) {
        wc->waveHeight = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("alpha");
        j && j->type == Json::Type::Number) {
        wc->alpha = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("cor");
        j && j->type == Json::Type::Array && j->items.size() >= 3) {
        for (int i = 0; i < 3; ++i) {
            if (j->items[i].type == Json::Type::Number) {
                wc->color[i] = static_cast<f32>(j->items[i].number);
            }
        }
    }
    if (const Json* j = comp.find("active");
        j && j->type == Json::Type::Number) {
        wc->active = j->number != 0.0;
    }
    wc->clampFields();
}

// 1.2.9 (ADR-006) — A VEGETAÇÃO no load: o tipo por NOME canónico (o
// desconhecido cai no default — a política forward-compat da casa)
void fillVegetationComp(VegetationComp* vc, const Json& comp) {
    if (const Json* j = comp.find("tipo");
        j && j->type == Json::Type::String) {
        vc->kind = vegKindFromName(j->string.c_str());
    }
    if (const Json* j = comp.find("raio");
        j && j->type == Json::Type::Number) {
        vc->radius = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("dens");
        j && j->type == Json::Type::Number) {
        vc->density = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("seed");
        j && j->type == Json::Type::Number) {
        vc->seed = static_cast<i32>(j->number);
    }
    if (const Json* j = comp.find("active");
        j && j->type == Json::Type::Number) {
        vc->active = j->number != 0.0;
    }
    vc->clampFields();
}

// 1.2.12 (ADR-008 P3) — O DIÁLOGO no load: cada fala lê as chaves dela
// (as ausentes ficam nos defaults — a conversa linear é {"quem","txt"});
// a clamp corta os tetos (o texto podre NUNCA crasha o painel)
void fillDialogComp(DialogComp* dc, const Json& comp) {
    const Json* fl = comp.find("dlg");
    if (fl && fl->type == Json::Type::Array) {
        dc->falas.clear();
        for (const Json& o : fl->items) {
            if (o.type != Json::Type::Object) {
                continue;
            }
            DialogComp::Fala f;
            if (const Json* j = o.find("quem");
                j && j->type == Json::Type::String) {
                f.who = j->string;
            }
            if (const Json* j = o.find("txt");
                j && j->type == Json::Type::String) {
                f.text = j->string;
            }
            if (const Json* j = o.find("optA");
                j && j->type == Json::Type::String) {
                f.optA = j->string;
            }
            if (const Json* j = o.find("optB");
                j && j->type == Json::Type::String) {
                f.optB = j->string;
            }
            if (const Json* j = o.find("pA");
                j && j->type == Json::Type::Number) {
                f.nextA = static_cast<i32>(j->number);
            }
            if (const Json* j = o.find("pB");
                j && j->type == Json::Type::Number) {
                f.nextB = static_cast<i32>(j->number);
            }
            if (const Json* j = o.find("condA");
                j && j->type == Json::Type::String) {
                f.condA = j->string;
            }
            if (const Json* j = o.find("condB");
                j && j->type == Json::Type::String) {
                f.condB = j->string;
            }
            if (const Json* j = o.find("cmdA");
                j && j->type == Json::Type::String) {
                f.cmdA = j->string;
            }
            if (const Json* j = o.find("cmdB");
                j && j->type == Json::Type::String) {
                f.cmdB = j->string;
            }
            dc->falas.push_back(std::move(f));
        }
    }
    dc->clampFields();
}

// 1.2.12 (ADR-008 P1) — O NPC no load: os waypoints por NOME (a lista
// ausente/vazia = sem percurso — o NPC fica à espera de ordens); o
// RUNTIME nunca vem do ficheiro (nasce zerado)
void fillNpcComp(NpcComp* nc, const Json& comp) {
    const Json* wp = comp.find("wp");
    if (wp && wp->type == Json::Type::Array) {
        nc->waypoints.clear();
        for (const Json& w : wp->items) {
            if (w.type == Json::Type::String && !w.string.empty()) {
                nc->waypoints.push_back(w.string);
            }
        }
    }
    if (const Json* j = comp.find("spd");
        j && j->type == Json::Type::Number) {
        nc->speed = static_cast<f32>(j->number);
    }
    if (const Json* j = comp.find("loop");
        j && j->type == Json::Type::Number) {
        nc->loop = j->number != 0.0;
    }
    if (const Json* j = comp.find("dlg");
        j && j->type == Json::Type::String) {
        nc->dialog = j->string;
    }
    nc->clampFields();
}

// 1.3.4 (a linha TPS — §10) — A VIDA no load: hpmax/resp/respawnbirth
// (ausentes = defaults; a defesa nega o lixo — hpmax > 0, resp ≥ 0; o
// RUNTIME hp/dead/birthPos NUNCA vem do ficheiro: o TIC nasce cheio)
void fillHealthComp(HealthComp* hc, const Json& comp) {
    if (const Json* j = comp.find("hpmax");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        hc->hpMax = j->number > 0.0 && j->number < 1e6
                        ? static_cast<f32>(j->number)
                        : 100.0f;
    }
    if (const Json* j = comp.find("resp");
        j && j->type == Json::Type::Number && std::isfinite(j->number)) {
        hc->respawnDelay = j->number >= 0.0 && j->number < 3600.0
                               ? static_cast<f32>(j->number)
                               : 0.0f;
    }
    if (const Json* j = comp.find("respawnbirth");
        j && j->type == Json::Type::Number) {
        hc->respawnAtBirth = j->number != 0.0;
    }
    hc->hp = hc->hpMax;   // o TIC novo nasce CHEIO (o runtime nunca viaja)
}

// ---- 0.12-Y-F2 — AmbientEnvironment: SÓ weatherType + intensity + o
// ALVO da W-1 viajam (o thunderFlash/thunderTimer são RUNTIME — a cena
// carrega SEM raio pendente; os defaults ficam FORA do dump)
void appendComponentJson(Json& arr, const AmbientEnvironment* ae) {
    if (!ae) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("AmbientEnvironment"));
    if (ae->weatherType != AmbientEnvironment::kWeatherNone) {
        c.addMember("weather", Json::makeNumber(ae->weatherType));
    }
    if (ae->intensity != AmbientEnvironment::kIntensityDefault) {
        c.addMember("intensity", Json::makeNumber(ae->intensity));
    }
    // 0.12-W-1 — o ALVO POR NOME (default "RainEmitter" omitido = o .goni
    // da Y-F2 carrega byte a byte)
    if (ae->targetEmitter != AmbientEnvironment::kTargetDefault) {
        c.addMember("target", Json::makeString(ae->targetEmitter));
    }
    // 1.2.4.3 — o ACTIVE grava (a auditoria do dono; default true omitido)
    if (!ae->active) {
        c.addMember("active", Json::makeNumber(0));
    }
    arr.addItem(std::move(c));
}

void fillAmbientEnvironment(AmbientEnvironment* ae, const Json& comp) {
    if (const Json* j = comp.find("weather");
        j && j->type == Json::Type::Number) {
        ae->weatherType = static_cast<u8>(j->number);
    }
    if (const Json* j = comp.find("intensity");
        j && j->type == Json::Type::Number) {
        ae->intensity = static_cast<f32>(j->number);
    }
    // 0.12-W-1 — o ALVO (ausente = o default "RainEmitter")
    if (const Json* j = comp.find("target");
        j && j->type == Json::Type::String) {
        ae->targetEmitter = j->string;
    }
    // 1.2.4.3 — o ACTIVE lê de volta (ausente = o default true da casa)
    if (const Json* j = comp.find("active");
        j && j->type == Json::Type::Number) {
        ae->active = j->number != 0.0;
    }
    ae->clampFields();   // o tipo desconhecido cai no NONE (o seguro)
}

void appendComponentJson(Json& arr, const AnimationPlayer* ap) {
    if (!ap) {
        return;
    }
    Json c = Json::makeObject();
    c.addMember("type", Json::makeString("AnimationPlayer"));
    // playback: defaults omitidos (loop/1.0/clip 0)
    if (ap->mode != AnimationPlayer::Mode::Loop) {
        c.addMember("mode", Json::makeString(AnimationPlayer::modeName(ap->mode)));
    }
    if (ap->speed != 1.0f) {
        c.addMember("speed", Json::makeNumber(ap->speed));
    }
    if (ap->activeClip != 0) {
        c.addMember("active", Json::makeNumber(static_cast<f64>(ap->activeClip)));
    }
    // F4 (1.2.2): as transições da máquina de estados (fim de clip once →
    // crossfade ao destino) — SÓ quando existem (os ficheiros de sempre
    // ficam byte a byte); o BLEND continua NUNCA serializado (runtime).
    if (!ap->transitions.empty()) {
        Json trans = Json::makeArray();
        for (const AnimTransition& tr : ap->transitions) {
            Json jt = Json::makeObject();
            jt.addMember("from", Json::makeNumber(static_cast<f64>(tr.from)));
            jt.addMember("to", Json::makeNumber(static_cast<f64>(tr.to)));
            jt.addMember("dur", Json::makeNumber(static_cast<f64>(tr.dur)));
            trans.addItem(std::move(jt));
        }
        c.addMember("transitions", std::move(trans));
    }
    // clips (com tracks/keys) — só quando existem; o runtime (playing/time)
    // NÃO é serializado: cena carregada nasce PARADA no t=0
    if (!ap->clips.empty()) {
        Json clips = Json::makeArray();
        for (const AnimClip& clip : ap->clips) {
            Json jc = Json::makeObject();
            jc.addMember("name", Json::makeString(clip.name.empty() ? "edit" : clip.name));
            Json tracks = Json::makeArray();
            for (const AnimTrack& tr : clip.tracks) {
                Json jt = Json::makeObject();
                jt.addMember("target", Json::makeString(animTargetName(tr.target)));
                if (!tr.element.empty()) {
                    jt.addMember("element", Json::makeString(tr.element));
                }
                if (tr.curve != AnimCurve::Linear) {
                    // 0.11-S: o default (lin) continua FORA do ficheiro —
                    // os ficheiros 0.11-M e antigos ficam byte a byte
                    jt.addMember("curve", Json::makeString(animCurveName(tr.curve)));
                }
                Json keys = Json::makeArray();
                for (const AnimKey& k : tr.keys) {
                    appendAnimKey(keys, k);
                }
                jt.addMember("keys", std::move(keys));
                tracks.addItem(std::move(jt));
            }
            jc.addMember("tracks", std::move(tracks));
            clips.addItem(std::move(jc));
        }
        c.addMember("clips", std::move(clips));
    }
    arr.addItem(std::move(c));
}

} // namespace

Json migrate(Json doc) {
    // v0 (rascunho pré-F3-final): sem "version" e tics sem "active".
    // v1 (atual): version=1 explícito; active default true.
    const Json* pv = doc.find("version");
    const u32 from = (pv && pv->type == Json::Type::Number) ? static_cast<u32>(pv->number) : 0u;

    if (from < 1) {
        if (pv == nullptr) {
            doc.addMember("version", Json::makeNumber(kVersion));
        }
        if (Json* tics = doc.find("tics")) {
            for (Json& tic : tics->items) {
                if (tic.find("active") == nullptr) {
                    tic.addMember("active", Json::makeBool(true));
                }
            }
        }
    }
    // if (from < 2) { … renomeia campos / converte dados … }  — F4+
    return doc;
}

bool save(const Scene& scene, const char* path) {
    const std::string text = dump(scene);
    FILE* f = std::fopen(path, "wb");
    if (!f) {
        return false;
    }
    const size_t n = text.size();
    const bool ok = std::fwrite(text.data(), 1, n, f) == n && std::fclose(f) == 0;
    return ok;
}

std::string dump(const Scene& scene) {
    Json root = Json::makeObject();
    root.addMember("version", Json::makeNumber(kVersion));

    Json tics = Json::makeArray();

    // mapa slot→posição no array (parent serializa a posição, não o slot)
    std::vector<i32> slotToPos(scene.capacity(), -1);
    i32 pos = 0;
    scene.forEachActive([&](const Tic& t) {
        slotToPos[t.handle.index] = pos++;
    });

    i32 id = 0;
    scene.forEachActive([&](const Tic& t) {
        Json jt = Json::makeObject();
        jt.addMember("id", Json::makeNumber(id++));
        jt.addMember("name", Json::makeString(t.name));
        jt.addMember("active", Json::makeBool(t.active));
        // 0.7.0 — visibilidade do TIC (gestão de TICs): só gravada quando
        // ESCONDIDO (ficheiros 0.6.x abrem visíveis — default true)
        if (!t.visible) {
            jt.addMember("visible", Json::makeBool(false));
        }
        const i32 parentPos =
            (t.parent >= 0 && static_cast<u32>(t.parent) < slotToPos.size())
                ? slotToPos[static_cast<u32>(t.parent)] : -1;
        jt.addMember("parent", Json::makeNumber(parentPos));

        // componentes lidos dos storages por tipo, ordem fixa (registry)
        Json comps = Json::makeArray();
        const ComponentStore& cs = scene.components();
        appendComponentJson(comps, cs.transforms().find(t.handle));
        appendComponentJson(comps, cs.meshRenderers().find(t.handle));
        appendComponentJson(comps, cs.inputMaps().find(t.handle));
        appendComponentJson(comps, cs.bodies().find(t.handle));
        appendComponentJson(comps, cs.colliders().find(t.handle));   // 1.2.6 (ADR-001)
        appendComponentJson(comps, cs.ropes().find(t.handle));   // 1.2.8 (ADR-011)
        appendComponentJson(comps, cs.waters().find(t.handle));   // 1.2.9 (ADR-006)
        appendComponentJson(comps, cs.vegetations().find(t.handle));   // 1.2.9 (ADR-006)
        appendComponentJson(comps, cs.dialogs().find(t.handle));   // 1.2.12 (ADR-008)
        appendComponentJson(comps, cs.npcs().find(t.handle));      // 1.2.12 (ADR-008)
        appendComponentJson(comps, cs.healths().find(t.handle));   // 1.3.4 (a linha TPS)
        appendComponentJson(comps, cs.touchControls().find(t.handle));
        appendComponentJson(comps, cs.uiCanvases().find(t.handle));   // 0.7.0
        appendComponentJson(comps, cs.cameras().find(t.handle));       // 0.7.7
        appendComponentJson(comps, cs.animators().find(t.handle));     // 0.8.0
        appendComponentJson(comps, cs.skeletons().find(t.handle));      // 0.8.2
        appendComponentJson(comps, cs.audioPlayers().find(t.handle));   // 0.8.11
        appendComponentJson(comps, cs.environments().find(t.handle));   // 0.12-Y
        appendComponentJson(comps, cs.particleEmitters().find(t.handle));   // 0.12-Y-F1
        appendComponentJson(comps, cs.winds().find(t.handle));   // 0.12-Y-F2
        appendComponentJson(comps, cs.ambients().find(t.handle));   // 0.12-Y-F2
        // BISECT-2: env dump off
        appendComponentJson(comps, cs.scripts().find(t.handle));       // 0.9.2
        appendComponentJson(comps, cs.controls().find(t.handle));      // 0.12-B
        appendComponentJson(comps, cs.uiRoots().find(t.handle));       // 0.12-B
        appendComponentJson(comps, cs.terrains().find(t.handle));      // fase/terreno T1
        appendComponentJson(comps, cs.lights().find(t.handle));        // c33-rendering-mobile
        jt.addMember("components", std::move(comps));

        tics.addItem(std::move(jt));
    });

    root.addMember("tics", std::move(tics));
    return root.dump();
}

bool load(Scene& scene, const char* path, const LoadCtx& ctx) {
    FILE* f = std::fopen(path, "rb");
    if (!f) {
        return false;
    }
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        text.append(buf, n);
    }
    std::fclose(f);
    return loadText(scene, text, ctx);
}

// 0.12-B — COMPAT (B-1): o .goni antigo com UiCanvas abre como UIRoot +
// filhos automáticos. Para cada TIC com UiCanvas NÃO-vazio (e sem UIRoot —
// nunca converter uma árvore): o TIC hospedeiro ganha o marcador UIRoot;
// cada elemento vira um TIC FILHO (nome = o do elemento, o padrão do
// duplicateTic) com um Control (o elem por valor — âncoras 3×3/rot/…);
// os elementos com `parent` (container por NOME da 0.7.4) ficam parentados
// ao TIC filho do container. O UiCanvas SAI do TIC (deprecated — os
// elementos novos nunca o usam; o componente vive no código SÓ para este
// leitor). A migração é DE MEMÓRIA: o .goni no disco não é reescrito (o
// próximo save já grava a árvore — o formato novo).
// O TouchControls do hospedeiro NÃO se mexe (o input da física nunca muda;
// joysticks antigos continuam a desenhar pelo caminho de sempre).
void migrateUiCanvasToTree(Scene& scene) {
    // 1) recolher os hospedeiros ANTES de criar (criar durante o
    //    forEachActive invalida a iteração — Scene::create move nada em
    //    slots_, mas o contrato da casa é iterar depois de criar)
    std::vector<Handle> hosts;
    scene.forEachActive([&](Tic& t) {
        if (t.getComponent<UIRoot>()) {
            return;   // já é árvore — nada a fazer
        }
        if (UiCanvas* c = t.getComponent<UiCanvas>();
            c && !c->elements.empty()) {
            hosts.push_back(t.handle);
        }
    });
    for (const Handle hHost : hosts) {
        Tic* host = scene.get(hHost);
        if (!host) {
            continue;
        }
        UiCanvas* c = host->getComponent<UiCanvas>();
        if (!c) {
            continue;
        }
        if (!host->addComponent<UIRoot>()) {
            continue;   // a cena recusou — mantém o canvas (nunca perde dados)
        }
        // 2) um TIC filho por elemento (ordem do array = a de sempre)
        std::vector<std::pair<std::string, Handle>> made;
        made.reserve(c->elements.size());
        const i32 parentSlot = static_cast<i32>(hHost.index);
        for (const UiElement& e : c->elements) {
            const std::string name =
                e.name.empty() ? "elemento" : e.name;
            const Handle ch = scene.create(name, parentSlot);
            Tic* ct = scene.get(ch);
            if (!ct) {
                continue;   // a cena recusou — o elemento morre com o canvas
            }
            if (Control* ctl = ct->addComponent<Control>()) {
                ctl->elem = e;                  // payload por valor (0.7.0)
                ctl->elem.name = ct->name;      // o nome TIC é a identidade
            }
            made.emplace_back(e.name, ch);
        }
        // 3) containers por NOME (0.7.4) → pai TIC (o filho segue o container)
        for (const auto& [elemName, hChild] : made) {
            Tic* ct = scene.get(hChild);
            Control* ctl = ct ? ct->getComponent<Control>() : nullptr;
            if (!ct || !ctl || ctl->elem.parent.empty()) {
                continue;
            }
            for (const auto& [otherName, hOther] : made) {
                if (otherName == ctl->elem.parent && !(hOther == hChild)) {
                    ct->parent = static_cast<i32>(hOther.index);
                    break;
                }
            }
        }
        // 4) o canvas sai (deprecated) — a árvore é a única fonte daqui
        host->removeComponent<UiCanvas>();
    }
}

bool loadText(Scene& scene, const std::string& text, const LoadCtx& ctx) {
    Json doc;
    if (!Json::parse(text.data(), text.size(), doc)) {
        return false;
    }
    doc = migrate(std::move(doc));

    const Json* tics = doc.find("tics");
    if (!tics || tics->type != Json::Type::Array) {
        return false;
    }

    scene.clear();

    // 1ª passada: cria os TICs (ordem do array = ordem de criação)
    std::vector<Handle> created;
    created.reserve(tics->items.size());
    for (const Json& jt : tics->items) {
        const Json* jname = jt.find("name");
        const char* name =
            (jname && jname->type == Json::Type::String) ? jname->string.c_str() : "tic";
        created.push_back(scene.create(name));
        if (Tic* t = scene.get(created.back())) {
            if (const Json* ja = jt.find("active"); ja && ja->type == Json::Type::Bool) {
                t->active = ja->boolean;
            }
            // 0.7.0 — visibilidade (ausente = true, o default do campo)
            if (const Json* jv = jt.find("visible"); jv && jv->type == Json::Type::Bool) {
                t->visible = jv->boolean;
            }
        }
    }

    // 2ª passada: parent (por posição no array) + componentes via registry
    for (size_t i = 0; i < tics->items.size(); ++i) {
        const Json& jt = tics->items[i];
        Handle h = created[i];
        Tic* t = scene.get(h);
        if (!t) {
            continue;   // active=false não impede create; só defesa
        }
        if (const Json* jp = jt.find("parent"); jp && jp->type == Json::Type::Number) {
            const i64 p = static_cast<i64>(jp->number);
            if (p >= 0 && p < static_cast<i64>(created.size()) && p != static_cast<i64>(i) &&
                scene.alive(created[static_cast<size_t>(p)])) {
                t->parent = static_cast<i32>(created[static_cast<size_t>(p)].index);
            }
        }
        const Json* comps = jt.find("components");
        if (!comps || comps->type != Json::Type::Array) {
            continue;
        }
        ComponentStore& store = scene.components();
        for (const Json& jc : comps->items) {
            const Json* jt2 = jc.find("type");
            if (!jt2 || jt2->type != Json::Type::String) {
                continue;
            }
            const i32 tid = store.registry().find(jt2->string.c_str());
            if (tid < 0) {
                continue;   // tipo desconhecido — ignora (forward-compat)
            }
            if (!store.registry().create(static_cast<u32>(tid), store, h)) {
                continue;
            }
            if (jt2->string == "Transform3D") {
                fillTransform3D(store.get<Transform3D>(h), jc);
            } else if (jt2->string == "MeshRenderer") {
                fillMeshRenderer(store.get<MeshRenderer>(h), jc, ctx);
            } else if (jt2->string == "BodyComp") {
                fillBodyComp(store.get<BodyComp>(h), jc);
            } else if (jt2->string == "Collider") {   // 1.2.6 (ADR-001)
                fillColliderComp(store.get<ColliderComp>(h), jc);
            } else if (jt2->string == "RopeComp") {   // 1.2.8 (ADR-011)
                fillRopeComp(store.get<RopeComp>(h), jc);
            } else if (jt2->string == "AguaComp") {   // 1.2.9 (ADR-006)
                fillWaterComp(store.get<WaterComp>(h), jc);
            } else if (jt2->string == "VegetationComp") {   // 1.2.9 (ADR-006)
                fillVegetationComp(store.get<VegetationComp>(h), jc);
            } else if (jt2->string == "DialogComp") {   // 1.2.12 (ADR-008 P3)
                fillDialogComp(store.get<DialogComp>(h), jc);
            } else if (jt2->string == "NpcComp") {   // 1.2.12 (ADR-008 P1)
                fillNpcComp(store.get<NpcComp>(h), jc);
            } else if (jt2->string == "HealthComp") {   // 1.3.4 (a linha TPS)
                fillHealthComp(store.get<HealthComp>(h), jc);
            } else if (jt2->string == "UiCanvas") {
                fillUiCanvas(store.get<UiCanvas>(h), jc);   // 0.7.0 (compat)
            } else if (jt2->string == "Control") {
                fillControl(store.get<Control>(h), jc);   // 0.12-B: a árvore
            } else if (jt2->string == "UIRoot") {
                // marcador — presença basta (o factory já criou)
            } else if (jt2->string == "TouchControls") {
                fillTouchControls(store.get<TouchControls>(h), jc);   // 0.7.3
            } else if (jt2->string == "Camera") {
                fillCameraComp(store.get<CameraComp>(h), jc);   // 0.7.7
            } else if (jt2->string == "AnimationPlayer") {
                fillAnimationPlayer(store.get<AnimationPlayer>(h), jc);   // 0.8.0
            } else if (jt2->string == "Skeleton") {
                fillSkeleton(store.get<SkeletonComp>(h), jc);   // 0.8.2
            } else if (jt2->string == "AudioPlayer") {
                fillAudioPlayer(store.get<AudioPlayer>(h), jc);   // 0.8.11
            } else if (jt2->string == "Environment") {
                fillEnvironment(store.get<Environment>(h), jc);   // 0.12-Y
            } else if (jt2->string == "ParticleEmitter") {
                fillParticleEmitter(store.get<ParticleEmitter>(h), jc);   // 0.12-Y-F1
            } else if (jt2->string == "WindTIC") {
                fillWindTIC(store.get<WindTIC>(h), jc);   // 0.12-Y-F2
            } else if (jt2->string == "AmbientEnvironment") {
                fillAmbientEnvironment(store.get<AmbientEnvironment>(h), jc);   // 0.12-Y-F2
            } else if (jt2->string == "TerrenoComp") {
                fillTerreno(store.get<TerrainComp>(h), jc);   // fase/terreno T1
            } else if (jt2->string == "Script") {
                fillScriptComp(store.get<ScriptComp>(h), jc);   // 0.9.2
            } else if (jt2->string == "Light") {
                fillLight(*store.get<Light>(h), jc);
            }
            // InputMap: sem dados — presença basta
        }
    }
    // 0.7.7 — invariante UMA câmara ativa por cena: a primeira (ordem do
    // manifesto) fica; as restantes saem (fallback orbit se nenhuma)
    enforceSingleActiveCamera(scene);
    // 0.12-B — COMPAT: o .goni antigo com UiCanvas abre como UIRoot + filhos
    // (a migração é DE MEMÓRIA — o ficheiro no disco não é reescrito)
    migrateUiCanvasToTree(scene);
    return true;
}

} // namespace SceneSerializer
} // namespace vv
