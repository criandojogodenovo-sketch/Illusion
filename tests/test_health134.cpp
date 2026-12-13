// tests/test_health134.cpp — 1.3.4 (a linha TPS — AUDITORIA-TPS §10):
// A VIDA, O DANO E O HITSCAN. Os pins aferram, NO MOTOR REAL (VoniSystem
// + EngineHost sobre Scene, o molde do test_camtps133):
//   1. O ALVO perde HP com cada tiro (dano), MORRE a 0 (o evento morreu()
//      consome 1×, o TIC some) e RENASCE (o healthPlayStep — a FONTE ÚNICA
//      das transições, chamada aqui como o main a chama);
//   2. A RECUSA honesta ensina (vida() sem HealthComp; dano negativo);
//   3. O RAYCAST MELHORADO: rayPonto/rayNormal/rayDist devolvem o ponto, a
//      normal e a distância contra a PAREDE (exato) e VEEM O TERRENO (a
//      rampa 45° do heightfield — o pin «o tiro acerta o chão em rampa»);
//   4. O HUD por script: o crosshair liga e o acertou() arma o flash;
//   5. A ACAO lê o input REAL (o botão acao2 do TouchControls);
//   6. A SERIALIZAÇÃO grava SÓ o não-default (o .goni de sempre fica byte
//      a byte) e o round-trip repõe;
//   7. A SANDBOX do Play: o PlaySnapshot repõe o HP ao sair (o TIC volta
//      cheio, o morto volta vivo).
// Tudo GL-free (o motor é C++ puro — o MESMO molde do test_charbody131).
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include "components/BodyComp.h"
#include "components/HealthComp.h"
#include "components/TouchControls.h"
#include "components/TerrainComp.h"
#include "components/Transform3D.h"
#include "core/PlaySnapshot.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "core/VoniSystem.h"

using namespace vv;
using ::test::nearEqF;

namespace {

constexpr f32 kDt = 1.0f / 60.0f;

// o ambiente: um ALVO (corpo + HealthComp) e um MOTOR (o script) — os
// scripts correm pelo VoniSystem REAL (o caminho do device)
struct HealthEnv {
    Scene scene;
    VoniSystem voni;
    Handle alvo{};
    Handle motor{};

    HealthEnv() {
        alvo = scene.create("alvo");
        Tic* ta = scene.get(alvo);
        Transform3D* tr = ta->addComponent<Transform3D>();
        tr->pos = Vec3{0.0f, 0.5f, 5.0f};
        tr->updateWorld();
        BodyComp* b = ta->addComponent<BodyComp>();
        b->type = BodyType::Static;
        b->shape = phys::OBB{Vec3{0, 0, 0}, Vec3{0.5f, 0.5f, 0.5f},
                             Quat::identity()};
        ta->addComponent<HealthComp>();
        motor = scene.create("Motor");
        scene.get(motor)->addComponent<ScriptComp>();
    }

    HealthComp* hp() {
        return scene.get(alvo)->getComponent<HealthComp>();
    }
    Tic* ticAlvo() {
        return scene.get(alvo);
    }

    // arranca o script e dá N ticks (o voni PRIMEIRO, o health DEPOIS —
    // a MESMA ordem do passo fixo do main)
    bool run(const char* src, u32 nTicks) {
        scene.get(motor)->getComponent<ScriptComp>()->source = src;
        voni::Error err;
        if (!voni.editorStart(scene, motor, err)) {
            return false;
        }
        for (u32 i = 0; i < nTicks; ++i) {
            voni.tick(scene, kDt);
            healthPlayStep(scene, kDt);
        }
        return true;
    }

    // lê um exportado (o caminho do Inspector)
    f64 exportedNum(const char* name) {
        for (const voni::ExportedVar& v : voni.exported(scene, motor)) {
            if (v.name == name && v.value.t == voni::Type::Num) {
                return v.value.n;
            }
            if (v.name == name && v.value.t == voni::Type::Int) {
                return (f64)v.value.i;
            }
        }
        return -9e9;
    }
    f32 exportedVecY(const char* name) {
        for (const voni::ExportedVar& v : voni.exported(scene, motor)) {
            if (v.name == name && v.value.t == voni::Type::Vec3) {
                return v.value.v3[1];
            }
            if (v.name == name && v.value.t == voni::Type::Vec2) {
                return v.value.v2[1];
            }
        }
        return -9e9f;
    }
    f32 exportedVecZ(const char* name) {
        for (const voni::ExportedVar& v : voni.exported(scene, motor)) {
            if (v.name == name && v.value.t == voni::Type::Vec3) {
                return v.value.v3[2];
            }
        }
        return -9e9f;
    }
    bool exportedBool(const char* name) {
        for (const voni::ExportedVar& v : voni.exported(scene, motor)) {
            if (v.name == name && v.value.t == voni::Type::Bool) {
                return v.value.b;
            }
        }
        return false;
    }
};

} // namespace

// ---- 1. O ALVO perde HP, morre e renasce ------------------------------------
TEST(health134_alvo_perde_hp_morre_e_renasce) {
    HealthEnv e;
    EXPECT(e.run(
        "v++@+morri=false\n"
        "central main {\n"
        "  allmoments {\n"
        "    every(0.5) { dano(\"alvo\", 40) }\n"
        "    when(morreu(\"alvo\")) { morri=true }\n"
        "  }\n"
        "}\n",
        1));
    EXPECT(nearEqF(e.hp()->hp, 100.0f, 1e-3f));   // nasce CHEIO
    EXPECT(!e.hp()->dead);
    // 3 TIROS de 40 (a cada 0,5 s): 100 → 60 → 20 → 0 (MORTE)
    for (u32 i = 0; i < 31; ++i) {
        e.voni.tick(e.scene, kDt);
        healthPlayStep(e.scene, kDt);
    }
    EXPECT(nearEqF(e.hp()->hp, 60.0f, 1e-3f));   // o 1.º tiro tirou 40
    for (u32 i = 0; i < 30; ++i) {
        e.voni.tick(e.scene, kDt);
        healthPlayStep(e.scene, kDt);
    }
    EXPECT(nearEqF(e.hp()->hp, 20.0f, 1e-3f));
    for (u32 i = 0; i < 30; ++i) {
        e.voni.tick(e.scene, kDt);
        healthPlayStep(e.scene, kDt);
    }
    EXPECT(nearEqF(e.hp()->hp, 0.0f, 1e-3f));   // o 3.º tiro clampa a 0
    EXPECT(e.hp()->dead);
    EXPECT(!e.ticAlvo()->visible);   // o alvo SUMIU
    e.voni.tick(e.scene, kDt);      // agora o when() consome (1×)
    healthPlayStep(e.scene, kDt);
    EXPECT(!e.hp()->diedPending);   // o contrato 1× do morreu()
    EXPECT(e.exportedBool("morri"));   // o script VIU a morte
    // o RENASCER: 2 s de Play → o alvo volta (visível, cheio, no sítio)
    for (u32 i = 0; i < 125; ++i) {
        e.voni.tick(e.scene, kDt);
        healthPlayStep(e.scene, kDt);
    }
    EXPECT(!e.hp()->dead);
    EXPECT(e.ticAlvo()->visible);
    EXPECT(nearEqF(e.hp()->hp, 100.0f, 1e-3f));
    EXPECT(nearEqF(e.ticAlvo()->getComponent<Transform3D>()->pos.y,
                   0.5f, 1e-3f));   // renasceu no SÍTIO de nascimento
}

// ---- 2. As RECUSAS honestas ensinam -------------------------------------------
TEST(health134_recusas_ensinam_o_caminho) {
    HealthEnv e;
    // vida() num TIC SEM HealthComp — o erro ensina o attach (o
    // top-level corre no editorStart: a falha SOBE com o erro dele)
    {
        const Handle hSem = e.scene.create("semVida");
        e.scene.get(hSem)->addComponent<Transform3D>();
        e.voni.stopAll();
        ScriptComp& sc = *e.scene.get(e.motor)->getComponent<ScriptComp>();
        sc.source =
            "v++x=vida(\"semVida\")\n"
            "central main { }\n";
        voni::Error err;
        EXPECT(!e.voni.editorStart(e.scene, e.motor, err));
        EXPECT(!err.ok);
        EXPECT(err.message.find("HealthComp") != std::string::npos);
    }
    // dano NEGATIVO — a quantidade tem de ser > 0 (o hp fica intocado)
    {
        e.voni.stopAll();
        ScriptComp& sc = *e.scene.get(e.motor)->getComponent<ScriptComp>();
        sc.source =
            "central main {\n"
            "  on moment { dano(\"alvo\", -5) }\n"
            "}\n";
        voni::Error err;
        EXPECT(!e.voni.editorStart(e.scene, e.motor, err));
        EXPECT(!err.ok);
        EXPECT(err.message.find("dano") != std::string::npos);
        EXPECT(nearEqF(e.hp()->hp, 100.0f, 1e-3f));   // nada desceu
    }
}

// ---- 3. O RAYCAST melhorado: ponto/normal/distância + o TERRENO --------------
TEST(health134_ray_ponto_normal_dist_parede_e_terreno) {
    HealthEnv e;
    // a PAREDE do alvo (a caixa 1×1×1 em (0,0.5,5)): o raio de (0,2,0)
    // para +Z acerta a face frontal em z=4,5 — EXATO (o slab do OBB)
    {
        e.voni.stopAll();
        ScriptComp& sc = *e.scene.get(e.motor)->getComponent<ScriptComp>();
        sc.source =
            "v++@+dist=rayDist(0, 0.5, 0, 0, 0, 1, 12)\n"
            "v++@+ponto=rayPonto(0, 0.5, 0, 0, 0, 1, 12)\n"
            "v++@+norm=rayNormal(0, 0.5, 0, 0, 0, 1, 12)\n"
            "central main { }\n";
        voni::Error err;
        EXPECT(e.voni.editorStart(e.scene, e.motor, err));
        e.voni.tick(e.scene, kDt);
        EXPECT(nearEqF((f32)e.exportedNum("dist"), 4.5f, 0.01f));
        EXPECT(nearEqF(e.exportedVecZ("ponto"), 4.5f, 0.01f));
        EXPECT(nearEqF(e.exportedVecZ("norm"), -1.0f, 0.01f));
    }
    // O MISS: um raio para cima → dist −1 e o ponto (0,0,0)
    {
        e.voni.stopAll();
        ScriptComp& sc = *e.scene.get(e.motor)->getComponent<ScriptComp>();
        sc.source =
            "v++@+dist=rayDist(0, 0, 0, 0, 1, 0, 12)\n"
            "v++@+ponto=rayPonto(0, 0, 0, 0, 1, 0, 12)\n"
            "central main { }\n";
        voni::Error err;
        EXPECT(e.voni.editorStart(e.scene, e.motor, err));
        e.voni.tick(e.scene, kDt);
        EXPECT(nearEqF((f32)e.exportedNum("dist"), -1.0f, 1e-4f));
        EXPECT(nearEqF(e.exportedVecY("ponto"), 0.0f, 1e-4f));
    }
    // O TERRENO em RAMPA (o heightfield — o pin «o tiro acerta o chão em
    // rampa»): a rampa de 45° (h=x) acerta a x=8 em y=8 com a normal 45°
    {
        e.voni.stopAll();
        const Handle hRampa = e.scene.create("rampa");
        Tic* t = e.scene.get(hRampa);
        Transform3D* tr = t->addComponent<Transform3D>();
        tr->updateWorld();
        TerrainComp* tc = t->addComponent<TerrainComp>();
        for (u32 gz = 0; gz < tc->gridZ(); ++gz) {
            for (u32 gx = 0; gx < tc->gridX(); ++gx) {
                tc->setHeight(gx, gz,
                              (static_cast<f32>(gx) - 32.0f) * 0.25f);
            }
        }
        ScriptComp& sc = *e.scene.get(e.motor)->getComponent<ScriptComp>();
        sc.source =
            "v++@+dist=rayDist(4, 20, 4, 0, -1, 0, 40)\n"
            "v++@+ponto=rayPonto(4, 20, 4, 0, -1, 0, 40)\n"
            "v++@+norm=rayNormal(4, 20, 4, 0, -1, 0, 40)\n"
            "central main { }\n";
        voni::Error err;
        EXPECT(e.voni.editorStart(e.scene, e.motor, err));
        e.voni.tick(e.scene, kDt);
        // a rampa a 45°: h(x)=x → o raio de (4,20,4) para baixo acerta
        // y=4 (dist 16) e a normal sobe 45° (o INTERIOR da grelha — o
        // bilinear reproduz o linear: gradiente exato)
        EXPECT(nearEqF((f32)e.exportedNum("dist"), 16.0f, 0.4f));
        EXPECT(nearEqF(e.exportedVecY("ponto"), 4.0f, 0.3f));
        EXPECT(nearEqF(e.exportedVecY("norm"), 0.707f, 0.12f));
    }
}

// ---- 4. O HUD por script: o crosshair e o marcador de acerto ------------------
TEST(health134_crosshair_e_acertou_pelo_hud) {
    HealthEnv e;
    bool crossOn = false;
    f32 marker = 0.0f;
    e.voni.setHudFn([&](const char* what, bool on, std::string& err) {
        if (std::strcmp(what, "crosshair") == 0) {
            crossOn = on;
            return true;
        }
        if (std::strcmp(what, "hitmarker") == 0) {
            marker = 0.2f;
            return true;
        }
        err = "desconhecido";
        return false;
    });
    EXPECT(e.run("central main {\n"
                 "  on moment {\n"
                 "    crosshair(true)\n"
                 "    acertou()\n"
                 "  }\n"
                 "}\n",
                 1));
    EXPECT(crossOn);              // a cruz LIGOU
    EXPECT(marker > 0.19f);       // o marcador ACENDEU (o flash ~0,2 s)
}

// ---- 5. A ACAO lê o input REAL (o botão do TouchControls) --------------------
TEST(health134_acao_le_o_input_real) {
    HealthEnv e;
    // o input: TIC com TouchControls (a área útil 1600×720 de sempre)
    const Handle hIn = e.scene.create("input");
    TouchControls* tc = e.scene.get(hIn)->addComponent<TouchControls>();
    ScriptComp& sc = *e.scene.get(e.motor)->getComponent<ScriptComp>();
    sc.source =
        "v++@+disparou=false\n"
        "central main {\n"
        "  allmoments {\n"
        "    when(acao(\"acao2\")) { disparou=true }\n"
        "  }\n"
        "}\n";
    voni::Error err;
    EXPECT(e.voni.editorStart(e.scene, e.motor, err));
    e.voni.tick(e.scene, kDt);   // sem botão: o when NÃO dispara
    EXPECT(!e.exportedBool("disparou"));
    // SEGURA o ACAO2 (o botão REAL — o MESMO caminho da física): a BORDA
    // do when() dispara 1×
    const TouchControls::Layout l = tc->layoutFor(1600.0f, 720.0f);
    EXPECT(tc->touchBegin(7, l.btn2X + l.btn2W * 0.5f,
                          l.btn2Y + l.btn2H * 0.5f, 1600.0f, 720.0f));
    e.voni.tick(e.scene, kDt);
    EXPECT(e.exportedBool("disparou"));   // consultou o TouchControls REAL
    tc->touchEnd(7);
}

// ---- 6. A SERIALIZAÇÃO: só o não-default (o .goni de sempre fica igual) ------
TEST(health134_serializacao_so_o_nao_default) {
    Scene s;
    const Handle h = s.create("alvo");
    HealthComp* hc = s.get(h)->addComponent<HealthComp>();
    // o default NÃO grava nada além do type
    std::string txt = SceneSerializer::dump(s);
    EXPECT(txt.find("\"HealthComp\"") != std::string::npos);
    EXPECT(txt.find("hpmax") == std::string::npos);
    EXPECT(txt.find("\"resp\"") == std::string::npos);
    EXPECT(txt.find("respawnbirth") == std::string::npos);

    // o CUSTOM grava e o round-trip repõe
    hc->hpMax = 50.0f;
    hc->respawnDelay = 1.0f;
    hc->respawnAtBirth = false;
    const std::string custom = SceneSerializer::dump(s);
    EXPECT(custom.find("\"hpmax\"") != std::string::npos);
    EXPECT(custom.find("\"resp\"") != std::string::npos);
    EXPECT(custom.find("\"respawnbirth\"") != std::string::npos);
    Scene s2;
    SceneSerializer::LoadCtx ctx;
    EXPECT(SceneSerializer::loadText(s2, custom, ctx));
    const Handle h2 = s2.find("alvo");
    const HealthComp* hc2 = s2.get(h2)->getComponent<HealthComp>();
    EXPECT(hc2 != nullptr);
    EXPECT(nearEqF(hc2->hpMax, 50.0f, 1e-4f));
    EXPECT(nearEqF(hc2->respawnDelay, 1.0f, 1e-4f));
    EXPECT(!hc2->respawnAtBirth);
    EXPECT(nearEqF(hc2->hp, 50.0f, 1e-4f));   // o TIC novo nasce CHEIO

    // o .goni VELHO (só o type) abre com os DEFAULTS
    Scene s3;
    const char* velho =
        "{\"version\":1,\"name\":\"v\",\"tics\":[{\"name\":\"alvo\","
        "\"components\":[{\"type\":\"HealthComp\"}]}]}";
    SceneSerializer::LoadCtx ctx3;
    EXPECT(SceneSerializer::loadText(s3, velho, ctx3));
    const HealthComp* hc3 =
        s3.get(s3.find("alvo"))->getComponent<HealthComp>();
    EXPECT(hc3 != nullptr);
    EXPECT(nearEqF(hc3->hpMax, 100.0f, 1e-4f));
    EXPECT(nearEqF(hc3->respawnDelay, 2.0f, 1e-4f));
    EXPECT(hc3->respawnAtBirth);
}

// ---- 7. A SANDBOX do Play: o HP volta ao de ENTRADA --------------------------
TEST(health134_sandbox_do_play_repoe_o_hp) {
    Scene s;
    const Handle h = s.create("alvo");
    Tic* t = s.get(h);
    t->addComponent<Transform3D>();
    HealthComp* hc = t->addComponent<HealthComp>();
    PlaySnapshot snap;
    playSnapshotCapture(s, snap);
    EXPECT(snap.healths.size() == 1);
    // o dano e a morte em Play
    hc->hp = 0.0f;
    hc->dead = true;
    hc->diedPending = true;
    t->visible = false;
    playSnapshotRestore(s, snap);
    EXPECT(nearEqF(hc->hp, 100.0f, 1e-3f));   // o TIC volta CHEIO
    EXPECT(!hc->dead);
    EXPECT(!hc->diedPending);
    EXPECT(t->visible);
    EXPECT(!hc->birthSet);   // o próximo Play volta a capturar o sítio
}
