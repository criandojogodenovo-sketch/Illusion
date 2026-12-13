// voni/VoniEngineHost.cpp — a bridge Host↔engine (ver header). Nomes de
// propriedades CANÓNICOS da engine (animTargetName): pos/rot/escala; o
// alias `scale` aceita-se por ser universal. Erros em PT, legíveis, SEM
// linha (a Vm acrescenta a linha do comando).
#include "voni/VoniEngineHost.h"

#include "core/Scene.h"
#include "core/Tic.h"
#include "components/AnimationPlayer.h"
#include "components/BodyComp.h"       // 1.2.6: os eventos de colisão (hit)
#include "components/CameraComp.h"    // 1.3.3: o FOV do mira (getCamFov)
#include "components/HealthComp.h"    // 1.3.4: a vida do TIC
#include "components/TerrainComp.h"    // 1.3.4: o heightfield do rayHit
#include "components/Collider.h"       // 1.2.6: o raycast contra os colisores
#include "components/Control.h"         // 1.2.7: o texto do InputText (prop)
#include "components/MeshRenderer.h"   // 0.9.5: cor (tint) p/ o colorpars
#include "components/ScriptComp.h"
#include "components/TouchControls.h"   // 1.2.6: acao/acao2 (o 2.º botão)
#include "components/Transform3D.h"
#include "components/WindTIC.h"   // 1.2.8 (ADR-011): o campo
#include "components/WaterComp.h"   // 1.2.9 (ADR-006): a água
#include "math/Math.h"
#include "physics/PhysicsSystem.h"    // 1.2.6: deriveBody/shapeBody (raio)
#include "physics/Shapes.h"           // 1.2.6: closest-point do raycast
#include "platform/EngineLog.h"
#include "render/Primitives.h"          // 0.12-U (3.9b): os tipos do spawn
#include "render/TerrainMesh.h"         // 1.3.4: terrainWorldHeight (o raio)

#include <cstdio>
#include <cmath>

namespace voni {

using vv::Tic;
using vv::Quat;
using vv::Vec3;
using vv::Transform3D;
using vv::AnimationPlayer;
using vv::MeshRenderer;
using vv::BodyComp;       // 1.2.6: os eventos de colisão (hit)
using vv::TouchControls;   // 1.2.6: acao/acao2 (o 2.º botão)
using vv::Control;         // 1.2.7: o texto do InputText (prop texto)
using vv::i32;
using vv::phys::closestPointOnSegment;   // 1.2.6: o raycast
using vv::length;                        // idem (o helper do math/Math.h)

// (graus↔radianos — helpers locais como no AnimationPlayer/GltfAnim)
inline f32 locDeg2Rad(f32 d) { return d * 0.01745329252f; }
inline f32 locRad2Deg(f32 r) { return r * 57.2957795131f; }

EngineHost::EngineHost(vv::Scene& scene, vv::Handle hostTic,
                       const vv::voni_engine::TransitionHook* transition,
                       const vv::voni_engine::SceneNameFn* sceneName,
                       const vv::voni_engine::LookDeltaFn* lookDelta,
                       const vv::voni_engine::AudioPlayFn* audioPlay,
                       const vv::voni_engine::AudioStopFn* audioStop,
                       std::vector<i32>* voices,
                       const vv::voni_engine::WindClockFn* windClock,
                       const vv::voni_engine::AudioPlayBusFn* audioPlayBus,
                       const vv::voni_engine::PressedFn* pressed,
                       const vv::voni_engine::DialogOpenFn* dialogOpen,
                       const vv::voni_engine::DialogCloseFn* dialogClose,
                       const vv::voni_engine::DialogStateFn* dialogState,
                       const vv::voni_engine::CompPropGetFn* compPropGet,
                       const vv::voni_engine::CompPropSetFn* compPropSet,
                       const vv::voni_engine::CompAttachFn* compAttach,
                       const vv::voni_engine::HudFn* hud)
    : scene_(scene), hostTic_(hostTic), transition_(transition),
      sceneName_(sceneName), lookDelta_(lookDelta), audioPlay_(audioPlay),
      audioStop_(audioStop), voices_(voices), windClock_(windClock),
      audioPlayBus_(audioPlayBus), pressed_(pressed),
      dialogOpen_(dialogOpen), dialogClose_(dialogClose),
      dialogState_(dialogState), compPropGet_(compPropGet),
      compPropSet_(compPropSet), compAttach_(compAttach), hud_(hud) {}

namespace {

// 0.12-U (3.9b): o nome único do spawn — a MESMA convenção do
// createTicFromPreset (base, base.001, base.002… contra a cena viva;
// limite prático 999 — o mesmo do Presets/uiEditor)
std::string uniqueSpawnName(vv::Scene& scene, const std::string& base) {
    if (!scene.find(base).valid()) {
        return base;
    }
    char buf[96];
    for (u32 i = 1; i < 1000u; ++i) {
        std::snprintf(buf, sizeof(buf), "%s.%03u", base.c_str(), i);
        if (!scene.find(buf).valid()) {
            return std::string(buf);
        }
    }
    return base + ".999";
}

} // namespace

Tic* EngineHost::hostTic() { return scene_.get(hostTic_); }

Tic* EngineHost::ticByName(const std::string& name, std::string& err) {
    // Scene::find devolve o primeiro TIC ATIVO com o nome (F1)
    const vv::Handle h = scene_.find(name);
    Tic* t = h.valid() ? scene_.get(h) : nullptr;
    if (!t) {
        err = "TIC '" + name + "' não existe (na cena ativa)";
    }
    return t;
}

// ---------------------------------------------------------------------------
// RTTI de propriedades (registo v0 — a 0.9.3 estende com funções)
// ---------------------------------------------------------------------------
bool EngineHost::isTicProp(const std::string& prop) {
    return prop == "pos" || prop == "rot" || prop == "escala" ||
           prop == "scale" || prop == "name" || prop == "visible" ||
           prop == "active" || prop == "cor";   // 0.9.5: tint do material
}

bool EngineHost::propGet(Tic& tic, const std::string& prop, Value& out,
                         std::string& err) {
    if (prop == "pos" || prop == "rot" || prop == "escala" ||
        prop == "scale") {
        Transform3D* tr = tic.getComponent<Transform3D>();
        if (!tr) {
            err = "TIC '" + tic.name + "' não tem Transform3D";
            return false;
        }
        if (prop == "pos") {
            out = Value::ofVec3(tr->pos.x, tr->pos.y, tr->pos.z);
            return true;
        }
        if (prop == "escala" || prop == "scale") {
            out = Value::ofVec3(tr->scale.x, tr->scale.y, tr->scale.z);
            return true;
        }
        // rot: GRAUS Euler XYZ (a convenção do Inspector/engine)
        f32 px = 0, py = 0, pz = 0;
        Quat::toEuler(tr->rot, px, py, pz);
        out = Value::ofVec3(locRad2Deg(px), locRad2Deg(py), locRad2Deg(pz));
        return true;
    }
    if (prop == "name") {
        out = Value::ofTxt(tic.name);
        return true;
    }
    if (prop == "visible") {
        out = Value::ofBool(tic.visible);
        return true;
    }
    if (prop == "active") {
        out = Value::ofBool(tic.active);
        return true;
    }
    // 1.2.6 (ADR-004 P1): os BOTÕES de toque do TIC (jump→acao; o 2.º botão
    // → acao2) — leitura-Only (o toque é do jogador, o script consulta)
    if (prop == "acao" || prop == "acao2") {
        TouchControls* tc = tic.getComponent<TouchControls>();
        if (!tc) {
            err = "TIC '" + tic.name + "' não tem controlos de toque";
            return false;
        }
        out = Value::ofBool(tc->action(prop == "acao" ? "jump" : "acao2"));
        return true;
    }
    // 1.2.7 (ADR-005 P1): o TEXTO do Control — o VALOR do InputText (o
    // campo de escrita; o hook onInput pode filtrar por tecla no Play) e o
    // texto de sempre de Label/Button/Menu/... (é O texto do elemento)
    if (prop == "texto") {
        Control* ctl = tic.getComponent<Control>();
        if (!ctl) {
            err = "TIC '" + tic.name + "' não tem Control (texto)";
            return false;
        }
        out = Value::ofTxt(ctl->elem.text);
        return true;
    }
    // 0.9.5 · LINKERS & TYKERS: cor do material (Vec3 0..1) — o colorpars
    // escreve aqui (o 'cor' do tyker tinge o TIC de origem)
    if (prop == "cor") {
        MeshRenderer* mr = tic.getComponent<MeshRenderer>();
        if (!mr) {
            err = "TIC '" + tic.name + "' não tem material (cor)";
            return false;
        }
        out = Value::ofVec3(mr->tint[0], mr->tint[1], mr->tint[2]);
        return true;
    }
    err = "propriedade '" + prop +
          "' não existe (propriedades: pos rot escala cor name visible "
          "active acao acao2 texto)";
    return false;
}

bool EngineHost::propSet(Tic& tic, const std::string& prop, const Value& v,
                         std::string& err) {
    if (prop == "pos" || prop == "escala" || prop == "scale" ||
        prop == "rot") {
        Transform3D* tr = tic.getComponent<Transform3D>();
        if (!tr) {
            err = "TIC '" + tic.name + "' não tem Transform3D";
            return false;
        }
        if (v.t != Type::Vec3) {
            err = "'" + prop + "' é Vec3 (veio " + typeName(v.t) + ")";
            return false;
        }
        if (prop == "pos") {
            tr->pos = vv::Vec3{v.v3[0], v.v3[1], v.v3[2]};
        } else if (prop == "escala" || prop == "scale") {
            tr->scale = vv::Vec3{v.v3[0], v.v3[1], v.v3[2]};
        } else {
            // graus → quat (convenção do engine)
            tr->rot = Quat::fromEuler(locDeg2Rad(v.v3[0]),
                                      locDeg2Rad(v.v3[1]),
                                      locDeg2Rad(v.v3[2]));
        }
        tr->updateWorld();
        return true;
    }
    if (prop == "name") {
        if (v.t != Type::Txt) {
            err = "'name' é Txt";
            return false;
        }
        tic.name = v.s;
        return true;
    }
    if (prop == "visible") {
        if (v.t != Type::Bool) {
            err = "'visible' é Bool (true/false)";
            return false;
        }
        tic.visible = v.b;
        return true;
    }
    if (prop == "active") {
        if (v.t != Type::Bool) {
            err = "'active' é Bool (true/false)";
            return false;
        }
        tic.active = v.b;
        return true;
    }
    // 0.9.5 · LINKERS & TYKERS: escrita da cor (o colorpars do tyker)
    if (prop == "cor") {
        if (v.t != Type::Vec3) {
            err = "'cor' é Vec3 (veio " + typeName(v.t) + ")";
            return false;
        }
        MeshRenderer* mr = tic.getComponent<MeshRenderer>();
        if (!mr) {
            err = "TIC '" + tic.name + "' não tem material (cor)";
            return false;
        }
        mr->tint[0] = v.v3[0];
        mr->tint[1] = v.v3[1];
        mr->tint[2] = v.v3[2];
        return true;
    }
    // 1.2.7 (ADR-005 P1): a escrita do VALOR do InputText — só o CAMPO
    // (os Label/Button não se escrevem daqui) e PELO hook onInput do
    // Control (o hook pode FILTRAR/RECUSAR — o mesmo caminho do teclado)
    if (prop == "texto") {
        Control* ctl = tic.getComponent<Control>();
        if (!ctl) {
            err = "TIC '" + tic.name + "' não tem Control (texto)";
            return false;
        }
        if (ctl->kind() != Control::Kind::InputText) {
            err = "TIC '" + tic.name + "' não é um InputText (texto)";
            return false;
        }
        if (v.t != Type::Txt) {
            err = "'texto' é Txt (veio " + typeName(v.t) + ")";
            return false;
        }
        if (!ctl->writeInputText(v.s.c_str())) {
            err = "texto RECUSADO pelo onInput do InputText '" + tic.name + "'";
            return false;
        }
        return true;
    }
    err = "propriedade '" + prop + "' não existe ou é só de leitura";
    return false;
}

// ---------------------------------------------------------------------------
// Host: propriedades por cadeia (TIC + prop + componentes .x/.y/.z)
// ---------------------------------------------------------------------------
bool EngineHost::getProp(const std::string& ticName,
                         const std::vector<std::string>& chain, Value& out,
                         std::string& err) {
    Tic* t = ticByName(ticName, err);
    if (!t) {
        return false;
    }
    if (chain.empty()) {
        out = Value::ofTic(t->name);
        return true;
    }
    // 1.2.25 (o adendo V.ONI · Bloco F): tic.COMPONENTE.campo — a leitura
    // pela MESMA TABELA do Inspector (ComponentProps); o hook decide se
    // chain[0] é um componente (o erro que ensina vem da tabela)
    size_t inicio = 1;
    if (!propGet(*t, chain[0], out, err)) {
        if (chain.size() >= 2 && compPropGet_ != nullptr) {
            std::string cErr;
            if (!(*compPropGet_)(ticName, chain[0], chain[1], out, cErr)) {
                err = cErr;   // o MOTIVO da tabela (ensina o attach/Docs)
                return false;
            }
            inicio = 2;   // a prop foi chain[1] — o .x/.y/.z segue nela
        } else {
            return false;
        }
    }
    // componentes .x/.y/.z sobre o VALOR (jogador.pos.x · agua.AguaComp.cor.x)
    for (size_t i = inicio; i < chain.size(); ++i) {
        const std::string& seg = chain[i];
        u32 idx = 9;
        if (seg == "x") idx = 0;
        else if (seg == "y") idx = 1;
        else if (seg == "z") idx = 2;
        f32 c = 0;
        if (idx != 9 && out.vecComponent(idx, c)) {
            out = Value::ofNum((f64)c);
            continue;
        }
        if (out.t == Type::Tic) {
            // cadeia através de um valor TIC (alvo.pos com alvo:TIC)
            if (!propGet(*ticByName(out.tic, err), seg, out, err)) {
                return false;
            }
            continue;
        }
        err = "'" + seg + "' não existe em '" + ticName + "." + chain[0] +
              "' (o valor é " + typeName(out.t) + ")";
        return false;
    }
    return true;
}

bool EngineHost::setProp(const std::string& ticName,
                         const std::vector<std::string>& chain, const Value& v,
                         std::string& err) {
    Tic* t = ticByName(ticName, err);
    if (!t) {
        return false;
    }
    if (chain.empty()) {
        err = "nada para escrever em '" + ticName + "'";
        return false;
    }
    // 1.2.25 (o adendo V.ONI · Bloco F): tic.COMPONENTE.campo=valor — a
    // escrita pela MESMA TABELA do Inspector (a defesa é a do pd.write de
    // sempre; o afterSet corre). Se chain[0] NÃO é prop de TIC e o hook
    // existe, a tabela decide (o erro que ensina vem dela)
    {
        Value sonda;
        if (!propGet(*t, chain[0], sonda, err) && chain.size() >= 2 &&
            compPropSet_ != nullptr) {
            if (chain.size() == 2) {
                // tic.COMP.campo=valor — a escrita DIRETA pela tabela
                return (*compPropSet_)(ticName, chain[0], chain[1], v, err);
            }
            // tic.COMP.campo.x=5 — lê o Vec3 ATUAL pela tabela, troca o
            // componente e escreve de volta (o MESMO protocolo do pos.x)
            Value cur;
            std::string gErr;
            if (compPropGet_ == nullptr ||
                !(*compPropGet_)(ticName, chain[0], chain[1], cur, gErr)) {
                err = gErr.empty() ? err : gErr;
                return false;
            }
            if (cur.t != Type::Vec3 && cur.t != Type::Vec2) {
                err = "'" + chain[1] + "' não tem componentes";
                return false;
            }
            Value nv = cur;
            for (size_t i = 2; i < chain.size(); ++i) {
                const std::string& seg = chain[i];
                u32 idx = 9;
                if (seg == "x") idx = 0;
                else if (seg == "y") idx = 1;
                else if (seg == "z") idx = 2;
                f32 c = 0;
                bool okC = false;
                if (v.t == Type::Num) {
                    c = (f32)v.n;
                    okC = true;
                } else if (v.t == Type::Int) {
                    c = (f32)v.i;
                    okC = true;
                } else {
                    okC = v.vecComponent(idx, c);
                }
                if (idx != 9 && okC && nv.setVecComponent(idx, c)) {
                    continue;
                }
                err = "componente '" + seg + "' inválida";
                return false;
            }
            return (*compPropSet_)(ticName, chain[0], chain[1], nv, err);
        }
    }
    // jogador.pos.x=5 → escreve o Vec3 inteiro com o componente trocado
    if (chain.size() > 1) {
        // ler o valor atual (pos → Vec3), trocar o componente, escrever
        Value cur;
        if (!propGet(*t, chain[0], cur, err)) {
            return false;
        }
        if (cur.t != Type::Vec3 && cur.t != Type::Vec2) {
            err = "'" + chain[0] + "' não tem componentes";
            return false;
        }
        Value nv = cur;
        for (size_t i = 1; i < chain.size(); ++i) {
            const std::string& seg = chain[i];
            u32 idx = 9;
            if (seg == "x") idx = 0;
            else if (seg == "y") idx = 1;
            else if (seg == "z") idx = 2;
            // componente recebe Vec do mesmo tipo OU escalar Int/Num
            // (jogador.pos.x=5 — o 5 é Int, não Vec3)
            f32 c = 0;
            bool okC = false;
            if (v.t == Type::Num) {
                c = (f32)v.n;
                okC = true;
            } else if (v.t == Type::Int) {
                c = (f32)v.i;
                okC = true;
            } else {
                okC = v.vecComponent(idx, c);
            }
            if (idx != 9 && okC && nv.setVecComponent(idx, c)) {
                continue;
            }
            err = "componente '" + seg + "' inválida";
            return false;
        }
        return propSet(*t, chain[0], nv, err);
    }
    return propSet(*t, chain[0], v, err);
}

// 1.2.25 (o adendo V.ONI · Bloco F): attach("tic", "Componente") — monta
// um componente no TIC pelo NÚCLEO da bridge (UMA só defesa: o registo da
// engine decide · o attachable/requires do CompMeta · a recusa honesta)
bool EngineHost::attachComponent(const std::string& ticName,
                                 const std::string& comp, std::string& err) {
    Tic* t = ticByName(ticName, err);
    if (!t) {
        return false;
    }
    if (compAttach_ == nullptr) {
        err = "attach(): a reflexão não está instalada neste hospedeiro";
        return false;
    }
    return (*compAttach_)(ticName, comp, err);
}

bool EngineHost::ticExists(const std::string& ticName) {
    const vv::Handle h = scene_.find(ticName);
    return h.valid() && scene_.get(h) != nullptr;
}

// ---------------------------------------------------------------------------
// comandos do TIC anfitrião
// ---------------------------------------------------------------------------
void EngineHost::moveTic(f32 dx, f32 dy, f32 dz) {
    Tic* t = hostTic();
    if (!t) {
        return;
    }
    if (Transform3D* tr = t->getComponent<Transform3D>()) {
        tr->pos.x += dx;
        tr->pos.y += dy;
        tr->pos.z += dz;
        tr->updateWorld();
    }
}

void EngineHost::explodeTic(bool hide) {
    Tic* t = hostTic();
    if (!t) {
        return;
    }
    // et=desaparecer / er=aparecer — VISIBILIDADE (0.7.0: invisível ≠
    // inativo; a lógica/scripts continuam — o .er pode voltar a mostrar)
    t->visible = !hide;
}

bool EngineHost::importAnim(const std::string& name, std::string& err) {
    Tic* t = hostTic();
    if (!t) {
        err = "TIC anfitrião não existe";
        return false;
    }
    AnimationPlayer* ap = t->getComponent<AnimationPlayer>();
    if (!ap) {
        err = "Import.Animation: o TIC '" + t->name +
              "' não tem AnimationPlayer";
        return false;
    }
    // procura o clip pelo NOME (0.8.0: lista nomeada; clips[0] é o "edit")
    for (size_t i = 0; i < ap->clips.size(); ++i) {
        if (ap->clips[i].name == name) {
            ap->activeClip = static_cast<i32>(i);
            ap->time = 0.0f;      // nasce a tocar do início
            ap->playing = true;   // avança no Play (AnimationSystem)
            return true;
        }
    }
    err = "Import.Animation: animação '" + name + "' não encontrada";
    return false;
}

// 0.11-S (FASE 3): stop() — o par do play()/Import.Animation: PARA a
// animação do anfitrião (playing=false + tempo a 0 + blend cancelado — o
// próximo play() nasce do início; o crossfade a meio morre com o stop,
// senão a pose continuava a migrar depois de "parado")
bool EngineHost::stopAnim(std::string& err) {
    Tic* t = hostTic();
    if (!t) {
        err = "TIC anfitrião não existe";
        return false;
    }
    AnimationPlayer* ap = t->getComponent<AnimationPlayer>();
    if (!ap) {
        err = "stop(): o TIC '" + t->name + "' não tem AnimationPlayer";
        return false;
    }
    ap->playing = false;
    ap->time = 0.0f;
    ap->stopBlend();
    return true;
}

// 0.11-S (FASE 3): blend("nome", seg) — o CROSSFADE do player (o peso
// anima 0→1 em seg segundos; ao completar o clip de destino é o ATIVO com
// o tempo contínuo — a pose não salta). seg ≤ 0 → 0.3 s (o default do
// crossfade da 0.8.3).
bool EngineHost::blendAnim(const std::string& clip, f32 seconds,
                           std::string& err) {
    Tic* t = hostTic();
    if (!t) {
        err = "TIC anfitrião não existe";
        return false;
    }
    AnimationPlayer* ap = t->getComponent<AnimationPlayer>();
    if (!ap) {
        err = "blend(): o TIC '" + t->name + "' não tem AnimationPlayer";
        return false;
    }
    for (size_t i = 0; i < ap->clips.size(); ++i) {
        if (ap->clips[i].name == clip) {
            if (static_cast<i32>(i) == ap->activeClip) {
                err = "blend(): o clip '" + clip + "' já é o ativo";
                return false;
            }
            ap->crossfade(static_cast<i32>(i),
                          seconds > 0.0f ? seconds : 0.3f);
            return true;
        }
    }
    err = "blend(): animação '" + clip + "' não encontrada";
    return false;
}

// 0.12-U (3.9b): spawn(tipo, x, y, z) → TIC — CRIA na cena REAL: o tipo
// é da lista VIVA (0.8.10: esfera e box — o primFromName do render é
// defesa de LOAD; aqui o script tem de ser HONESTO e o erro ENSINA os
// tipos); nasce ACTIVE (Scene::create) + VISIBLE (o default do Tic) com
// Transform3D na pos + MeshRenderer com a primitiva (o mesmo corpo do
// preset Mesh do core/Presets.cpp) e NOME ÚNICO (a convenção base.001)
bool EngineHost::spawnTic(const std::string& tipo, f32 x, f32 y, f32 z,
                          std::string& outName, std::string& err) {
    vv::PrimKind kind;
    if (tipo == "esfera") {
        kind = vv::PrimKind::Sphere;
    } else if (tipo == "box") {
        kind = vv::PrimKind::Box;
    } else {
        err = "spawn: o tipo '" + tipo +
              "' não existe (tipos: esfera box)";
        return false;
    }
    const vv::Handle h = scene_.create(uniqueSpawnName(scene_, tipo));
    vv::Tic* t = scene_.get(h);
    if (!t) {
        err = "spawn: a cena recusou o TIC novo";
        return false;
    }
    if (Transform3D* tr = t->addComponent<Transform3D>()) {
        tr->pos = Vec3{x, y, z};
        tr->updateWorld();
    }
    if (MeshRenderer* mr = t->addComponent<MeshRenderer>()) {
        mr->primOn = true;
        mr->prim = vv::primDefaults(kind);
    }
    outName = t->name;
    return true;
}

// 0.12-X: o delta do arrasto de olhar (camdrag) — delega no hook que o
// main alimenta; sem hook (hospedeiro sem input) devolve false e o
// camdrag ignora (o script não morre — o padrão do stopAnim/spawnTic)
bool EngineHost::lookDelta(f32& dx, f32& dy) {
    return lookDelta_ && *lookDelta_ ? (*lookDelta_)(dx, dy) : false;
}

f32 EngineHost::windForce(f32 x, f32 y, f32 z, bool hasPoint,
                         std::string& err) {
    // 1.2.8 (ADR-011): a FONTE ÚNICA do campo — o 1.º WindTIC ATIVO (o
    // MESMO critério das partículas e da física) + o RELÓGIO da física
    // (o hook do main: g_physics.windTime — um vento só). Sem vento na
    // cena: 0 (o silêncio da F1 — NÃO é erro).
    const auto& ws = scene_.components().winds();
    const vv::WindTIC* w = nullptr;
    for (u32 i = 0; i < ws.size(); ++i) {
        const vv::Tic* t = scene_.get(ws.owner(i));
        if (t && t->active && ws.at(i).active) {
            w = &ws.at(i);
            break;
        }
    }
    if (!w) {
        return 0.0f;
    }
    vv::Vec3 pos{x, y, z};
    if (!hasPoint) {
        // sem argumentos: a posição do TIC DONO do script (o prego dele)
        vv::Tic* t = hostTic();
        if (!t) {
            err = "windForce(): o TIC dono não existe";
            return 0.0f;
        }
        const vv::Transform3D* tr =
            scene_.components().transforms().find(t->handle);
        if (!tr) {
            err = "windForce(): o TIC dono não tem Transform";
            return 0.0f;
        }
        pos = vv::Vec3{tr->world.m[12], tr->world.m[13], tr->world.m[14]};
    }
    const f32 t = windClock_ ? (*windClock_)() : 0.0f;
    const vv::Vec3 v = vv::windAt(*w, pos, t);
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

f32 EngineHost::aguaAltura(f32 x, f32 z, bool hasPoint,
                           std::string& err) {
    // 1.2.9 (ADR-006): a FONTE ÚNICA da água — o 1.º WaterComp ATIVO com
    // Transform (o MESMO critério da física e do drawTics) + a MESMA
    // waveHeightAt do VS (física e visual nunca divergem) + o RELÓGIO da
    // física (o hook do main: g_physics.windTime). A direção do vento é
    // a do 1.º WindTIC ativo (a onda VIAJA nela — o padrão uWind×t).
    // Sem água na cena: 0 (o silêncio — NÃO é erro).
    const auto& was = scene_.components().waters();
    const vv::WaterComp* wc = nullptr;
    const vv::Transform3D* wtr = nullptr;
    for (u32 i = 0; i < was.size(); ++i) {
        const vv::Tic* t = scene_.get(was.owner(i));
        if (!t || !t->active || !t->visible || !was.at(i).active) {
            continue;
        }
        const vv::Transform3D* tr =
            scene_.components().transforms().find(was.owner(i));
        if (!tr) {
            continue;
        }
        wc = &was.at(i);
        wtr = tr;
        break;
    }
    if (!wc || !wtr) {
        return 0.0f;
    }
    vv::Vec2 pos{x, z};
    if (!hasPoint) {
        // sem argumentos: a posição do TIC DONO do script (o prego dele)
        vv::Tic* t = hostTic();
        if (!t) {
            err = "aguaAltura(): o TIC dono não existe";
            return 0.0f;
        }
        const vv::Transform3D* tr =
            scene_.components().transforms().find(t->handle);
        if (!tr) {
            err = "aguaAltura(): o TIC dono não tem Transform";
            return 0.0f;
        }
        pos = vv::Vec2{tr->world.m[12], tr->world.m[14]};
    }
    const f32 t = windClock_ ? (*windClock_)() : 0.0f;
    // o vento do MESMO relógio (a direção de viagem da onda)
    f32 windDir[3] = {1.0f, 0.0f, 0.0f};
    const auto& ws = scene_.components().winds();
    for (u32 i = 0; i < ws.size(); ++i) {
        const vv::Tic* wt = scene_.get(ws.owner(i));
        if (wt && wt->active && ws.at(i).active) {
            windDir[0] = ws.at(i).windDirection[0];
            windDir[1] = ws.at(i).windDirection[1];
            windDir[2] = ws.at(i).windDirection[2];
            break;
        }
    }
    return vv::agua::surfaceAt(*wc, wtr->world.m[13], pos.x, pos.y, t,
                               windDir);
}

bool EngineHost::transitionTo(const std::string& fromName,
                              const std::string& toName, std::string& err) {
    // a cena nomeada tem de ser a ATUAL (decisão 🔶: nomedacena = origem)
    const std::string cur = currentSceneName();
    if (fromName != cur) {
        err = "'" + fromName + ".transition.for': '" + fromName +
              "' não é a cena atual (" + (cur.empty() ? "?" : cur) + ")";
        return false;
    }
    if (!transition_ || !*transition_) {
        err = "transições indisponíveis aqui";
        return false;
    }
    return (*transition_)(fromName, toName, err);
}

std::string EngineHost::currentSceneName() {
    return sceneName_ && *sceneName_ ? (*sceneName_)() : std::string();
}

bool EngineHost::search(const std::string& target,
                        const std::vector<std::string>& chain, Value& out,
                        std::string& err) {
    // v0: Search.alvo.propriedade == leitura RTTI (a forma "função" —
    // Search.alvo.função — resolve no mesmo registo; funções RTTI chegam
    // com a 0.9.3, pelo que um nome desconhecido dá erro que menciona
    // propriedades E funções)
    if (!getProp(target, chain, out, err)) {
        err = "Search: " + err + " (propriedades registadas: pos rot " +
              "escala name visible active — funções RTTI chegam na 0.9.3)";
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// 1.2.5 (ADR-003 · FASE 1): destroy/som — o gameplay chega à linguagem
// ---------------------------------------------------------------------------

// destroy(alvo) — o SOFT-DESTROY: o TIC DESATIVA pela API da Scene
// (`deactivate` — a Scene é dona da contagem; o handle e os componentes
// ficam para o PlaySnapshot::revive ao SAIR do Play). As iterações do tick
// (forEachActive/runs_) não são partidas (nenhuma mutação estrutural) e o
// undo do editor não é contornado. O destroy REAL estrutural fica para
// fase futura (ADR-003).
bool EngineHost::destroyTic(const std::string& ticName, std::string& err) {
    const vv::Handle h = scene_.find(ticName);   // só vê ATIVOS: 2.º destroy = "não existe"
    if (!h.valid()) {
        err = "TIC '" + ticName + "' não existe";
        return false;
    }
    Tic* t = scene_.deactivate(h);
    if (!t) {
        err = "TIC '" + ticName + "' não existe";
        return false;
    }
    t->visible = false;
    return true;
}

// playSound(clip, loop, volume) — o hook do main resolve o clip (cache
// .gi) e cria a voz; a voz fica AGARRADA à run (o VoniSystem para-a quando
// a run morre — o vetor voices_ É da run).
bool EngineHost::playSound(const std::string& clipPath, bool loop,
                           f32 volume, i32& voiceId, std::string& err) {
    voiceId = -1;
    if (!audioPlay_) {
        err = "playSound(): áudio indisponível aqui";
        return false;
    }
    if (!(*audioPlay_)(clipPath, loop, volume, voiceId, err)) {
        return false;
    }
    if (voices_ && voiceId >= 0) {
        voices_->push_back(voiceId);
    }
    return true;
}

// 1.2.11 — o playSound COM BARRAMENTO: o gancho do main com o bus a
// mais; sem gancho novo (build antiga) DELEGA no playSound (o default
// do barramento é Efeitos — o host que não conhece buses toca IGUAL).
bool EngineHost::playSoundBus(const std::string& clipPath, bool loop,
                              f32 volume, const std::string& bus,
                              i32& voiceId, std::string& err) {
    // o teste é da FUNÇÃO (não do ponteiro): o VoniSystem passa &hook SEMPRE
    // — um hook não-instalado é std::function VAZIA e chamar-lhe é
    // bad_function_call (apanhado no local pela suite 1.2.11)
    if (audioPlayBus_ && *audioPlayBus_) {
        voiceId = -1;
        if (!(*audioPlayBus_)(clipPath, loop, volume, bus, voiceId, err)) {
            return false;
        }
        if (voices_ && voiceId >= 0) {
            voices_->push_back(voiceId);
        }
        return true;
    }
    if (bus.empty() || bus == "efeitos") {
        return playSound(clipPath, loop, volume, voiceId, err);
    }
    voiceId = -1;
    err = "playSound(): o barramento '" + bus +
          "' não existe (efeitos | musica | interface)";
    return false;
}

// 1.2.11 — uiPressed(alvo?): o anel de presses do main; a leitura
// CONSOME (o MESMO contrato 1× do collisionEvent).
bool EngineHost::pressedEvent(const std::string& alvo, bool& out,
                              std::string& outName, std::string& err) {
    out = false;
    outName.clear();
    // idem: o teste é da FUNÇÃO (o ponteiro existe sempre)
    if (!(pressed_ && *pressed_)) {
        err = "uiPressed(): indisponível neste hospedeiro";
        return false;
    }
    return (*pressed_)(alvo, out, outName, err);
}

// 1.2.12 (ADR-008 · FASE 5) — os DIÁLOGOS: o runtime do painel vive no
// main (a FONTE ÚNICA); a V.ONI pede por aqui (o MESMO padrão do pressed_)
bool EngineHost::openDialog(const std::string& ticName, std::string& err) {
    if (!(dialogOpen_ && *dialogOpen_)) {
        err = "dialog(): diálogos indisponíveis neste hospedeiro";
        return false;
    }
    return (*dialogOpen_)(ticName, err);
}

bool EngineHost::closeDialog(std::string& err) {
    if (!(dialogClose_ && *dialogClose_)) {
        err = "dialogClose(): diálogos indisponíveis neste hospedeiro";
        return false;
    }
    return (*dialogClose_)(err);
}

bool EngineHost::dialogActive(std::string& outName) {
    outName.clear();
    if (!(dialogState_ && *dialogState_)) {
        return false;   // sem hook = sem diálogo (o silêncio, NÃO é erro)
    }
    return (*dialogState_)(outName);
}

// stopSound() — para TODAS as vozes desta run (o comando do script).
bool EngineHost::stopSounds(std::string& err) {
    if (!voices_ || voices_->empty()) {
        return true;   // nada tocando por esta run — não é erro
    }
    if (!audioStop_) {
        err = "playSound(): áudio indisponível aqui";
        return false;
    }
    for (const i32 id : *voices_) {
        (*audioStop_)(id);
    }
    voices_->clear();
    return true;
}

// ---------------------------------------------------------------------------
// 1.2.6 (ADR-001 P3): os eventos de colisão do TIC dono — hit()/entered()/
// exited(). O PhysicsSystem escreveu no BodyComp; a leitura CONSOME (1×).
// ---------------------------------------------------------------------------
bool EngineHost::collisionEvent(u8 kind, const std::string& alvo, bool& out,
                                std::string& err) {
    out = false;
    Tic* t = hostTic();
    if (!t) {
        err = "hit(): o TIC dono do script não existe (foi destruído?)";
        return false;
    }
    BodyComp* bc = t->getComponent<BodyComp>();
    if (!bc) {
        // sem corpo não há eventos — NÃO é erro (um TIC sem física não
        // colide; o script vê false e segue)
        return true;
    }
    const std::string* name = nullptr;
    bool* pending = nullptr;
    if (kind == 0) {
        name = &bc->lastHitName;
        pending = &bc->hitPending;
    } else if (kind == 1) {
        name = &bc->lastEnterName;
        pending = &bc->enterPending;
    } else {
        name = &bc->lastExitName;
        pending = &bc->exitPending;
    }
    if (!*pending) {
        return true;   // sem evento novo (out fica false)
    }
    if (!alvo.empty() && *name != alvo) {
        // o pendente é de OUTRO TIC — o filtro não casou; NÃO consome (um
        // hit() sem filtro a seguir ainda o vê)
        return true;
    }
    *pending = false;   // CONSOME (a leitura é 1×)
    out = true;
    return true;
}

// ---------------------------------------------------------------------------
// 1.2.6 (ADR-001 P3): raycast — o TIC SÓLIDO mais próximo ao longo do raio.
// Deriva IGUAL à física (PhysicsSystem::deriveBody/shapeBody — uma fonte);
// os colliders passam pelo `mask` (legacy bodies = todas as camadas); os
// TRIGGERS nunca respondem ao raio (são volumétricos de eventos).
// ---------------------------------------------------------------------------
std::string EngineHost::raycast(f32 ox, f32 oy, f32 oz, f32 dx, f32 dy,
                                f32 dz, f32 dist, u8 mask, std::string& err) {
    const Vec3 o{ox, oy, oz};
    Vec3 d{dx, dy, dz};
    const f32 len = length(d);
    if (len < 1e-9f) {
        err = "raycast: a direção é nula";
        return "";
    }
    d = d * (1.0f / len);
    const Vec3 end = o + d * dist;
    vv::ComponentStore& store = scene_.components();
    std::string best;
    f32 bestAlong = dist + 1.0f;

    // dist do segmento (o→end) à forma + o ponto mais próximo do raio
    auto consider = [&](const vv::phys::WorldBody& w, const Tic* t) {
        if (!t) {
            return;
        }
        f32 segDist = 1e30f;
        Vec3 ps = o;
        if (w.kind == 1) {
            Vec3 pb;
            vv::phys::segBoxClosest(vv::phys::Segment{o, end}, w.center, w.he,
                                    w.rot, ps, pb);
            segDist = length(ps - pb);
        } else if (w.kind == 0) {
            ps = closestPointOnSegment(o, end, w.center);
            segDist = length(ps - w.center);
        } else {
            Vec3 p2;
            vv::phys::segSegClosest(vv::phys::Segment{o, end},
                                    vv::phys::Segment{w.segA, w.segB}, ps, p2);
            segDist = length(ps - p2);
        }
        const f32 touch = w.kind == 1 ? 0.0f : w.r;
        if (segDist <= touch + 1e-4f) {
            const f32 along = length(ps - o);
            if (along < bestAlong) {
                bestAlong = along;
                best = t->name;
            }
        }
    };

    // os corpos da cena (com Collider, o Collider manda — como na física)
    auto& bs = store.bodies();
    for (u32 i = 0; i < bs.size(); ++i) {
        const vv::Handle oh = bs.owner(i);
        Tic* t = scene_.get(oh);
        vv::Transform3D* tr = store.transforms().find(oh);
        if (!t || !t->active || !tr) {
            continue;
        }
        if (const vv::ColliderComp* col = store.colliders().find(oh)) {
            for (const vv::ColliderComp::Shape& sh : col->shapes) {
                if (sh.trigger || (sh.mask & mask) == 0) {
                    continue;
                }
                consider(vv::phys::PhysicsSystem::shapeBody(
                             sh, *tr, oh, vv::BodyType::Static, 0.0f),
                         t);
            }
            continue;
        }
        consider(vv::phys::PhysicsSystem::deriveBody(bs.at(i), *tr, oh), t);
    }
    // os colisores de TICs SÓ com Collider
    auto& cs = store.colliders();
    for (u32 i = 0; i < cs.size(); ++i) {
        const vv::Handle oh = cs.owner(i);
        if (store.bodies().find(oh)) {
            continue;   // já tratado no ciclo de cima
        }
        Tic* t = scene_.get(oh);
        vv::Transform3D* tr = store.transforms().find(oh);
        if (!t || !t->active || !tr) {
            continue;
        }
        for (const vv::ColliderComp::Shape& sh : cs.at(i).shapes) {
            if (sh.trigger || (sh.mask & mask) == 0) {
                continue;
            }
            consider(vv::phys::PhysicsSystem::shapeBody(
                         sh, *tr, oh, vv::BodyType::Static, 0.0f),
                     t);
        }
    }
    return best;
}

// ---------------------------------------------------------------------------
// 1.3.3 (a linha TPS — AUDITORIA-TPS §3): O BRAÇO DA CÂMARA — o sweep de
// esfera do camcol. O MESMO iterador do raycast (uma fonte: corpos com
// Collider mandam no Collider; os outros derivam o body; triggers FORA
// — o braço não encurta contra um gatilho). Cápsulas-alvo usam MARCHA de
// 16 + bisseção 8 (determinístico — não existe sweep esfera↔cápsula
// fechado na Shapes.h de hoje; documentado no relatório).
// ---------------------------------------------------------------------------
bool EngineHost::camSweep(f32 ox, f32 oy, f32 oz, f32 dx, f32 dy, f32 dz,
                          f32 dist, f32 raio, f32& outDist,
                          std::string& err) {
    outDist = dist;
    if (raio <= 0.0f) {
        return true;   // braço LIVRE (a defesa — o tyker nem chama)
    }
    const Vec3 o{ox, oy, oz};
    Vec3 d{dx, dy, dz};
    const f32 len = length(d);
    if (len < 1e-9f) {
        err = "camcol: o braço é nulo (a câmara está no pivô)";
        return false;
    }
    d = d * (1.0f / len);
    const f32 distF = dist > 0.0f ? dist : 0.0f;
    vv::ComponentStore& store = scene_.components();
    f32 bestToi = 2.0f;   // fração do delta do 1.º contacto (2 = livre)

    // o sweep contra UMA forma; devolve a fração do braço onde a esfera
    // toca (1 = não toca; 0 = já nascia em cima)
    auto armToi = [&](const vv::phys::WorldBody& w) -> f32 {
        if (w.kind == 1) {   // caixa (a OBB geral — AABB = rotação identidade)
            const vv::phys::Sphere mover{o, raio};
            const vv::phys::SweepResult r =
                vv::phys::sweep(mover, d * distF,
                                vv::phys::OBB{w.center, w.he, w.rot});
            return r.hit ? r.toi : 1.0f;
        }
        if (w.kind == 0) {   // esfera-alvo (expandida pelo raio do braço)
            const vv::phys::SweepResult r = vv::phys::sweepSegSphere(
                vv::phys::Segment{o, o}, raio, d * distF, w.center, w.r);
            return r.hit ? r.toi : 1.0f;
        }
        // cápsula-alvo: MARCHA 16 + BISSEÇÃO 8 sobre a distância ao eixo
        // (determinístico; o documento do limite está no comentário acima)
        const f32 alvoR = w.r + raio;
        auto distDaCapsula = [&](f32 t) -> f32 {
            const Vec3 p = o + d * (distF * t);
            const Vec3 pc = vv::phys::closestPointOnSegment(
                w.segA, w.segB, p);
            return vv::length(p - pc) - alvoR;
        };
        if (distDaCapsula(0.0f) <= 0.0f) {
            return 0.0f;   // o pivô já nasceu em cima da cápsula
        }
        f32 prev = 0.0f;
        for (int i = 1; i <= 16; ++i) {
            const f32 t = (f32)i / 16.0f;
            if (distDaCapsula(t) <= 0.0f) {
                f32 lo = prev, hi = t;
                for (int b = 0; b < 8; ++b) {
                    const f32 m = (lo + hi) * 0.5f;
                    if (distDaCapsula(m) <= 0.0f) {
                        hi = m;
                    } else {
                        lo = m;
                    }
                }
                return hi;
            }
            prev = t;
        }
        return 1.0f;
    };

    auto consider = [&](const vv::phys::WorldBody& w) {
        const f32 toi = armToi(w);
        if (toi < bestToi) {
            bestToi = toi;
        }
    };

    // os corpos da cena (com Collider, o Collider manda — como no raycast)
    auto& bs = store.bodies();
    for (u32 i = 0; i < bs.size(); ++i) {
        const vv::Handle oh = bs.owner(i);
        Tic* t = scene_.get(oh);
        vv::Transform3D* tr = store.transforms().find(oh);
        if (!t || !t->active || !tr) {
            continue;
        }
        if (const vv::ColliderComp* col = store.colliders().find(oh)) {
            for (const vv::ColliderComp::Shape& sh : col->shapes) {
                if (sh.trigger) {
                    continue;   // gatilhos não encurtam o braço
                }
                consider(vv::phys::PhysicsSystem::shapeBody(
                    sh, *tr, oh, vv::BodyType::Static, 0.0f));
            }
            continue;
        }
        consider(vv::phys::PhysicsSystem::deriveBody(bs.at(i), *tr, oh));
    }
    // os colisores de TICs SÓ com Collider
    auto& cs = store.colliders();
    for (u32 i = 0; i < cs.size(); ++i) {
        const vv::Handle oh = cs.owner(i);
        if (store.bodies().find(oh)) {
            continue;   // já tratado no ciclo de cima
        }
        Tic* t = scene_.get(oh);
        vv::Transform3D* tr = store.transforms().find(oh);
        if (!t || !t->active || !tr) {
            continue;
        }
        for (const vv::ColliderComp::Shape& sh : cs.at(i).shapes) {
            if (sh.trigger) {
                continue;
            }
            consider(vv::phys::PhysicsSystem::shapeBody(
                sh, *tr, oh, vv::BodyType::Static, 0.0f));
        }
    }
    if (bestToi <= 1.0f) {
        // o encurtamento conservador: uma folga de 5% do braço (a câmara
        // fica RENTÊ — nunca DENTRO — e sai suavemente depois)
        f32 f = bestToi - 0.05f;
        if (f < 0.0f) {
            f = 0.0f;
        }
        outDist = distF * f;
    }
    return true;
}

// 1.3.3 — inputAction(nome): o estado held da ação nos TouchControls
// ATIVOS da cena (jump/acao2 — a MESMA fonte da física; sem controlos =
// false, o silêncio de sempre — não é erro).
bool EngineHost::inputAction(const std::string& name, bool& held) {
    held = false;
    auto& tcs = scene_.components().touchControls();
    for (u32 i = 0; i < tcs.size(); ++i) {
        Tic* t = scene_.get(tcs.owner(i));
        if (!t || !t->active) {
            continue;
        }
        if (tcs.at(i).action(name.c_str())) {
            held = true;
            return true;
        }
    }
    return true;
}

// 1.3.3 — getCamFov/setCamFov: o FOV do TIC CÂMARA (o mira interpola-o;
// a escrita passa pela defesa 1..170 da CameraComp — o MESMO limite do
// Inspector).
bool EngineHost::getCamFov(const std::string& ticName, f32& fov,
                            std::string& err) {
    Tic* t = ticByName(ticName, err);
    if (!t) {
        return false;
    }
    const vv::CameraComp* cam =
        scene_.components().cameras().find(t->handle);
    if (!cam) {
        err = "mira: o TIC '" + ticName + "' não é uma câmara (não tem "
              "CameraComp — cria-o pelo preset Câmara)";
        return false;
    }
    fov = cam->fovY;
    return true;
}

bool EngineHost::setCamFov(const std::string& ticName, f32 fov,
                           std::string& err) {
    Tic* t = ticByName(ticName, err);
    if (!t) {
        return false;
    }
    vv::CameraComp* cam = scene_.components().cameras().find(t->handle);
    if (!cam) {
        err = "mira: o TIC '" + ticName + "' não é uma câmara (não tem "
              "CameraComp — cria-o pelo preset Câmara)";
        return false;
    }
    if (fov < vv::CameraComp::kMinFov || fov > vv::CameraComp::kMaxFov) {
        err = "mira: o FOV é 1..170 graus (o MESMO limite da câmara)";
        return false;
    }
    cam->fovY = fov;
    return true;
}

// ---------------------------------------------------------------------------
// 1.3.4 (a linha TPS — AUDITORIA-TPS §10): O RAYCAST MELHORADO — devolve
// PONTO, NORMAL e DISTÂNCIA e VÊ O HEIGHTFIELD do terreno. O MESMO
// iterador do raycast de 1.2.6 (corpos+colisores, triggers FORA) + os
// TERRENOS ativos/visíveis; o mais PRÓXIMO ganha. Esferas/caixas são
// EXATOS (a quadrática do raio↔esfera e o slab local do OBB); cápsulas e
// o heightfield por MARCHA 16 + BISSEÇÃO 8 (determinístico — o MESMO
// molde do camSweep da 1.3.3). O raycast() de 1.2.6 fica como está.
// ---------------------------------------------------------------------------
bool EngineHost::rayHit(f32 ox, f32 oy, f32 oz, f32 dx, f32 dy, f32 dz,
                         f32 dist, u8 mask, f32& outPx, f32& outPy, f32& outPz,
                         f32& outNx, f32& outNy, f32& outNz, f32& outDist,
                         std::string& outName, std::string& err) {
    outName.clear();
    outPx = outPy = outPz = 0.0f;
    outNx = outNy = outNz = 0.0f;
    outDist = -1.0f;
    const Vec3 o{ox, oy, oz};
    Vec3 d{dx, dy, dz};
    const f32 len = length(d);
    if (len < 1e-9f) {
        err = "rayPonto: a direção é nula";
        return true;   // sem acerto (dist −1) — o contrato do −1
    }
    d = d * (1.0f / len);
    if (dist <= 0.0f) {
        err = "rayPonto: a distância tem de ser > 0";
        return true;
    }
    vv::ComponentStore& store = scene_.components();
    f32 bestDist = dist + 1.0f;   // o acerto mais próximo (dentro do alcance)

    // acumula O acerto (ponto/normal/dist/nome) se for o mais próximo
    auto aceita = [&](f32 t, const Vec3& p, const Vec3& n, const Tic* t2) {
        if (t >= 0.0f && t <= dist && t < bestDist && t2) {
            bestDist = t;
            outDist = t;
            outPx = p.x;
            outPy = p.y;
            outPz = p.z;
            outNx = n.x;
            outNy = n.y;
            outNz = n.z;
            outName = t2->name;
        }
    };

    // UMA forma-alvo: o t do 1.º contacto (e o ponto/normal do contacto)
    auto contraForma = [&](const vv::phys::WorldBody& w, const Tic* t2) {
        if (w.kind == 0) {   // esfera-alvo: a quadrática EXATA do raio
            const Vec3 oc = o - w.center;
            const f32 b = oc.x * d.x + oc.y * d.y + oc.z * d.z;
            const f32 c = oc.x * oc.x + oc.y * oc.y + oc.z * oc.z - w.r * w.r;
            const f32 disc = b * b - c;
            if (disc < 0.0f) {
                return;
            }
            const f32 sq = std::sqrt(disc);
            f32 t = -b - sq;
            if (t < 0.0f) {
                t = -b + sq;   // já dentro: o 1.º à frente
            }
            if (t < 0.0f || t > dist) {
                return;
            }
            const Vec3 p = o + d * t;
            const Vec3 n = w.r > 1e-6f ? (p - w.center) * (1.0f / w.r)
                                       : Vec3{0.0f, 1.0f, 0.0f};
            aceita(t, p, n, t2);
            return;
        }
        if (w.kind == 1) {   // caixa (OBB): o SLAB no espaço local da caixa
            const vv::phys::OBB box{w.center, w.he, w.rot};
            const Vec3 lo = vv::phys::obbToLocal(box, o);
            const Vec3 ld = vv::phys::obbToLocal(box, o + d) - lo;
            f32 tEnter = 0.0f;
            f32 tExit = 1e30f;
            int eixo = -1;   // o eixo do slab que fechou a entrada
            const f32 loA[3] = {lo.x, lo.y, lo.z};
            const f32 ldA[3] = {ld.x, ld.y, ld.z};
            const f32 heA[3] = {w.he.x, w.he.y, w.he.z};
            for (int i = 0; i < 3; ++i) {
                if (std::fabs(ldA[i]) < 1e-8f) {
                    if (std::fabs(loA[i]) > heA[i]) {
                        return;   // paralelo e fora
                    }
                    continue;
                }
                f32 t0 = (-heA[i] - loA[i]) / ldA[i];
                f32 t1 = (heA[i] - loA[i]) / ldA[i];
                if (t0 > t1) {
                    const f32 tmp = t0;
                    t0 = t1;
                    t1 = tmp;
                }
                if (t0 > tEnter) {
                    tEnter = t0;
                    eixo = i;
                }
                if (t1 < tExit) {
                    tExit = t1;
                }
                if (tEnter > tExit) {
                    return;
                }
            }
            // tEnter em fração do delta ld (o comprimento local ~ mundo
            // com rotação RÍGIDA: |ld| == |d|) — o t de mundo é igual
            const f32 ldLen = length(ld);
            if (ldLen < 1e-9f) {
                return;
            }
            const f32 t = tEnter * ldLen;
            if (t < 0.0f || t > dist || t > bestDist) {
                return;
            }
            // a NORMAL: o eixo do slab de entrada, sinal contra o raio
            Vec3 nl{0.0f, 0.0f, 0.0f};
            f32 sgn = 0.0f;
            if (eixo >= 0) {
                sgn = ldA[eixo] > 0.0f ? -1.0f : 1.0f;
                (&nl.x)[eixo] = sgn;
                nl = box.rot.rotate(nl);
            }
            const Vec3 p = o + d * t;
            aceita(t, p, eixo >= 0 ? nl : Vec3{0.0f, 1.0f, 0.0f}, t2);
            return;
        }
        // cápsula-alvo: MARCHA 16 + BISSEÇÃO 8 (determinístico — o molde
        // do camSweep; a normal sai do ponto mais próximo do eixo)
        auto distDaCapsula = [&](f32 t) -> f32 {
            const Vec3 p = o + d * t;
            const Vec3 pc = vv::phys::closestPointOnSegment(w.segA, w.segB, p);
            return vv::length(p - pc) - w.r;
        };
        if (distDaCapsula(0.0f) <= 0.0f) {
            const Vec3 p = o;
            const Vec3 pc = vv::phys::closestPointOnSegment(w.segA, w.segB, p);
            Vec3 n = p - pc;
            const f32 nl2 = length(n);
            n = nl2 > 1e-6f ? n * (1.0f / nl2) : Vec3{0.0f, 1.0f, 0.0f};
            aceita(0.0f, p, n, t2);
            return;
        }
        f32 prev = 0.0f;
        for (int i = 1; i <= 16; ++i) {
            const f32 t = dist * (f32)i / 16.0f;
            if (distDaCapsula(t) <= 0.0f) {
                f32 lo2 = prev, hi2 = t;
                for (int b = 0; b < 8; ++b) {
                    const f32 m = (lo2 + hi2) * 0.5f;
                    if (distDaCapsula(m) <= 0.0f) {
                        hi2 = m;
                    } else {
                        lo2 = m;
                    }
                }
                const Vec3 p = o + d * hi2;
                const Vec3 pc =
                    vv::phys::closestPointOnSegment(w.segA, w.segB, p);
                Vec3 n = p - pc;
                const f32 nl2 = length(n);
                n = nl2 > 1e-6f ? n * (1.0f / nl2) : Vec3{0.0f, 1.0f, 0.0f};
                aceita(hi2, p, n, t2);
                return;
            }
            prev = t;
        }
    };

    // os corpos da cena (com Collider, o Collider manda — como no raycast)
    auto& bs = store.bodies();
    for (u32 i = 0; i < bs.size(); ++i) {
        const vv::Handle oh = bs.owner(i);
        Tic* t = scene_.get(oh);
        vv::Transform3D* tr = store.transforms().find(oh);
        if (!t || !t->active || !tr) {
            continue;
        }
        if (const vv::ColliderComp* col = store.colliders().find(oh)) {
            for (const vv::ColliderComp::Shape& sh : col->shapes) {
                if (sh.trigger || (sh.mask & mask) == 0) {
                    continue;
                }
                contraForma(vv::phys::PhysicsSystem::shapeBody(
                               sh, *tr, oh, vv::BodyType::Static, 0.0f),
                           t);
            }
            continue;
        }
        contraForma(vv::phys::PhysicsSystem::deriveBody(bs.at(i), *tr, oh), t);
    }
    // os colisores de TICs SÓ com Collider
    auto& cs = store.colliders();
    for (u32 i = 0; i < cs.size(); ++i) {
        const vv::Handle oh = cs.owner(i);
        if (store.bodies().find(oh)) {
            continue;
        }
        Tic* t = scene_.get(oh);
        vv::Transform3D* tr = store.transforms().find(oh);
        if (!t || !t->active || !tr) {
            continue;
        }
        for (const vv::ColliderComp::Shape& sh : cs.at(i).shapes) {
            if (sh.trigger || (sh.mask & mask) == 0) {
                continue;
            }
            contraForma(vv::phys::PhysicsSystem::shapeBody(
                            sh, *tr, oh, vv::BodyType::Static, 0.0f),
                        t);
        }
    }
    // 1.3.4 — OS TERRENOS: o heightfield em coords de MUNDO (a MESMA
    // fonte do repouso da física — terrainWorldHeight; marcha+bisseção)
    auto& ts = store.terrains();
    for (u32 i = 0; i < ts.size(); ++i) {
        const vv::Handle oh = ts.owner(i);
        Tic* t = scene_.get(oh);
        const vv::TerrainComp& tc = ts.at(i);
        const vv::Transform3D* tr = store.transforms().find(oh);
        if (!t || !t->active || !t->visible || !tc.active || !tr ||
            !tc.gridOk()) {
            continue;
        }
        // o AABB de MUNDO conservador (os 8 cantos locais transformados)
        f32 lmn[3], lmx[3];
        tc.localAABB(lmn, lmx);
        Vec3 wmn{1e30f, 1e30f, 1e30f};
        Vec3 wmx{-1e30f, -1e30f, -1e30f};
        for (int ci = 0; ci < 8; ++ci) {
            const Vec3 corner{ci & 1 ? lmx[0] : lmn[0],
                              ci & 2 ? lmx[1] : lmn[1],
                              ci & 4 ? lmx[2] : lmn[2]};
            const Vec3 wc = tr->pos +
                tr->rot.rotate(Vec3{corner.x * tr->scale.x,
                                    corner.y * tr->scale.y,
                                    corner.z * tr->scale.z});
            wmn.x = wmn.x < wc.x ? wmn.x : wc.x;
            wmn.y = wmn.y < wc.y ? wmn.y : wc.y;
            wmn.z = wmn.z < wc.z ? wmn.z : wc.z;
            wmx.x = wmx.x > wc.x ? wmx.x : wc.x;
            wmx.y = wmx.y > wc.y ? wmx.y : wc.y;
            wmx.z = wmx.z > wc.z ? wmx.z : wc.z;
        }
        // o slab do raio contra o AABB de mundo → a janela de marcha
        f32 tEnter = 0.0f, tExit = dist;
        const f32 oA[3] = {o.x, o.y, o.z};
        const f32 dA[3] = {d.x, d.y, d.z};
        const f32 mnA[3] = {wmn.x, wmn.y, wmn.z};
        const f32 mxA[3] = {wmx.x, wmx.y, wmx.z};
        bool fora = false;
        for (int k = 0; k < 3; ++k) {
            if (std::fabs(dA[k]) < 1e-8f) {
                if (oA[k] < mnA[k] || oA[k] > mxA[k]) {
                    fora = true;
                    break;
                }
                continue;
            }
            f32 t0 = (mnA[k] - oA[k]) / dA[k];
            f32 t1 = (mxA[k] - oA[k]) / dA[k];
            if (t0 > t1) {
                const f32 tmp = t0;
                t0 = t1;
                t1 = tmp;
            }
            if (t0 > tEnter) {
                tEnter = t0;
            }
            if (t1 < tExit) {
                tExit = t1;
            }
            if (tEnter > tExit) {
                fora = true;
                break;
            }
        }
        if (fora || tExit < 0.0f || tEnter > dist) {
            continue;
        }
        // o olho JÁ por baixo da superfície → acerto imediato (o molde
        // do raycastLocal da escultura)
        const f32 h0 = vv::terrain::terrainWorldHeight(tc, *tr, o.x, o.z);
        if (h0 > -1e29f && o.y <= h0) {
            const Vec3 p = o;
            // a normal do heightfield por diferenças finitas
            const f32 e = 0.25f;
            const f32 hx = vv::terrain::terrainWorldHeight(tc, *tr, o.x + e, o.z);
            const f32 hz = vv::terrain::terrainWorldHeight(tc, *tr, o.x, o.z + e);
            Vec3 n{0.0f, 1.0f, 0.0f};
            if (hx > -1e29f && hz > -1e29f) {
                const Vec3 g{-(hx - h0) / e, 1.0f, -(hz - h0) / e};
                const f32 gl = length(g);
                n = gl > 1e-9f ? g * (1.0f / gl) : n;
            }
            aceita(0.0f, p, n, t);
            continue;
        }
        // a MARCHA (passo = meio do passo da grelha em mundo, chão 0,1)
        // + BISSEÇÃO 8 — a fonte da altura é a MESMA da física
        const f32 passo = std::max(
            tc.step() * (std::fabs(tr->scale.x) + std::fabs(tr->scale.z)) *
                0.5f,
            0.1f);
        f32 prev = tEnter < 0.0f ? 0.0f : tEnter;
        const f32 tFim = tExit + passo * 2.0f;
        for (f32 tt = prev + passo; tt <= tFim; tt += passo) {
            const Vec3 p = o + d * tt;
            const f32 h = vv::terrain::terrainWorldHeight(tc, *tr, p.x, p.z);
            if (h < -1e29f) {
                prev = tt;   // fora da pegada — continua
                continue;
            }
            if (p.y <= h) {
                f32 lo2 = prev, hi2 = tt;
                for (int b = 0; b < 8; ++b) {
                    const f32 m = (lo2 + hi2) * 0.5f;
                    const Vec3 pm = o + d * m;
                    const f32 hm =
                        vv::terrain::terrainWorldHeight(tc, *tr, pm.x, pm.z);
                    if (hm > -1e29f && pm.y <= hm) {
                        hi2 = m;
                    } else {
                        lo2 = m;
                    }
                }
                const Vec3 p2 = o + d * hi2;
                const f32 h2 = vv::terrain::terrainWorldHeight(tc, *tr, p2.x, p2.z);
                // a normal por diferenças finitas da superfície
                const f32 e = std::max(passo * 0.5f, 0.05f);
                const f32 hxa =
                    vv::terrain::terrainWorldHeight(tc, *tr, p2.x + e, p2.z);
                const f32 hza =
                    vv::terrain::terrainWorldHeight(tc, *tr, p2.x, p2.z + e);
                Vec3 n{0.0f, 1.0f, 0.0f};
                if (hxa > -1e29f && hza > -1e29f) {
                    const Vec3 g{-(hxa - h2) / e, 1.0f, -(hza - h2) / e};
                    const f32 gl = length(g);
                    n = gl > 1e-9f ? g * (1.0f / gl) : n;
                }
                aceita(hi2, p2, n, t);
                break;
            }
            prev = tt;
        }
    }
    return true;
}

// 1.3.4 — vida/vidaMax: o HP do TIC com HealthComp (sem HealthComp o erro
// ENSINA — o caminho é o attach no Inspector)
bool EngineHost::healthOf(const std::string& ticName, f32& hp, f32& hpMax,
                          std::string& err) {
    Tic* t = ticByName(ticName, err);
    if (!t) {
        return false;
    }
    const vv::HealthComp* hc = scene_.components().healths().find(t->handle);
    if (!hc) {
        err = "vida(): o TIC '" + ticName + "' não tem HealthComp (monta-o "
              "no Inspector — o adicionar componente)";
        return false;
    }
    hp = hc->hp;
    hpMax = hc->hpMax;
    return true;
}

// 1.3.4 — dano(alvo, quantidade): aplica o dano ao HealthComp (clamp ≥ 0;
// morto fica morto — o no-op honesto). A MORTE é do healthPlayStep no main
// (uma só dona de transições — o dano só escreve o número)
bool EngineHost::damageTic(const std::string& ticName, f32 qty,
                           std::string& err) {
    if (qty <= 0.0f || !std::isfinite(qty)) {
        err = "dano: a quantidade tem de ser > 0 (o tiro que CURA não "
              "existe — a fila §15 decide)";
        return false;
    }
    Tic* t = ticByName(ticName, err);
    if (!t) {
        return false;
    }
    vv::HealthComp* hc = scene_.components().healths().find(t->handle);
    if (!hc) {
        err = "dano: o TIC '" + ticName + "' não tem HealthComp (monta-o "
              "no Inspector — o adicionar componente)";
        return false;
    }
    if (hc->dead) {
        return true;   // morto: o tiro cai no cadáver — não é erro
    }
    hc->hp = hc->hp - qty;
    if (hc->hp < 0.0f) {
        hc->hp = 0.0f;   // o healthPlayStep vê o 0 e mata
    }
    return true;
}

// 1.3.4 — morreu(alvo): True UMA vez quando o TIC morreu (a leitura
// CONSOME — o MESMO contrato 1× do hit()/entered(); o filtro opcional é o
// NOME, alvo vazio = o TIC dono do script)
bool EngineHost::deathEvent(const std::string& alvo, bool& out,
                            std::string& err) {
    out = false;
    Tic* t = nullptr;
    if (alvo.empty()) {
        t = hostTic();
        if (!t) {
            err = "morreu(): o TIC dono do script não existe (filtro vazio)";
            return false;
        }
    } else {
        t = ticByName(alvo, err);
        if (!t) {
            return false;
        }
    }
    vv::HealthComp* hc = scene_.components().healths().find(t->handle);
    if (!hc) {
        err = "morreu(): o TIC '" + (alvo.empty() ? t->name : alvo) +
              "' não tem HealthComp (monta-o no Inspector)";
        return false;
    }
    if (!hc->diedPending) {
        return true;   // sem morte nova (out false)
    }
    hc->diedPending = false;   // CONSOME (1×)
    out = true;
    return true;
}

// 1.3.4 — o HUD de jogo: o crosshair/acertou pelo hook do main (as flags
// que o draw de Play lê); sem hook o erro honesto que ensina
bool EngineHost::setCrosshair(bool on, std::string& err) {
    if (!(hud_ && *hud_)) {
        err = "crosshair(): o HUD indisponível neste hospedeiro";
        return false;
    }
    return (*hud_)("crosshair", on, err);
}

bool EngineHost::flashHitMarker(std::string& err) {
    if (!(hud_ && *hud_)) {
        err = "acertou(): o HUD indisponível neste hospedeiro";
        return false;
    }
    return (*hud_)("hitmarker", true, err);
}

void EngineHost::log(const char* line) {
    // o core já acrescentou o prefixo "voni: " (spec §9 🔶)
    vv::elog::info("%s", line);
}

f64 EngineHost::frameDt() { return dt_; }

} // namespace voni
