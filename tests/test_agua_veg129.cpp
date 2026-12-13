// tests/test_agua_veg129.cpp — 1.2.9 (ADR-006): A ÁGUA (nível SIMPLES) E A
// VEGETAÇÃO.
//
// Os pins da fase (os critérios de aceitação do ADR-006 + a auditoria):
//   agua_a_formula_e_pura_e_deterministica — a waveHeightAt é PURA: a
//       mesma (x,z,t) → o MESMO valor; o campo VARIA no espaço e no
//       tempo; waveHeight 0 devolve EXATAMENTE 0 (o espelho morto).
//   agua_a_onda_viaja_na_direcao_do_vento — a crista da onda principal
//       (na direção do vento) AVANÇA a ω/k u/s (a fase = k·(d·p) − ω·t
//       — o padrão uWind×t da casa).
//   agua_o_teto_da_amplitude — a onda vive em [−waveHeight, +waveHeight]
//       (a soma das 2 senos ×0.5 nunca passa da amplitude declarada).
//   agua_o_serializer_grava_so_nao_default — os defaults FORA; os campos
//       viajam; o round-trip dump==dump(load(dump)) é o contrato.
//   agua_o_glsl_replica_a_formula — o VS da água copia LINHA A LINHA as
//       constantes e a fórmula da CPU (WaterComp.h) e o FS traz o
//       Fresnel de 2 termos (céu+sol) + o alpha por distância + o
//       `precision highp int;` (a LIÇÃO P0 do GE8320).
//   agua_a_flutuacao_e_a_mesma_formula — o corpo Rigid DENTRO da pegada
//       flutua (sobe/assenta à volta da superfície da MESMA fórmula);
//       FORA da pegada cai como SEM água (byte a byte de trajetória).
//   agua_o_render_da_agua — 1 draw call GL_TRIANGLES com a tesselação
//       da meia-largura (o teto 64), o blend contado no stub, o destroy
//       limpa.
//   agua_veg_o_registo_e_os_ids — o registry tem 23 (a água é o 21, a
//       vegetação é o 22 — NO FIM, ids intactos); o create por NOME
//       funciona para os DOIS.
//   veg_o_plantio_e_deterministico — a MESMA semente planta o MESMO
//       campo; sementes diferentes plantam diferente; todas dentro do
//       disco; a distribuição é UNIFORME (sem empilhar no centro).
//   veg_o_teto_de_contagem_por_area — a contagem = density×π·r² CLAMPADA
//       ao teto kMaxInstances (a spec do dono: «teto de contagem por
//       área»).
//   veg_os_perfis_por_tipo — capim/arbusto → Folha; árvore → Arvore (a
//       tabela kWindProfiles da 1.2.8 manda no abano).
//   veg_o_serializer_so_nao_default — idem o da água.
//   veg_o_render_instanciado — 1 draw call INSTANCIADO (o MESMO molde
//       das partículas), 4×count vértices, o teto defende.
//   veg_o_glsl_replica_o_campo — o VS da vegetação copia o windFieldGL
//       (o MESMO GLSL das partículas) + o abano pelo perfil (uSway ×
//       topness — a raiz fica) + o discard do MASK.
//   agua_veg_os_presets_do_menu — os kinds novos no FIM (Agua=18,
//       Vegetacao=19, Count=20) + o preset cria Transform+comp certos.
//   agua_veg_o_clamp_e_a_defesa — o clampFields saneia os NaN e corta
//       aos tetos (os DOIS componentes).
//   aguaaltura_a_voni_le_a_superficie — o script lê a altura da água
//       (a MESMA surfaceAt da física) na posição do TIC dono e no ponto.
//   aguaaltura_o_silencio — sem água na cena: 0 (NÃO é erro).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.9.md):
//   M-Aa — o teto da amplitude sem o ×0.5 (a soma das senos direta) →
//          agua_o_teto_da_amplitude FALHOU: a onda fugiu a ±waveHeight.
//   M-Ab — a flutuação lê a superfície SEM a onda (origem fixa) →
//          agua_a_flutuacao_e_a_mesma_formula FALHOU: o corpo assentou
//          na origem em vez de seguir a onda.
//   M-Ac — o serializer da água sem o "wave" → o pin do serializer FALHOU.
//   M-Va — o teto do plantio removido (o clamp do vegCount) →
//          veg_o_teto_de_contagem_por_area FALHOU.
//   M-Vb — o abano do VS sem o windFieldGL (o uWind zombie) →
//          veg_o_glsl_replica_o_campo FALHOU.
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "components/BodyComp.h"
#include "components/Transform3D.h"
#include "components/WindTIC.h"
#include "components/WaterComp.h"
#include "components/VegetationComp.h"
#include "core/Presets.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "core/ComponentRegistry.h"
#include "physics/PhysicsSystem.h"
#include "render/WaterRender.h"
#include "render/WaterShader.h"
#include "render/VegetationRender.h"
#include "render/VegetationShader.h"
#include "voni/Voni.h"
#include "voni/VoniEngineHost.h"
#include "components/ScriptComp.h"
#include <GLES3/gl3.h>   // o stub (as stats do draw)

using namespace vv;

namespace {

std::string repoRoot() {
    if (const char* e = std::getenv("GONI_ROOT_OVERRIDE")) return e;
#ifdef REPO_ROOT
    return REPO_ROOT;
#else
    return ".";
#endif
}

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

} // namespace

// ---- PIN 1 — a fórmula é PURA e determinística ------------------------------
TEST(agua_a_formula_e_pura_e_deterministica) {
    WaterComp w;
    w.waveHeight = 0.15f;
    const f32 wind[3] = {1.0f, 0.0f, 0.0f};
    // (A) a MESMA entrada → o MESMO valor (determinismo EXATO)
    const f32 h1 = agua::waveHeightAt(w, 3.7f, -2.2f, 1.234f, wind);
    const f32 h2 = agua::waveHeightAt(w, 3.7f, -2.2f, 1.234f, wind);
    EXPECT_MSG(h1 == h2,
               "agua_a_formula_e_pura_e_deterministica: o determinismo "
               "partiu (%.6f vs %.6f)",
               (double)h1, (double)h2);
    // (B) o campo VARIA no espaço e no tempo
    bool varEspaco = false;
    bool varTempo = false;
    for (int i = 0; i < 64; ++i) {
        const f32 x = -6.0f + 0.31f * i;
        const f32 z = -4.0f + 0.17f * i;
        if (!nearEq(agua::waveHeightAt(w, x, z, 0.5f, wind),
                   agua::waveHeightAt(w, x + 0.01f, z, 0.5f, wind), 1e-6f)) {
            varEspaco = true;
        }
        if (!nearEq(agua::waveHeightAt(w, x, z, 0.5f, wind),
                    agua::waveHeightAt(w, x, z, 0.6f, wind), 1e-6f)) {
            varTempo = true;
        }
    }
    EXPECT_MSG(varEspaco && varTempo,
               "agua_a_formula_e_pura_e_deterministica: a onda não varia "
               "no espaço (%d) nem no tempo (%d)",
               (int)varEspaco, (int)varTempo);
    // (C) waveHeight 0 = o espelho MORTO (EXATAMENTE 0 — o plano parado)
    WaterComp morta;
    morta.waveHeight = 0.0f;
    for (int i = 0; i < 128; ++i) {
        const f32 x = -9.0f + 0.14f * i;
        const f32 z = 3.0f - 0.09f * i;
        const f32 h = agua::waveHeightAt(morta, x, z, 0.77f * i, wind);
        EXPECT_MSG(h == 0.0f,
                   "agua_a_formula_e_pura_e_deterministica: o espelho "
                   "morto ondulou (%.6f no instante %d)",
                   (double)h, i);
        if (h != 0.0f) {
            return;
        }
    }
    // (D) a surfaceAt soma a ORIGEM (a leitura da física e do script)
    EXPECT_MSG(nearEq(agua::surfaceAt(w, 2.0f, 3.7f, -2.2f, 1.5f, wind),
                      2.0f + agua::waveHeightAt(w, 3.7f, -2.2f, 1.5f, wind)),
               "agua_a_formula_e_pura_e_deterministica: a surfaceAt não "
               "é a origem + a onda");
}

// ---- PIN 2 — a onda VIAJA na direção do vento (o padrão uWind×t) ------------
TEST(agua_a_onda_viaja_na_direcao_do_vento) {
    WaterComp w;
    w.waveHeight = 0.3f;
    const f32 wind[3] = {1.0f, 0.0f, 0.0f};   // +x: d1=(1,0), d2=(0,1)
    // na linha z=0 a onda 2 (que viaja em z) é CONSTANTE em x — o MÁXIMO
    // da soma anda com a crista da onda 1 a exatamente ω1/k1 u/s
    const f32 vel = agua::kOmega1 / agua::waveK1();   // a velocidade de fase
    f32 melhor = -1e30f;
    f32 xMelhor = 0.0f;
    const f32 passo = 0.002f;
    for (f32 x = 0.0f; x <= agua::kLambda1; x += passo) {
        const f32 h = agua::waveHeightAt(w, x, 0.0f, 0.0f, wind);
        if (h > melhor) {
            melhor = h;
            xMelhor = x;
        }
    }
    const f32 dt = 1.25f;
    f32 melhor2 = -1e30f;
    f32 xMelhor2 = 0.0f;
    for (f32 x = vel * dt; x <= vel * dt + agua::kLambda1; x += passo) {
        const f32 h = agua::waveHeightAt(w, x, 0.0f, dt, wind);
        if (h > melhor2) {
            melhor2 = h;
            xMelhor2 = x;
        }
    }
    // a crista em t=dt está em xMelhor + vel·dt (mod λ1) — o AVANÇO é
    // 0 para a componente que viaja (a onda 2 é CONSTANTE em x na linha
    // z=0 — só soma um offset que não move o argmax)
    f32 avanco = xMelhor2 - vel * dt - xMelhor;
    while (avanco < -agua::kLambda1 * 0.5f) avanco += agua::kLambda1;
    while (avanco > agua::kLambda1 * 0.5f) avanco -= agua::kLambda1;
    EXPECT_MSG(std::fabs(avanco) < 4.0f * passo,
               "agua_a_onda_viaja_na_direcao_do_vento: a crista andou "
               "%.4f em vez de 0 (a onda não viaja a ω/k)",
               (double)avanco);
}

// ---- PIN 3 — o TETO da amplitude (±waveHeight) ------------------------------
TEST(agua_o_teto_da_amplitude) {
    WaterComp w;
    w.waveHeight = 0.25f;
    const f32 wind[3] = {0.6f, 0.0f, -0.8f};   // nem eixo, nem unitário
    // o clampFields NORMALIZA (o contrato do componente)
    WaterComp wc = w;
    (void)wc;
    f32 maior = -1e30f;
    f32 menor = 1e30f;
    for (int i = 0; i < 4000; ++i) {
        const f32 x = -23.0f + 0.011f * i;
        const f32 z = 17.0f - 0.007f * i;
        const f32 t = 0.0031f * i;
        const f32 h = agua::waveHeightAt(w, x, z, t, wind);
        if (h > maior) maior = h;
        if (h < menor) menor = h;
    }
    EXPECT_MSG(maior <= w.waveHeight + 1e-4f,
               "agua_o_teto_da_amplitude: a onda fugiu ao teto (o maior "
               "foi %.6f, o teto é %.3f)",
               (double)maior, (double)w.waveHeight);
    EXPECT_MSG(menor >= -w.waveHeight - 1e-4f,
               "agua_o_teto_da_amplitude: a onda fundiu ao piso (o menor "
               "foi %.6f, o piso é %.3f)",
               (double)menor, (double)-w.waveHeight);
    EXPECT_MSG(agua::waveMax(w) == w.waveHeight,
               "agua_o_teto_da_amplitude: o waveMax não afere o teto");
}

// ---- PIN 4 — o serializer da água (só o não-default) ------------------------
TEST(agua_o_serializer_grava_so_nao_default) {
    // (1) os defaults FORA (um TIC de água de fábrica grava "type" só)
    {
        Scene c;
        const Handle h = c.create("c");
        c.get(h)->addComponent<Transform3D>();
        c.get(h)->addComponent<WaterComp>();
        const std::string dump = SceneSerializer::dump(c);
        EXPECT_MSG(countSub(dump, "\"AguaComp\"") == 1,
                   "agua_o_serializer_grava_so_nao_default: a água não "
                   "viajou no .goni");
        EXPECT_MSG(countSub(dump, "\"wave\"") == 0 &&
                       countSub(dump, "\"alpha\"") == 0 &&
                       countSub(dump, "\"cor\"") == 0,
                   "agua_o_serializer_grava_so_nao_default: os defaults "
                   "da água invadiram o .goni");
    }
    // (2) os valores VIAJAM + o round-trip byte a byte
    {
        Scene a;
        const Handle h = a.create("lago");
        a.get(h)->addComponent<Transform3D>();
        WaterComp* wa = a.get(h)->addComponent<WaterComp>();
        wa->waveHeight = 0.32f;
        wa->alpha = 0.8f;
        wa->color[0] = 0.05f;
        wa->color[1] = 0.5f;
        wa->color[2] = 0.7f;
        const std::string dump = SceneSerializer::dump(a);
        EXPECT_MSG(countSub(dump, "\"wave\"") == 1 &&
                       countSub(dump, "\"alpha\"") == 1 &&
                       countSub(dump, "\"cor\"") == 1,
                   "agua_o_serializer_grava_so_nao_default: os valores da "
                   "água não viajaram inteiros");
        Scene b;
        SceneSerializer::LoadCtx ctx;
        ASSERT(SceneSerializer::loadText(b, dump, ctx));
        const Handle hb = b.find("lago");
        ASSERT(hb.valid());
        const WaterComp* wb = b.get(hb)->getComponent<WaterComp>();
        ASSERT(wb != nullptr);
        EXPECT_MSG(nearEq(wb->waveHeight, 0.32f) &&
                       nearEq(wb->alpha, 0.8f) &&
                       nearEq(wb->color[0], 0.05f) &&
                       nearEq(wb->color[1], 0.5f) &&
                       nearEq(wb->color[2], 0.7f) && wb->active,
                   "agua_o_serializer_grava_so_nao_default: a água não "
                   "voltou inteira do .goni");
        EXPECT_MSG(SceneSerializer::dump(b) == dump,
                   "agua_o_serializer_grava_so_nao_default: o round-trip "
                   "não é byte a byte");
    }
}

// ---- PIN 5 — o GLSL replica a fórmula (a paridade por construção) ----------
TEST(agua_o_glsl_replica_a_formula) {
    std::string shd;
    ASSERT(readFile(repoRoot() +
                        "/app/src/main/cpp/render/WaterShader.h",
                    shd));
    const std::string glsl = test::stripCppComments(shd);
    // (1) as MESMAS CONSTANTES da CPU (λ e ω das 2 ondas — uma fonte só)
    EXPECT_MSG(countSub(glsl, "* (6.2831853 / 3.0)") == 2,
               "agua_o_glsl_replica_a_formula: o k1 do GLSL não é o "
               "2π/λ1 da CPU (2 leituras: a fase e a derivada)");
    EXPECT_MSG(countSub(glsl, "* (6.2831853 / 1.7)") == 2,
               "agua_o_glsl_replica_a_formula: o k2 do GLSL não é o "
               "2π/λ2 da CPU");
    EXPECT_MSG(countSub(glsl, "- uTime * 1.6;") == 2 &&
                   countSub(glsl, "- uTime * 2.7;") == 2,
               "agua_o_glsl_replica_a_formula: os ω do GLSL não são os "
               "da CPU (a fase viaja a ω — o padrão uWind×t; 2 leituras: "
               "a onda e a derivada)");
    // (2) a fórmula da ONDA (a MESMA conta da CPU, a MESMA ordem)
    EXPECT_MSG(countSub(glsl, "return uWave * 0.5 * (sin(ph1) + "
                              "sin(ph2));") == 1,
               "agua_o_glsl_replica_a_formula: a fórmula da onda do GLSL "
               "divergiu da CPU (wave·0.5·(sin+sin))");
    // (3) a direção do vento PROJETADA no plano XZ + a perpendicular
    EXPECT_MSG(countSub(glsl, "normalize(uWindDir.xz)") == 1 &&
                   countSub(glsl, "vec2(-d1.y, d1.x)") == 2,
               "agua_o_glsl_replica_a_formula: as direções d1/d2 do GLSL "
               "não são as da CPU (o vento no plano + a perpendicular; a "
               "d2 lê-se na onda E na derivada)");
    // (4) o FRESNEL DE 2 TERMOS (o céu do raio refletido + o sol) e o
    // SCHLICK com o F0 da água
    EXPECT_MSG(countSub(glsl, "0.02 + 0.98 * pow(1.0 - ndv, 5.0)") == 1,
               "agua_o_glsl_replica_a_formula: o Schlick do Fresnel "
               "divergiu (F0=0.02 da água)");
    EXPECT_MSG(countSub(glsl, "mix(uHorizon, uZenith, clamp(r.y, 0.0, "
                              "1.0))") == 1,
               "agua_o_glsl_replica_a_formula: o TERMO DO CÉU (o "
               "gradiente do raio refletido) não existe no FS");
    EXPECT_MSG(countSub(glsl, "pow(max(dot(r, uSunDir), 0.0), 96.0)") == 1,
               "agua_o_glsl_replica_a_formula: o TERMO DO SOL (o "
               "especular na direção do sol) não existe no FS");
    // (5) o ALPHA por distância (o kAlphaFar da CPU — 20 u) + a LIÇÃO P0
    EXPECT_MSG(countSub(glsl, "clamp(dist / 20.0, 0.0, 1.0)") == 1,
               "agua_o_glsl_replica_a_formula: o alpha por distância não "
               "usa o kAlphaFar da CPU (20 u)");
    // 1.2.26 (CONTRACT CHANGE documentada): o FALLBACK SIMPLES
    // (kFragmentSimpleSrc — cor+alpha sem Fresnel) traz TAMBÉM o
    // «precision highp int;» — a LIÇÃO P0 agora conta 2 (o shader COMPLETO
    // e o SIMPLES garantido; nenhum dos dois a perde)
    EXPECT_MSG(countSub(glsl, "precision highp int;") == 2,
               "agua_o_glsl_replica_a_formula: a LIÇÃO P0 morreu (o FS "
               "precisa do highp int desde o 1.º dia)");
    // (6) a CPU tem as MESMAS constantes (a fonte única WaterComp.h)
    std::string cpu;
    ASSERT(readFile(repoRoot() +
                        "/app/src/main/cpp/components/WaterComp.h",
                    cpu));
    const std::string cpus = test::stripCppComments(cpu);
    EXPECT_MSG(countSub(cpus, "kLambda1 = 3.0f") == 1 &&
                   countSub(cpus, "kLambda2 = 1.7f") == 1 &&
                   countSub(cpus, "kOmega1  = 1.6f") == 1 &&
                   countSub(cpus, "kOmega2  = 2.7f") == 1,
               "agua_o_glsl_replica_a_formula: as constantes da CPU "
               "mudaram (o GLSL replica-as — uma fonte só)");
}

// ---- PIN 6 — a flutuação usa a MESMA fórmula (física↔visual) ---------------
TEST(agua_a_flutuacao_e_a_mesma_formula) {
    const BodyShape bola = phys::Sphere{Vec3{0, 0, 0}, 0.5f};
    const f32 dt = 1.0f / 60.0f;
    // (A) DENTRO da pegada: a bola flutua (assenta à volta da superfície
    // da MESMA fórmula — a leitura da física é a waveHeightAt/surfaceAt)
    {
        Scene s;
        makeBody(s, "boia", BodyType::Rigid, Vec3{0.0f, 2.0f, 0.0f}, bola);
        const Handle hw = s.create("lago");
        Transform3D* tw = s.get(hw)->addComponent<Transform3D>();
        tw->pos = Vec3{0.0f, 0.0f, 0.0f};
        tw->scale = Vec3{4.0f, 1.0f, 4.0f};   // a pegada 8×8 u
        tw->updateWorld();
        WaterComp* wc = s.get(hw)->addComponent<WaterComp>();
        wc->waveHeight = 0.15f;
        phys::PhysicsSystem sys;
        sys.enabled = true;
        // 6 s de tick: a bola cai, toca a água e ASSENTA no balanço
        for (int i = 0; i < 360; ++i) {
            sys.tick(s, dt);
        }
        const Transform3D* tr =
            s.get(s.find("boia"))->getComponent<Transform3D>();
        ASSERT(tr != nullptr);
        // o equilíbrio: submersão = 1/kEmpuxo = 0.4 da altura (1 u) → o
        // centro assenta a ~surfaceAt − 0.4 + o embalo da onda
        f32 soma = 0.0f;
        f32 desvioMax = 0.0f;
        f32 yMin = 1e30f;
        f32 yMax = -1e30f;
        f32 surfMin = 1e30f;
        f32 surfMax = -1e30f;
        for (int i = 0; i < 180; ++i) {   // 3 s de observação
            sys.tick(s, dt);
            const f32 t = sys.windTime;
            const f32 surf = agua::surfaceAt(*wc, 0.0f, tr->pos.x,
                                             tr->pos.z, t,
                                             WindTIC{}.windDirection);
            const f32 esperado = surf - 0.4f;   // o equilíbrio do empuxo
            soma += tr->pos.y - esperado;
            const f32 d = std::fabs(tr->pos.y - esperado);
            if (d > desvioMax) desvioMax = d;
            if (tr->pos.y < yMin) yMin = tr->pos.y;
            if (tr->pos.y > yMax) yMax = tr->pos.y;
            if (surf < surfMin) surfMin = surf;
            if (surf > surfMax) surfMax = surf;
        }
        const f32 media = soma / 180.0f;
        EXPECT_MSG(std::fabs(media) < 0.08f,
                   "agua_a_flutuacao_e_a_mesma_formula: a bola não "
                   "assentou na superfície da MESMA fórmula (o desvio "
                   "médio foi %.4f)",
                   (double)media);
        EXPECT_MSG(desvioMax < 0.30f,
                   "agua_a_flutuacao_e_a_mesma_formula: a bola divergiu "
                   "da onda (o desvio máximo foi %.4f — o embalo devia "
                   "ser ~a onda 0.15)",
                   (double)desvioMax);
        // A COERÊNCIA VIVA: o corpo SEGUE a onda — a BANDA do embalo do
        // corpo ≈ a banda da superfície NO CORPO (uma flutuação morta na
        // origem fixa — sem a fórmula — tem banda ~0 e morre aqui)
        const f32 bandaCorpo = yMax - yMin;
        const f32 bandaSurf = surfMax - surfMin;
        EXPECT_MSG(bandaCorpo > 0.5f * bandaSurf &&
                       bandaCorpo < 1.6f * bandaSurf,
                   "agua_a_flutuacao_e_a_mesma_formula: o corpo não "
                   "segue a onda (a banda do corpo %.4f vs a da "
                   "superfície %.4f — o embalo devia casar)",
                   (double)bandaCorpo, (double)bandaSurf);
    }
    // (B) FORA da pegada: a bola cai como SEM água (byte a byte)
    {
        Scene semAgua;
        makeBody(semAgua, "pedra", BodyType::Rigid, Vec3{50.0f, 2.0f, 0.0f},
                 bola);
        Scene comAgua;
        makeBody(comAgua, "pedra", BodyType::Rigid, Vec3{50.0f, 2.0f, 0.0f},
                 bola);
        const Handle hw = comAgua.create("lago");
        Transform3D* tw =
            comAgua.get(hw)->addComponent<Transform3D>();
        tw->pos = Vec3{0.0f, 0.0f, 0.0f};
        tw->scale = Vec3{4.0f, 1.0f, 4.0f};   // a pegada acaba em x=4
        tw->updateWorld();
        comAgua.get(hw)->addComponent<WaterComp>();
        phys::PhysicsSystem sysA;
        phys::PhysicsSystem sysB;
        sysA.enabled = true;
        sysB.enabled = true;
        bool igual = true;
        for (int i = 0; i < 240; ++i) {   // 4 s de queda
            sysA.tick(semAgua, dt);
            sysB.tick(comAgua, dt);
            const Transform3D* ta = semAgua.get(semAgua.find("pedra"))
                                        ->getComponent<Transform3D>();
            const Transform3D* tb = comAgua.get(comAgua.find("pedra"))
                                        ->getComponent<Transform3D>();
            if (!nearEq(ta->pos.x, tb->pos.x, 1e-4f) ||
                !nearEq(ta->pos.y, tb->pos.y, 1e-4f) ||
                !nearEq(ta->pos.z, tb->pos.z, 1e-4f)) {
                igual = false;
                break;
            }
        }
        EXPECT_MSG(igual,
                   "agua_a_flutuacao_e_a_mesma_formula: a bola FORA da "
                   "pegada sentiu a água (a trajetória divergiu da cena "
                   "sem água)");
    }
}

// ---- PIN 7 — o render da água (1 draw, a tesselação, o teto) ---------------
TEST(agua_o_render_da_agua) {
    WaterRender wr;
    ASSERT(wr.init());
    const f32 vp[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    WaterRender::Params p;
    p.vp = vp;
    p.origin[0] = 0.0f;
    p.origin[1] = 0.0f;
    p.origin[2] = 0.0f;
    p.half[0] = 2.0f;   // o default 4×4 u → 8 segmentos (a água barata)
    p.half[1] = 2.0f;
    glstub::reset();
    const DrawStats st = wr.draw(p);
    EXPECT_MSG(st.drawCalls == 1,
               "agua_o_render_da_agua: o draw deixou de ser 1 call (%u)",
               st.drawCalls);
    EXPECT_MSG(st.vertices == 8u * 8u * 6u,
               "agua_o_render_da_agua: a tesselação default devia dar "
               "%u índices (saíram %u)",
               8u * 8u * 6u, st.vertices);
    EXPECT_MSG(glstub::stats.drawElementsCalls == 1,
               "agua_o_render_da_agua: o glDrawElements não correu 1× "
               "(%d)",
               glstub::stats.drawElementsCalls);
    EXPECT_MSG(glstub::stats.blendFuncCalls >= 1,
               "agua_o_render_da_agua: o BLEND não ligou (o passe "
               "transparente do ADR)");
    // o TETO: a meia-largura gigante satura nos 64 segmentos
    p.half[0] = 500.0f;
    p.half[1] = 500.0f;
    const DrawStats st2 = wr.draw(p);
    EXPECT_MSG(st2.vertices == WaterRender::kMaxSegs * WaterRender::kMaxSegs * 6u,
               "agua_o_render_da_agua: o teto de 64 segmentos não defendeu "
               "(saíram %u índices)",
               st2.vertices);
    EXPECT_MSG(wr.segmentsOf(1.0f) == 8 && wr.segmentsOf(500.0f) == 64,
               "agua_o_render_da_agua: a tesselação não afere os pisos "
               "(8 e 64)");
    // a água DEGENERADA (meia-largura 0) não desenha NADA
    p.half[0] = 0.0f;
    p.half[1] = 0.0f;
    const DrawStats st3 = wr.draw(p);
    EXPECT_MSG(st3.drawCalls == 0,
               "agua_o_render_da_agua: a água degenerada desenhou (%u)",
               st3.drawCalls);
    wr.destroy();
    EXPECT_MSG(!wr.ok(), "agua_o_render_da_agua: o destroy não limpou");
}

// ---- PIN 8 — o registry: a água é o 21, a vegetação é o 22 ----------------
TEST(agua_veg_o_registo_e_os_ids) {
    Scene s;
    const ComponentRegistry& reg = s.components().registry();
    // 1.2.12 (CONTRACT CHANGE documentada): +DialogComp/+NpcComp (NO FIM
    // — ADR-008); os ids 0..22 ficam INTACTOS (a água continua o 21)
    EXPECT_MSG(reg.count() == 26,
               "agua_veg_o_registo_e_os_ids: o registry tem %u (o esperado "
               "é 26 — 21 de sempre + água + vegetação + diálogo + NPC + "
               "vida da 1.3.4)",
               (unsigned)reg.count());
    EXPECT_MSG(reg.find("RopeComp") == 20,
               "agua_veg_o_registo_e_os_ids: a corda deixou de ser o 20");
    EXPECT_MSG(reg.find("AguaComp") == 21,
               "agua_veg_o_registo_e_os_ids: a água não é o 21 NO FIM");
    EXPECT_MSG(reg.find("VegetationComp") == 22,
               "agua_veg_o_registo_e_os_ids: a vegetação não é o 22 NO FIM");
    // o CREATE por nome funciona para os DOIS
    {
        const Handle h = s.create("lago");
        ASSERT(reg.create("AguaComp", s.components(), h));
        EXPECT_MSG(s.get(h)->getComponent<WaterComp>() != nullptr,
                   "agua_veg_o_registo_e_os_ids: o create por nome não "
                   "nasceu com WaterComp");
    }
    {
        const Handle h = s.create("mata");
        ASSERT(reg.create("VegetationComp", s.components(), h));
        EXPECT_MSG(s.get(h)->getComponent<VegetationComp>() != nullptr,
                   "agua_veg_o_registo_e_os_ids: o create por nome não "
                   "nasceu com VegetationComp");
    }
}

// ---- PIN 9 — o plantio é DETERMINÍSTICO (a semente manda) ------------------
TEST(veg_o_plantio_e_deterministico) {
    VegetationComp v;
    v.radius = 4.0f;
    v.density = 5.0f;
    v.seed = 7;
    const u32 n = veg::vegCount(v.density, v.radius);
    ASSERT(n > 100);
    static veg::VegInstance a[veg::kMaxInstances];
    static veg::VegInstance b[veg::kMaxInstances];
    static veg::VegInstance c[veg::kMaxInstances];
    veg::vegPlant(v, 1.0f, 2.0f, 0.5f, nullptr, nullptr, a, n);
    veg::vegPlant(v, 1.0f, 2.0f, 0.5f, nullptr, nullptr, b, n);
    // (A) a MESMA semente → o MESMO plantio (EXATO) e a MESMA semente
    // NOUTRA origem planta a MESMA forma deslocada
    bool igual = true;
    for (u32 i = 0; i < n; ++i) {
        if (a[i].x != b[i].x || a[i].z != b[i].z || a[i].y != b[i].y ||
            a[i].phase != b[i].phase) {
            igual = false;
            break;
        }
    }
    EXPECT_MSG(igual,
               "veg_o_plantio_e_deterministico: a MESMA semente plantou "
               "diferente");
    // (B) TODAS dentro do disco (a raio do TIC)
    bool dentro = true;
    for (u32 i = 0; i < n; ++i) {
        const f32 dx = a[i].x - 1.0f;
        const f32 dz = a[i].z - 2.0f;
        if (std::sqrt(dx * dx + dz * dz) > v.radius + 1e-4f) {
            dentro = false;
            break;
        }
    }
    EXPECT_MSG(dentro,
               "veg_o_plantio_e_deterministico: uma planta nasceu fora "
               "do disco do raio");
    // (C) a distribuição é UNIFORME: ~75% fora do círculo de raio R/2
    // (o sqrt(u) da estatística; o empilhar-no-centro morreria aqui)
    u32 fora = 0;
    for (u32 i = 0; i < n; ++i) {
        const f32 dx = a[i].x - 1.0f;
        const f32 dz = a[i].z - 2.0f;
        if (std::sqrt(dx * dx + dz * dz) > v.radius * 0.5f) {
            ++fora;
        }
    }
    EXPECT_MSG(fora * 100u > n * 60u && fora * 100u < n * 90u,
               "veg_o_plantio_e_deterministico: a distribuição não é "
               "uniforme no disco (%u%% fora de R/2 — o esperado ~75%%)",
               (unsigned)(fora * 100u / n));
    // (D) a semente DIFERENTE planta DIFERENTE + o callback da altura
    VegetationComp v7 = v;
    v7.seed = 8;
    veg::vegPlant(v7, 1.0f, 2.0f, 0.5f, nullptr, nullptr, c, n);
    bool diferente = false;
    for (u32 i = 0; i < n; ++i) {
        if (a[i].x != c[i].x || a[i].z != c[i].z) {
            diferente = true;
            break;
        }
    }
    EXPECT_MSG(diferente,
               "veg_o_plantio_e_deterministico: a semente diferente "
               "plantou igual");
    // o callback: a altura do terreno chega à planta
    auto alturaFixa = [](f32, f32, void* ctx) -> f32 {
        return *static_cast<const f32*>(ctx);
    };
    const f32 altura = 3.25f;
    veg::vegPlant(v, 0.0f, 0.0f, 0.5f, alturaFixa, const_cast<f32*>(&altura),
                  c, n);
    EXPECT_MSG(nearEq(c[0].y, 3.25f) && nearEq(c[n - 1].y, 3.25f),
               "veg_o_plantio_e_deterministico: o callback da altura não "
               "chegou às plantas");
    EXPECT_MSG(nearEq(a[0].y, 0.5f),
               "veg_o_plantio_e_deterministico: sem callback devia cair "
               "na origem Y (o fallback)");
}

// ---- PIN 10 — o TETO de contagem por área ----------------------------------
TEST(veg_o_teto_de_contagem_por_area) {
    // (A) a fórmula: density × π·r² (arredondada)
    EXPECT_MSG(veg::vegCount(2.0f, 3.0f) ==
                   static_cast<u32>(2.0f * 3.1415927f * 9.0f + 0.5f),
               "veg_o_teto_de_contagem_por_area: a contagem não é "
               "density×π·r²");
    // (B) o TETO corta (a densidade absurda não passa de 512)
    EXPECT_MSG(veg::vegCount(20.0f, 20.0f) == veg::kMaxInstances,
               "veg_o_teto_de_contagem_por_area: o teto de %u não cortou "
               "(saíram %u)",
               (unsigned)veg::kMaxInstances,
               (unsigned)veg::vegCount(20.0f, 20.0f));
    EXPECT_MSG(veg::vegCount(99.0f, 99.0f) == veg::kMaxInstances,
               "veg_o_teto_de_contagem_por_area: o teto não defende o "
               "absurdo");
    // (C) a densidade 0 = nada plantado
    EXPECT_MSG(veg::vegCount(0.0f, 5.0f) == 0,
               "veg_o_teto_de_contagem_por_area: a densidade 0 plantou");
}

// ---- PIN 11 — os PERFIS por tipo (a tabela da 1.2.8 manda) -----------------
TEST(veg_os_perfis_por_tipo) {
    EXPECT_MSG(veg::vegWindProfile(VegKind::Capim) == WindProfile::Folha &&
                   veg::vegWindProfile(VegKind::Arbusto) == WindProfile::Folha,
               "veg_os_perfis_por_tipo: o capim/arbusto não abana como "
               "FOLHA (o perfil da 1.2.8)");
    EXPECT_MSG(veg::vegWindProfile(VegKind::Arvore) == WindProfile::Arvore,
               "veg_os_perfis_por_tipo: a árvore não balança como ÁRVORE");
    // a amplitude da árvore é a da TABELA (não inventada aqui)
    EXPECT_MSG(nearEq(kWindProfiles[static_cast<u8>(
                            veg::vegWindProfile(VegKind::Arvore))].swayA,
                       kWindProfiles[static_cast<u8>(WindProfile::Arvore)]
                           .swayA),
               "veg_os_perfis_por_tipo: a amplitude da árvore não vem da "
               "tabela kWindProfiles");
    // a DIMENSÃO: a árvore é alta, o capim é baixo (o desenho lê)
    f32 wCapim = 0.0f;
    f32 hCapim = 0.0f;
    f32 wArv = 0.0f;
    f32 hArv = 0.0f;
    veg::vegSize(VegKind::Capim, wCapim, hCapim);
    veg::vegSize(VegKind::Arvore, wArv, hArv);
    EXPECT_MSG(hArv > hCapim * 3.0f,
               "veg_os_perfis_por_tipo: a árvore não é visivelmente mais "
               "alta que o capim");
}

// ---- PIN 12 — o serializer da vegetação (só o não-default) ----------------
TEST(veg_o_serializer_so_nao_default) {
    // (1) os defaults FORA
    {
        Scene c;
        const Handle h = c.create("c");
        c.get(h)->addComponent<Transform3D>();
        c.get(h)->addComponent<VegetationComp>();
        const std::string dump = SceneSerializer::dump(c);
        EXPECT_MSG(countSub(dump, "\"VegetationComp\"") == 1,
                   "veg_o_serializer_so_nao_default: a vegetação não "
                   "viajou no .goni");
        EXPECT_MSG(countSub(dump, "\"tipo\"") == 0 &&
                       countSub(dump, "\"raio\"") == 0 &&
                       countSub(dump, "\"dens\"") == 0 &&
                       countSub(dump, "\"seed\"") == 0,
                   "veg_o_serializer_so_nao_default: os defaults da "
                   "vegetação invadiram o .goni");
    }
    // (2) os valores VIAJAM (o tipo por NOME canónico) + o round-trip
    {
        Scene a;
        const Handle h = a.create("mata");
        a.get(h)->addComponent<Transform3D>();
        VegetationComp* va = a.get(h)->addComponent<VegetationComp>();
        va->kind = VegKind::Arvore;
        va->radius = 8.0f;
        va->density = 4.5f;
        va->seed = 42;
        const std::string dump = SceneSerializer::dump(a);
        EXPECT_MSG(countSub(dump, "\"tipo\"") == 1 &&
                       countSub(dump, "\"arvore\"") == 1 &&
                       countSub(dump, "\"raio\"") == 1 &&
                       countSub(dump, "\"dens\"") == 1 &&
                       countSub(dump, "\"seed\"") == 1,
                   "veg_o_serializer_so_nao_default: os valores não "
                   "viajaram inteiros");
        Scene b;
        SceneSerializer::LoadCtx ctx;
        ASSERT(SceneSerializer::loadText(b, dump, ctx));
        const Handle hb = b.find("mata");
        ASSERT(hb.valid());
        const VegetationComp* vb =
            b.get(hb)->getComponent<VegetationComp>();
        ASSERT(vb != nullptr);
        EXPECT_MSG(vb->kind == VegKind::Arvore &&
                       nearEq(vb->radius, 8.0f) &&
                       nearEq(vb->density, 4.5f) && vb->seed == 42,
                   "veg_o_serializer_so_nao_default: a vegetação não "
                   "voltou inteira do .goni");
        EXPECT_MSG(SceneSerializer::dump(b) == dump,
                   "veg_o_serializer_so_nao_default: o round-trip não é "
                   "byte a byte");
    }
}

// ---- PIN 13 — o render INSTANCIADO (o molde das partículas) ---------------
TEST(veg_o_render_instanciado) {
    VegetationRender vr;
    ASSERT(vr.init());
    const f32 vp[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static veg::VegInstance plantas[veg::kMaxInstances];
    for (u32 i = 0; i < veg::kMaxInstances; ++i) {
        plantas[i].x = 0.05f * static_cast<f32>(i % 32) - 0.8f;
        plantas[i].y = 0.0f;
        plantas[i].z = 0.05f * static_cast<f32>(i / 32) - 0.8f;
        plantas[i].phase = static_cast<f32>(i) / 512.0f;
    }
    VegetationRender::Params p;
    p.vp = vp;
    p.eye[0] = 3.0f;
    p.eye[1] = 2.0f;
    p.eye[2] = 3.0f;
    p.plants = plantas;
    p.count = 100;
    p.kind = VegKind::Capim;
    glstub::reset();
    const DrawStats st = vr.draw(p);
    EXPECT_MSG(st.drawCalls == 1,
               "veg_o_render_instanciado: o draw deixou de ser 1 call "
               "(%u)",
               st.drawCalls);
    EXPECT_MSG(st.vertices == 4u * 100u,
               "veg_o_render_instanciado: 100 plantas deviam dar 400 "
               "vértices (saíram %u)",
               st.vertices);
    EXPECT_MSG(glstub::stats.drawArraysInstancedCalls == 1,
               "veg_o_render_instanciado: o glDrawArraysInstanced não "
               "correu 1× (%d) — o MESMO molde das partículas",
               glstub::stats.drawArraysInstancedCalls);
    // o TETO: o count absurdo não passa do kMaxPlants (a defesa do draw)
    p.count = 9999;
    const DrawStats st2 = vr.draw(p);
    EXPECT_MSG(st2.vertices == 4u * veg::kMaxInstances,
               "veg_o_render_instanciado: o teto de %u não defendeu "
               "(saíram %u vértices)",
               (unsigned)veg::kMaxInstances, st2.vertices);
    // o count 0 não desenha NADA
    p.count = 0;
    const DrawStats st3 = vr.draw(p);
    EXPECT_MSG(st3.drawCalls == 0,
               "veg_o_render_instanciado: o count 0 desenhou (%u)",
               st3.drawCalls);
    vr.destroy();
    EXPECT_MSG(!vr.ok(), "veg_o_render_instanciado: o destroy não limpou");
}

// ---- PIN 14 — o GLSL da vegetação replica o CAMPO -------------------------
TEST(veg_o_glsl_replica_o_campo) {
    std::string shd;
    ASSERT(readFile(repoRoot() +
                        "/app/src/main/cpp/render/VegetationShader.h",
                    shd));
    const std::string glsl = test::stripCppComments(shd);
    // (1) o MESMO windFieldGL das partículas (o hash + os cantos + o
    // domínio que viaja — o MESMO campo da CPU windAt)
    EXPECT_MSG(countSub(glsl, "x *= 0x7feb352du;") == 1 &&
                   countSub(glsl, "x *= 0x846ca68bu;") == 1,
               "veg_o_glsl_replica_o_campo: o hash do GLSL divergiu do "
               "lowbias32 da casa");
    EXPECT_MSG(countSub(glsl, "(pos - uWindDir * drift) * "
                              "(1.0 / uWindNoise.x)") == 1,
               "veg_o_glsl_replica_o_campo: o domínio do ruído não viaja "
               "com o vento");
    // (2) o ABANO pelo PERFIL: o campo × a amplitude × o peso da altura
    // (a raiz FICA plantada — o topness é 0 nela)
    EXPECT_MSG(countSub(glsl, "p += wind * uSway * topness;") == 1,
               "veg_o_glsl_replica_o_campo: o abano não segue o perfil "
               "(o uSway da tabela) com a raiz plantada");
    // (3) o BILBOARD VERTICAL (o quad encara a câmara SEM tombar) —
    // 1.2.26: o kVertexSimpleSrc (o fallback garantido) repete o MESMO
    // cross do bilboard — conta 2 (o completo E o simples)
    EXPECT_MSG(countSub(glsl, "cross(vec3(0.0, 1.0, 0.0), toEye)") == 2,
               "veg_o_glsl_replica_o_campo: o billboard vertical morreu");
    // (4) o MASK (o discard do FS) + a LIÇÃO P0
    EXPECT_MSG(countSub(glsl, "if (a < 0.5) discard;") == 1,
               "veg_o_glsl_replica_o_campo: o discard do MASK morreu (a "
               "vegetação é opaca com recorte)");
    // 1.2.26 (CONTRACT CHANGE documentada): o FS SIMPLES do fallback
    // também nasce com o highp int — a LIÇÃO P0 conta 2
    EXPECT_MSG(countSub(glsl, "precision highp int;") == 2,
               "veg_o_glsl_replica_o_campo: a LIÇÃO P0 morreu (o FS "
               "precisa do highp int)");
    // (5) os uniforms do CAMPO todos presentes (o MESMO conjunto das
    // partículas — o uWind zombie NÃO existe)
    EXPECT_MSG(countSub(glsl, "uniform vec3 uWindDir;") == 1 &&
                   countSub(glsl, "uniform float uWindStrength;") == 1 &&
                   countSub(glsl, "uniform vec2 uWindGust;") == 1 &&
                   countSub(glsl, "uniform vec2 uWindNoise;") == 1,
               "veg_o_glsl_replica_o_campo: os uniforms do campo não "
               "estão todos no VS");
}

// ---- PIN 15 — os PRESETS do menu (kinds NO FIM + criação) -----------------
TEST(agua_veg_os_presets_do_menu) {
    // 1.2.12 (CONTRACT CHANGE documentada): +Diálogo/NPC (20/21 NO FIM —
    // ADR-008); os kinds 0..19 ficam INTACTOS (a água 18, a vegetação 19)
    EXPECT_MSG(static_cast<int>(PresetKind::Agua) == 18 &&
                   static_cast<int>(PresetKind::Vegetacao) == 19 &&
                   static_cast<int>(PresetKind::Dialogo) == 20 &&
                   static_cast<int>(PresetKind::Npc) == 21 &&
                   static_cast<int>(PresetKind::Count) == 22,
               "agua_veg_os_presets_do_menu: os kinds novos não estão NO "
               "FIM (Agua=18, Vegetacao=19, Dialogo=20, Npc=21, Count=22)");
    EXPECT_MSG(std::strcmp(presetName(PresetKind::Agua), "Water") == 0 &&
                   std::strcmp(presetName(PresetKind::Vegetacao),
                               "Vegetation") == 0,
               "agua_veg_os_presets_do_menu: os nomes canónicos mudaram");
    // o preset ÁGUA cria Transform + AguaComp (com a pegada 8×8)
    {
        Scene s;
        const Handle h = createTicFromPreset(s, PresetKind::Agua, nullptr,
                                              nullptr);
        ASSERT(h.valid());
        const Tic* t = s.get(h);
        EXPECT_MSG(t->getComponent<Transform3D>() != nullptr &&
                       t->getComponent<WaterComp>() != nullptr,
                   "agua_veg_os_presets_do_menu: o preset Agua não nasceu "
                   "com Transform+AguaComp");
        const Transform3D* tr = t->getComponent<Transform3D>();
        EXPECT_MSG(nearEq(tr->scale.x, 4.0f) &&
                       nearEq(tr->scale.z, 4.0f),
                   "agua_veg_os_presets_do_menu: o preset Agua não nasceu "
                   "com a mancha 8×8 de fábrica");
    }
    // o preset VEGETAÇÃO cria Transform + VegetationComp
    {
        Scene s;
        const Handle h = createTicFromPreset(s, PresetKind::Vegetacao,
                                              nullptr, nullptr);
        ASSERT(h.valid());
        const Tic* t = s.get(h);
        EXPECT_MSG(t->getComponent<Transform3D>() != nullptr &&
                       t->getComponent<VegetationComp>() != nullptr,
                   "agua_veg_os_presets_do_menu: o preset Vegetacao não "
                   "nasceu com Transform+VegetationComp");
    }
}

// ---- PIN 16 — o clampFields dos DOIS (a defesa contra o lixo) -------------
TEST(agua_veg_o_clamp_e_a_defesa) {
    WaterComp w;
    w.waveHeight = 99.0f;
    w.alpha = 12.0f;
    w.color[0] = -5.0f;
    const f32 nan = std::sqrt(-1.0f);
    w.waveHeight = nan;
    w.clampFields();
    EXPECT_MSG(nearEq(w.waveHeight, WaterComp::kWaveDefault),
               "agua_veg_o_clamp_e_a_defesa: o NaN da onda não voltou ao "
               "default");
    w.waveHeight = 99.0f;
    w.clampFields();
    EXPECT_MSG(nearEq(w.waveHeight, WaterComp::kWaveMax),
               "agua_veg_o_clamp_e_a_defesa: a onda não cortou ao teto");
    EXPECT_MSG(nearEq(w.alpha, 1.0f) && nearEq(w.color[0], 0.0f),
               "agua_veg_o_clamp_e_a_defesa: o alpha/cor não cortaram");
    VegetationComp v;
    v.radius = 999.0f;
    v.density = 999.0f;
    v.seed = -3;
    v.kind = static_cast<VegKind>(99);
    v.clampFields();
    EXPECT_MSG(nearEq(v.radius, VegetationComp::kRadiusMax) &&
                   nearEq(v.density, VegetationComp::kDensityMax) &&
                   v.seed == VegetationComp::kSeedMin &&
                   v.kind == VegKind::Capim,
               "agua_veg_o_clamp_e_a_defesa: a vegetação não cortou aos "
               "tetos (ou o tipo lixo não caiu no capim)");
}

// ---- PIN 17 — a V.ONI lê a superfície da água (aguaAltura) ----------------
TEST(aguaaltura_a_voni_le_a_superficie) {
    // (A) sem argumentos: a posição do TIC DONO (o prego dele)
    {
        Scene s;
        const Handle h = s.create("sensor");
        Transform3D* tr = s.get(h)->addComponent<Transform3D>();
        tr->pos = Vec3{1.5f, 1.0f, -2.5f};
        tr->updateWorld();
        ScriptComp* sc = s.get(h)->addComponent<ScriptComp>();
        sc->source =
            "v++@+f=0.0\n"
            "central main { on moment { f=aguaAltura() } allmoments { } }";
        const Handle hw = s.create("lago");
        Transform3D* tw = s.get(hw)->addComponent<Transform3D>();
        tw->pos = Vec3{0.0f, 0.4f, 0.0f};
        tw->updateWorld();
        WaterComp* wc = s.get(hw)->addComponent<WaterComp>();
        wc->waveHeight = 0.25f;
        const f32 tRelogio = 3.75f;
        voni_engine::WindClockFn clockFn = [tRelogio] {
            return tRelogio;
        };
        // o valor ESPERADO: a FONTE ÚNICA surfaceAt na posição do TIC dono
        const f32 esperado = agua::surfaceAt(
            *wc, 0.4f, 1.5f, -2.5f, tRelogio, WindTIC{}.windDirection);
        voni::EngineHost host(s, h, nullptr, nullptr, nullptr, nullptr,
                              nullptr, nullptr, &clockFn);
        voni::Error err;
        voni::Script script =
            voni::Script::compile(sc->source.c_str(), err);
        ASSERT(err.ok);
        ASSERT(script.runStart(host, err));
        auto ex = script.exported();
        ASSERT(ex.size() == 1);
        EXPECT_MSG(std::fabs(ex[0].value.n - esperado) < 1e-3,
                   "aguaaltura_a_voni_le_a_superficie: o script leu "
                   "%.5f, a surfaceAt dá %.5f",
                   ex[0].value.n, (double)esperado);
    }
    // (B) com PONTO: aguaAltura(x, z) lê a superfície no ponto
    {
        Scene s;
        const Handle h = s.create("sensor");
        s.get(h)->addComponent<Transform3D>();
        ScriptComp* sc = s.get(h)->addComponent<ScriptComp>();
        sc->source =
            "v++@+f=0.0\n"
            "central main { on moment { f=aguaAltura(3.0, 4.0) } "
            "allmoments { } }";
        const Handle hw = s.create("lago");
        Transform3D* tw = s.get(hw)->addComponent<Transform3D>();
        tw->pos = Vec3{0.0f, -1.0f, 0.0f};
        tw->updateWorld();
        WaterComp* wc = s.get(hw)->addComponent<WaterComp>();
        wc->waveHeight = 0.2f;
        WindTIC* w = s.get(s.create("vento"))->addComponent<WindTIC>();
        w->windDirection[0] = 0.0f;
        w->windDirection[1] = 0.0f;
        w->windDirection[2] = 1.0f;   // o vento em +z
        w->windStrength = 2.0f;
        w->clampFields();
        const f32 t0 = 1.25f;
        voni_engine::WindClockFn clockFn = [t0] { return t0; };
        const f32 esperado = agua::surfaceAt(*wc, -1.0f, 3.0f, 4.0f, t0,
                                             w->windDirection);
        voni::EngineHost host(s, h, nullptr, nullptr, nullptr, nullptr,
                              nullptr, nullptr, &clockFn);
        voni::Error err;
        voni::Script script =
            voni::Script::compile(sc->source.c_str(), err);
        ASSERT(err.ok);
        ASSERT(script.runStart(host, err));
        auto ex = script.exported();
        ASSERT(ex.size() == 1);
        EXPECT_MSG(std::fabs(ex[0].value.n - esperado) < 1e-3,
                   "aguaaltura_a_voni_le_a_superficie: o ponto não foi "
                   "lido (o script leu %.5f, a surfaceAt dá %.5f)",
                   ex[0].value.n, (double)esperado);
    }
}

// ---- PIN 18 — aguaAltura SEM água: o silêncio (0, NÃO é erro) -------------
TEST(aguaaltura_o_silencio) {
    Scene s;
    const Handle h = s.create("sensor");
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->pos = Vec3{0.0f, 0.0f, 0.0f};
    tr->updateWorld();
    ScriptComp* sc = s.get(h)->addComponent<ScriptComp>();
    sc->source =
        "v++@+f=0.0\n"
        "central main { on moment { f=aguaAltura() } allmoments { } }";
    voni::EngineHost host(s, h, nullptr, nullptr);   // sem clock, sem água, sem vento
    voni::Error err;
    voni::Script script = voni::Script::compile(sc->source.c_str(), err);
    ASSERT(err.ok);
    ASSERT(script.runStart(host, err));
    auto ex = script.exported();
    ASSERT(ex.size() == 1);
    EXPECT_MSG(ex[0].value.t == voni::Type::Num &&
                   std::fabs(ex[0].value.n) < 1e-6,
               "aguaaltura_o_silencio: sem água devia ler 0 (leu %.5f)",
               ex[0].value.n);
}
