// tests/test_vento128.cpp — 1.2.8 (ADR-011): O VENTO COMO CAMPO.
//
// Os pins da fase (os critérios de aceitação do ADR-011):
//   vento_o_zero_e_o_global_de_sempre — rajada/ruído a ZERO: windAt ==
//       dir×strength EXATO (o contrato byte a byte; a igualdade com a
//       windVector de sempre é a prova de que um .goni antigo não muda).
//   vento_a_rajada_respeita_a_envolvente — o módulo mora em
//       [strength, strength+gust] e a oscilação VARRE o intervalo.
//   vento_o_ruido_e_deterministico — mesma (pos,t) → mesmo valor; lugares
//       distantes → valores distintos (o campo VARIA no espaço).
//   vento_o_ruido_viaja_com_o_vento — o domínio do ruído desliza na
//       direção do vento: windAt(p, t) == windAt(p+dir·Δt·noiseSpeed,
//       t+Δt) (os rajudos ATRAVESSAM a cena — a leitura física do ADR).
//   vento_o_modulo_nunca_e_negativo — o ruído MATA a brisa, NUNCA a
//       inverte (o sinal dos componentes segue o sinal da direção).
//   vento_o_clamp_dos_tetos — gust/gfreq/nscale/nspeed têm os tetos da
//       casa (constantes nomeadas; o clampFields afere cada um).
//   vento_o_serializer_grava_so_nao_default — os campos novos NÃO viajam
//       a zero; viajam todos com valor; o round-trip dump==dump(load(dump)).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.8.md):
//   M-Va — o windAt soma o ruído SEM o clamp mag<0 → pin 5 vermelho (o
//          vento INVERTE com a direção em contrário).
//   M-Vb — o domínio do ruído perde o deslize −dir·t·noiseSpeed → pin 4
//          vermelho (o ruído FICA no sítio em vez de viajar).
//   M-Vc — o serializer deixa de gravar o "gust" → pin 7 vermelho (o
//          campo carrega SEM a rajada).
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "components/BodyComp.h"    // 1.2.8: os perfis de vento
#include "components/Transform3D.h"
#include "components/WindTIC.h"
#include "core/PlaySnapshot.h"       // 1.2.8: o reset do balanço no restore
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "physics/PhysicsSystem.h"   // 1.2.8: o tick do vento
#include "components/RopeComp.h"    // 1.2.8: a corda
#include "render/RopeRender.h"      // 1.2.8: o render por linha
#include "voni/Voni.h"             // 1.2.8: o windForce (o molde do test_voni)
#include "voni/VoniEngineHost.h"   // 1.2.8: o host REAL com a cena
#include "components/ScriptComp.h"   // 1.2.8: o script dono
#include <GLES3/gl3.h>                  // o stub (as stats do draw)

using namespace vv;

namespace {

// o padrão da casa (test_012y_f2.cpp): a macro do cmake manda (o ctest
// corre com cwd = build-tests — o "." morre no CI)
std::string repoRoot() {
    if (const char* e = std::getenv("GONI_ROOT_OVERRIDE")) return e;
#ifdef REPO_ROOT
    return REPO_ROOT;
#else
    return ".";
#endif
}

// o comparador escalar da casa (o padrão do test_012y_f2: fabs com eps)
bool nearEq(f32 a, f32 b, f32 eps = 1e-5f) {
    return std::fabs(a - b) <= eps;
}

int countSub(const std::string& hay, const std::string& needle) {
    int n = 0;
    for (size_t p = hay.find(needle); p != std::string::npos;
         p = hay.find(needle, p + needle.size())) {
        ++n;
    }
    return n;
}

bool readFile(const std::string& path, std::string& out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        return false;
    }
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        out.append(buf, n);
    }
    std::fclose(f);
    return true;
}

// o corpo de física de teste (o molde do test_physics.cpp)
Handle makeBody(Scene& s, const char* name, BodyType t, const Vec3& pos,
                BodyShape shape) {
    const Handle h = s.create(name);
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->pos = pos;
    tr->updateWorld();
    BodyComp* b = s.get(h)->addComponent<BodyComp>();
    b->type = t;
    b->shape = shape;
    return h;
}

// o vento de teste: direção +x (a leitura é o módulo = windAt.x)
WindTIC ventoPadrao() {
    WindTIC w;
    w.windDirection[0] = 1.0f;
    w.windDirection[1] = 0.0f;
    w.windDirection[2] = 0.0f;
    w.windStrength = 2.0f;
    w.clampFields();
    return w;
}

} // namespace

// ---- PIN 1 — o zero é o global de sempre (EXATO, byte a byte) ------------------
TEST(vento_o_zero_e_o_global_de_sempre) {
    const WindTIC w = ventoPadrao();
    const Vec3 p{3.7f, -1.2f, 8.4f};
    // 240 instantes de passo fixo (4 s a 60 Hz — o relógio da física)
    for (i32 i = 0; i < 240; ++i) {
        const f32 t = static_cast<f32>(i) / 60.0f;
        const Vec3 v = windAt(w, p, t);
        // EXATO (==): sem rajada e sem ruído a fórmula é dir×strength —
        // as MESMAS multiplicações da windVector de sempre
        f32 base[3];
        windVector(w, base);
        EXPECT_MSG(v.x == base[0] && v.y == base[1] && v.z == base[2],
                   "vento_o_zero_e_o_global_de_sempre: com rajada/ruído a "
                   "ZERO o windAt divergiu do vento global de sempre "
                   "(t=%.3f: %.6f vs %.6f)",
                   static_cast<double>(t), static_cast<double>(v.x),
                   static_cast<double>(base[0]));
        if (v.x != base[0] || v.y != base[1] || v.z != base[2]) {
            break;   // o EXPECT já gritou; para de spammar o log
        }
    }
    // a rajada com FORÇA zero também é silêncio (mag = 0 → (0,0,0) EXATO)
    {
        WindTIC z = ventoPadrao();
        z.windStrength = 0.0f;
        z.gustStrength = 4.0f;   // rajada sem brisa: o módulo é só a rajada
        const Vec3 v = windAt(z, Vec3{0.0f, 0.0f, 0.0f}, 1.0f);
        EXPECT_MSG(v.y == 0.0f && v.z == 0.0f && v.x >= 1.9f && v.x <= 2.1f,
                   "vento_o_zero_e_o_global_de_sempre: a rajada SEM brisa "
                   "tem de ser a rajada sozinha (só +x, 0..4) — saiu "
                   "(%.3f, %.3f, %.3f)",
                   static_cast<double>(v.x), static_cast<double>(v.y),
                   static_cast<double>(v.z));
    }
}

// ---- PIN 2 — a envolvente da rajada ------------------------------------------
TEST(vento_a_rajada_respeita_a_envolvente) {
    WindTIC w = ventoPadrao();   // strength 2
    w.gustStrength = 3.0f;       // envolvente [2, 5]
    w.gustFreq = 1.0f;           // 1 Hz — varre o seno inteiro em 1 s
    f32 lo = 1e9f, hi = -1e9f;
    bool dentro = true;
    for (i32 i = 0; i < 240; ++i) {
        const f32 t = static_cast<f32>(i) / 60.0f;
        const f32 mag = windAt(w, Vec3{1.0f, 2.0f, 3.0f}, t).x;
        if (mag < lo) lo = mag;
        if (mag > hi) hi = mag;
        if (mag < 2.0f - 1e-4f || mag > 5.0f + 1e-4f) {
            dentro = false;
        }
    }
    EXPECT_MSG(dentro,
               "vento_a_rajada_respeita_a_envolvente: o módulo saiu de "
               "[strength, strength+gust]=[2,5] (min=%.4f max=%.4f)",
               static_cast<double>(lo), static_cast<double>(hi));
    EXPECT_MSG(hi - lo > 2.9f,
               "vento_a_rajada_respeita_a_envolvente: a rajada NÃO varreu o "
               "intervalo (a amplitude saiu %.4f — esperada ≈3)",
               static_cast<double>(hi - lo));
    // a FASE por lugar: dois lugares DIFERENTES oscilam desfasados (a
    // rajada nunca é sincronizada em toda a cena — o ADR manda)
    f32 dif = 0.0f;
    for (i32 i = 0; i < 60; ++i) {
        const f32 t = static_cast<f32>(i) / 60.0f;
        const f32 a = windAt(w, Vec3{1.0f, 2.0f, 3.0f}, t).x;
        const f32 b = windAt(w, Vec3{40.0f, 2.0f, 3.0f}, t).x;
        dif += std::fabs(a - b);
    }
    EXPECT_MSG(dif > 0.5f,
               "vento_a_rajada_respeita_a_envolvente: a fase por lugar NÃO "
               "desfasa (a soma das diferenças entre lugares saiu %.4f — "
               "toda a cena oscila em uníssono)",
               static_cast<double>(dif));
}

// ---- PIN 3 — o ruído é determinístico -----------------------------------------
TEST(vento_o_ruido_e_deterministico) {
    WindTIC w = ventoPadrao();
    w.noiseScale = 4.0f;
    w.noiseSpeed = 2.0f;
    const Vec3 p{1.5f, -2.5f, 7.25f};
    const Vec3 a = windAt(w, p, 3.75f);
    const Vec3 b = windAt(w, p, 3.75f);
    EXPECT_MSG(a.x == b.x && a.y == b.y && a.z == b.z,
               "vento_o_ruido_e_deterministico: duas chamadas IGUAIS "
               "devolveram valores diferentes");
    // o campo VARIA no espaço (o value-noise não é constante)
    f32 menor = 1e9f, maior = -1e9f;
    for (i32 i = 0; i < 200; ++i) {
        const f32 x = static_cast<f32>(i) * 0.5f;
        const f32 m = windAt(w, Vec3{x, 0.0f, 0.0f}, 1.0f).x;
        if (m < menor) menor = m;
        if (m > maior) maior = m;
    }
    EXPECT_MSG(maior - menor > 0.5f,
               "vento_o_ruido_e_deterministico: o ruído NÃO varia no espaço "
               "(toda a linha deu [%.4f, %.4f])",
               static_cast<double>(menor), static_cast<double>(maior));
}

// ---- PIN 4 — o ruído VIAJA com o vento ----------------------------------------
TEST(vento_o_ruido_viaja_com_o_vento) {
    WindTIC w = ventoPadrao();
    w.noiseScale = 4.0f;
    w.noiseSpeed = 3.0f;
    const Vec3 p{5.0f, 1.0f, -2.0f};
    const f32 t0 = 2.0f;
    const f32 dt = 1.5f;
    // o campo em (p, t0) == o campo em (p + dir·Δt·noiseSpeed, t0+Δt):
    // o PADRÃO de ruído desliza NA DIREÇÃO do vento (os rajudos
    // atravessam a cena — o ADR: «amostrado em pos·(1/noiseScale) com
    // t·noiseSpeed»)
    const Vec3 a = windAt(w, p, t0);
    const Vec3 b = windAt(w,
                          Vec3{p.x + dt * w.noiseSpeed, p.y, p.z},
                          t0 + dt);
    EXPECT_MSG(nearEq(a.x, b.x, 1e-4f) && nearEq(a.y, b.y, 1e-4f) &&
                   nearEq(a.z, b.z, 1e-4f),
               "vento_o_ruido_viaja_com_o_vento: o ruído não desliza com o "
               "vento (%.5f vs %.5f)",
               static_cast<double>(a.x), static_cast<double>(b.x));
    // e NÃO desliza ao CONTRÁRIO (a prova do sinal — o domínio viaja na
    // direção do vento, não contra ele)
    const Vec3 c = windAt(w,
                          Vec3{p.x - dt * w.noiseSpeed, p.y, p.z},
                          t0 + dt);
    EXPECT_MSG(std::fabs(c.x - a.x) > 1e-3f,
               "vento_o_ruido_viaja_com_o_vento: o ruído desliza ao "
               "CONTRÁRIO (o padrão andou ao contrário do vento)");
}

// ---- PIN 5 — o módulo nunca é negativo ---------------------------------------
TEST(vento_o_modulo_nunca_e_negativo) {
    WindTIC w = ventoPadrao();
    w.windStrength = 0.1f;     // brisa fraca
    w.noiseScale = 1.0f;      // ruído GROSSO (perturba ±0.1 = ±strength)
    w.noiseSpeed = 2.0f;
    bool sinalOk = true;
    f32 minimo = 1e9f;
    bool trilhoOk = true;
    f32 maiorFuga = 0.0f;
    for (i32 i = 0; i < 4000; ++i) {
        const f32 x = static_cast<f32>(i % 63) * 0.17f;
        const f32 y = static_cast<f32>((i / 63) % 47) * 0.23f;
        const f32 z = static_cast<f32>(i) * 0.011f;
        const f32 t = static_cast<f32>(i) * 0.007f;
        const Vec3 v = windAt(w, Vec3{x, y, z}, t);
        if (v.x < minimo) minimo = v.x;
        // dir = +x: o vento NUNCA aponta a −x (o ruído mata, não inverte)
        if (v.x < 0.0f || v.y != 0.0f || v.z != 0.0f) {
            sinalOk = false;
        }
        // e o ruído NUNCA passa de ±strength: o módulo vive no TRILHO
        // [0, 2·strength] (sem rajada — a envolvente do campo)
        if (v.x > 2.0f * 0.1f + 1e-4f) {
            trilhoOk = false;
            if (v.x > maiorFuga) maiorFuga = v.x;
        }
    }
    EXPECT_MSG(sinalOk,
               "vento_o_modulo_nunca_e_negativo: o ruído INVERTEU o vento "
               "(módulo mínimo %.5f — devia ser ≥ 0)",
               static_cast<double>(minimo));
    EXPECT_MSG(trilhoOk,
               "vento_o_modulo_nunca_e_negativo: o ruído fugiu ao trilho "
               "±strength (o maior módulo foi %.5f — o teto é 0.2)",
               static_cast<double>(maiorFuga));
}

// ---- PIN 6 — o clamp dos tetos ------------------------------------------------
TEST(vento_o_clamp_dos_tetos) {
    WindTIC w;
    w.gustStrength = 15.0f;
    w.gustFreq = 9.0f;
    w.noiseScale = 60.0f;
    w.noiseSpeed = 20.0f;
    w.clampFields();
    EXPECT_MSG(w.gustStrength == WindTIC::kGustMax &&
                   w.gustFreq == WindTIC::kGustFreqMax &&
                   w.noiseScale == WindTIC::kNoiseScaleMax &&
                   w.noiseSpeed == WindTIC::kNoiseSpeedMax,
               "vento_o_clamp_dos_tetos: os tetos não clamparam (saiu "
               "gust=%.2f gfreq=%.2f nscale=%.2f nspeed=%.2f)",
               static_cast<double>(w.gustStrength),
               static_cast<double>(w.gustFreq),
               static_cast<double>(w.noiseScale),
               static_cast<double>(w.noiseSpeed));
    w.gustStrength = -1.0f;
    w.gustFreq = -1.0f;
    w.noiseScale = -1.0f;
    w.noiseSpeed = -1.0f;
    w.clampFields();
    EXPECT_MSG(w.gustStrength == 0.0f && w.gustFreq == 0.0f &&
                   w.noiseScale == 0.0f && w.noiseSpeed == 0.0f,
               "vento_o_clamp_dos_tetos: os negativos não caíram a 0");
    // o piso consciente: a escala de ruído ACIMA de 0 liga o ruído (0 é
    // OFF — a leitura do default; não há 0.1 a subir à força)
    EXPECT_MSG(WindTIC::kNoiseScaleMax == 50.0f &&
                   WindTIC::kGustMax == WindTIC::kStrengthMax,
               "vento_o_clamp_dos_tetos: as constantes não são as da casa");
}

// ---- PIN 7 — o serializer grava só o não-default ------------------------------
TEST(vento_o_serializer_grava_so_nao_default) {
    // (1) OS DEFAULTS FORA — o .goni de um projeto antigo fica igual
    {
        Scene c;
        const Handle h = c.create("brisa");
        c.get(h)->addComponent<Transform3D>();
        c.get(h)->addComponent<WindTIC>();
        const std::string dump = SceneSerializer::dump(c);
        EXPECT_MSG(countSub(dump, "\"gust\"") == 0 &&
                       countSub(dump, "\"gfreq\"") == 0 &&
                       countSub(dump, "\"nscale\"") == 0 &&
                       countSub(dump, "\"nspeed\"") == 0,
                   "vento_o_serializer_grava_so_nao_default: os defaults "
                   "ZERO invadiram o .goni");
    }
    // (2) O CAMPO INTEIRO VIAJA + o round-trip dump == dump(load(dump))
    {
        Scene a;
        const Handle h = a.create("vento");
        a.get(h)->addComponent<Transform3D>();
        WindTIC* w = a.get(h)->addComponent<WindTIC>();
        w->gustStrength = 2.5f;
        w->gustFreq = 0.8f;
        w->noiseScale = 4.0f;
        w->noiseSpeed = 1.5f;
        w->clampFields();
        const std::string dump = SceneSerializer::dump(a);
        EXPECT_MSG(countSub(dump, "\"gust\"") == 1 &&
                       countSub(dump, "\"gfreq\"") == 1 &&
                       countSub(dump, "\"nscale\"") == 1 &&
                       countSub(dump, "\"nspeed\"") == 1,
                   "vento_o_serializer_grava_so_nao_default: o campo "
                   "(rajada/ruído) NÃO viajou no .goni");
        Scene b;
        SceneSerializer::LoadCtx ctx;
        ASSERT(SceneSerializer::loadText(b, dump, ctx));
        const Handle hb = b.find("vento");
        ASSERT(hb.valid());
        const WindTIC* w2 = b.get(hb)->getComponent<WindTIC>();
        ASSERT(w2 != nullptr);
        EXPECT_MSG(nearEq(w2->gustStrength, 2.5f) &&
                       nearEq(w2->gustFreq, 0.8f) &&
                       nearEq(w2->noiseScale, 4.0f) &&
                       nearEq(w2->noiseSpeed, 1.5f),
                   "vento_o_serializer_grava_so_nao_default: o campo não "
                   "voltou do .goni (gust=%.3f gfreq=%.3f nscale=%.3f "
                   "nspeed=%.3f)",
                   static_cast<double>(w2->gustStrength),
                   static_cast<double>(w2->gustFreq),
                   static_cast<double>(w2->noiseScale),
                   static_cast<double>(w2->noiseSpeed));
        const std::string dump2 = SceneSerializer::dump(b);
        EXPECT_MSG(dump2 == dump,
                   "vento_o_serializer_grava_so_nao_default: o round-trip "
                   "não é byte a byte (dump(load(dump)) != dump)");
    }
}

// ---- PIN 8 — o GLSL replica a fórmula (a paridade por construção) ------
TEST(vento_o_glsl_replica_a_formula) {
    std::string shd;
    ASSERT(readFile(repoRoot() +
                        "/app/src/main/cpp/render/ParticleShader.h",
                    shd));
    const std::string glsl = test::stripCppComments(shd);
    // (1) o CAMPO no VS: o desvio é o windField do VÉRTICE (a aproximação
    // de Euler — o uWind·lt de sempre é o caso exato do campo constante)
    EXPECT_MSG(countSub(glsl, "p += windFieldGL(p, uTime) * localTime;") ==
                   1,
               "vento_o_glsl_replica_a_formula: o VS deixou de aplicar o "
               "campo no vértice");
    // (2) o hash e os cantos — as MESMAS constantes da CPU (a réplica
    // linha a linha; o pin aferra as expressões sem comentários)
    EXPECT_MSG(countSub(glsl, "x *= 0x7feb352du;") == 1 &&
                   countSub(glsl, "x *= 0x846ca68bu;") == 1,
               "vento_o_glsl_replica_a_formula: o hash do GLSL divergiu "
               "do lowbias32 da CPU");
    EXPECT_MSG(countSub(glsl, "uint(c.x) * 374761393u") == 1 &&
                   countSub(glsl, "uint(c.y) * 668265263u") == 1 &&
                   countSub(glsl, "uint(c.z) * 1274126177u") == 1,
               "vento_o_glsl_replica_a_formula: os cantos do GLSL não são "
               "os da CPU");
    // (3) o ruído viaja com o vento E o módulo nunca inverte — as MESMAS
    // expressões da CPU (o drift e o clamp)
    EXPECT_MSG(countSub(glsl, "(pos - uWindDir * drift) * "
                              "(1.0 / uWindNoise.x)") == 1,
               "vento_o_glsl_replica_a_formula: o domínio do ruído no "
               "GLSL não viaja com o vento");
    EXPECT_MSG(countSub(glsl, "if (mag < 0.0) {") == 1 &&
                   countSub(glsl, "mag = 0.0;") >= 1,
               "vento_o_glsl_replica_a_formula: o clamp do módulo "
               "negativo não existe no GLSL");
    // (4) o uWind antigo MORREU (nenhum zombie: o campo substituiu-o; os
    // uniforms do campo existem todos)
    EXPECT_MSG(countSub(glsl, "uniform vec3 uWind;") == 0,
               "vento_o_glsl_replica_a_formula: o uWind da F2 ficou "
               "pendurado (o campo substituiu-o — o zombie morre)");
    EXPECT_MSG(countSub(glsl, "uniform vec3 uWindDir;") == 1 &&
                   countSub(glsl, "uniform float uWindStrength;") == 1 &&
                   countSub(glsl, "uniform vec2 uWindGust;") == 1 &&
                   countSub(glsl, "uniform vec2 uWindNoise;") == 1,
               "vento_o_glsl_replica_a_formula: os uniforms do campo não "
               "estão todos no VS");
    // (5) A MESMA FÓRMULA DA CPU — o WindTIC.h tem o MESMO hash, o
    // MESMO deslize do domínio e a MESMA normalização das 2 oitavas
    std::string cpu;
    ASSERT(readFile(repoRoot() +
                        "/app/src/main/cpp/components/WindTIC.h",
                    cpu));
    const std::string cpus = test::stripCppComments(cpu);
    EXPECT_MSG(countSub(cpus, "x *= 0x7feb352du;") == 1 &&
                   countSub(cpus, "374761393u") == 1,
               "vento_o_glsl_replica_a_formula: o hash da CPU mudou (o "
               "GLSL replica o lowbias32 — uma fonte só)");
    EXPECT_MSG(countSub(cpus, "- dir.x * drift") == 1,
               "vento_o_glsl_replica_a_formula: o domínio na CPU não usa "
               "o MESMO agrupamento do GLSL (dir·drift)");
    EXPECT_MSG(countSub(cpus, "(1.0f / 1.5f)") == 1 &&
                   countSub(glsl, "* (1.0 / 1.5);") == 1,
               "vento_o_glsl_replica_a_formula: a normalização das 2 "
               "oitavas divergiu entre a CPU e o GLSL");
}

// ---- PIN 9 — nenhum perfil = byte a byte --------------------------------------
TEST(vento_o_nenhum_e_byte_a_byte) {
    const BodyShape bola = phys::Sphere{Vec3{0, 0, 0}, 0.5f};
    // (A) SEM WindTIC — o caminho de sempre
    Scene a;
    const Handle ra =
        makeBody(a, "bola", BodyType::Rigid, Vec3{0, 5, 0}, bola);
    const Handle sa =
        makeBody(a, "caixa", BodyType::Static, Vec3{3, 1, 3}, bola);
    phys::PhysicsSystem sysA;
    sysA.enabled = true;
    // (B) COM WindTIC forte — mas SEM perfil em corpo nenhum
    Scene b;
    const Handle rb =
        makeBody(b, "bola", BodyType::Rigid, Vec3{0, 5, 0}, bola);
    const Handle sb =
        makeBody(b, "caixa", BodyType::Static, Vec3{3, 1, 3}, bola);
    WindTIC* w = b.get(b.create("vento"))->addComponent<WindTIC>();
    w->windDirection[0] = 1.0f;
    w->windDirection[1] = 0.0f;
    w->windDirection[2] = 0.0f;
    w->windStrength = 10.0f;
    w->clampFields();
    phys::PhysicsSystem sysB;
    sysB.enabled = true;
    // 120 ticks: a trajetória do Rigid e o pos do Static são IGUAIS nos
    // dois mundos (EXATO — o perfil Nenhum não toca em número nenhum)
    for (int i = 0; i < 120; ++i) {
        sysA.tick(a, 1.0f / 60.0f);
        sysB.tick(b, 1.0f / 60.0f);
        const BodyComp* ba = a.get(ra)->getComponent<BodyComp>();
        const BodyComp* bb = b.get(rb)->getComponent<BodyComp>();
        EXPECT_MSG(ba->velocity.x == bb->velocity.x &&
                       ba->velocity.y == bb->velocity.y &&
                       ba->velocity.z == bb->velocity.z,
                   "vento_o_nenhum_e_byte_a_byte: o perfil Nenhum mexeu "
                   "no Rigid (tick %d: %.6f vs %.6f)", i,
                   (double)ba->velocity.x, (double)bb->velocity.x);
        if (ba->velocity.x != bb->velocity.x ||
            ba->velocity.y != bb->velocity.y ||
            ba->velocity.z != bb->velocity.z) {
            break;
        }
    }
    const Vec3 pa = a.get(sa)->getComponent<Transform3D>()->pos;
    const Vec3 pb = b.get(sb)->getComponent<Transform3D>()->pos;
    EXPECT_MSG(pa.x == pb.x && pa.y == pb.y && pa.z == pb.z,
               "vento_o_nenhum_e_byte_a_byte: o Static SEM perfil se "
               "mexeu com o vento na cena (%.4f vs %.4f)",
               (double)pa.x, (double)pb.x);
}

// ---- PIN 10 — a folha abana e assenta -----------------------------------------
TEST(vento_a_folha_abana_e_assenta) {
    Scene s;
    const Handle h = makeBody(s, "folha", BodyType::Static,
                              Vec3{0, 2, 0},
                              phys::Sphere{Vec3{0, 0, 0}, 0.3f});
    s.get(h)->getComponent<BodyComp>()->windProfile = WindProfile::Folha;
    WindTIC* w = s.get(s.create("vento"))->addComponent<WindTIC>();
    w->windStrength = 10.0f;   // vento CONSTANTE +x (a mola pura)
    w->clampFields();
    phys::PhysicsSystem sys;
    sys.enabled = true;
    const Vec3 rest = s.get(h)->getComponent<Transform3D>()->pos;
    PlaySnapshot snap;   // a pose de EDITOR (antes do Play)
    playSnapshotCapture(s, snap);
    i32 trocasDeSinal = 0;
    f32 velAntiga = 0.0f;
    f32 somaInicio = 0.0f, somaFim = 0.0f;
    for (int i = 0; i < 400; ++i) {   // ~6,7 s
        sys.tick(s, 1.0f / 60.0f);
        const BodyComp* b = s.get(h)->getComponent<BodyComp>();
        const f32 v = b->swayVel.x;
        if (i > 0 && ((v > 0.0f && velAntiga < 0.0f) ||
                      (v < 0.0f && velAntiga > 0.0f))) {
            ++trocasDeSinal;
        }
        velAntiga = v;
        if (i < 60) somaInicio += std::fabs(v);
        if (i >= 340) somaFim += std::fabs(v);
    }
    const Transform3D* tr = s.get(h)->getComponent<Transform3D>();
    const f32 off = tr->pos.x - rest.x;
    // (1) a folha INCLINA com o vento (a brisa move o corpo)
    EXPECT_MSG(off > 0.02f,
               "vento_a_folha_abana_e_assenta: a folha não inclinou com o "
               "vento (off=%.4f)", (double)off);
    // (2) o balanço é LIMITADO (a mola segura; a envolvente do ADR)
    EXPECT_MSG(off < 0.6f,
               "vento_a_folha_abana_e_assenta: o balanço fugiu ao teto "
               "(off=%.4f)", (double)off);
    // (3) ABANA de verdade (subamortecida: ζ=0.5 — o sinal da velocidade
    // troca pelo menos 2×)
    EXPECT_MSG(trocasDeSinal >= 2,
               "vento_a_folha_abana_e_assenta: a mola não oscila (ζ>=1? "
               "trocas=%d)", (int)trocasDeSinal);
    // (4) ASSENTA (a energia do fim < a do início)
    EXPECT_MSG(somaFim < somaInicio * 0.5f,
               "vento_a_folha_abana_e_assenta: o balanço não assenta "
               "(fim=%.4f início=%.4f)", (double)somaFim,
               (double)somaInicio);
    // (5) o restore do Play repõe o pos DE EDITOR E mata o estado do
    // balanço (o próximo Play volta a capturar o repouso — o PlaySnapshot)
    {
        for (int i = 0; i < 60; ++i) {   // mais Play — o offset persiste
            sys.tick(s, 1.0f / 60.0f);
        }
        playSnapshotRestore(s, snap);
        const BodyComp* b = s.get(h)->getComponent<BodyComp>();
        EXPECT_MSG(!b->swayInit && b->swayOff.x == 0.0f &&
                       nearEq(s.get(h)
                                  ->getComponent<Transform3D>()
                                  ->pos.x,
                              rest.x, 1e-4f),
                   "vento_a_folha_abana_e_assenta: o restore do Play não "
                   "repôs o pos/não matou o balanço");
    }
}

// ---- PIN 11 — a bola deriva, a folha voa, o nenhum fica -----------------------
TEST(vento_a_bola_deriva_e_a_folha_voa) {
    Scene s;
    const BodyShape bola = phys::Sphere{Vec3{0, 0, 0}, 0.5f};
    const Handle hf = makeBody(s, "folha", BodyType::Rigid,
                              Vec3{0, 20, 0}, bola);
    const Handle hb = makeBody(s, "bola", BodyType::Rigid,
                              Vec3{0, 20, 0}, bola);
    const Handle hn = makeBody(s, "pedra", BodyType::Rigid,
                              Vec3{0, 20, 0}, bola);
    s.get(hf)->getComponent<BodyComp>()->windProfile = WindProfile::Folha;
    s.get(hb)->getComponent<BodyComp>()->windProfile = WindProfile::Bola;
    s.get(hn)->getComponent<BodyComp>()->windProfile = WindProfile::Nenhum;
    WindTIC* w = s.get(s.create("vento"))->addComponent<WindTIC>();
    w->windStrength = 10.0f;
    w->clampFields();
    phys::PhysicsSystem sys;
    sys.enabled = true;
    for (int i = 0; i < 60; ++i) {   // 1 s em queda livre (sem chão)
        sys.tick(s, 1.0f / 60.0f);
    }
    const f32 vf = s.get(hf)->getComponent<BodyComp>()->velocity.x;
    const f32 vb = s.get(hb)->getComponent<BodyComp>()->velocity.x;
    const f32 vn = s.get(hn)->getComponent<BodyComp>()->velocity.x;
    EXPECT_MSG(vn == 0.0f,
               "vento_a_bola_deriva_e_a_folha_voa: o Nenhum derivou "
               "(v=%.5f — o caminho de sempre partiu-se)", (double)vn);
    EXPECT_MSG(vb > 0.05f && vb < 3.0f,
               "vento_a_bola_deriva_e_a_folha_voa: a bola não deriva pouco "
               "(v=%.4f — o π·r² com arrasto baixo)", (double)vb);
    EXPECT_MSG(vf > 8.0f,
               "vento_a_bola_deriva_e_a_folha_voa: a folha não voou "
               "(v=%.4f — a área alta e a massa ×0.1 convergem depressa)",
               (double)vf);
}

// ---- PIN 12 — o serializer do perfil (só o não-default) -----------------------
TEST(vento_o_serializer_windp_so_nao_default) {
    // (1) o default FICA FORA (byte a byte)
    {
        Scene c;
        makeBody(c, "pedra", BodyType::Static, Vec3{0, 0, 0},
                 phys::Sphere{Vec3{0, 0, 0}, 0.5f});
        const std::string dump = SceneSerializer::dump(c);
        EXPECT_MSG(countSub(dump, "\"windp\"") == 0,
                   "vento_o_serializer_windp_so_nao_default: o Nenhum "
                   "invadiu o .goni");
    }
    // (2) o perfil VIAJA + o round-trip + a defesa do loader
    {
        Scene a;
        const Handle h =
            makeBody(a, "folha", BodyType::Static, Vec3{0, 0, 0},
                     phys::Sphere{Vec3{0, 0, 0}, 0.5f});
        a.get(h)->getComponent<BodyComp>()->windProfile = WindProfile::Folha;
        const std::string dump = SceneSerializer::dump(a);
        EXPECT_MSG(countSub(dump, "\"windp\"") == 1,
                   "vento_o_serializer_windp_so_nao_default: o perfil não "
                   "viajou no .goni");
        Scene b;
        SceneSerializer::LoadCtx ctx;
        ASSERT(SceneSerializer::loadText(b, dump, ctx));
        const Handle hb = b.find("folha");
        ASSERT(hb.valid());
        const BodyComp* bc2 = b.get(hb)->getComponent<BodyComp>();
        ASSERT(bc2 != nullptr);
        EXPECT_MSG(bc2->windProfile == WindProfile::Folha,
                   "vento_o_serializer_windp_so_nao_default: o perfil não "
                   "voltou do .goni");
        EXPECT_MSG(SceneSerializer::dump(b) == dump,
                   "vento_o_serializer_windp_so_nao_default: o round-trip "
                   "não é byte a byte");
    }
}

// ---- PIN 13 — a corda: o prego segue o TIC -----------------------------------
TEST(corda_o_prego_segue_o_tic) {
    Scene s;
    const Handle h = s.create("corda");
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->pos = Vec3{1.0f, 5.0f, 2.0f};
    tr->updateWorld();
    RopeComp* rc = s.get(h)->addComponent<RopeComp>();
    rc->segments = 4;
    rc->length = 2.0f;
    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.tick(s, 1.0f / 60.0f);   // nasce esticada ao alto
    EXPECT_MSG(nearEq(rc->pts[0].x, 1.0f, 1e-4f) &&
                   nearEq(rc->pts[0].y, 5.0f, 1e-4f) &&
                   nearEq(rc->pts[0].z, 2.0f, 1e-4f),
               "corda_o_prego_segue_o_tic: o prego não nasce na origem do "
               "TIC");
    // o TIC MUDA DE SÍTIO — o prego segue (a corda pende do novo sítio)
    tr->pos = Vec3{3.0f, 6.0f, 4.0f};
    tr->updateWorld();
    sys.tick(s, 1.0f / 60.0f);
    EXPECT_MSG(nearEq(rc->pts[0].x, 3.0f, 1e-4f) &&
                   nearEq(rc->pts[0].y, 6.0f, 1e-4f) &&
                   nearEq(rc->pts[0].z, 4.0f, 1e-4f),
               "corda_o_prego_segue_o_tic: o prego não seguiu o TIC");
    // e a RESTO da corda segue o prego (as restrições puxam: depois de 90
    // ticks o último ponto está AO ALCANCE do prego — a corda não estica)
    for (int i = 0; i < 90; ++i) {
        sys.tick(s, 1.0f / 60.0f);
    }
    const Vec3 fim = rc->pts.back();
    const f32 dx = fim.x - 3.0f, dy = fim.y - 6.0f, dz = fim.z - 4.0f;
    EXPECT_MSG(std::sqrt(dx * dx + dy * dy + dz * dz) <= rc->length + 0.01f,
               "corda_o_prego_segue_o_tic: a corda esticou além do "
               "comprimento (o fim está a %.3f do prego, comprimento 2)",
               (double)std::sqrt(dx * dx + dy * dy + dz * dz));
}

// ---- PIN 14 — as restrições mantêm as distâncias ------------------------------
TEST(corda_as_restricoes_mantem_as_distancias) {
    Scene s;
    const Handle h = s.create("corda");
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->pos = Vec3{0, 3, 0};
    tr->updateWorld();
    RopeComp* rc = s.get(h)->addComponent<RopeComp>();
    rc->segments = 8;      // 9 pontos, elos de 2/8 = 0.25
    phys::PhysicsSystem sys;
    sys.enabled = true;
    for (int i = 0; i < 240; ++i) {   // 4 s — pende e assenta
        sys.tick(s, 1.0f / 60.0f);
    }
    const f32 sl = rc->segLen();
    bool ok = true;
    f32 pior = 0.0f;
    for (size_t i = 1; i < rc->pts.size(); ++i) {
        const Vec3 d = rc->pts[i] - rc->pts[i - 1];
        const f32 dist = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        const f32 err = std::fabs(dist - sl);
        if (err > pior) pior = err;
        if (err > 1e-3f) ok = false;
    }
    EXPECT_MSG(ok,
               "corda_as_restricoes_mantem_as_distancias: um elo fugiu ao "
               "comprimento (o pior erro é %.5f, o elo é %.5f)",
               (double)pior, (double)sl);
    // e a corda PENDE: o último ponto está LÁ EM BAIXO (a gravidade venceu
    // a pose de nascimento esticada ao alto)
    EXPECT_MSG(rc->pts.back().y < 3.0f - rc->length * 0.5f,
               "corda_as_restricoes_mantem_as_distancias: a corda não "
               "pendeu (o fim está a y=%.3f)",
               (double)rc->pts.back().y);
}

// ---- PIN 15 — o vento empurra a corda -----------------------------------------
TEST(corda_o_vento_empurra) {
    const f32 dt = 1.0f / 60.0f;
    // (A) SEM vento
    Scene a;
    {
        const Handle h = a.create("c");
        Transform3D* tr = a.get(h)->addComponent<Transform3D>();
        tr->pos = Vec3{0, 3, 0};
        tr->updateWorld();
        a.get(h)->addComponent<RopeComp>();
    }
    // (B) COM vento +x constante
    Scene b;
    {
        const Handle h = b.create("c");
        Transform3D* tr = b.get(h)->addComponent<Transform3D>();
        tr->pos = Vec3{0, 3, 0};
        tr->updateWorld();
        b.get(h)->addComponent<RopeComp>();
        WindTIC* w = b.get(b.create("vento"))->addComponent<WindTIC>();
        w->windStrength = 10.0f;
        w->clampFields();
    }
    phys::PhysicsSystem sysA, sysB;
    sysA.enabled = true;
    sysB.enabled = true;
    for (int i = 0; i < 240; ++i) {
        sysA.tick(a, dt);
        sysB.tick(b, dt);
    }
    const RopeComp* ra =
        a.get(a.find("c"))->getComponent<RopeComp>();
    const RopeComp* rb =
        b.get(b.find("c"))->getComponent<RopeComp>();
    EXPECT_MSG(rb->pts.back().x > ra->pts.back().x + 0.05f,
               "corda_o_vento_empurra: o vento não empurrou a corda "
               "(com vento x=%.4f, sem vento x=%.4f)",
               (double)rb->pts.back().x, (double)ra->pts.back().x);
}

// ---- PIN 16 — a corda BATE no colisor -----------------------------------------
TEST(corda_bate_no_colisor) {
    Scene s;
    // a caixa sob o prego: topo em y=1 (a corda de 2,0 pendurada a y=3
    // chega ao 0 — TEM de bater no topo da caixa e ficar POR CIMA)
    const Handle hcaixa =
        makeBody(s, "caixa", BodyType::Static, Vec3{0, 0.5f, 0},
                 phys::OBB{Vec3{0, 0, 0}, Vec3{1.0f, 0.5f, 1.0f},
                           Quat::identity()});
    (void)hcaixa;
    const Handle h = s.create("corda");
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->pos = Vec3{0, 3, 0};
    tr->updateWorld();
    RopeComp* rc = s.get(h)->addComponent<RopeComp>();
    rc->segments = 8;
    rc->length = 2.0f;
    phys::PhysicsSystem sys;
    sys.enabled = true;
    for (int i = 0; i < 240; ++i) {
        sys.tick(s, 1.0f / 60.0f);
    }
    bool fora = true;
    f32 pior = -1e9f;
    for (const Vec3& p : rc->pts) {
        // dentro da pegada da caixa (|x|<1, |z|<1): o ponto tem de estar
        // ACIMA do topo (y >= 1 − o raio... o push-out assenta à superfície
        // + raio: y >= 1 + raio − tolerância)
        if (p.x > -1.0f && p.x < 1.0f && p.z > -1.0f && p.z < 1.0f) {
            if (p.y < pior) pior = p.y;
            if (p.y < 1.0f - 1e-3f) fora = false;
        }
    }
    EXPECT_MSG(fora,
               "corda_bate_no_colisor: um ponto da corda entrou na caixa "
               "(o mais baixo dentro da pegada está a y=%.4f; o topo é 1)",
               (double)pior);
    // e a corda NÃO atravessou para o chão (o fim está na caixa, não a y=0)
    EXPECT_MSG(rc->pts.back().y > 1.0f,
               "corda_bate_no_colisor: a corda atravessou a caixa (o fim "
               "está a y=%.4f)",
               (double)rc->pts.back().y);
}

// ---- PIN 17 — o serializer da corda (só o não-default) -------------------------
TEST(corda_o_serializer_so_nao_default) {
    // (1) os defaults FORA (o .goni de sempre fica igual)
    {
        Scene c;
        const Handle h = c.create("c");
        c.get(h)->addComponent<Transform3D>();
        c.get(h)->addComponent<RopeComp>();
        const std::string dump = SceneSerializer::dump(c);
        EXPECT_MSG(countSub(dump, "\"RopeComp\"") == 1,
                   "corda_o_serializer_so_nao_default: a corda não viajou "
                   "no .goni");
        EXPECT_MSG(countSub(dump, "\"segs\"") == 0 &&
                       countSub(dump, "\"len\"") == 0 &&
                       countSub(dump, "\"r\"") == 0,
                   "corda_o_serializer_so_nao_default: os defaults da "
                   "corda invadiram o .goni");
    }
    // (2) os valores VIAJAM + o round-trip + o runtime NUNCA viaja
    {
        Scene a;
        const Handle h = a.create("corda");
        a.get(h)->addComponent<Transform3D>();
        RopeComp* rc = a.get(h)->addComponent<RopeComp>();
        rc->segments = 12;
        rc->length = 5.0f;
        rc->radius = 0.2f;
        const std::string dump = SceneSerializer::dump(a);
        EXPECT_MSG(countSub(dump, "\"segs\"") == 1 &&
                       countSub(dump, "\"len\"") == 1 &&
                       countSub(dump, "\"r\"") == 1,
                   "corda_o_serializer_so_nao_default: os valores da "
                   "corda não viajaram inteiros");
        Scene b;
        SceneSerializer::LoadCtx ctx;
        ASSERT(SceneSerializer::loadText(b, dump, ctx));
        const Handle hb = b.find("corda");
        ASSERT(hb.valid());
        const RopeComp* r2 = b.get(hb)->getComponent<RopeComp>();
        ASSERT(r2 != nullptr);
        EXPECT_MSG(r2->segments == 12 && nearEq(r2->length, 5.0f) &&
                       nearEq(r2->radius, 0.2f) && !r2->init &&
                       r2->pts.empty(),
                   "corda_o_serializer_so_nao_default: a corda não voltou "
                   "limpa do .goni (segs=%d len=%.2f r=%.2f init=%d)",
                   (int)r2->segments, (double)r2->length,
                   (double)r2->radius, (int)r2->init);
        EXPECT_MSG(SceneSerializer::dump(b) == dump,
                   "corda_o_serializer_so_nao_default: o round-trip não é "
                   "byte a byte");
    }
}

// ---- PIN 18 — o render por linha ----------------------------------------------
TEST(corda_o_render_por_linha) {
    RopeRender rr;
    ASSERT(rr.init());
    // a identidade como VP (o stub não olha — o RETURN afere a conta)
    const f32 vp[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const f32 col[4] = {1.0f, 0.5f, 0.2f, 1.0f};
    Vec3 pts[9];   // 8 elos → 16 vértices de LINHA
    for (int i = 0; i < 9; ++i) {
        pts[i] = Vec3{0.0f, 2.0f - 0.25f * i, 0.0f};
    }
    glstub::reset();
    const DrawStats st = rr.draw(vp, pts, 9, col);
    EXPECT_MSG(st.drawCalls == 1,
               "corda_o_render_por_linha: o draw deixou de ser 1 call "
               "(%u)", st.drawCalls);
    EXPECT_MSG(st.vertices == 16,
               "corda_o_render_por_linha: 8 elos deviam dar 16 vértices "
               "de linha (saíram %u)", st.vertices);
    EXPECT_MSG(glstub::stats.drawArraysCalls == 1,
               "corda_o_render_por_linha: o glDrawArrays não correu 1× "
               "(%d)", glstub::stats.drawArraysCalls);
    // o TETO: 26 pontos (> kMaxPts 25) não desenha NADA (a defesa)
    Vec3 muitos[26];
    const DrawStats st2 = rr.draw(vp, muitos, 26, col);
    EXPECT_MSG(st2.drawCalls == 0,
               "corda_o_render_por_linha: o teto de 25 pontos não "
               "defendeu (desenhou %u vértices)", st2.vertices);
    rr.destroy();
    EXPECT_MSG(!rr.ok(), "corda_o_render_por_linha: o destroy não limpou");
}

// ---- PIN 19 — a V.ONI lê o vento (windForce) ----------------------------------
TEST(windforce_a_voni_le_a_forca_do_tic_dono) {
    // a cena: o TIC dono (Transform em (1,2,3) + Script) + o vento com
    // rajada e ruído (o campo INTEIRO tem de chegar ao script)
    Scene s;
    const Handle h = s.create("sensor");
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->pos = Vec3{1.0f, 2.0f, 3.0f};
    tr->updateWorld();
    ScriptComp* sc = s.get(h)->addComponent<ScriptComp>();
    sc->source =
        "v++@+f=0.0\n"
        "central main { on moment { f=windForce() } allmoments { } }";
    WindTIC* w = s.get(s.create("vento"))->addComponent<WindTIC>();
    w->windStrength = 4.0f;
    w->gustStrength = 2.0f;
    w->gustFreq = 1.0f;
    w->noiseScale = 5.0f;
    w->noiseSpeed = 1.5f;
    w->clampFields();
    // o RELÓGIO da física (o hook do main liga o g_physics.windTime; o
    // pin usa um valor FIXO — determinístico)
    const f32 tRelogio = 3.25f;
    voni_engine::WindClockFn clockFn = [tRelogio] { return tRelogio; };
    // o valor ESPERADO: a FONTE ÚNICA windAt na posição do TIC dono
    const Vec3 esperado = windAt(*w, Vec3{1.0f, 2.0f, 3.0f}, tRelogio);
    const f64 modulo = std::sqrt((f64)(esperado.x * esperado.x +
                                       esperado.y * esperado.y +
                                       esperado.z * esperado.z));
    voni::EngineHost host(s, h, nullptr, nullptr, nullptr, nullptr,
                          nullptr, nullptr, &clockFn);
    voni::Error err;
    voni::Script script = voni::Script::compile(sc->source.c_str(), err);
    EXPECT_MSG(err.ok, "windforce_a_voni_le_a_forca_do_tic_dono: o "
                       "script não compilou (%s)",
               err.message.c_str());
    if (!err.ok) {
        return;
    }
    EXPECT_MSG(script.runStart(host, err),
               "windforce_a_voni_le_a_forca_do_tic_dono: o run falhou "
               "(%s)",
               err.message.c_str());
    if (!script.started()) {
        return;
    }
    auto ex = script.exported();
    ASSERT(ex.size() == 1);
    EXPECT_MSG(ex[0].value.t == voni::Type::Num &&
                   std::fabs(ex[0].value.n - modulo) < 1e-3,
               "windforce_a_voni_le_a_forca_do_tic_dono: o script leu "
               "%.5f, o campo no TIC dá %.5f",
               ex[0].value.n, modulo);
}

// ---- PIN 20 — windForce com PONTO e SEM vento --------------------------------
TEST(windforce_o_ponto_e_o_silencio) {
    // (A) COM PONTO: windForce(x, y, z) lê o CAMPO no ponto
    {
        Scene s;
        const Handle h = s.create("sensor");
        s.get(h)->addComponent<Transform3D>();
        ScriptComp* sc = s.get(h)->addComponent<ScriptComp>();
        sc->source =
            "v++@+f=0.0\n"
            "central main { on moment { f=windForce(10.0, 2.0, 3.0) } "
            "allmoments { } }";
        WindTIC* w = s.get(s.create("vento"))->addComponent<WindTIC>();
        w->windStrength = 4.0f;
        w->clampFields();
        const f32 t0 = 2.5f;
        voni_engine::WindClockFn clockFn = [t0] { return t0; };
        const Vec3 esp = windAt(*w, Vec3{10.0f, 2.0f, 3.0f}, t0);
        const f64 modulo = std::sqrt((f64)(esp.x * esp.x + esp.y * esp.y +
                                           esp.z * esp.z));
        voni::EngineHost host(s, h, nullptr, nullptr, nullptr, nullptr,
                              nullptr, nullptr, &clockFn);
        voni::Error err;
        voni::Script script = voni::Script::compile(sc->source.c_str(), err);
        ASSERT(err.ok);
        ASSERT(script.runStart(host, err));
        auto ex = script.exported();
        ASSERT(ex.size() == 1);
        EXPECT_MSG(std::fabs(ex[0].value.n - modulo) < 1e-3,
                   "windforce_o_ponto_e_o_silencio: o ponto não foi lido "
                   "(o script leu %.5f, o campo dá %.5f)",
                   ex[0].value.n, modulo);
    }
    // (B) SEM VENTO: 0 (o silêncio da F1 — NÃO é erro)
    {
        Scene s;
        const Handle h = s.create("sensor");
        s.get(h)->addComponent<Transform3D>();
        ScriptComp* sc = s.get(h)->addComponent<ScriptComp>();
        sc->source =
            "v++@+f=-1.0\n"
            "central main { on moment { f=windForce(0, 0, 0) } "
            "allmoments { } }";
        voni::EngineHost host(s, h, nullptr, nullptr, nullptr, nullptr,
                              nullptr, nullptr, nullptr);
        voni::Error err;
        voni::Script script = voni::Script::compile(sc->source.c_str(), err);
        ASSERT(err.ok);
        ASSERT(script.runStart(host, err));
        auto ex = script.exported();
        ASSERT(ex.size() == 1);
        EXPECT_MSG(ex[0].value.n == 0.0,
                   "windforce_o_ponto_e_o_silencio: sem WindTIC a força "
                   "não é 0 (leu %.5f)",
                   ex[0].value.n);
    }
}

// ---- PIN 21 — o registo: a corda é o id 20 (NO FIM, ids intactos) ------------
TEST(corda_o_registo_e_o_id_20) {
    Scene s;
    ComponentStore& store = s.components();
    // o Collider CONTINUA a ser o 19 (a casa de sempre — ids intactos) e a
    // corda entra DEPOIS (o NO FIM do registry — a regra da 1.2.6)
    EXPECT_MSG(store.registry().find("Collider") == 19,
               "corda_o_registo_e_o_id_20: o Collider deixou de ser o 19");
    EXPECT_MSG(store.registry().find("RopeComp") == 20,
               "corda_o_registo_e_o_id_20: a corda não é o id 20 (NO FIM)");
    // o create pelo nome funciona (o loader usa este caminho)
    const Handle h = s.create("c");
    EXPECT_MSG(store.registry().create("RopeComp", store, h),
               "corda_o_registo_e_o_id_20: o create por nome falhou");
    EXPECT_MSG(store.get<RopeComp>(h) != nullptr,
               "corda_o_registo_e_o_id_20: o get<RopeComp> falhou");
}
