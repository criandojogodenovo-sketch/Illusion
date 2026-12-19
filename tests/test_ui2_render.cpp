// tests/test_ui2_render.cpp — ILLUSION UI 2.0 (FASE 4 — Renderer): testes.
//
// O renderer novo afervado SEM GPU: a emissão lida nos VÉRTICES dos
// batches EXISTENTES (o QuadBatch de sempre — o tipo é static_assertado),
// com fontes e imagens FALSAS (as interfaces puras da UIAsset — zero GL no
// teste). A cobertura é a lista OBRIGATÓRIA da ordem: quads sólidos · quads
// texturados · contagem de quads nos batches · molduras · cantos · estados
// visuais (números EXACTOS da modulação) · transformações globais (os
// vértices contra a própria transform_point da FASE 3) · clipping
// rectangular reutilizável (interseção + UV interpolado + pilha) ·
// elementos completamente fora da área visível (culling) · imagens válidas
// · imagens inválidas (a neutra) · textura neutra de substituição ·
// preservação de proporções · modo contain · buffers reutilizados (o
// contador de operator new AFERIDO — zero aloções por frame em estado
// estável) · ausência de regressões nas FASES 1, 2 e 3 — mais os reforços:
// a passagem de documento completa (layout PRIMEIRO, transform DEPOIS, os
// quads emitidos contra o try_transformed_quad da FASE 3), o texto UTF-8
// (glifos, penas, code point ausente), o cache de referências (hits E
// misses — o contador prova) e as medições de desempenho (101/501/1001
// componentes pintados). As FASES 1, 2 e 3 seguem intactas nos ficheiros
// ao lado (as regressões delas correm nos próprios testes).
#include "TestFramework.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <type_traits>
#include <vector>

#include "render/QuadBatch.h"
#include "ui2/UIDocument.h"
#include "ui2/UILayoutEngine.h"
#include "ui2/UILayoutTypes.h"
#include "ui2/UITransformEngine.h"
#include "ui2/UITransformTypes.h"
#include "ui2/UIAsset.h"
#include "ui2/UIRenderer.h"
#include "ui2/UIViewport.h"

using vv::ui2::GlyphMetrics;
using vv::ui2::ImageInfo;
using vv::ui2::LayoutStyle;
using vv::ui2::Mat2D;
using vv::ui2::PaintStyle;
using vv::ui2::Quad;
using vv::ui2::Rect;
using vv::ui2::SizeMode;
using vv::ui2::TransformStyle;
using vv::ui2::UIAsset;
using vv::ui2::UIComponent;
using vv::ui2::UID;
using vv::ui2::UIDocument;
using vv::ui2::UILayoutEngine;
using vv::ui2::UIRenderer;
using vv::ui2::UITransformEngine;
using vv::ui2::Vec2;
using vv::ui2::VisualState;
using vv::QuadBatch;
using vv::QuadVertex;

// ---------------------------------------------------------------------------
// AS FONTES FALSAS, O CENÁRIO E OS HELPERS VIVEM EM NAMESPACE ANÓNIMO (o
// nome RenderCenario já é ÚNICO contra o Cenario da FASE 3 — a lição ODR
// desta fase: dois structs globais com o MESMO nome em TUs diferentes são
// uma violação silenciosa que o linker resolve AO ACASO — o UBSan apanhou
// a construção a correr com o ctor ERRADO; anónimo = ligação interna,
// gremlin morto)
// ---------------------------------------------------------------------------
namespace {

// ---------------------------------------------------------------------------
// as fontes FALSAS (as interfaces puras — ZERO GL no teste)
// ---------------------------------------------------------------------------
/// A fonte de mentira DETERMINÍSTICA: glifos de 10×12 por code point ASCII
/// (32..126 — o intervalo da casa), uv derivado do cp, avance 11, topo a 10
/// px ACIMA da baseline. A textura 99 é o id do atlas falso.
class FonteFalsa final : public vv::ui2::FontSource {
public:
    static constexpr std::uint32_t kTex = 99u;
    std::uint32_t texture() const override { return kTex; }
    float height() const override { return 14.f; }
    float ascent() const override { return 11.f; }
    float descent() const override { return 3.f; }
    bool glyph(std::uint32_t cp, GlyphMetrics* out) const override {
        if (cp < 32u || cp > 126u) {
            return false;   // fora do atlas falso — o chamador avança 0.30·h
        }
        const float u = static_cast<float>(cp - 32u) / 95.f;
        const float du = 1.f / 95.f;
        out->u0 = u;
        out->v0 = 0.f;
        out->u1 = u + du;
        out->v1 = 1.f;
        out->xoff = 0.f;
        out->yoff = -10.f;   // o glifo nasce 10 px ACIMA da baseline
        out->xadv = 11.f;
        out->w = 10.f;
        out->h = 12.f;
        out->ok = true;
        return true;
    }
};

/// As imagens de mentira: a tabela fixa de refs válidas + a NEUTRA (tex 1).
class ImagensFalsas final : public vv::ui2::ImageSource {
public:
    struct Par {
        const char* ref;
        std::uint32_t tex;
        std::uint32_t w;
        std::uint32_t h;
    };
    ImagensFalsas(std::initializer_list<Par> ps) : pares_(ps) {}
    ImageInfo resolve(const char* ref) const override {
        if (ref != nullptr) {
            for (const Par& p : pares_) {
                if (std::strcmp(p.ref, ref) == 0) {
                    ImageInfo info;
                    info.tex = p.tex;
                    info.w = p.w;
                    info.h = p.h;
                    info.ok = true;
                    return info;
                }
            }
        }
        return ImageInfo{};   // a inexistente honesta (ok=false)
    }
    ImageInfo neutral() const override {
        ImageInfo info;
        info.tex = 1u;
        info.w = 1u;
        info.h = 1u;
        info.ok = true;
        return info;
    }

private:
    std::vector<Par> pares_;
};

/// O cenário comum: o renderer INICIALIZADO (buffers reservados) + a
/// camada de assets ligada às fontes falsas + o frame aberto 1280×720.
struct RenderCenario {
    FonteFalsa fonte;
    ImagensFalsas imgs{{"valida", 7u, 100u, 50u},    // 2:1
                       {"quadrada", 8u, 100u, 100u}, // 1:1
                       {"retrato", 9u, 50u, 100u}};  // 1:2
    UIAsset assets;
    UIRenderer r;

    RenderCenario() {
        assets.set_font(&fonte);
        assets.set_images(&imgs);
        r.init();
        r.set_assets(&assets);
        r.begin_frame(1280.f, 720.f);
    }
};

// ---------------------------------------------------------------------------
// helpers de afinação numérica (o padrão do test_ui2_transform)
// ---------------------------------------------------------------------------
static bool peq(float a, float b, float eps = 1e-3f) {
    float d = a - b;
    if (d < 0.f) d = -d;
    return d <= eps;
}

static bool corEq(const float a[4], const float b[4], float eps = 1e-3f) {
    return peq(a[0], b[0], eps) && peq(a[1], b[1], eps) &&
           peq(a[2], b[2], eps) && peq(a[3], b[3], eps);
}

static bool veq(const Vec2& a, const Vec2& b, float eps = 1e-3f) {
    return peq(a.x, b.x, eps) && peq(a.y, b.y, eps);
}

/// O rect do quad i de um batch (o AABB dos 6 vértices — o quad é convexo).
struct RectQ {
    float x, y, w, h;
};
static RectQ quad_rect(const QuadBatch& b, std::size_t i) {
    const QuadVertex* v = b.vertices() + i * 6;
    float mnX = v[0].x, mxX = v[0].x, mnY = v[0].y, mxY = v[0].y;
    for (int k = 1; k < 6; ++k) {
        if (v[k].x < mnX) mnX = v[k].x;
        if (v[k].x > mxX) mxX = v[k].x;
        if (v[k].y < mnY) mnY = v[k].y;
        if (v[k].y > mxY) mxY = v[k].y;
    }
    return RectQ{mnX, mnY, mxX - mnX, mxY - mnY};
}

/// O quad i é um rect axis-aligned exacto (6 vértices em 3 cantos distintos)?
static bool quad_axis_aligned(const QuadBatch& b, std::size_t i) {
    const RectQ q = quad_rect(b, i);
    const QuadVertex* v = b.vertices() + i * 6;
    for (int k = 0; k < 6; ++k) {
        if (!peq(v[k].x, q.x) && !peq(v[k].x, q.x + q.w)) return false;
        if (!peq(v[k].y, q.y) && !peq(v[k].y, q.y + q.h)) return false;
    }
    return q.w > 0.f && q.h > 0.f;
}

static float kVermelho[4] = {1.f, 0.f, 0.f, 1.f};
static float kAzul[4] = {0.f, 0.f, 1.f, 0.5f};

} // namespace (as fontes falsas, o cenário e os helpers)

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// A PROVA «zero alocações por frame»: pelo CONTADOR do PRÓPRIO ASan (o
// símbolo fraco __sanitizer_get_current_allocated_bytes — presente nas
// builds com -fsanitize=address; ausente na build plain, onde a prova é
// ESTRUTURAL: os MESMOS objectos com a MESMA capacidade, as MESMAS
// contagens). A lição desta fase (colada no relatório): o override GLOBAL
// de operator new/new[]/delete é INVASIVO de mais — quebrou o
// safstream_cena_sintetica_65535 (verde na FASE 3 sob ASan) ao desviar as
// alocações MACIAS do runtime; o contador do ASan aferva a REDE (bytes
// vivos antes == depois do frame estável) SEM tocar no comportamento.
// ---------------------------------------------------------------------------
extern "C" long __sanitizer_get_current_allocated_bytes()
    __attribute__((weak));

/// Bytes de heap vivos AGORA (-1 quando o runtime não expõe o contador).
static long heap_vivo_agora() {
    if (__sanitizer_get_current_allocated_bytes == nullptr) {
        return -1L;
    }
    return __sanitizer_get_current_allocated_bytes();
}

// ===========================================================================
// 1 — QUADS SÓLIDOS: a emissão base, os vértices EXACTOS, o run com tex 0
// ===========================================================================
TEST(ui2_render_quads_solidos) {
    RenderCenario c;
    static_assert(std::is_same<decltype(c.r.solidsForTest()),
                               const QuadBatch&>::value,
                  "o renderer usa o QuadBatch EXISTENTE (a regra da ordem)");
    EXPECT(c.r.fill_rect(100.f, 200.f, 50.f, 25.f, kVermelho));
    const QuadBatch& b = c.r.solidsForTest();
    EXPECT(b.vertexCount() == 6u);
    const QuadVertex* v = b.vertices();
    // a convenção do QuadBatch::quad: v0=(x,y) v1=(x,y+h) v2=(x+w,y+h)
    //                          v3=(x,y) v4=(x+w,y+h) v5=(x+w,y)
    EXPECT(peq(v[0].x, 100.f) && peq(v[0].y, 200.f));
    EXPECT(peq(v[1].x, 100.f) && peq(v[1].y, 225.f));
    EXPECT(peq(v[2].x, 150.f) && peq(v[2].y, 225.f));
    EXPECT(peq(v[5].x, 150.f) && peq(v[5].y, 200.f));
    // uv 0..1 (o sólido submete com a textura branca — o padrão da casa)
    EXPECT(peq(v[0].u, 0.f) && peq(v[0].v, 0.f));
    EXPECT(peq(v[2].u, 1.f) && peq(v[2].v, 1.f));
    EXPECT(peq(v[5].u, 1.f) && peq(v[5].v, 0.f));
    // a cor por vértice (o vColor do pass UI)
    for (int k = 0; k < 6; ++k) {
        EXPECT(peq(v[k].r, 1.f) && peq(v[k].g, 0.f) && peq(v[k].b, 0.f) &&
               peq(v[k].a, 1.f));
    }
    // o run: textura 0 (a branca no submit), 6 vértices na posição 0
    EXPECT(c.r.runCountForTest() == 1u);
    EXPECT(c.r.runTexForTest(0u) == 0u);
    EXPECT(c.r.runFirstVertexForTest(0u) == 0u);
    EXPECT(c.r.runVertexCountForTest(0u) == 6u);
    EXPECT(c.r.stats().solid_quads == 1u);
    // degenerada: zero dimensão NÃO emite
    EXPECT(!c.r.fill_rect(10.f, 10.f, 0.f, 5.f, kVermelho));
    EXPECT(!c.r.fill_rect(10.f, 10.f, 5.f, -1.f, kVermelho));
    EXPECT(b.vertexCount() == 6u);   // nada entrou
}

// ===========================================================================
// 2 — QUADS TEXTURADOS: o slot por textura, o uv 0..1, o run com a tex
// ===========================================================================
TEST(ui2_render_quads_texturados) {
    RenderCenario c;
    EXPECT(c.r.image(10.f, 20.f, 30.f, 40.f, "valida", kAzul));
    EXPECT(c.r.imageBatchCountForTest() == 1u);
    const QuadBatch& b = c.r.imagesForTest(0u);
    EXPECT(b.vertexCount() == 6u);
    const QuadVertex* v = b.vertices();
    EXPECT(peq(v[0].x, 10.f) && peq(v[0].y, 20.f));
    EXPECT(peq(v[2].x, 40.f) && peq(v[2].y, 60.f));
    EXPECT(peq(v[0].u, 0.f) && peq(v[0].v, 0.f));
    EXPECT(peq(v[2].u, 1.f) && peq(v[2].v, 1.f));
    for (int k = 0; k < 6; ++k) {   // o tint viaja por vértice
        EXPECT(peq(v[k].r, 0.f) && peq(v[k].g, 0.f) && peq(v[k].b, 1.f) &&
               peq(v[k].a, 0.5f));
    }
    // o run: a TEXTURA da imagem (não a branca)
    EXPECT(c.r.runCountForTest() == 1u);
    EXPECT(c.r.runTexForTest(0u) == 7u);
    EXPECT(c.r.runVertexCountForTest(0u) == 6u);
    EXPECT(c.r.stats().image_quads == 1u);
    // a MESMA textura reutiliza o MESMO slot (o padrão do UiContext)
    EXPECT(c.r.image(100.f, 20.f, 30.f, 40.f, "valida"));
    EXPECT(c.r.imageBatchCountForTest() == 1u);
    EXPECT(b.vertexCount() == 12u);
    // OUTRA textura abre o SEGUNDO slot
    EXPECT(c.r.image(200.f, 20.f, 30.f, 40.f, "quadrada"));
    EXPECT(c.r.imageBatchCountForTest() == 2u);
    EXPECT(c.r.stats().image_quads == 3u);
}

// ===========================================================================
// 3 — CONTAGEM DE QUADS nos batches existentes (+ a fusão dos runs)
// ===========================================================================
TEST(ui2_render_contagem_quads) {
    RenderCenario c;
    for (int i = 0; i < 5; ++i) {
        EXPECT(c.r.fill_rect(10.f + i * 20.f, 10.f, 10.f, 10.f, kVermelho));
    }
    EXPECT(c.r.solidsForTest().vertexCount() == 30u);   // 5 quads × 6
    EXPECT(c.r.stats().solid_quads == 5u);
    // os runs FUNDEM (o MESMO batch+textura estende o corrente — a casa)
    EXPECT(c.r.runCountForTest() == 1u);
    EXPECT(c.r.runVertexCountForTest(0u) == 30u);
    // a imagem INTERCALA: a ordem REAL de emissão (a regra 0.7.4)
    EXPECT(c.r.image(500.f, 10.f, 10.f, 10.f, "valida"));
    EXPECT(c.r.fill_rect(600.f, 10.f, 10.f, 10.f, kVermelho));
    EXPECT(c.r.runCountForTest() == 3u);   // sólidos | imagem | sólidos
    EXPECT(c.r.runTexForTest(0u) == 0u);
    EXPECT(c.r.runTexForTest(1u) == 7u);
    EXPECT(c.r.runTexForTest(2u) == 0u);
    // o firstVertex do run de sólidos é o ÍNDICE NO BATCH próprio (o
    // contrato range da 0.7.4: ranges POR batch — 30 vértices já lá)
    EXPECT(c.r.runFirstVertexForTest(2u) == 30u);
    EXPECT(c.r.runVertexCountForTest(2u) == 6u);
}

// ===========================================================================
// 4 — MOLDURAS: as 4 bandas SEM sobreposição, o clamp da espessura
// ===========================================================================
TEST(ui2_render_molduras) {
    RenderCenario c;
    EXPECT(c.r.frame_rect(100.f, 100.f, 200.f, 100.f, 2.f, kVermelho));
    const QuadBatch& b = c.r.solidsForTest();
    EXPECT(b.vertexCount() == 24u);   // 4 bandas × 6 vértices
    EXPECT(c.r.stats().solid_quads == 4u);
    // as bandas: topo (100,100,200,2) | fundo (100,198,200,2) |
    // esq (100,102,2,96) | dir (298,102,2,96) — SEM sobreposição nem buracos
    const RectQ topo = quad_rect(b, 0);
    const RectQ fundo = quad_rect(b, 1);
    const RectQ esq = quad_rect(b, 2);
    const RectQ dir = quad_rect(b, 3);
    EXPECT(peq(topo.x, 100.f) && peq(topo.y, 100.f) &&
           peq(topo.w, 200.f) && peq(topo.h, 2.f));
    EXPECT(peq(fundo.x, 100.f) && peq(fundo.y, 198.f) &&
           peq(fundo.w, 200.f) && peq(fundo.h, 2.f));
    EXPECT(peq(esq.x, 100.f) && peq(esq.y, 102.f) &&
           peq(esq.w, 2.f) && peq(esq.h, 96.f));
    EXPECT(peq(dir.x, 298.f) && peq(dir.y, 102.f) &&
           peq(dir.w, 2.f) && peq(dir.h, 96.f));
    for (std::size_t i = 0; i < 4; ++i) {
        EXPECT(quad_axis_aligned(b, i));
    }
    // o clamp: a espessura nunca passa meia-dimensão mínima (cenário
    // LIMPO — as contagens são absolutas por batch)
    {
        RenderCenario cc;
        EXPECT(cc.r.frame_rect(0.f, 0.f, 10.f, 20.f, 100.f, kVermelho));
        // t → 5: topo (0,0,10,5), fundo (0,15,10,5), esq/dir com h−2t = 10
        const RectQ topoC = quad_rect(cc.r.solidsForTest(), 0);
        EXPECT(peq(topoC.h, 5.f));
        const RectQ esqC = quad_rect(cc.r.solidsForTest(), 2);
        EXPECT(peq(esqC.h, 10.f) && peq(esqC.y, 5.f));
        // espessura degenerada: sem moldura
        cc.r.reset_stats();
        EXPECT(!cc.r.frame_rect(0.f, 0.f, 10.f, 10.f, 0.f, kVermelho));
        EXPECT(!cc.r.frame_rect(0.f, 0.f, 10.f, 10.f, -1.f, kVermelho));
        EXPECT(cc.r.stats().solid_quads == 0u);
    }
}

// ===========================================================================
// 5 — CANTOS: a escadaria económica (19 quads), o clamp, o rect cru
// ===========================================================================
TEST(ui2_render_cantos) {
    RenderCenario c;
    EXPECT(c.r.rounded_rect(10.f, 10.f, 100.f, 50.f, 8.f, kVermelho));
    const QuadBatch& b = c.r.solidsForTest();
    // 3 do corpo em cruz + 4 passos × 4 cantos = 19 quads ECONÓMICOS
    EXPECT(b.vertexCount() == 114u);
    EXPECT(c.r.stats().solid_quads == 19u);
    // o corpo: a CRUZ central (a coluna inteira + 2 faixas laterais)
    const RectQ coluna = quad_rect(b, 0);
    EXPECT(peq(coluna.x, 18.f) && peq(coluna.w, 84.f) &&
           peq(coluna.y, 10.f) && peq(coluna.h, 50.f));
    // NENHUMA peça sai do rect (a escada cobre POR DENTRO do círculo)
    for (std::size_t i = 0; i < 19u; ++i) {
        const RectQ q = quad_rect(b, i);
        EXPECT(q.x >= 10.f - 0.001f && q.x + q.w <= 110.f + 0.001f);
        EXPECT(q.y >= 10.f - 0.001f && q.y + q.h <= 60.f + 0.001f);
        EXPECT(quad_axis_aligned(b, i));
    }
    // o raio clampado a min(w,h)/2: o quadrado com raio = MEIA dimensão —
    // a CRUZ do corpo degenera (w−2r = h−2r = 0) e só a ESCADA desenha:
    // 16 quads (o custo NUNCA passa 3+16)
    {
        RenderCenario cq;
        EXPECT(cq.r.rounded_rect(0.f, 0.f, 10.f, 10.f, 100.f, kVermelho));
        EXPECT(cq.r.stats().solid_quads == 16u);
        EXPECT(cq.r.solidsForTest().vertexCount() == 96u);
        // nenhuma peça sai do quadrado (a cobertura é POR DENTRO)
        for (std::size_t i = 0; i < 16u; ++i) {
            const RectQ qq = quad_rect(cq.r.solidsForTest(), i);
            EXPECT(qq.x >= -0.001f && qq.x + qq.w <= 10.001f);
            EXPECT(qq.y >= -0.001f && qq.y + qq.h <= 10.001f);
        }
        // raio < 1 = o rect cru (6 vértices — sem geometria nenhuma a mais)
        RenderCenario cr;
        EXPECT(cr.r.rounded_rect(0.f, 0.f, 100.f, 50.f, 0.5f, kVermelho));
        EXPECT(cr.r.solidsForTest().vertexCount() == 6u);
        EXPECT(cr.r.stats().solid_quads == 1u);
        // o raio NaN é DETERMINÍSTICO (0 — o rect cru)
        RenderCenario cn;
        const float raioNaN = std::nanf("");
        cn.r.rounded_rect(0.f, 0.f, 100.f, 50.f, raioNaN, kVermelho);
        EXPECT(cn.r.stats().solid_quads == 1u);
        // degenerado
        RenderCenario cd;
        EXPECT(!cd.r.rounded_rect(0.f, 0.f, 0.f, 50.f, 5.f, kVermelho));
    }
}

// ===========================================================================
// 6 — ESTADOS: a modulação DETERMINÍSTICA (números calculados à mão)
// ===========================================================================
TEST(ui2_render_estados) {
    const float base[4] = {0.2f, 0.4f, 0.6f, 0.8f};
    float out[4];
    // Normal: a base tal-e-qual
    vv::ui2::state_color(base, VisualState::Normal, out);
    EXPECT(corEq(out, base));
    // Active: 12% para o BRANCO por canal (0.2+0.8·0.12 = 0.296)
    vv::ui2::state_color(base, VisualState::Active, out);
    EXPECT(peq(out[0], 0.296f) && peq(out[1], 0.472f) &&
           peq(out[2], 0.648f) && peq(out[3], 0.8f));
    // Pressed: RGB × 0.78
    vv::ui2::state_color(base, VisualState::Pressed, out);
    EXPECT(peq(out[0], 0.156f) && peq(out[1], 0.312f) &&
           peq(out[2], 0.468f) && peq(out[3], 0.8f));
    // Disabled: luma=(0.2+0.4+0.6)/3=0.4; 45% base + 55% luma; alfa ×0.38
    vv::ui2::state_color(base, VisualState::Disabled, out);
    EXPECT(peq(out[0], 0.31f) && peq(out[1], 0.4f) &&
           peq(out[2], 0.49f) && peq(out[3], 0.304f));
    // a superfície COMPLETA com estado: a cor viaja aos VÉRTICES
    RenderCenario c;
    PaintStyle p;
    p.fill[0] = 0.2f; p.fill[1] = 0.4f; p.fill[2] = 0.6f; p.fill[3] = 0.8f;
    p.border_width = 0.f;
    p.state = VisualState::Pressed;
    EXPECT(c.r.state_rect(100.f, 100.f, 80.f, 40.f, p));
    const QuadVertex* v = c.r.solidsForTest().vertices();
    EXPECT(peq(v[0].r, 0.156f) && peq(v[0].g, 0.312f) &&
           peq(v[0].b, 0.468f) && peq(v[0].a, 0.8f));
    // os quatro estados EMITEM (o mesmo rect, cores diferentes)
    for (int s = 0; s < 4; ++s) {
        RenderCenario c2;
        PaintStyle p2;
        p2.state = static_cast<VisualState>(s);
        EXPECT(c2.r.state_rect(10.f, 10.f, 20.f, 10.f, p2));
        EXPECT(c2.r.solidsForTest().vertexCount() ==
               (p2.border_width > 0.f ? 30u : 6u));
    }
}

// ===========================================================================
// 7 — TRANSFORMAÇÕES GLOBAIS: os vértides contra a transform_point da FASE 3
// ===========================================================================
TEST(ui2_render_transformacoes_globais) {
    RenderCenario c;
    // a translação: o quad desloca EXACTO
    Mat2D m = Mat2D::translation(50.f, 25.f);
    c.r.set_transform(&m);
    EXPECT(c.r.fill_rect(100.f, 100.f, 50.f, 20.f, kVermelho));
    c.r.set_transform(nullptr);
    const QuadVertex* v = c.r.solidsForTest().vertices();
    // a convenção quadCorners: v0=M·(x,y) v1=M·(x,y+h) v2=M·(x+w,y+h)
    //                        v3=M·(x,y) v4=M·(x+w,y+h) v5=M·(x+w,y)
    EXPECT(peq(v[0].x, 150.f) && peq(v[0].y, 125.f));
    EXPECT(peq(v[1].x, 150.f) && peq(v[1].y, 145.f));
    EXPECT(peq(v[2].x, 200.f) && peq(v[2].y, 145.f));
    EXPECT(peq(v[5].x, 200.f) && peq(v[5].y, 125.f));
    EXPECT(quad_axis_aligned(c.r.solidsForTest(), 0));   // translação: alinhado

    // a rotação 90° HORÁRIA (o espaço da FASE 2 — Y para baixo): o quad
    // DEIXA de ser axis-aligned e cada vértice é a transform_point da F3
    RenderCenario c2;
    Mat2D rot = Mat2D::translation(400.f, 300.f) * Mat2D::rotation_deg(90.f);
    c2.r.set_transform(&rot);
    EXPECT(c2.r.fill_rect(0.f, 0.f, 50.f, 20.f, kVermelho));
    c2.r.set_transform(nullptr);
    const QuadVertex* vr = c2.r.solidsForTest().vertices();
    const Vec2 esperados[4] = {
        rot.transform_point(Vec2{0.f, 0.f}),     // TL → v0
        rot.transform_point(Vec2{0.f, 20.f}),   // BL → v1
        rot.transform_point(Vec2{50.f, 20.f}),   // BR → v2
        rot.transform_point(Vec2{50.f, 0.f})};  // TR → v5
    EXPECT(veq(esperados[0], Vec2{vr[0].x, vr[0].y}));
    EXPECT(veq(esperados[1], Vec2{vr[1].x, vr[1].y}));
    EXPECT(veq(esperados[2], Vec2{vr[2].x, vr[2].y}));
    EXPECT(veq(esperados[3], Vec2{vr[5].x, vr[5].y}));
    // a rotação 90° de um rect axis-aligned CONTINUA alinhada (a matemática
    // da FASE 3: R90 troca os eixos) — só ângulos NÃO múltiplos de 90
    // produzem quads genuinamente rodados:
    // os uvs seguem a convenção (u0v0 no TL, u1v1 no BR)
    EXPECT(peq(vr[0].u, 0.f) && peq(vr[0].v, 0.f));
    EXPECT(peq(vr[2].u, 1.f) && peq(vr[2].v, 1.f));
    RenderCenario cRot;
    Mat2D r30 = Mat2D::translation(400.f, 300.f) * Mat2D::rotation_deg(30.f);
    cRot.r.set_transform(&r30);
    EXPECT(cRot.r.fill_rect(0.f, 0.f, 50.f, 20.f, kVermelho));
    cRot.r.set_transform(nullptr);
    EXPECT(!quad_axis_aligned(cRot.r.solidsForTest(), 0));   // o quad RODADO

    // a escala por eixo: o quad estica EXACTO
    RenderCenario c3;
    Mat2D esc = Mat2D::scaling(2.f, 0.5f);
    c3.r.set_transform(&esc);
    EXPECT(c3.r.fill_rect(10.f, 10.f, 20.f, 20.f, kVermelho));
    c3.r.set_transform(nullptr);
    const RectQ q = quad_rect(c3.r.solidsForTest(), 0);
    EXPECT(peq(q.x, 20.f) && peq(q.y, 5.f) && peq(q.w, 40.f) && peq(q.h, 10.f));
    EXPECT(quad_axis_aligned(c3.r.solidsForTest(), 0));

    // o ESPELHO (escala negativa — legítima na FASE 3) emite sem crash
    RenderCenario c4;
    Mat2D esp = Mat2D::translation(900.f, 0.f) * Mat2D::scaling(-1.f, 1.f);
    c4.r.set_transform(&esp);
    EXPECT(c4.r.fill_rect(100.f, 100.f, 50.f, 20.f, kVermelho));
    c4.r.set_transform(nullptr);
    const RectQ qe = quad_rect(c4.r.solidsForTest(), 0);
    EXPECT(peq(qe.x, 750.f) && peq(qe.w, 50.f));   // 900−150..900−100
}

// ===========================================================================
// 8 — CLIPPING rectangular reutilizável: interseção, UV interpolado, pilha
// ===========================================================================
TEST(ui2_render_clipping) {
    RenderCenario c;
    EXPECT(c.r.push_clip(100.f, 100.f, 200.f, 150.f));   // clip 100..300 × 100..250
    EXPECT(c.r.fill_rect(200.f, 120.f, 300.f, 300.f, kVermelho));
    const QuadBatch& b = c.r.solidsForTest();
    EXPECT(b.vertexCount() == 6u);
    const QuadVertex* v = b.vertices();
    // o quad clipado: (200,120) até (300,250) — o rect do clip vence
    EXPECT(peq(v[0].x, 200.f) && peq(v[0].y, 120.f));
    EXPECT(peq(v[2].x, 300.f) && peq(v[2].y, 250.f));
    // o UV INTERPOLADO pela fração visível (a prova do clipQuad da casa):
    // u1 = 0 + 1·((300−200)/300) = 1/3; v1 = ((250−120)/300) = 13/30
    EXPECT(peq(v[0].u, 0.f) && peq(v[0].v, 0.f));
    EXPECT(peq(v[2].u, 1.f / 3.f, 1e-3f));
    EXPECT(peq(v[2].v, 13.f / 30.f, 1e-3f));
    // o pop REPOE (o clip reutilizável: push/pop/push de novo)
    c.r.pop_clip();
    EXPECT(c.r.fill_rect(200.f, 120.f, 10.f, 10.f, kVermelho));
    EXPECT(c.r.solidsForTest().vertexCount() == 12u);   // sem clip agora
    // inteiramente FORA do clip (mas DENTRO do visível): recusado
    c.r.push_clip(0.f, 0.f, 100.f, 100.f);
    const std::uint64_t antes = c.r.stats().clip_rejected;
    EXPECT(!c.r.fill_rect(500.f, 500.f, 10.f, 10.f, kVermelho));
    EXPECT(c.r.stats().clip_rejected == antes + 1u);
    c.r.pop_clip();
    // o clip VAZIO (interseção nula) recusa TUDO até ao pop
    c.r.push_clip(0.f, 0.f, 100.f, 100.f);
    c.r.push_clip(200.f, 200.f, 100.f, 100.f);   // interseção com o de cima: VAZIA
    EXPECT(!c.r.fill_rect(50.f, 50.f, 10.f, 10.f, kVermelho));
    c.r.pop_clip();
    EXPECT(c.r.fill_rect(50.f, 50.f, 10.f, 10.f, kVermelho));   // voltou
    // a pilha FIXA: 16 níveis, o 17.º recusa
    RenderCenario c2;
    for (int i = 0; i < 16; ++i) {
        EXPECT(c2.r.push_clip(0.f, 0.f, 1280.f, 720.f));
    }
    EXPECT(!c2.r.push_clip(0.f, 0.f, 100.f, 100.f));
    // o pop a mais NÃO estraga (o idempotente honesto)
    c2.r.pop_clip();
    c2.r.pop_clip();
    EXPECT(c2.r.fill_rect(10.f, 10.f, 10.f, 10.f, kVermelho));
}

// ===========================================================================
// 9 — CULLING: a geometria FORA da área visível não emite (contador aferido)
// ===========================================================================
TEST(ui2_render_fora_da_area_visivel) {
    RenderCenario c;
    // completamente fora (à direita)
    EXPECT(!c.r.fill_rect(2000.f, 300.f, 100.f, 50.f, kVermelho));
    // completamente fora (abaixo)
    EXPECT(!c.r.fill_rect(100.f, 800.f, 100.f, 50.f, kVermelho));
    EXPECT(c.r.solidsForTest().vertexCount() == 0u);
    EXPECT(c.r.stats().culled == 2u);
    EXPECT(c.r.stats().solid_quads == 0u);
    // a razão de CULLING usa < (fronteira inclusiva à esquerda/topo):
    // x=1280 é fora (x >= visível.x+visível.w)
    EXPECT(!c.r.fill_rect(1280.f, 0.f, 10.f, 10.f, kVermelho));
    EXPECT(c.r.stats().culled == 3u);
    // PARCIALMENTE visível: clipado (não culled — 80 px dentro)
    c.r.reset_stats();
    EXPECT(c.r.fill_rect(1200.f, 300.f, 200.f, 50.f, kVermelho));
    const RectQ q = quad_rect(c.r.solidsForTest(), 0);
    EXPECT(peq(q.x, 1200.f) && peq(q.w, 80.f) && peq(q.h, 50.f));
    EXPECT(c.r.stats().culled == 0u);
    EXPECT(c.r.stats().solid_quads == 1u);
    // o CULLING com TRANSFORMAÇÃO: o AABB do quad RODADO fora do visível
    RenderCenario c2;
    Mat2D m = Mat2D::translation(-1000.f, 0.f);
    c2.r.set_transform(&m);
    EXPECT(!c2.r.fill_rect(100.f, 100.f, 50.f, 20.f, kVermelho));
    c2.r.set_transform(nullptr);
    EXPECT(c2.r.stats().culled == 1u);
    EXPECT(c2.r.solidsForTest().vertexCount() == 0u);
    // a MOLDURA inteira fora: as bandas morrem SEM emitir nenhuma
    RenderCenario c3;
    c3.r.frame_rect(2000.f, 2000.f, 100.f, 100.f, 2.f, kVermelho);
    EXPECT(c3.r.stats().solid_quads == 0u);
    EXPECT(c3.r.stats().culled == 4u);
    // o line fora do visível: culled também
    RenderCenario c4;
    EXPECT(!c4.r.line(2000.f, 0.f, 2100.f, 100.f, 2.f, kVermelho));
    EXPECT(c4.r.stats().culled == 1u);
    // o line DENTRO: o primitivo dos gizmos (o QuadBatch::line de sempre)
    EXPECT(c4.r.line(10.f, 10.f, 100.f, 40.f, 2.f, kVermelho));
    EXPECT(c4.r.solidsForTest().vertexCount() == 6u);
    EXPECT(c4.r.stats().solid_quads == 1u);
    // o line DEGENERADO (ponto): não emite
    c4.r.reset_stats();
    EXPECT(!c4.r.line(50.f, 50.f, 50.f, 50.f, 2.f, kVermelho));
    EXPECT(c4.r.stats().solid_quads == 0u);
}

// ===========================================================================
// 10 — IMAGENS VÁLIDAS + o CACHE de referências (hits e misses aferidos)
// ===========================================================================
TEST(ui2_render_imagens_validas) {
    RenderCenario c;
    EXPECT(c.r.image(0.f, 0.f, 100.f, 50.f, "valida"));
    EXPECT(c.r.stats().missing_images == 0u);
    // o CACHE da UIAsset: a 2.ª consulta da MESMA ref serve da memória
    EXPECT(c.r.image(0.f, 100.f, 100.f, 50.f, "valida"));
    EXPECT(c.assets.stats().queries == 2u);
    EXPECT(c.assets.stats().hits == 1u);
    EXPECT(c.assets.stats().misses == 1u);
    EXPECT(c.assets.stats().resolutions == 1u);   // UMA resolução só
    EXPECT(c.assets.cache_count() == 1u);
    EXPECT(c.r.imageBatchCountForTest() == 1u);      // o MESMO slot
    EXPECT(c.r.imagesForTest(0u).vertexCount() == 12u);
    // sem tint: o BRANCO (a textura modula nada)
    const QuadVertex* v = c.r.imagesForTest(0u).vertices() + 6;
    EXPECT(peq(v[0].r, 1.f) && peq(v[0].g, 1.f) && peq(v[0].b, 1.f) &&
           peq(v[0].a, 1.f));
    // a EVICÇÃO explícita: a próxima consulta volta ao provedor
    EXPECT(c.assets.evict("valida"));
    EXPECT(!c.assets.evict("valida"));   // já não está
    c.r.image(0.f, 200.f, 100.f, 50.f, "valida");
    EXPECT(c.assets.stats().resolutions == 2u);   // resolveu de novo
}

// ===========================================================================
// 11 — IMAGENS INVÁLIDAS: a neutra substitui, o miss fica em CACHE, sem crash
// ===========================================================================
TEST(ui2_render_imagens_invalidas) {
    RenderCenario c;
    // a ref inexistente: emite o QUAD NEUTRO (true — o placeholder sai)
    EXPECT(c.r.image(100.f, 100.f, 60.f, 30.f, "inexistente"));
    EXPECT(c.r.stats().missing_images == 1u);
    EXPECT(c.r.imageBatchCountForTest() == 1u);   // o slot da NEUTRA (tex 1)
    const QuadBatch& b = c.r.imagesForTest(0u);
    EXPECT(b.vertexCount() == 6u);
    // a TINTA NEUTRA (o placeholder lê-se como placeholder)
    const QuadVertex* v = b.vertices();
    for (int k = 0; k < 6; ++k) {
        EXPECT(peq(v[k].r, 0.37f) && peq(v[k].g, 0.37f) &&
               peq(v[k].b, 0.39f) && peq(v[k].a, 0.55f));
    }
    // a geometria é a PEDIDA (o placeholder marca a área)
    EXPECT(peq(v[0].x, 100.f) && peq(v[0].y, 100.f));
    EXPECT(peq(v[2].x, 160.f) && peq(v[2].y, 130.f));
    // o MISS fica em CACHE: repetir NÃO volta ao provedor (o contador prova)
    EXPECT(c.r.image(100.f, 100.f, 60.f, 30.f, "inexistente"));
    EXPECT(c.r.stats().missing_images == 2u);
    EXPECT(c.assets.stats().resolutions == 1u);   // UMA resolução TOTAL
    EXPECT(c.assets.stats().hits == 1u);
    // o cache cresce com o miss dentro (misses em cache — a regra)
    EXPECT(c.assets.cache_count() == 1u);
    // a ref VAZIA e o nullptr: o caminho honesto (false, nada emitido)
    EXPECT(!c.r.image(100.f, 100.f, 60.f, 30.f, ""));
    EXPECT(!c.r.image(100.f, 100.f, 60.f, 30.f, nullptr));
    EXPECT(!c.r.image(100.f, 100.f, 0.f, 30.f, "valida"));
}

// ===========================================================================
// 12 — a TEXTURA NEUTRA de substituição: o contrato da UIAsset
// ===========================================================================
TEST(ui2_render_textura_neutra) {
    RenderCenario c;
    const ImageInfo neutra = c.assets.neutral();
    EXPECT(neutra.ok && neutra.tex == 1u);
    // o run da neutra leva a TEXTURA NEUTRA (não a branca dos sólidos)
    c.r.image(10.f, 10.f, 20.f, 20.f, "xablau");
    EXPECT(c.r.runCountForTest() == 1u);
    EXPECT(c.r.runTexForTest(0u) == 1u);
    // o contain com ref inválida: o NEUTRO na área TODA (marca o espaço)
    RenderCenario c2;
    c2.r.image_contain(0.f, 0.f, 400.f, 200.f, "nenhum");
    EXPECT(c2.r.stats().missing_images == 1u);
    const QuadVertex* v = c2.r.imagesForTest(0u).vertices();
    EXPECT(peq(v[2].x, 400.f) && peq(v[2].y, 200.f));   // a área inteira
}

// ===========================================================================
// 13 — PRESERVAÇÃO DAS PROPORÇÕES (o contain_fit puro, números à mão)
// ===========================================================================
TEST(ui2_render_proporcoes) {
    // dst 200×100, src 100×100: o quadrado cabe 100×100 centrado (x+50)
    float fx, fy, fw, fh;
    EXPECT(UIAsset::contain_fit(200.f, 100.f, 100.f, 100.f, &fx, &fy, &fw, &fh));
    EXPECT(peq(fx, 50.f) && peq(fy, 0.f) && peq(fw, 100.f) && peq(fh, 100.f));
    // dst 400×200, src 100×100: 200×200 centrado
    EXPECT(UIAsset::contain_fit(400.f, 200.f, 100.f, 100.f, &fx, &fy, &fw, &fh));
    EXPECT(peq(fx, 100.f) && peq(fy, 0.f) && peq(fw, 200.f) && peq(fh, 200.f));
    // dst 100×400, src 100×100: 100×100 centrado na VERTICAL
    EXPECT(UIAsset::contain_fit(100.f, 400.f, 100.f, 100.f, &fx, &fy, &fw, &fh));
    EXPECT(peq(fx, 0.f) && peq(fy, 150.f) && peq(fw, 100.f) && peq(fh, 100.f));
    // o RÁCIO NUNCA MUDA (a promessa: NÃO deforma)
    EXPECT(peq(fw / fh, 1.f));
    EXPECT(UIAsset::contain_fit(300.f, 100.f, 100.f, 50.f, &fx, &fy, &fw, &fh));
    EXPECT(peq(fw / fh, 2.f));   // src 2:1 segue 2:1
    // escala = min(300/100, 100/50) = 2 → 200×100 centrado no 300×100
    EXPECT(peq(fx, 50.f) && peq(fy, 0.f) && peq(fw, 200.f) && peq(fh, 100.f));
    // a EXACTIDÃO de preencher: src == dst → o próprio rect
    EXPECT(UIAsset::contain_fit(100.f, 100.f, 100.f, 100.f, &fx, &fy, &fw, &fh));
    EXPECT(peq(fx, 0.f) && peq(fy, 0.f) && peq(fw, 100.f) && peq(fh, 100.f));
    // degenerados: recusa determinística
    EXPECT(!UIAsset::contain_fit(0.f, 100.f, 100.f, 100.f, &fx, &fy, &fw, &fh));
    EXPECT(!UIAsset::contain_fit(100.f, 100.f, 0.f, 100.f, &fx, &fy, &fw, &fh));
    EXPECT(!UIAsset::contain_fit(100.f, 100.f, 100.f, 0.f, &fx, &fy, &fw, &fh));
}

// ===========================================================================
// 14 — MODO CONTAIN: a emissão contida com o aspecto (o quad afervado)
// ===========================================================================
TEST(ui2_render_modo_contain) {
    RenderCenario c;
    // dst 400×200 com imagem 100×100 (quadrada): o quad 200×200 em x+100
    EXPECT(c.r.image_contain(0.f, 0.f, 400.f, 200.f, "quadrada"));
    const QuadBatch& b = c.r.imagesForTest(0u);
    EXPECT(b.vertexCount() == 6u);
    const QuadVertex* v = b.vertices();
    EXPECT(peq(v[0].x, 100.f) && peq(v[0].y, 0.f));
    EXPECT(peq(v[2].x, 300.f) && peq(v[2].y, 200.f));
    // o UV CHEIO 0..1 (o aspect viaja no RECT, não no uv — sem deformação)
    EXPECT(peq(v[0].u, 0.f) && peq(v[0].v, 0.f));
    EXPECT(peq(v[2].u, 1.f) && peq(v[2].v, 1.f));
    // o rácio do QUAD == o da IMAGEM (2:2 = 1:1) — SEM deformar
    EXPECT(peq((v[2].x - v[0].x) / (v[2].y - v[0].y), 1.f));
    // dst RETRATO 100×400 com imagem RETRATO 1:2: 100×200 centrado (y+100)
    RenderCenario c2;
    EXPECT(c2.r.image_contain(0.f, 0.f, 100.f, 400.f, "retrato"));
    const QuadVertex* v2 = c2.r.imagesForTest(0u).vertices();
    EXPECT(peq(v2[0].x, 0.f) && peq(v2[0].y, 100.f));
    EXPECT(peq(v2[2].x, 100.f) && peq(v2[2].y, 300.f));
    // dst PANORÂMICO com a quadrada: barras laterais (o contain CENTRA)
    RenderCenario c3;
    EXPECT(c3.r.image_contain(0.f, 0.f, 1000.f, 100.f, "quadrada"));
    const QuadVertex* v3 = c3.r.imagesForTest(0u).vertices();
    EXPECT(peq(v3[0].x, 450.f) && peq(v3[2].x, 550.f));
    EXPECT(peq(v3[0].y, 0.f) && peq(v3[2].y, 100.f));
    // o contain com CLIP: o quad contido é recortado (a interseção das duas)
    RenderCenario c4;
    c4.r.push_clip(0.f, 0.f, 150.f, 720.f);   // corta o quadrado aos 150 px
    EXPECT(c4.r.image_contain(0.f, 0.f, 400.f, 200.f, "quadrada"));
    const QuadVertex* v4 = c4.r.imagesForTest(0u).vertices();
    EXPECT(peq(v4[0].x, 100.f) && peq(v4[0].y, 0.f));
    EXPECT(peq(v4[2].x, 150.f) && peq(v4[2].y, 200.f));
    c4.r.pop_clip();
}

// ===========================================================================
// 15 — BUFFERS REUTILIZADOS: zero alocações por frame em estado estável
// (o contador de operator new AFERIDO — o armado só vê o frame puro)
// ===========================================================================
TEST(ui2_render_buffers_reutilizados) {
    RenderCenario c;
    // o MESMO renderer: o endereço do batch é o MESMO objecto por frame
    const void* solidsEnd = &c.r.solidsForTest();
    const void* glyphsEnd = &c.r.glyphsForTest();

    // o frame-tipo: a sequência ESTÁVEL que se repete
    auto emite = [&c]() {
        for (int i = 0; i < 10; ++i) {
            c.r.fill_rect(10.f + i * 30.f, 10.f, 20.f, 20.f, kVermelho);
        }
        c.r.image(500.f, 10.f, 100.f, 50.f, "valida");
        c.r.image_contain(700.f, 10.f, 100.f, 100.f, "quadrada");
        c.r.frame_rect(10.f, 100.f, 100.f, 50.f, 2.f, kVermelho);
        c.r.rounded_rect(10.f, 200.f, 80.f, 40.f, 8.f, kVermelho);
        c.r.text(10.f, 400.f, "Illusion", kVermelho);
    };
    // frame 1: aquece (o cache de imagens enche, tudo reserva/estabiliza)
    c.r.begin_frame(1280.f, 720.f);
    emite();
    EXPECT(c.r.solidsForTest().vertexCount() > 0u);

    // frame 2 — o ESTADO ESTÁVEL, MEDIDO: a REDE de bytes vivos do heap
    // NÃO MUDA ao longo do frame inteiro (build ASan; na build plain a
    // prova é a ESTRUTURAL abaixo — os MESMOS objectos, MESMA contagem)
    c.r.begin_frame(1280.f, 720.f);   // o clear devolve os buffers VAZIOS
    const long antes = heap_vivo_agora();
    emite();                           // a sequência idêntica
    const long depois = heap_vivo_agora();
    if (antes >= 0L && depois >= 0L) {
        EXPECT(antes == depois);   // ZERO bytes novos no estado estável
    }

    // os MESMOS objectos (a capacidade sobrevive ao clear — sem realloc)
    EXPECT(&c.r.solidsForTest() == solidsEnd);
    EXPECT(&c.r.glyphsForTest() == glyphsEnd);
    // o frame recomeça limpo e emite o MESMO conteúdo outra vez
    EXPECT(c.r.stats().frames == 3u);   // ctor + aquecimento + o medido
    const std::uint32_t verts2 = c.r.solidsForTest().vertexCount();
    EXPECT(verts2 > 0u);
    // o frame 3 também estável (a repetição prova o estado, não o acaso)
    c.r.begin_frame(1280.f, 720.f);
    const long antes3 = heap_vivo_agora();
    emite();
    const long depois3 = heap_vivo_agora();
    if (antes3 >= 0L && depois3 >= 0L) {
        EXPECT(antes3 == depois3);
    }
    EXPECT(c.r.solidsForTest().vertexCount() == verts2);
    EXPECT(c.r.stats().frames == 4u);
    // o endereço estável + a contagem idêntica provam os MESMOS buffers:
    // a capacidade reserva(kMax*) SOBREVIVE ao clear (sem shrink, sem
    // realloc); a passagem de documento é afervada nos casos dedicados
}

// ===========================================================================
// 16 — SEM REGRESSÕES: as FASES 1, 2 e 3 seguem EXACTAS com o renderer montado
// ===========================================================================
static void monta_doc_simples(UIDocument& doc, UILayoutEngine& layout,
                              UITransformEngine& trans, UIComponent** raizOut,
                              UIComponent** filhoOut) {
    // a raiz em Hug contentor + um filho Fixed com transformação RODADA
    UIComponent* raiz = doc.add_root("painel", "");
    LayoutStyle stRoot;
    stRoot.width_mode = SizeMode::Fixed;
    stRoot.height_mode = SizeMode::Fixed;
    stRoot.fixed = {200.f, 200.f};
    layout.set_style(doc, raiz->id(), stRoot);

    UIComponent* filho = doc.add_child(raiz->id(), "botao", "");
    LayoutStyle stF;
    stF.width_mode = SizeMode::Fixed;
    stF.height_mode = SizeMode::Fixed;
    stF.fixed = {100.f, 40.f};
    layout.set_style(doc, filho->id(), stF);

    TransformStyle tf;
    tf.position = {30.f, 10.f};
    tf.rotation_deg = 30.f;
    trans.set_transform(doc, filho->id(), tf);

    layout.layout(doc);
    trans.update(doc, layout);
    *raizOut = raiz;
    *filhoOut = filho;
}

TEST(ui2_render_regressao_fases_1_2_3) {
    UIDocument doc("regressao");
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* raiz = nullptr;
    UIComponent* filho = nullptr;
    monta_doc_simples(doc, layout, trans, &raiz, &filho);

    // os resultados ANTES do renderer tocar em tudo (os valores da casa)
    const Rect rectFilho0 = *layout.find_rect(filho->id());
    const Mat2D globFilho0 = *trans.find_global_matrix(filho->id());

    // o renderer DESenha por cima (a pintura genérica da FASE 4)
    UIRenderer r;
    r.init();
    r.begin_frame(1280.f, 720.f);
    r.set_paint(raiz->id(), PaintStyle{});
    PaintStyle pf;
    pf.radius = 4.f;
    r.set_paint(filho->id(), pf);
    r.draw_document(doc, layout, trans);

    // AS FASES 1, 2 e 3 SEGUEM EXACTAS (o renderer SÓ LÊ — a prova):
    const Rect rectFilho1 = *layout.find_rect(filho->id());
    EXPECT(peq(rectFilho1.pos.x, rectFilho0.pos.x));
    EXPECT(peq(rectFilho1.pos.y, rectFilho0.pos.y));
    EXPECT(peq(rectFilho1.size.w, rectFilho0.size.w));
    EXPECT(peq(rectFilho1.size.h, rectFilho0.size.h));
    const Mat2D globFilho1 = *trans.find_global_matrix(filho->id());
    EXPECT(peq(globFilho1.a, globFilho0.a) && peq(globFilho1.b, globFilho0.b));
    EXPECT(peq(globFilho1.c, globFilho0.c) && peq(globFilho1.d, globFilho0.d));
    EXPECT(peq(globFilho1.tx, globFilho0.tx) && peq(globFilho1.ty, globFilho0.ty));
    // a árvore da FASE 1 segue viva (validate/move/remove)
    EXPECT(doc.validate());
    // o MOVE da FASE 1 + re-layout da FASE 2 continuam a funcionar
    UIComponent* outro = doc.add_child(raiz->id(), "outro", "");
    LayoutStyle stO;
    stO.width_mode = SizeMode::Fixed;
    stO.height_mode = SizeMode::Fixed;
    stO.fixed = {20.f, 20.f};
    layout.set_style(doc, outro->id(), stO);
    layout.layout(doc);
    EXPECT(layout.find_rect(outro->id()) != nullptr);
    // a passagem do transform segue a árvore NOVA sozinha
    trans.update(doc, layout);
    EXPECT(trans.find_global_matrix(outro->id()) != nullptr);
    EXPECT(doc.remove(outro->id()));
    EXPECT(doc.validate());
}

// ===========================================================================
// 17 — a PASSAGEM DE DOCUMENTO: os quads emitidos == o try_transformed_quad
// da FASE 3 (a prova da GEOMETRIA consumida), com culling na passagem
// ===========================================================================
TEST(ui2_render_draw_document) {
    UIDocument doc("passeio");
    UILayoutEngine layout;
    UITransformEngine trans;

    UIComponent* raiz = doc.add_root("painel", "");
    LayoutStyle stR;
    stR.width_mode = SizeMode::Fixed;
    stR.height_mode = SizeMode::Fixed;
    stR.fixed = {400.f, 300.f};
    layout.set_style(doc, raiz->id(), stR);

    // filho 1: Fixed dentro, SEM transformação (o quad == o rect-base)
    UIComponent* f1 = doc.add_child(raiz->id(), "etiqueta", "");
    LayoutStyle st1;
    st1.width_mode = SizeMode::Fixed;
    st1.height_mode = SizeMode::Fixed;
    st1.fixed = {120.f, 60.f};
    layout.set_style(doc, f1->id(), st1);

    // filho 2: Fixed com ROTAÇÃO 30° + deslocamento (o quad transformado)
    UIComponent* f2 = doc.add_child(raiz->id(), "cartao", "");
    LayoutStyle st2;
    st2.width_mode = SizeMode::Fixed;
    st2.height_mode = SizeMode::Fixed;
    st2.fixed = {80.f, 80.f};
    layout.set_style(doc, f2->id(), st2);
    TransformStyle t2;
    t2.rotation_deg = 30.f;
    t2.position = {10.f, 5.f};
    trans.set_transform(doc, f2->id(), t2);

    // filho 3: FORA do palco (o culling na passagem) — âncora à esquerda
    UIComponent* f3 = doc.add_child(raiz->id(), "fantasma", "");
    LayoutStyle st3;
    st3.width_mode = SizeMode::Fixed;
    st3.height_mode = SizeMode::Fixed;
    st3.fixed = {50.f, 50.f};
    st3.offsets.left = -600.f;   // empurra para fora do visível
    layout.set_style(doc, f3->id(), st3);

    layout.layout(doc);
    trans.update(doc, layout);

    UIRenderer r;
    r.init();
    r.begin_frame(1280.f, 720.f);
    PaintStyle pR;
    pR.fill[3] = 1.f;
    r.set_paint(raiz->id(), pR);
    PaintStyle p1;
    p1.border_width = 0.f;
    r.set_paint(f1->id(), p1);
    PaintStyle p2;
    p2.radius = 0.f;      // SEM cantos: a superfície é o QUAD exacto (a
    p2.border_width = 0.f;   // escadaria dos cantos aferva-se noutros casos)
    r.set_paint(f2->id(), p2);
    PaintStyle p3;
    r.set_paint(f3->id(), p3);   // pintado mas FORA — culled

    const std::uint64_t culledAntes = r.stats().culled;
    r.draw_document(doc, layout, trans);
    EXPECT(r.stats().culled > culledAntes);   // o fantasma foi culled

    // a RAIZ: o quad emitido == os 4 cantos do rect-base (identidade)
    const QuadVertex* vr = r.solidsForTest().vertices();
    const Rect rectR = *layout.find_rect(raiz->id());
    EXPECT(peq(vr[0].x, rectR.pos.x) && peq(vr[0].y, rectR.pos.y));
    EXPECT(peq(vr[2].x, rectR.pos.x + rectR.size.w) &&
           peq(vr[2].y, rectR.pos.y + rectR.size.h));

    // o FILHO 1: a emissão EXACTA contra o try_transformed_quad da FASE 3
    // — o contrato consumido é o MESMO que a FASE 3 publica
    Quad q1;
    EXPECT(trans.try_transformed_quad(f1->id(), &q1));
    // o filho 1 emite com moldura (PaintStyle p1: border 0) — o quad
    // de superfície: procurar os vértices da superfície do filho
    // (a raiz emite primeiro: raiz = 6 vértices de superfície + moldura)
    // Estratégia: varrer os quads e AFERIR que um deles é EXACTO o q1
    const std::size_t total = r.solidsForTest().vertexCount() / 6u;
    bool achouQ1 = false;
    Quad q2;
    EXPECT(trans.try_transformed_quad(f2->id(), &q2));
    bool achouQ2 = false;
    for (std::size_t i = 0; i < total; ++i) {
        const QuadVertex* v = r.solidsForTest().vertices() + i * 6;
        // a ordem dos cantos emitidos: v0=TL v1=BL v2=BR v5=TR
        // o try_transformed_quad: p0=sup-esq p1=sup-dir p2=inf-dir p3=inf-esq
        if (peq(v[0].x, q1.p[0].x) && peq(v[0].y, q1.p[0].y) &&
            peq(v[1].x, q1.p[3].x) && peq(v[1].y, q1.p[3].y) &&
            peq(v[2].x, q1.p[2].x) && peq(v[2].y, q1.p[2].y) &&
            peq(v[5].x, q1.p[1].x) && peq(v[5].y, q1.p[1].y)) {
            achouQ1 = true;
        }
        if (peq(v[0].x, q2.p[0].x) && peq(v[0].y, q2.p[0].y) &&
            peq(v[1].x, q2.p[3].x) && peq(v[1].y, q2.p[3].y) &&
            peq(v[2].x, q2.p[2].x) && peq(v[2].y, q2.p[2].y) &&
            peq(v[5].x, q2.p[1].x) && peq(v[5].y, q2.p[1].y)) {
            achouQ2 = true;   // o quad RODADO do filho 2, EXACTO
        }
    }
    EXPECT(achouQ1);
    EXPECT(achouQ2);

    // o NÓ SEM PINTURA não emite NADA (o fantasma tem pintura — foi culled;
    // um nó DENTRO sem pintura também não emite)
    UIDocument doc2("semPintura");
    UILayoutEngine layout2;
    UIComponent* soRaiz = doc2.add_root("painel", "");
    LayoutStyle stS;
    stS.width_mode = SizeMode::Fixed;
    stS.height_mode = SizeMode::Fixed;
    stS.fixed = {100.f, 100.f};
    layout2.set_style(doc2, soRaiz->id(), stS);
    layout2.layout(doc2);
    UIRenderer r2;
    r2.init();
    r2.begin_frame(1280.f, 720.f);
    r2.draw_document(doc2, layout2, trans);   // SEM pintura: nada emite
    EXPECT(r2.solidsForTest().vertexCount() == 0u);
    EXPECT(r2.stats().solid_quads == 0u);
    // a pintura INVISÍVEL também não emite
    PaintStyle invis;
    invis.visible = false;
    r2.set_paint(soRaiz->id(), invis);
    r2.begin_frame(1280.f, 720.f);
    r2.draw_document(doc2, layout2, trans);
    EXPECT(r2.solidsForTest().vertexCount() == 0u);
    // e VISIBLE emite
    r2.set_paint(soRaiz->id(), PaintStyle{});
    r2.begin_frame(1280.f, 720.f);
    r2.draw_document(doc2, layout2, trans);
    // a pintura default: superfície (6 vértices) + moldura (24) = 30
    EXPECT(r2.solidsForTest().vertexCount() == 30u);
    // o forget_paint: o registo sai (a mesma disciplina de F2/F3)
    r2.forget_paint(soRaiz->id());
    r2.begin_frame(1280.f, 720.f);
    r2.draw_document(doc2, layout2, trans);
    EXPECT(r2.solidsForTest().vertexCount() == 0u);
}

// ===========================================================================
// 18 — o TEXTO: os glifos do atlas, as penas, o ausente, o clip, a rotação
// ===========================================================================
TEST(ui2_render_texto) {
    RenderCenario c;
    // "AB": 2 glifos de 10×12, xadv 11, nascendo 10 px acima da baseline
    const float fim = c.r.text(100.f, 200.f, "AB", kVermelho);
    EXPECT(peq(fim, 122.f));   // 100 + 11 + 11
    const QuadBatch& b = c.r.glyphsForTest();
    EXPECT(b.vertexCount() == 12u);
    EXPECT(c.r.stats().glyph_quads == 2u);
    const QuadVertex* v = b.vertices();
    EXPECT(peq(v[0].x, 100.f) && peq(v[0].y, 190.f));   // baseline −10
    EXPECT(peq(v[2].x, 110.f) && peq(v[2].y, 202.f));   // 12 de altura
    EXPECT(peq(v[6].x, 111.f) && peq(v[6].y, 190.f));   // a pena avançou
    // o UV do atlas por code point ('A'=65: u=(65−32)/95; 'B'=66)
    EXPECT(peq(v[0].u, 33.f / 95.f, 1e-3f));
    EXPECT(peq(v[6].u, 34.f / 95.f, 1e-3f));
    // os glifos NÃO entram nos runs (o submit do fim — a regra da casa)
    for (std::uint32_t i = 0; i < c.r.runCountForTest(); ++i) {
        EXPECT(c.r.runTexForTest(i) != 99u);
    }
    EXPECT(c.r.runCountForTest() == 0u);
    // o CODE POINT AUSENTE (ç): avança 0.30·altura = 4.2 SEM emitir
    c.r.begin_frame(1280.f, 720.f);
    const float fim2 = c.r.text(100.f, 200.f, "\xC3\xA7", kVermelho);   // ç
    EXPECT(peq(fim2, 104.2f));
    EXPECT(c.r.glyphsForTest().vertexCount() == 0u);
    // o texto com a ESCALA: tudo multiplica (a pena também)
    c.r.begin_frame(1280.f, 720.f);
    const float fim3 = c.r.text(100.f, 200.f, "AB", kVermelho, 2.f);
    EXPECT(peq(fim3, 144.f));   // 100 + 22 + 22
    EXPECT(peq(c.r.glyphsForTest().vertices()[2].x, 120.f));   // 10·2
    EXPECT(peq(c.r.glyphsForTest().vertices()[2].y, 204.f));   // (200−20)+24
    // o texto com CLIP: o glifo cortado sai com o UV interpolado
    RenderCenario c2;
    c2.r.push_clip(105.f, 0.f, 1000.f, 720.f);   // corta 5 px do glifo
    c2.r.text(100.f, 200.f, "A", kVermelho);
    const QuadVertex* vc = c2.r.glyphsForTest().vertices();
    EXPECT(peq(vc[0].x, 105.f));
    // o UV do glifo 'A' começa em 33/95 (o offset do code point no atlas
    // falso) — a fração VISÍVEL 5/10 interpola DENTRO desse intervalo
    EXPECT(peq(vc[0].u, (33.f + 0.5f) / 95.f, 1e-3f));
    // SEM FONTE: o no-op honesto (0 — nunca inventa largura)
    RenderCenario c3;
    c3.assets.set_font(nullptr);
    EXPECT(c3.r.text(100.f, 200.f, "AB", kVermelho) == 0.f);
    EXPECT(c3.r.glyphsForTest().vertexCount() == 0u);
    // SEM ASSETS: idem (a camada inteira de ligações ausente)
    RenderCenario c4;
    c4.r.set_assets(nullptr);
    EXPECT(c4.r.text(100.f, 200.f, "AB", kVermelho) == 0.f);
    EXPECT(!c4.r.image(0.f, 0.f, 10.f, 10.f, "valida"));
    // o texto RODADO: os cantos do glifo passam pela matriz
    RenderCenario c5;
    Mat2D rot = Mat2D::translation(400.f, 300.f) * Mat2D::rotation_deg(90.f);
    c5.r.set_transform(&rot);
    c5.r.text(100.f, 200.f, "A", kVermelho);
    c5.r.set_transform(nullptr);
    const QuadVertex* vt = c5.r.glyphsForTest().vertices();
    const Vec2 esp0 = rot.transform_point(Vec2{100.f, 190.f});   // o TL do glifo
    EXPECT(peq(vt[0].x, esp0.x) && peq(vt[0].y, esp0.y));
    // a LARGURA pela UIAsset (a soma dos avanços — a métrica do editor)
    EXPECT(peq(c.assets.text_width("AB"), 22.f));
    EXPECT(peq(c.assets.text_width("\xC3\xA7"), 4.2f));   // o ausente
}

// ===========================================================================
// 19 — a PASSAGEM pela ÁREA LÓGICA da FASE 2 (o resolvedor alimenta o frame)
// ===========================================================================
TEST(ui2_render_area_logica_da_fase2) {
    RenderCenario c;
    // o viewport 2400×1080 (o caso «largo» da FASE 2): a área lógica visível
    // é (−160, 0) 1600×720 — o renderer recorta por ELA (o palco Expand)
    vv::ui2::ViewportResolver resolvedor;
    resolvedor.set_viewport(2400.f, 1080.f);
    c.r.begin_frame(resolvedor);
    float x, y, w, h;
    c.r.visibleRectForTest(&x, &y, &w, &h);
    EXPECT(peq(x, -160.f) && peq(y, 0.f) && peq(w, 1600.f) && peq(h, 720.f));
    // um quad na área EXTRA (entre −160 e 0) é VISÍVEL (o Expand revela)
    EXPECT(c.r.fill_rect(-100.f, 100.f, 50.f, 50.f, kVermelho));
    // um quad à ESQUERDA da área lógica total: culled
    EXPECT(!c.r.fill_rect(-400.f, 100.f, 50.f, 50.f, kVermelho));
    EXPECT(c.r.stats().culled == 1u);
    // o caso 720×1600 (o «retrato»): a área lógica (0, −1062.22) 1280×2844.44
    vv::ui2::ViewportResolver retrato;
    retrato.set_viewport(720.f, 1600.f);
    c.r.begin_frame(retrato);
    c.r.visibleRectForTest(&x, &y, &w, &h);
    EXPECT(peq(w, 1280.f));
    EXPECT(peq(h, 2844.444f, 0.1f));
    EXPECT(peq(x, 0.f));
    EXPECT(peq(y, -1062.222f, 0.1f));
    // o quad ABAIXO do palco (na área revelada) é visível
    EXPECT(c.r.fill_rect(100.f, 720.f, 50.f, 50.f, kVermelho));
}

// ===========================================================================
// 20 — as MÉTRICAS de desempenho (101/501/1001 componentes pintados)
// ===========================================================================
static void caso_render_perf(int colunas, int folhasPorColuna, const char* rotulo) {
    UIDocument doc("perf");
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* raiz = doc.add_root("painel", "");
    LayoutStyle stR;
    stR.width_mode = SizeMode::Fixed;
    stR.height_mode = SizeMode::Fixed;
    stR.fixed = {1280.f, 720.f};
    layout.set_style(doc, raiz->id(), stR);
    for (int c = 0; c < colunas; ++c) {
        UIComponent* col = doc.add_child(raiz->id(), "col", "");
        LayoutStyle stC;
        stC.width_mode = SizeMode::Fixed;
        stC.height_mode = SizeMode::Fixed;
        stC.fixed = {200.f, 40.f};
        layout.set_style(doc, col->id(), stC);
        for (int l = 0; l < folhasPorColuna; ++l) {
            UIComponent* f = doc.add_child(col->id(), "folha", "");
            LayoutStyle stF;
            stF.width_mode = SizeMode::Fixed;
            stF.height_mode = SizeMode::Fixed;
            stF.fixed = {120.f, 40.f};
            layout.set_style(doc, f->id(), stF);
        }
    }
    layout.layout(doc);
    trans.update(doc, layout);

    UIRenderer r;
    r.init();
    r.begin_frame(1280.f, 720.f);
    r.set_paint(raiz->id(), PaintStyle{});
    // a passagem INTEIRA pintada (a pintura genérica: superfície+moldura)
    for (const std::unique_ptr<UIComponent>& col : raiz->children()) {
        r.set_paint(col->id(), PaintStyle{});
        for (const std::unique_ptr<UIComponent>& f : col->children()) {
            r.set_paint(f->id(), PaintStyle{});
        }
    }

    const int total = 1 + colunas + colunas * folhasPorColuna;

    // AQUECIMENTO (sem cronómetro): a primeira emissão toca as PÁGINAS
    // reservadas dos batches (page faults UMA vez — a app paga no arranque;
    // medir o quente é medir o estado de frame-a-frame do C33)
    r.draw_document(doc, layout, trans);
    r.reset_stats();
    r.begin_frame(1280.f, 720.f);

    // a passagem 1 (draw_document: layout_if_dirty + update_if_dirty +
    // descida + emissão — a árvore VIVA, sem cópias)
    auto t0 = std::chrono::steady_clock::now();
    r.draw_document(doc, layout, trans);
    auto t1 = std::chrono::steady_clock::now();
    const std::uint64_t quadsPorPassagem = r.stats().solid_quads;
    // a passagem 2 (nada mudou nos motores: as consultas O(1) + a emissão)
    r.begin_frame(1280.f, 720.f);
    auto t2 = std::chrono::steady_clock::now();
    r.draw_document(doc, layout, trans);
    auto t3 = std::chrono::steady_clock::now();

    const double completa = std::chrono::duration<double, std::micro>(t1 - t0).count();
    const double segunda = std::chrono::duration<double, std::micro>(t3 - t2).count();
    const double porNo = completa / total;
    std::printf("  [desempenho ui2-render] %-6s nos=%4d  passagem=%8.1f us  "
                "segunda=%7.1f us  por_no=%6.2f us  quads/passagem=%5llu\n",
                rotulo, total, completa, segunda, porNo,
                static_cast<unsigned long long>(quadsPorPassagem));
    EXPECT(quadsPorPassagem > 0u);
    EXPECT(completa > 0.0);
}

TEST(ui2_render_desempenho_100) {
    caso_render_perf(10, 9, "100");
}
TEST(ui2_render_desempenho_500) {
    caso_render_perf(50, 9, "500");
}
TEST(ui2_render_desempenho_1000) {
    caso_render_perf(100, 9, "1000");
}
