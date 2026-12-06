// tests/test_voni_reflexao.cpp — 1.2.25 (o adendo V.ONI · Bloco F da fase
// dos prints 1.2.19): A REFLEXÃO — o tic.COMPONENTE.campo lê e escreve
// pela MESMA TABELA do Inspector (ComponentProps — a fonte única da
// 1.2.13) e o attach("tic", "Componente") monta pelo NÚCLEO da bridge.
//
// Os pins da fase:
//   reflexao_1225_escreve_e_le_pela_tabela — o Num escreve E lê pela
//       linguagem (o volume do AudioPlayer 0.5; o export confirma).
//   reflexao_1225_bool_e_escolha — o Bool escreve (loop) e a ESCOLHA lê
//       como Texto canónico (o bus "efeitos").
//   reflexao_1225_o_x_da_cor — o tic.COMP.campo.x (a cadeia de 3) troca
//       SÓ o componente do Vec3 (o tint do MeshRenderer).
//   reflexao_1225_rgba_como_texto — o vec4 (RGBA) viaja como Texto
//       "r,g,b,a" nos DOIS sentidos (a linguagem não tem Vec4 — nunca
//       um Vec3 a mudar o alfa em silêncio).
//   reflexao_1225_os_erros_que_ensinam — o componente fora da tabela ·
//       o TIC sem o componente (diz o attach) · a prop desconhecida · o
//       tipo que não serve (o erro diz O QUE era e O QUE veio).
//   reflexao_1225_attach — o comando monta o componente (o registo da
//       engine decide) e o duplicado recusa com o motivo.
//   reflexao_1225_o_mesmo_caminho_da_bridge — o setComponentPropValue e
//       o compPropSetVoni escrevem pelo MESMO PropDesc (o afterSet corre
//       — o clampFields do AudioPlayer com pitch 5 vira 2).
#include <cmath>
#include <string>

#include "TestFramework.h"
#include "components/AudioPlayer.h"
#include "components/Environment.h"
#include "components/MeshRenderer.h"
#include "components/ScriptComp.h"
#include "components/Transform3D.h"
#include "core/Scene.h"
#include "core/Tic.h"
#include "editor-bridge/ComponentProps.h"
#include "editor-bridge/EditorBridge.h"   // attachComponentToTic (o núcleo)
#include "editor-bridge/VoniReflect.h"
#include "voni/Voni.h"
#include "voni/VoniEngineHost.h"

using namespace vv;

namespace {

// o MESMO arranjo do main: os hooks fecham sobre a cena e chamam os
// adaptadores da tabela (VoniReflect) + o núcleo do attach (bridge) —
// os pins aferem o caminho INTEIRO (VM → cadeia → hook → tabela)
struct ReflexaoHost {
    Scene& s;
    voni_engine::CompPropGetFn getFn;
    voni_engine::CompPropSetFn setFn;
    voni_engine::CompAttachFn attachFn;

    explicit ReflexaoHost(Scene& cena)
        : s(cena),
          getFn([this](const std::string& ticName, const std::string& comp,
                       const std::string& prop, voni::Value& out,
                       std::string& err) {
              const Handle h = s.find(ticName);
              Tic* t = h.valid() ? s.get(h) : nullptr;
              if (!t) {
                  err = "TIC '" + ticName + "' não existe (na cena ativa)";
                  return false;
              }
              return bridge::compPropGetVoni(s, *t, comp.c_str(),
                                             prop.c_str(), out, err);
          }),
          setFn([this](const std::string& ticName, const std::string& comp,
                       const std::string& prop, const voni::Value& v,
                       std::string& err) {
              const Handle h = s.find(ticName);
              Tic* t = h.valid() ? s.get(h) : nullptr;
              if (!t) {
                  err = "TIC '" + ticName + "' não existe (na cena ativa)";
                  return false;
              }
              return bridge::compPropSetVoni(s, *t, comp.c_str(),
                                             prop.c_str(), v, err);
          }),
          attachFn([this](const std::string& ticName,
                          const std::string& comp, std::string& err) {
              const Handle h = s.find(ticName);
              Tic* t = h.valid() ? s.get(h) : nullptr;
              if (!t) {
                  err = "TIC '" + ticName + "' não existe (na cena ativa)";
                  return false;
              }
              std::string detail;
              const char* motivo =
                  bridge::attachComponentToTic(s, *t, comp, detail);
              if (motivo != nullptr) {
                  err = motivo;
                  return false;
              }
              return true;
          }) {}

    // o EngineHost COM os 3 hooks (o resto a nullptr — o padrão dos
    // pins do test_agua_veg129). O run() dá o nome ao host (o runStart
    // leva Host& não-const — um temporário não liga)
    voni::EngineHost host(Handle dono) {
        return voni::EngineHost(s, dono, nullptr, nullptr, nullptr, nullptr,
                                nullptr, nullptr, nullptr, nullptr, nullptr,
                                nullptr, nullptr, nullptr, &getFn, &setFn,
                                &attachFn);
    }
    bool run(voni::Script& sc, Handle dono, voni::Error& err) {
        voni::EngineHost hst = host(dono);
        return sc.runStart(hst, err);
    }
};

bool nearNum(f64 a, f64 b) { return std::fabs(a - b) < 1e-4; }

} // namespace

TEST(reflexao_1225_escreve_e_le_pela_tabela) {
    Scene s;
    const Handle h = s.create("buzina");
    s.get(h)->addComponent<AudioPlayer>();
    ReflexaoHost rx(s);
    // A ESCRITA pela linguagem: buzina.AudioPlayer.volume=0.5
    {
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "central main { on moment { buzina.AudioPlayer.volume=0.5 } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        ASSERT(rx.run(sc, h, err));
        const AudioPlayer* ap = s.get(h)->getComponent<AudioPlayer>();
        ASSERT(ap != nullptr);
        EXPECT_MSG(nearNum(ap->volume, 0.5),
                   "reflexao_1225: o volume escreveu 0.5 pela tabela (veio "
                   "%.3f)",
                   (double)ap->volume);
    }
    // A LEITURA pela linguagem: o export confirma o valor QUE VOLTOU
    {
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "v++@+lido=0.0\n"
            "central main { on moment { lido=buzina.AudioPlayer.volume } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        ASSERT(rx.run(sc, h, err));
        const auto ex = sc.exported();
        ASSERT(ex.size() == 1);
        EXPECT_MSG(nearNum(ex[0].value.n, 0.5),
                   "reflexao_1225: a linguagem LEU 0.5 pela tabela (veio "
                   "%.3f)",
                   ex[0].value.n);
    }
}

TEST(reflexao_1225_bool_e_escolha) {
    Scene s;
    const Handle h = s.create("buzina");
    s.get(h)->addComponent<AudioPlayer>();
    ReflexaoHost rx(s);
    {
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "central main { on moment { buzina.AudioPlayer.loop=true } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        ASSERT(rx.run(sc, h, err));
        EXPECT_MSG(s.get(h)->getComponent<AudioPlayer>()->loop,
                   "reflexao_1225_bool: o loop ligou pela tabela");
    }
    // a ESCOLHA lê como Texto CANÓNICO (o MESMO id do .goni)
    {
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "v++@+bus=\"\"\n"
            "central main { on moment { bus=buzina.AudioPlayer.bus } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        ASSERT(rx.run(sc, h, err));
        const auto ex = sc.exported();
        ASSERT(ex.size() == 1);
        EXPECT_MSG(ex[0].value.t == voni::Type::Txt &&
                       ex[0].value.s == "efeitos",
                   "reflexao_1225_bool: o bus lê como Texto «efeitos» (veio "
                   "'%s')",
                   ex[0].value.s.c_str());
    }
}

TEST(reflexao_1225_o_x_da_cor) {
    Scene s;
    const Handle h = s.create("caixa");
    MeshRenderer* mr = s.get(h)->addComponent<MeshRenderer>();
    mr->tint[0] = 1.0f;
    mr->tint[1] = 1.0f;
    mr->tint[2] = 1.0f;
    ReflexaoHost rx(s);
    // a cadeia de 3: troca SÓ o .x do Vec3 (o MESMO protocolo do pos.x)
    voni::Error err;
    voni::Script sc = voni::Script::compile(
        "central main { on moment { caixa.MeshRenderer.tint.x=0.25 } "
        "allmoments { } }",
        err);
    ASSERT(err.ok);
    ASSERT(rx.run(sc, h, err));
    const MeshRenderer* m = s.get(h)->getComponent<MeshRenderer>();
    ASSERT(m != nullptr);
    EXPECT_MSG(nearNum(m->tint[0], 0.25) && nearNum(m->tint[1], 1.0) &&
                   nearNum(m->tint[2], 1.0),
               "reflexao_1225_x: SÓ o x mudou (0.25,1,1 — veio %.3f,%.3f,"
               "%.3f)",
               (double)m->tint[0], (double)m->tint[1], (double)m->tint[2]);
}

TEST(reflexao_1225_rgba_como_texto) {
    Scene s;
    const Handle h = s.create("ceu");
    Environment* env = s.get(h)->addComponent<Environment>();
    ReflexaoHost rx(s);
    // o vec4 (RGBA) LÊ como Texto "r,g,b,a" (a linguagem não tem Vec4)
    {
        voni::Value out;
        std::string err;
        const bool ok = bridge::compPropGetVoni(s, *s.get(h), "Environment",
                                                "skyColor", out, err);
        ASSERT(ok);
        EXPECT_MSG(out.t == voni::Type::Txt,
                   "reflexao_1225_rgba: o vec4 lê como Texto (veio %d)",
                   (int)out.t);
        EXPECT_MSG(out.s.find(',') != std::string::npos &&
                       out.s.find(',') != out.s.rfind(','),
                   "reflexao_1225_rgba: o Texto traz os 4 componentes "
                   "separados («%s»)",
                   out.s.c_str());
    }
    // e ESCREVE como Texto "r,g,b,a" — nunca um Vec3 a mudar o alfa
    {
        voni::Value out;
        std::string err;
        const bool ok = bridge::compPropSetVoni(
            s, *s.get(h), "Environment", "skyColor",
            voni::Value::ofTxt("0.1,0.2,0.3,0.5"), err);
        ASSERT(ok);
        EXPECT_MSG(nearNum(env->skyColor[0], 0.1) &&
                       nearNum(env->skyColor[1], 0.2) &&
                       nearNum(env->skyColor[2], 0.3) &&
                       nearNum(env->skyColor[3], 0.5),
                   "reflexao_1225_rgba: os 4 componentes gravaram");
        // o Vec3 NÃO serve (o alfa mudaria em silêncio — nunca)
        std::string err2;
        const bool recusado = !bridge::compPropSetVoni(
            s, *s.get(h), "Environment", "skyColor",
            voni::Value::ofVec3(1, 0, 0), err2);
        EXPECT_MSG(recusado,
                   "reflexao_1225_rgba: o Vec3 é RECUSADO no vec4 (o erro: "
                   "%s)",
                   err2.c_str());
    }
}

TEST(reflexao_1225_os_erros_que_ensinam) {
    Scene s;
    const Handle h = s.create("buzina");
    s.get(h)->addComponent<AudioPlayer>();
    ReflexaoHost rx(s);
    // o componente fora da tabela
    {
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "central main { on moment { buzina.NaoExiste.volume=1 } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        EXPECT_MSG(!rx.run(sc, h, err) &&
                       err.message.find("NaoExiste") != std::string::npos,
                   "erros: o componente desconhecido ENSINA (veio '%s')",
                   err.message.c_str());
    }
    // o TIC sem o componente (o erro diz o attach)
    {
        const Handle h2 = s.create("secadora");
        (void)h2;
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "central main { on moment { secadora.AudioPlayer.volume=1 } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        EXPECT_MSG(!rx.run(sc, h, err) &&
                       err.message.find("attach") != std::string::npos,
                   "erros: o TIC sem o componente diz o attach (veio '%s')",
                   err.message.c_str());
    }
    // a prop desconhecida
    {
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "central main { on moment { buzina.AudioPlayer.naoTem=1 } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        EXPECT_MSG(!rx.run(sc, h, err) &&
                       err.message.find("naoTem") != std::string::npos,
                   "erros: a prop desconhecida ENSINA (veio '%s')",
                   err.message.c_str());
    }
    // o tipo que não serve (o erro diz O QUE era e O QUE veio)
    {
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "central main { on moment { buzina.AudioPlayer.volume=\"alto\" } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        EXPECT_MSG(!rx.run(sc, h, err) &&
                       err.message.find("Num") != std::string::npos,
                   "erros: o tipo errado ENSINA (veio '%s')",
                   err.message.c_str());
    }
}

TEST(reflexao_1225_attach) {
    Scene s;
    const Handle h = s.create("buzina");
    s.get(h)->addComponent<Transform3D>();
    ReflexaoHost rx(s);
    // o comando monta o componente (o registo da engine decide)
    {
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "central main { on moment { attach(\"buzina\", \"AudioPlayer\") } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        ASSERT(rx.run(sc, h, err));
        EXPECT_MSG(s.get(h)->getComponent<AudioPlayer>() != nullptr,
                   "attach: o AudioPlayer MONTOU pelo comando");
    }
    // o duplicado recusa com o motivo
    {
        std::string detail;
        const char* motivo = bridge::attachComponentToTic(
            s, *s.get(h), "AudioPlayer", detail);
        EXPECT_MSG(motivo != nullptr &&
                       std::string(motivo).find("já tem") != std::string::npos,
                   "attach: o duplicado recusa com o motivo (veio '%s')",
                   motivo ? motivo : "(null)");
    }
    // o desconhecido também
    {
        std::string detail;
        const char* motivo = bridge::attachComponentToTic(s, *s.get(h),
                                                          "NaoExiste", detail);
        EXPECT_MSG(motivo != nullptr &&
                       std::string(motivo).find("registo") != std::string::npos,
                   "attach: o desconhecido recusa (veio '%s')",
                   motivo ? motivo : "(null)");
    }
}

TEST(reflexao_1225_o_mesmo_caminho_da_bridge) {
    Scene s;
    const Handle h = s.create("buzina");
    AudioPlayer* ap = s.get(h)->addComponent<AudioPlayer>();
    ReflexaoHost rx(s);
    (void)ap;
    // a V.ONI escreve pitch 5 (fora do teto 0.5..2)
    {
        voni::Error err;
        voni::Script sc = voni::Script::compile(
            "central main { on moment { buzina.AudioPlayer.pitch=5 } "
            "allmoments { } }",
            err);
        ASSERT(err.ok);
        ASSERT(rx.run(sc, h, err));
    }
    // o afterSet da TABELA correu (o clampFields do AudioPlayer: 5 → 2)
    const AudioPlayer* a = s.get(h)->getComponent<AudioPlayer>();
    ASSERT(a != nullptr);
    EXPECT_MSG(nearNum(a->pitch, 2.0),
               "mesmo_caminho: o afterSet da tabela correu (o clamp 5→2; "
               "veio %.3f)",
               (double)a->pitch);
    // e o writeBool da tabela RECUSA um número (a defesa estrita)
    {
        std::string err;
        const bool recusado = !bridge::compPropSetVoni(
            s, *s.get(h), "AudioPlayer", "loop", voni::Value::ofNum(1), err);
        EXPECT_MSG(recusado,
                   "mesmo_caminho: o Bool recusa Num (a defesa de sempre)");
    }
}
