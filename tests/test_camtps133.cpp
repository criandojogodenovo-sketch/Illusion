// tests/test_camtps133.cpp — 1.3.3 (a linha TPS — AUDITORIA-TPS §3):
// A CÂMARA TPS. Os pins aferram, NO MOTOR REAL (VoniSystem + EngineHost
// sobre Scene, o molde do test_wiring092):
//   1. O CAMCOL encurta o braço contra a parede (a câmara NUNCA entra —
//      o sweep de esfera do physics/Shapes.h via EngineHost::camSweep) e
//      sem parede o braço fica LIVRE (byte a byte o camrig de sempre);
//   2. O OMBRO desloca o rig (pivô + ponto de olhar — a DIREÇÃO de visão
//      fica a de sempre, a câmara só muda de sítio);
//   3. O TREMOR arma na BORDA da ação (acao2 pelo TouchControls REAL da
//      cena — a MESMA fonte da física) e DECAI até zero (determinístico);
//   4. O CAMPITCH abre o clamp de pitch (−20..70 fica o DEFAULT: o
//      camdrag de sempre não muda um grau);
//   5. A MIRA aproxima o FOV e DEVOLVE ao largar (interpolação
//      exponencial, o snap final exato; a recusa honesta ensina);
//   6. O CONTROLO DE OLHAR do TouchControls: LIVRE (mode 0 — sempre), a
//      ZONA (mode 1 — o rect manda), o STICK DIREITO (mode 2 — o círculo
//      manda e o knob clamp ao raio); o lookSens escala o delta;
//   7. A SERIALIZAÇÃO grava SÓ o não-default (o .goni de sempre fica
//      byte a byte) e o round-trip repõe.
// Tudo GL-free (o motor é C++ puro — o MESMO molde do test_charbody131).
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include "components/BodyComp.h"
#include "components/CameraComp.h"
#include "components/TouchControls.h"
#include "components/Transform3D.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "core/VoniSystem.h"

using namespace vv;
using ::test::nearEqF;

namespace {

// o ambiente da câmara: o TIC câmara (Transform3D + CameraComp), o jogador
// (Transform3D + ScriptComp) e a fonte de input REAL (TouchControls no TIC
// dele — a MESMA que a física e o tremor/mira leem)
struct CamTpsEnv {
    Scene scene;
    VoniSystem voni;
    Handle cam{};
    Handle jogador{};
    Handle input{};

    CamTpsEnv() {
        cam = scene.create("camera");
        Tic* tc = scene.get(cam);
        tc->addComponent<Transform3D>();
        tc->addComponent<CameraComp>();   // fov 60 default
        jogador = scene.create("jogador");
        scene.get(jogador)->addComponent<Transform3D>();
        scene.get(jogador)->addComponent<ScriptComp>();
        // o input: TIC com TouchControls (a área útil 1600×720 de sempre)
        input = scene.create("input");
        TouchControls* tcs = scene.get(input)->addComponent<TouchControls>();
        (void)tcs;
    }

    Transform3D* camTr() {
        return scene.get(cam)->getComponent<Transform3D>();
    }
    CameraComp* camComp() {
        return scene.get(cam)->getComponent<CameraComp>();
    }
    TouchControls* tc() {
        return scene.get(input)->getComponent<TouchControls>();
    }

    // arranca o script do jogador e dá N ticks de 1/60
    bool run(const char* src, u32 nTicks) {
        scene.get(jogador)->getComponent<ScriptComp>()->source = src;
        voni::Error err;
        if (!voni.editorStart(scene, jogador, err)) {
            return false;
        }
        for (u32 i = 0; i < nTicks; ++i) {
            voni.tick(scene, 1.0f / 60.0f);
        }
        return true;
    }

    // prime/hold/release do botão ACAO2 do TouchControls (coords da área
    // útil 1600×720; o default deriva à esquerda do JUMP — layoutFor)
    void acao2Down() {
        const TouchControls::Layout l = tc()->layoutFor(1600.0f, 720.0f);
        tc()->touchBegin(7, l.btn2X + l.btn2W * 0.5f,
                         l.btn2Y + l.btn2H * 0.5f, 1600.0f, 720.0f);
    }
    void acao2Up() {
        tc()->touchEnd(7);
    }
    bool acao2Held() {
        return tc()->action("acao2");
    }
};

constexpr f32 kDt = 1.0f / 60.0f;

} // namespace

// ---- 1. O CAMCOL: o braço encurta contra a parede (nunca entra) --------------
TEST(camtps133_camcol_encurta_o_braco_contra_a_parede) {
    CamTpsEnv e;
    // a PAREDE entre o pivô (0,3,0) e a câmara desejada (0,3,8): caixa
    // estática de meia-extensão (4,4,0.25) centrada em (0,2,4) — a face
    // frontal vive em z=3,75
    const Handle parede = e.scene.create("parede");
    Tic* tp = e.scene.get(parede);
    Transform3D* tw = tp->addComponent<Transform3D>();
    tw->pos = Vec3{0.0f, 2.0f, 4.0f};
    tw->updateWorld();
    BodyComp* bw = tp->addComponent<BodyComp>();
    bw->type = BodyType::Static;
    bw->shape = phys::OBB{Vec3{0, 0, 0}, Vec3{4.0f, 4.0f, 0.25f},
                          Quat::identity()};

    // SEM camcol: o braço LIVRE atravessa (o de sempre — a câmara caÍ
    // DENTRO da parede; byte a byte o camrig da 0.12-X)
    EXPECT(e.run("linker(camera)to(jogador)=RF(cam)\n"
                 "tyker(camera_jogo){ find(cam) camrig(8, 3) }\n"
                 "central main { }\n",
                 2));
    {
        Transform3D* tr = e.camTr();
        EXPECT(nearEqF(tr->pos.z, 8.0f, 1e-3f));   // dentro/atrás da parede
    }

    // COM camcol(0.25): o braço ENCURTA e a esfera nunca entra na parede
    CamTpsEnv e2;
    const Handle parede2 = e2.scene.create("parede");
    Tic* tp2 = e2.scene.get(parede2);
    Transform3D* tw2 = tp2->addComponent<Transform3D>();
    tw2->pos = Vec3{0.0f, 2.0f, 4.0f};
    tw2->updateWorld();
    BodyComp* bw2 = tp2->addComponent<BodyComp>();
    bw2->type = BodyType::Static;
    bw2->shape = phys::OBB{Vec3{0, 0, 0}, Vec3{4.0f, 4.0f, 0.25f},
                           Quat::identity()};
    EXPECT(e2.run("linker(camera)to(jogador)=RF(cam)\n"
                  "tyker(camera_jogo){ find(cam) camrig(8, 3) camcol(0.25) }\n"
                  "central main { }\n",
                  2));
    {
        Transform3D* tr = e2.camTr();
        // encurtou: z < 8 (a parede parou o braço)...
        EXPECT(tr->pos.z < 7.0f);
        // ...e a ESFERA da câmara (raio 0,25) fica FORA da face frontal
        // (z=3,75): o centro + raio nunca passa a face (a prova «nunca
        // entra» — o sweep vÊ a parede ANTES de a câmara lá chegar)
        EXPECT(tr->pos.z + 0.25f <= 3.75f + 1e-3f);
        // o resto do rig intacto: mesma altura (pitch 0) e alinhada ao pivô
        EXPECT(nearEqF(tr->pos.y, 3.0f, 1e-2f));
        EXPECT(nearEqF(tr->pos.x, 0.0f, 1e-2f));
    }
}

// ---- 2. O OMBRO: o rig desloca, a direção de visão NÃO ------------------------
TEST(camtps133_ombro_desloca_o_rig_sem_tombar_a_vista) {
    CamTpsEnv e;
    EXPECT(e.run("linker(camera)to(jogador)=RF(cam)\n"
                 "tyker(camera_jogo){ find(cam) camrig(8, 3) ombro(1, 0.5) }\n"
                 "central main { }\n",
                 2));
    Transform3D* tr = e.camTr();
    // yaw 0: a direita do ecrã é +X; o rig desloca (1, +0, +0.5·Y)
    EXPECT(nearEqF(tr->pos.x, 1.0f, 1e-3f));
    EXPECT(nearEqF(tr->pos.y, 3.5f, 1e-3f));
    EXPECT(nearEqF(tr->pos.z, 8.0f, 1e-3f));
    // a VISTA não tomba: o pitch/yaw são os do camrig SEM ombro (olha ao
    // alvo+h/2 deslocado — paralelo à de sempre)
    f32 px = 0, py = 0, pz = 0;
    Quat::toEuler(tr->rot, px, py, pz);
    const f32 deg = 57.29577951308232f;
    EXPECT(nearEqF(px * deg, -10.62f, 5e-2f));
    EXPECT(nearEqF(py * deg, 0.0f, 5e-2f));
}

// ---- 3. O TREMOR: arma na borda da ACAO2 e decai até zero ---------------------
TEST(camtps133_tremor_arma_na_borda_e_decai) {
    CamTpsEnv e;
    EXPECT(e.run("linker(camera)to(jogador)=RF(cam)\n"
                 "tyker(camera_jogo){ find(cam) camrig(8, 3) "
                 "tremor(0.5, 6) }\n"
                 "central main { }\n",
                 2));
    const Vec3 limpo = e.camTr()->pos;   // a pose do rig SEM tremor (quieto)
    // a BORDA de subida da acao2 ARMA o tremor (o input é o TouchControls
    // REAL da cena — a MESMA fonte que a física lê)
    e.acao2Down();
    EXPECT(e.acao2Held());
    e.voni.tick(e.scene, kDt);
    e.voni.tick(e.scene, kDt);
    const Vec3 comTremor = e.camTr()->pos;
    f32 desvio[3] = {std::fabs(comTremor.x - limpo.x),
                     std::fabs(comTremor.y - limpo.y),
                     std::fabs(comTremor.z - limpo.z)};
    EXPECT(desvio[0] > 1e-4f || desvio[1] > 1e-4f || desvio[2] > 1e-4f);
    // a amplitude decae: 0,3 s depois o desvio é MENOR que no arranque
    for (u32 i = 0; i < 18; ++i) {
        e.voni.tick(e.scene, kDt);
    }
    const Vec3 maisTarde = e.camTr()->pos;
    f32 desvio2[3] = {std::fabs(maisTarde.x - limpo.x),
                      std::fabs(maisTarde.y - limpo.y),
                      std::fabs(maisTarde.z - limpo.z)};
    EXPECT(desvio2[0] < desvio[0] && desvio2[1] <= desvio[1] + 1e-5f &&
           desvio2[2] < desvio[2]);
    // e MORRE: 2 s de Play → a amplitude passa o corte (1e-4) e o jitter
    // é ZERO — a câmara assenta na pose do rig exatamente
    for (u32 i = 0; i < 120; ++i) {
        e.voni.tick(e.scene, kDt);
    }
    const Vec3 noFim = e.camTr()->pos;
    EXPECT(nearEqF(noFim.x, limpo.x, 1e-6f));
    EXPECT(nearEqF(noFim.y, limpo.y, 1e-6f));
    EXPECT(nearEqF(noFim.z, limpo.z, 1e-6f));
    e.acao2Up();
}

// ---- 4. O CAMPITCH: o clamp abre (o default fica −20..70) --------------------
TEST(camtps133_campitch_abre_o_clamp_e_o_default_fica) {
    // DEFAULT: o clamp de sempre −20..70 (a 0.12-X não muda um grau)
    {
        CamTpsEnv e;
        f32 accX = 0.0f, accY = 0.0f;
        e.voni.setLookDeltaFn([&accX, &accY](f32& dx, f32& dy) {
            dx = accX;
            dy = accY;
            accX = 0.0f;
            accY = 0.0f;
            return true;
        });
        EXPECT(e.run("linker(camera)to(jogador)=RF(cam)\n"
                     "tyker(camera_jogo){ find(cam) camdrag(1) camrig(4, 0) }\n"
                     "central main { }\n",
                     1));
        accY = 200.0f;   // arrasto bruto para cima
        e.voni.tick(e.scene, kDt);
        // a câmara SOBE até ao teto 70 (o clamp FIXO de sempre)
        Transform3D* tr = e.camTr();
        f32 px = 0, py = 0, pz = 0;
        Quat::toEuler(tr->rot, px, py, pz);
        const f32 deg = 57.29577951308232f;
        EXPECT(nearEqF(-px * deg, 70.0f, 1e-2f));
    }
    // CAMPITCH(-60, 75): o clamp ABRE — o mesmo arrasto sobe até 75
    {
        CamTpsEnv e;
        f32 accX = 0.0f, accY = 0.0f;
        e.voni.setLookDeltaFn([&accX, &accY](f32& dx, f32& dy) {
            dx = accX;
            dy = accY;
            accX = 0.0f;
            accY = 0.0f;
            return true;
        });
        EXPECT(e.run("linker(camera)to(jogador)=RF(cam)\n"
                     "tyker(camera_jogo){ find(cam) camdrag(1) camrig(4, 0) "
                     "campitch(-60, 75) }\n"
                     "central main { }\n",
                     1));
        accY = 200.0f;
        e.voni.tick(e.scene, kDt);
        Transform3D* tr = e.camTr();
        f32 px = 0, py = 0, pz = 0;
        Quat::toEuler(tr->rot, px, py, pz);
        const f32 deg = 57.29577951308232f;
        EXPECT(nearEqF(-px * deg, 75.0f, 1e-2f));
    }
}

// ---- 5. A MIRA: aproxima o FOV e devolve; a recusa ensina ----------------------
TEST(camtps133_mira_aproxima_o_fov_e_devolve) {
    CamTpsEnv e;
    EXPECT(e.run("linker(camera)to(jogador)=RF(cam)\n"
                 "tyker(camera_jogo){ find(cam) camrig(8, 3) mira(45) }\n"
                 "central main { }\n",
                 1));
    EXPECT(nearEqF(e.camComp()->fovY, 60.0f, 1e-3f));   // a base lida
    // SEGURA a acao2: o FOV caminha para 45 (interp. exponencial 10/s)
    e.acao2Down();
    e.voni.tick(e.scene, kDt);
    e.voni.tick(e.scene, kDt);
    EXPECT(e.camComp()->fovY < 59.5f);
    // 1 s a mirar: assenta EXATAMENTE em 45 (o snap final)
    for (u32 i = 0; i < 60; ++i) {
        e.voni.tick(e.scene, kDt);
    }
    EXPECT(nearEqF(e.camComp()->fovY, 45.0f, 1e-4f));
    // LARGA: devolve ao FOV de descanso (60 — o de editor, exato)
    e.acao2Up();
    for (u32 i = 0; i < 90; ++i) {
        e.voni.tick(e.scene, kDt);
    }
    EXPECT(nearEqF(e.camComp()->fovY, 60.0f, 1e-4f));

    // a RECUSA honesta: um TIC sem CameraComp não é câmara — o script
    // MORRE com a linha (o erro que ensina o preset Câmara)
    CamTpsEnv e2;
    e2.scene.get(e2.cam)->getComponent<CameraComp>();   // (sem remover)
    {
        // o alvo da mira SEM CameraComp: um TIC novo qualquer
        const Handle semCam = e2.scene.create("semcam");
        e2.scene.get(semCam)->addComponent<Transform3D>();
        e2.scene.get(e2.jogador)->getComponent<ScriptComp>()->source =
            "linker(semcam)to(jogador)=RF(cam)\n"
            "tyker(camera_jogo){ find(cam) camrig(8, 3) mira(45) }\n"
            "central main { }\n";
        voni::Error err;
        EXPECT(e2.voni.editorStart(e2.scene, e2.jogador, err));
        e2.voni.tick(e2.scene, kDt);
        voni::Error fatal;
        Handle hErr{};
        EXPECT(e2.voni.popError(hErr, fatal));
        EXPECT(!fatal.ok);
        EXPECT(fatal.message.find("CameraComp") != std::string::npos);
    }
}

// ---- 6. O CONTROLO DE OLHAR do TouchControls ----------------------------------
TEST(camtps133_controlo_de_olhar_livre_zona_e_stick) {
    Scene s;
    const Handle h = s.create("input");
    TouchControls* tc = s.get(h)->addComponent<TouchControls>();
    const f32 aw = 1600.0f, ah = 720.0f;

    // mode 0 (LIVRE — o default): QUALQUER press é olhar (o de sempre)
    tc->lookMode = 0;
    EXPECT(tc->lookPress(0, 5.0f, 5.0f, aw, ah));
    EXPECT(tc->lookPress(1, 1500.0f, 700.0f, aw, ah));
    EXPECT(nearEqF(tc->lookDeltaScale(), 1.0f, 1e-6f));   // delta CRU
    tc->lookEnd(0);
    tc->lookEnd(1);

    // mode 1 (ZONA): só o press DENTRO do rect é olhar
    tc->lookMode = 1;
    // o centro default (0,875·1600, 0,55·720) = (1400, 396); w=400 h=576
    EXPECT(tc->lookPress(0, 1400.0f, 396.0f, aw, ah));   // no centro
    EXPECT(tc->ownsLook(0));
    tc->lookEnd(0);
    EXPECT(!tc->lookPress(1, 100.0f, 100.0f, aw, ah));   // fora (lado esq)
    EXPECT(!tc->lookPress(2, 1590.0f, 100.0f, aw, ah));  // fora (topo)
    EXPECT(!tc->lookPress(3, 200.0f, 396.0f, aw, ah));   // fora (esq)
    // a sensibilidade escala o delta (mode != 0)
    tc->lookSens = 2.5f;
    EXPECT(nearEqF(tc->lookDeltaScale(), 2.5f, 1e-6f));

    // mode 2 (STICK DIREITO): só o press dentro do CÍRCULO (raio 75×1.3)
    tc->lookMode = 2;
    tc->lookSens = 1.0f;
    EXPECT(tc->lookPress(0, 1400.0f, 396.0f, aw, ah));   // no centro
    tc->lookMove(0, 1470.0f, 396.0f);                    // 70 u à direita
    EXPECT(nearEqF(tc->lookKnobX(), 70.0f, 1e-3f));      // o knob segue
    tc->lookMove(0, 1700.0f, 396.0f);                    // muito longe →
    EXPECT(nearEqF(tc->lookKnobX(), 75.0f, 1e-3f));     // clamp ao raio
    EXPECT(tc->lookJoyActive());
    tc->lookEnd(0);
    EXPECT(!tc->lookJoyActive());
    EXPECT(nearEqF(tc->lookKnobX(), 0.0f, 1e-6f));
    EXPECT(!tc->lookPress(1, 100.0f, 100.0f, aw, ah));   // fora do stick
    EXPECT(!tc->lookPress(2, 800.0f, 396.0f, aw, ah));   // fora (centro ecrã)

    // a ZONA desenhável: o rect/stick da área útil (o main desenha-o)
    f32 cx = 0, cy = 0, w = 0, hh = 0;
    tc->lookMode = 1;
    tc->lookLayoutFor(aw, ah, cx, cy, w, hh);
    EXPECT(nearEqF(cx, 1400.0f, 1e-2f));
    EXPECT(nearEqF(cy, 396.0f, 1e-2f));
    EXPECT(nearEqF(w, 400.0f, 1e-2f));
    EXPECT(nearEqF(hh, 576.0f, 1e-2f));
    tc->lookMode = 2;
    tc->lookLayoutFor(aw, ah, cx, cy, w, hh);
    EXPECT(nearEqF(w, 150.0f, 1e-2f));   // 2×75 (o raio do size 1)
    EXPECT(nearEqF(hh, 150.0f, 1e-2f));
}

// ---- 7. A SERIALIZAÇÃO: só o não-default (o .goni de sempre fica igual) ------
TEST(camtps133_serializacao_so_o_nao_default) {
    Scene s;
    const Handle h = s.create("input");
    TouchControls* tc = s.get(h)->addComponent<TouchControls>();
    const char* goni =
        "central main { }\n"
        "objects { }";
    (void)goni;
    // o default NÃO grava NENHUMA das chaves novas (byte a byte)
    std::string txt = SceneSerializer::dump(s);
    EXPECT(txt.find("lookm") == std::string::npos);
    EXPECT(txt.find("lookpos") == std::string::npos);
    EXPECT(txt.find("lookw") == std::string::npos);
    EXPECT(txt.find("lookh") == std::string::npos);
    EXPECT(txt.find("looksens") == std::string::npos);

    // o CUSTOM grava e o round-trip repõe (mode 2 + zona própria)
    tc->lookMode = 2;
    tc->lookX = 0.9f;
    tc->lookY = 0.6f;
    tc->lookSens = 1.5f;
    const std::string custom = SceneSerializer::dump(s);
    EXPECT(custom.find("\"lookm\"") != std::string::npos);
    EXPECT(custom.find("\"lookpos\"") != std::string::npos);
    EXPECT(custom.find("\"looksens\"") != std::string::npos);

    // o round-trip: grava → carrega → os campos voltam
    Scene s2;
    SceneSerializer::LoadCtx ctx2;
    EXPECT(SceneSerializer::loadText(s2, custom, ctx2));
    const Handle h2 = s2.find("input");
    EXPECT(h2.valid());
    const TouchControls* tc2 =
        s2.get(h2)->getComponent<TouchControls>();
    EXPECT(tc2 != nullptr);
    EXPECT(tc2->lookMode == 2);
    EXPECT(nearEqF(tc2->lookX, 0.9f, 1e-4f));
    EXPECT(nearEqF(tc2->lookY, 0.6f, 1e-4f));
    EXPECT(nearEqF(tc2->lookSens, 1.5f, 1e-4f));
    // os defaults intactos no round-trip (ausente = default)
    EXPECT(nearEqF(tc2->lookW, 0.25f, 1e-5f));
    EXPECT(nearEqF(tc2->lookH, 0.80f, 1e-5f));

    // o .goni VELHO (sem as chaves) abre com os DEFAULTS (o LIVRE)
    Scene s3;
    const char* velho =
        "{\"version\":1,\"name\":\"v\",\"tics\":[{\"name\":\"input\","
        "\"components\":[{\"type\":\"TouchControls\"}]}]}";
    SceneSerializer::LoadCtx ctx3;
    EXPECT(SceneSerializer::loadText(s3, velho, ctx3));
    const Handle h3 = s3.find("input");
    const TouchControls* tc3 = s3.get(h3)->getComponent<TouchControls>();
    EXPECT(tc3 != nullptr);
    EXPECT(tc3->lookMode == 0);
    EXPECT(nearEqF(tc3->lookX, 0.875f, 1e-5f));
}
