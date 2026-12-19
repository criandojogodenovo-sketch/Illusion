// tests/test_ui2_layout.cpp — ILLUSION UI 2.0 (FASE 2 — Layout Engine): testes.
//
// O motor de layout afervado SEM renderer: resolvedor de viewport (Expand
// 1280×720 em 16:9/20:9-largo/4:3/9:9-alto), conversões nos dois sentidos,
// área segura, os nove presets de âncora + âncoras personalizadas + offsets,
// Fixed/Stretch/Hug/Fill (horizontal E vertical), mínimos/máximos/aspecto,
// Column e Row (padding, espaçamento, alinhamento, distribuição do sobrado),
// contentores aninhados, componentes vazios, valores inválidos, invalidação
// e alterações de layout, combinações de propriedades, limites de
// profundidade — e medições de desempenho com árvores de 101/501/1001
// componentes. Tudo independente de OpenGL/Android/JNI (a suíte do host
// compila o ui2/ directamente; a FASE 1 segue intacta nas suas entradas).
#include "TestFramework.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "ui2/UILayoutEngine.h"
#include "ui2/UILayoutTypes.h"
#include "ui2/UID.h"
#include "ui2/UIDocument.h"
#include "ui2/UIViewport.h"

using vv::ui2::AnchorPreset;
using vv::ui2::Anchors;
using vv::ui2::AreaRef;
using vv::ui2::ContainerKind;
using vv::ui2::HAlign;
using vv::ui2::Insets;
using vv::ui2::LayoutError;
using vv::ui2::LayoutStyle;
using vv::ui2::LogicalResolution;
using vv::ui2::Offsets;
using vv::ui2::Rect;
using vv::ui2::SafeAreaInsets;
using vv::ui2::Size;
using vv::ui2::SizeLimits;
using vv::ui2::SizeMode;
using vv::ui2::UIComponent;
using vv::ui2::UIDocument;
using vv::ui2::UILayoutEngine;
using vv::ui2::UID;
using vv::ui2::Vec2;
using vv::ui2::VAlign;
using vv::ui2::ViewportResolver;

// ---------------------------------------------------------------------------
// helpers de afinação numérica (tolerância de floating point)
// ---------------------------------------------------------------------------
static bool peq(float a, float b, float eps = 0.01f) {
    float d = a - b;
    if (d < 0.f) d = -d;
    return d <= eps;
}

/// rectângulo esperado: EXPECT_MSG imprime os valores ao falhar.
static bool rect_e(const Rect& r, float x, float y, float w, float h) {
    return peq(r.pos.x, x) && peq(r.pos.y, y) &&
           peq(r.size.w, w) && peq(r.size.h, h);
}

#define RECT_IGUAL(r_, x_, y_, w_, h_)                                   \
    do {                                                                 \
        const Rect& _rr = (r_);                                         \
        EXPECT_MSG(rect_e(_rr, (x_), (y_), (w_), (h_)),                 \
                   "rect obtido (%.2f, %.2f, %.2f, %.2f) != esperado (%.2f, %.2f, %.2f, %.2f)", \
                   _rr.pos.x, _rr.pos.y, _rr.size.w, _rr.size.h,         \
                   (double)(x_), (double)(y_), (double)(w_), (double)(h_)); \
    } while (0)

/// estilo com os dois eixos FIXED.
static LayoutStyle st_fixo(float w, float h) {
    LayoutStyle st;
    st.width_mode  = SizeMode::Fixed;
    st.height_mode = SizeMode::Fixed;
    st.fixed = {w, h};
    return st;
}

/// estilo ancorado num preset, ambos os eixos FIXED, offsets dados.
static LayoutStyle st_preset_fixo(AnchorPreset p, float w, float h,
                                  Offsets ofs = Offsets{}) {
    LayoutStyle st = st_fixo(w, h);
    st.anchors = Anchors::preset(p);
    st.offsets = ofs;
    return st;
}

/// documento padrão de prova (montado NO SÍTIO — o UIDocument não se
/// move): raiz que cobre o palco 1280×720 (estilo por omissão).

// ---------------------------------------------------------------------------
// 1-4. o resolvedor: canvas 1280×720 e os quatro viewports
// ---------------------------------------------------------------------------
TEST(ui2_layout_viewport_1920x1080) {
    ViewportResolver vp;
    vp.set_viewport(1920.f, 1080.f);
    EXPECT(peq(vp.scale(), 1.5f));                    // min(1.5, 1.5)
    const Rect vis = vp.logical_visible();
    RECT_IGUAL(vis, 0.f, 0.f, 1280.f, 720.f);         // 16:9 exacto
    EXPECT(peq(vp.physical_origin().x, 0.f));
    EXPECT(peq(vp.physical_origin().y, 0.f));
    EXPECT(vp.reference_visible());                   // 1280×720 integral
    EXPECT(vp.reference().size.w == 1280.f && vp.reference().size.h == 720.f);
}

TEST(ui2_layout_viewport_2400x1080) {
    ViewportResolver vp;
    vp.set_viewport(2400.f, 1080.f);
    EXPECT(peq(vp.scale(), 1.5f));                    // min(1.875, 1.5)
    const Rect vis = vp.logical_visible();
    RECT_IGUAL(vis, -160.f, 0.f, 1600.f, 720.f);      // o eixo largo cresce
    EXPECT(peq(vp.physical_origin().x, 240.f));       // palco centrado
    EXPECT(peq(vp.physical_origin().y, 0.f));
    EXPECT(vp.reference_visible());                   // nada cortado
    const Vec2 l = vp.to_logical(0.f, 0.f);
    EXPECT(peq(l.x, -160.f) && peq(l.y, 0.f));
    const Vec2 l2 = vp.to_logical(2400.f, 1080.f);
    EXPECT(peq(l2.x, 1440.f) && peq(l2.y, 720.f));
    const Vec2 f = vp.to_physical(0.f, 0.f);
    EXPECT(peq(f.x, 240.f) && peq(f.y, 0.f));
    const Vec2 f2 = vp.to_physical(1280.f, 720.f);
    EXPECT(peq(f2.x, 2160.f) && peq(f2.y, 1080.f));
}

TEST(ui2_layout_viewport_1600x1200) {
    ViewportResolver vp;
    vp.set_viewport(1600.f, 1200.f);
    EXPECT(peq(vp.scale(), 1.25f));                   // min(1.25, 1.6667)
    const Rect vis = vp.logical_visible();
    RECT_IGUAL(vis, 0.f, -120.f, 1280.f, 960.f);      // o eixo ALTO cresce
    EXPECT(peq(vp.physical_origin().x, 0.f));
    EXPECT(peq(vp.physical_origin().y, 150.f));
    EXPECT(vp.reference_visible());
    const Vec2 l = vp.to_logical(800.f, 600.f);         // o centro fica centrado
    EXPECT(peq(l.x, 640.f) && peq(l.y, 360.f));
    const Vec2 f = vp.to_physical(640.f, 360.f);
    EXPECT(peq(f.x, 800.f) && peq(f.y, 600.f));
}

TEST(ui2_layout_viewport_720x1600) {
    ViewportResolver vp;
    vp.set_viewport(720.f, 1600.f);
    EXPECT(peq(vp.scale(), 0.5625f));                 // min(0.5625, 2.2222)
    const Rect vis = vp.logical_visible();
    RECT_IGUAL(vis, 0.f, -1062.2222f, 1280.f, 2844.4444f);
    EXPECT(peq(vp.physical_origin().x, 0.f));
    EXPECT(peq(vp.physical_origin().y, 597.5f));
    EXPECT(vp.reference_visible());                   // 1280×720 integral
    const Vec2 l = vp.to_logical(360.f, 800.f);
    EXPECT(peq(l.x, 640.f) && peq(l.y, 360.f));
    const Vec2 f = vp.to_physical(640.f, 360.f);
    EXPECT(peq(f.x, 360.f) && peq(f.y, 800.f));
}

TEST(ui2_layout_viewport_escala_uniforme) {
    // em TODAS as proporções: um quadrado lógico 100×100 mapeia num quadrado
    // físico 100·escala — nada se deforma (a exigência do Expand).
    const float viewports[][2] = {{1920.f, 1080.f}, {2400.f, 1080.f},
                                  {1600.f, 1200.f}, {720.f, 1600.f}};
    for (const auto& vw : viewports) {
        ViewportResolver vp;
        vp.set_viewport(vw[0], vw[1]);
        const Vec2 a = vp.to_physical(0.f, 0.f);
        const Vec2 b = vp.to_physical(100.f, 0.f);
        const Vec2 c = vp.to_physical(0.f, 100.f);
        EXPECT(peq(b.x - a.x, 100.f * vp.scale()));
        EXPECT(peq(c.y - a.y, 100.f * vp.scale()));
    }
}

// ---------------------------------------------------------------------------
// 24. conversões nos dois sentidos (ida e volta em pontos vários)
// ---------------------------------------------------------------------------
TEST(ui2_layout_conversoes_ida_e_volta) {
    const float viewports[][2] = {{1920.f, 1080.f}, {2400.f, 1080.f},
                                  {1600.f, 1200.f}, {720.f, 1600.f}};
    const float pts[][2] = {{0.f, 0.f}, {1.f, 2.f}, {37.f, 129.f},
                            {613.f, 617.f}, {1279.f, 719.f}};
    for (const auto& vw : viewports) {
        ViewportResolver vp;
        vp.set_viewport(vw[0], vw[1]);
        for (const auto& p : pts) {
            const Vec2 l = vp.to_logical(p[0], p[1]);
            const Vec2 f = vp.to_physical(l.x, l.y);
            EXPECT(peq(f.x, p[0]) && peq(f.y, p[1]));   // lógico→físico→lógico
            const Vec2 l2 = vp.to_logical(f.x, f.y);
            EXPECT(peq(l2.x, l.x) && peq(l2.y, l.y));   // e o inverso
        }
    }
}

// ---------------------------------------------------------------------------
// 7. os nove presets de âncora
// ---------------------------------------------------------------------------
TEST(ui2_layout_ancoras_nove_presets) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    motor.viewport().set_viewport(1920.f, 1080.f);
    ASSERT(doc.root() != nullptr);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(doc.root()->id()), 0.f, 0.f, 1280.f, 720.f);

    // os nove, com Fixed 100×50 e offsets que encaixam nos cantos
    const struct {
        AnchorPreset p;
        Offsets o;
        float x, y;
    } casos[] = {
        {AnchorPreset::TopLeft,      {10.f, 0.f, 10.f, 0.f},   10.f,  10.f},
        {AnchorPreset::TopCenter,    {-50.f, 0.f, 0.f, 0.f},  590.f,   0.f},
        {AnchorPreset::TopRight,     {-100.f, 0.f, 0.f, 0.f}, 1180.f,   0.f},
        {AnchorPreset::MiddleLeft,   {0.f, 0.f, -25.f, 0.f},    0.f, 335.f},
        {AnchorPreset::MiddleCenter, {-50.f, 0.f, -25.f, 0.f}, 590.f, 335.f},
        {AnchorPreset::MiddleRight,  {-100.f, 0.f, -25.f, 0.f},1180.f, 335.f},
        {AnchorPreset::BottomLeft,   {0.f, 0.f, -50.f, 0.f},    0.f, 670.f},
        {AnchorPreset::BottomCenter, {-50.f, 0.f, -50.f, 0.f}, 590.f, 670.f},
        {AnchorPreset::BottomRight,  {-100.f, 0.f, -50.f, 0.f},1180.f, 670.f},
    };
    for (const auto& c : casos) {
        UIComponent* no = doc.add_child(doc.root()->id(), "folha");
        ASSERT(no != nullptr);
        motor.set_style(doc, no->id(), st_preset_fixo(c.p, 100.f, 50.f, c.o));
    }
    EXPECT(motor.layout(doc));
    std::size_t i = 0;
    for (UIComponent* no = doc.root()->child_at(0); no != nullptr;
         no = doc.root()->child_at(++i)) {
        const auto& c = casos[i];
        RECT_IGUAL(motor.rect_of(no->id()), c.x, c.y, 100.f, 50.f);
    }
    EXPECT(doc.validate());   // a FASE 1 segue intacta com o layout montado
}

TEST(ui2_layout_ancora_pontual_estica) {
    // âncora PONTUAL + Stretch: os offsets estrangulam o ponto — o 100×50
    // fica CENTRADO no MiddleCenter com offsets negativos simétricos
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    LayoutStyle st;
    st.anchors = Anchors::preset(AnchorPreset::MiddleCenter);   // (0.5,0.5)
    st.width_mode  = SizeMode::Stretch;
    st.height_mode = SizeMode::Stretch;
    st.offsets = {-100.f, -100.f, -50.f, -50.f};
    UIComponent* no = doc.add_child(doc.root()->id(), "folha");
    ASSERT(no != nullptr);
    motor.set_style(doc, no->id(), st);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(no->id()), 540.f, 310.f, 200.f, 100.f);
}

// ---------------------------------------------------------------------------
// 8. âncoras personalizadas (os quatro valores normalizados)
// ---------------------------------------------------------------------------
TEST(ui2_layout_ancoras_personalizadas) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    LayoutStyle st;
    st.anchors = {0.25f, 0.25f, 0.75f, 0.75f};   // vão central de 50%
    st.width_mode  = SizeMode::Stretch;
    st.height_mode = SizeMode::Stretch;
    st.offsets = {5.f, 5.f, 5.f, 5.f};           // os quatro lados independentes
    UIComponent* no = doc.add_child(doc.root()->id(), "folha");
    ASSERT(no != nullptr);
    motor.set_style(doc, no->id(), st);
    motor.layout(doc);
    // x = 320+5 = 325; w = 640−10 = 630; y = 180+5 = 185; h = 360−10 = 350
    RECT_IGUAL(motor.rect_of(no->id()), 325.f, 185.f, 630.f, 350.f);
}

TEST(ui2_layout_ancoras_respeitadas_outra_proporcao) {
    // os MESMOS offsets lógicos mantêm-se estáveis na proporção larga: o
    // palco 1280×720 é que é a referência — nada se estica às escondidas
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    motor.viewport().set_viewport(2400.f, 1080.f);   // 20:9-ish
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(doc.root()->id()), 0.f, 0.f, 1280.f, 720.f);
    UIComponent* no = doc.add_child(doc.root()->id(), "folha");
    ASSERT(no != nullptr);
    motor.set_style(doc, no->id(),
                    st_preset_fixo(AnchorPreset::TopLeft, 100.f, 50.f,
                                   {20.f, 0.f, 20.f, 0.f}));
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(no->id()), 20.f, 20.f, 100.f, 50.f);
}

// ---------------------------------------------------------------------------
// 9-11. Fixed / Stretch / Hug / Fill — horizontal e vertical
// ---------------------------------------------------------------------------
TEST(ui2_layout_fixed_h_e_v) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    // Fixed HORIZONTAL + Stretch VERTICAL (âncoras 0..1 no y)
    LayoutStyle st;
    st.anchors = {0.f, 0.f, 0.f, 1.f};
    st.width_mode  = SizeMode::Fixed;  st.fixed.w = 200.f;
    st.height_mode = SizeMode::Stretch;
    st.offsets = {0.f, 0.f, 10.f, 20.f};
    UIComponent* no = doc.add_child(doc.root()->id(), "folha");
    ASSERT(no != nullptr);
    motor.set_style(doc, no->id(), st);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(no->id()), 0.f, 10.f, 200.f, 690.f);   // 720−30

    // o simétrico: Stretch HORIZONTAL + Fixed VERTICAL (âncora 0.5 no y)
    LayoutStyle st2;
    st2.anchors = {0.f, 0.5f, 1.f, 0.5f};
    st2.width_mode  = SizeMode::Stretch;
    st2.height_mode = SizeMode::Fixed;  st2.fixed.h = 100.f;
    UIComponent* no2 = doc.add_child(doc.root()->id(), "folha2");
    ASSERT(no2 != nullptr);
    motor.set_style(doc, no2->id(), st2);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(no2->id()), 0.f, 360.f, 1280.f, 100.f);
}

TEST(ui2_layout_stretch_h_e_v) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    LayoutStyle st;
    st.anchors = {0.1f, 0.f, 0.9f, 1.f};
    st.width_mode  = SizeMode::Stretch;
    st.height_mode = SizeMode::Stretch;
    st.offsets = {5.f, 10.f, 0.f, 0.f};
    UIComponent* no = doc.add_child(doc.root()->id(), "folha");
    ASSERT(no != nullptr);
    motor.set_style(doc, no->id(), st);
    motor.layout(doc);
    // x = 128+5 = 133; w = 1024−15 = 1009; h = 720
    RECT_IGUAL(motor.rect_of(no->id()), 133.f, 0.f, 1009.f, 720.f);
}

TEST(ui2_layout_hug) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    LayoutStyle st;
    st.width_mode  = SizeMode::Hug;
    st.height_mode = SizeMode::Hug;
    UIComponent* no = doc.add_child(doc.root()->id(), "texto");
    ASSERT(no != nullptr);
    motor.set_style(doc, no->id(), st);
    motor.set_intrinsic_size(doc, no->id(), {300.f, 150.f});   // manual
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(no->id()), 0.f, 0.f, 300.f, 150.f);
}

TEST(ui2_layout_hug_provedor) {
    // o PROVEDOR de intrínsecos (a interface das fases futuras — sem renderer)
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    motor.set_intrinsic_provider([](const UIComponent& no) {
        return (no.name() == std::string("titulo"))
                   ? Size{400.f, 60.f} : Size{80.f, 24.f};
    });
    LayoutStyle st;
    st.width_mode  = SizeMode::Hug;
    st.height_mode = SizeMode::Hug;
    UIComponent* t = doc.add_child(doc.root()->id(), "texto", "titulo");
    UIComponent* n = doc.add_child(doc.root()->id(), "texto", "nota");
    ASSERT(t != nullptr && n != nullptr);
    motor.set_style(doc, t->id(), st);
    motor.set_style(doc, n->id(), st);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(t->id()), 0.f, 0.f, 400.f, 60.f);
    // o segundo filho fica logo ABAIXO do primeiro (âncora 0 do pai… não:
    // sem contentor, âncoras 0..1 do PAI — por isso o desvio manual)
    EXPECT(motor.find_measured(n->id()) != nullptr);
    const Size* m = motor.find_measured(n->id());
    EXPECT(peq(m->w, 80.f) && peq(m->h, 24.f));
    // o MANUAL vence o provedor:
    motor.set_intrinsic_size(doc, n->id(), {120.f, 40.f});
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(n->id()), 0.f, 0.f, 120.f, 40.f);
}

TEST(ui2_layout_fill_sem_contentor) {
    // Fill num pai SIMPLES: ocupa o disponível; os offsets são MARGENS
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* pai = doc.add_child(doc.root()->id(), "painel");
    ASSERT(pai != nullptr);
    // posiciona o pai: Fixed 400×300 com offsets (100, 80)
    LayoutStyle st_pai = st_fixo(400.f, 300.f);
    st_pai.offsets = {100.f, 0.f, 80.f, 0.f};
    motor.set_style(doc, pai->id(), st_pai);
    UIComponent* no = doc.add_child(pai->id(), "folha");
    ASSERT(no != nullptr);
    LayoutStyle st;
    st.width_mode  = SizeMode::Fill;
    st.height_mode = SizeMode::Fill;
    st.offsets = {10.f, 20.f, 30.f, 40.f};
    motor.set_style(doc, no->id(), st);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(pai->id()), 100.f, 80.f, 400.f, 300.f);
    // filho: (100+10, 80+30) e (400−30, 300−70)
    RECT_IGUAL(motor.rect_of(no->id()), 110.f, 110.f, 370.f, 230.f);
}

// ---------------------------------------------------------------------------
// 12-13. mínimos, máximos (e o conflito: o MÍNIMO vence)
// ---------------------------------------------------------------------------
TEST(ui2_layout_min_e_max) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    // Fixed 200×100 com MIN_w 250 → alarga para 250
    LayoutStyle st = st_fixo(200.f, 100.f);
    st.limits.min_w = 250.f;
    UIComponent* a = doc.add_child(doc.root()->id(), "a");
    ASSERT(a != nullptr);
    motor.set_style(doc, a->id(), st);
    // Fixed 200×100 com MAX_w 150 → estreita para 150
    LayoutStyle st2 = st_fixo(200.f, 100.f);
    st2.limits.max_w = 150.f;
    UIComponent* b = doc.add_child(doc.root()->id(), "b");
    ASSERT(b != nullptr);
    motor.set_style(doc, b->id(), st2);
    // Fill (o pai tem 1280) com MAX_w 300 → 300
    LayoutStyle st3;
    st3.width_mode  = SizeMode::Fill;
    st3.height_mode = SizeMode::Fixed; st3.fixed.h = 50.f;
    st3.limits.max_w = 300.f;
    UIComponent* c = doc.add_child(doc.root()->id(), "c");
    ASSERT(c != nullptr);
    motor.set_style(doc, c->id(), st3);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(a->id()), 0.f, 0.f, 250.f, 100.f);
    RECT_IGUAL(motor.rect_of(b->id()), 0.f, 0.f, 150.f, 100.f);
    RECT_IGUAL(motor.rect_of(c->id()), 0.f, 0.f, 300.f, 50.f);
}

TEST(ui2_layout_min_vence_conflito) {
    // restrições incompatíveis (min > max): o MÍNIMO vence — regra
    // determinística da casa, afervada para não deixar margem a dúvidas
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    LayoutStyle st = st_fixo(200.f, 100.f);
    st.limits.min_w = 300.f;
    st.limits.max_w = 100.f;   // incompatível
    UIComponent* no = doc.add_child(doc.root()->id(), "folha");
    ASSERT(no != nullptr);
    motor.set_style(doc, no->id(), st);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(no->id()), 0.f, 0.f, 300.f, 100.f);
}

TEST(ui2_layout_min_fill_transborda) {
    // Fill com MINIMO maior que o pai: o mínimo vence e TRANSBORDA
    // (documentado — o clip é problema do renderer da FASE 4, não do layout)
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* pai = doc.add_child(doc.root()->id(), "painel");
    ASSERT(pai != nullptr);
    motor.set_style(doc, pai->id(), st_fixo(400.f, 300.f));
    LayoutStyle st;
    st.width_mode  = SizeMode::Fill;
    st.height_mode = SizeMode::Fill;
    st.limits.min_w = 500.f;
    UIComponent* no = doc.add_child(pai->id(), "folha");
    ASSERT(no != nullptr);
    motor.set_style(doc, no->id(), st);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(no->id()), 0.f, 0.f, 500.f, 300.f);
}

// ---------------------------------------------------------------------------
// 14. rácio de aspecto (a largura manda; limites vencem o rácio)
// ---------------------------------------------------------------------------
TEST(ui2_layout_aspecto) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    // 200×100 com rácio 2: h = 200/2 = 100 (idempotente)
    LayoutStyle st = st_fixo(200.f, 100.f);
    st.keep_aspect = true;
    st.aspect = 2.f;
    UIComponent* a = doc.add_child(doc.root()->id(), "a");
    ASSERT(a != nullptr);
    motor.set_style(doc, a->id(), st);
    // rácio 4: h = 200/4 = 50
    LayoutStyle st2 = st_fixo(200.f, 100.f);
    st2.keep_aspect = true;
    st2.aspect = 4.f;
    UIComponent* b = doc.add_child(doc.root()->id(), "b");
    ASSERT(b != nullptr);
    motor.set_style(doc, b->id(), st2);
    // rácio 4 com MAX_h 40: o LIMITE vence ao rácio (h=50→40)
    LayoutStyle st3 = st_fixo(200.f, 100.f);
    st3.keep_aspect = true;
    st3.aspect = 4.f;
    st3.limits.max_h = 40.f;
    UIComponent* c = doc.add_child(doc.root()->id(), "c");
    ASSERT(c != nullptr);
    motor.set_style(doc, c->id(), st3);
    // rácio 0.5: h = 200/0.5 = 400
    LayoutStyle st4 = st_fixo(200.f, 100.f);
    st4.keep_aspect = true;
    st4.aspect = 0.5f;
    UIComponent* d = doc.add_child(doc.root()->id(), "d");
    ASSERT(d != nullptr);
    motor.set_style(doc, d->id(), st4);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(a->id()), 0.f, 0.f, 200.f, 100.f);
    RECT_IGUAL(motor.rect_of(b->id()), 0.f, 0.f, 200.f, 50.f);
    RECT_IGUAL(motor.rect_of(c->id()), 0.f, 0.f, 200.f, 40.f);
    RECT_IGUAL(motor.rect_of(d->id()), 0.f, 0.f, 200.f, 400.f);
}

// ---------------------------------------------------------------------------
// 15-18. COLUMN / ROW — padding, espaçamento, alinhamento, Fill, Hug
// ---------------------------------------------------------------------------
TEST(ui2_layout_column_basico) {
    // Column 300×200, padding 10, spacing 8: A 100×50, B 100×80,
    // C Hug 40×20 — posições calculadas PELO MOTOR
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* col = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(col != nullptr);
    LayoutStyle st_col = st_fixo(300.f, 200.f);
    st_col.container = ContainerKind::Column;
    st_col.padding = {10.f, 10.f, 10.f, 10.f};
    st_col.spacing = 8.f;
    motor.set_style(doc, col->id(), st_col);
    UIComponent* a = doc.add_child(col->id(), "a");
    UIComponent* b = doc.add_child(col->id(), "b");
    UIComponent* c = doc.add_child(col->id(), "c");
    ASSERT(a && b && c);
    motor.set_style(doc, a->id(), st_fixo(100.f, 50.f));
    motor.set_style(doc, b->id(), st_fixo(100.f, 80.f));
    LayoutStyle st_c;
    st_c.width_mode  = SizeMode::Hug;
    st_c.height_mode = SizeMode::Hug;
    motor.set_style(doc, c->id(), st_c);
    motor.set_intrinsic_size(doc, c->id(), {40.f, 20.f});
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(col->id()), 0.f, 0.f, 300.f, 200.f);
    RECT_IGUAL(motor.rect_of(a->id()), 10.f, 10.f, 100.f, 50.f);
    RECT_IGUAL(motor.rect_of(b->id()), 10.f, 68.f, 100.f, 80.f);    // 10+50+8
    RECT_IGUAL(motor.rect_of(c->id()), 10.f, 156.f, 40.f, 20.f);   // 68+80+8
}

TEST(ui2_layout_column_hug_e_alinhamento) {
    // Column HUG na altura (138 de conteúdo + 20 de padding = 158) e
    // alinhamento CENTRO no cruzado
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* col = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(col != nullptr);
    LayoutStyle st_col;
    st_col.width_mode  = SizeMode::Fixed; st_col.fixed.w = 300.f;
    st_col.height_mode = SizeMode::Hug;
    st_col.container = ContainerKind::Column;
    st_col.padding = {10.f, 10.f, 10.f, 10.f};
    st_col.spacing = 8.f;
    st_col.child_align_h = HAlign::Center;
    motor.set_style(doc, col->id(), st_col);
    UIComponent* a = doc.add_child(col->id(), "a");
    UIComponent* b = doc.add_child(col->id(), "b");
    ASSERT(a && b);
    motor.set_style(doc, a->id(), st_fixo(100.f, 50.f));
    motor.set_style(doc, b->id(), st_fixo(100.f, 80.f));
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(col->id()), 0.f, 0.f, 300.f, 158.f);
    // cruzado centro: x = 10 + (280−100)/2 = 100
    RECT_IGUAL(motor.rect_of(a->id()), 100.f, 10.f, 100.f, 50.f);
    RECT_IGUAL(motor.rect_of(b->id()), 100.f, 68.f, 100.f, 80.f);
}

TEST(ui2_layout_column_fill_distribui) {
    // Column 300×260 com um Fill: content 240 → sobrado 240−40−8 = 192
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* col = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(col != nullptr);
    LayoutStyle st_col = st_fixo(300.f, 260.f);
    st_col.container = ContainerKind::Column;
    st_col.padding = {10.f, 10.f, 10.f, 10.f};
    st_col.spacing = 8.f;
    motor.set_style(doc, col->id(), st_col);
    UIComponent* a = doc.add_child(col->id(), "a");
    UIComponent* f = doc.add_child(col->id(), "f");
    ASSERT(a && f);
    motor.set_style(doc, a->id(), st_fixo(100.f, 40.f));
    LayoutStyle st_f;
    st_f.width_mode  = SizeMode::Fill;
    st_f.height_mode = SizeMode::Fill;
    motor.set_style(doc, f->id(), st_f);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(a->id()), 10.f, 10.f, 100.f, 40.f);
    RECT_IGUAL(motor.rect_of(f->id()), 10.f, 58.f, 280.f, 192.f);
}

TEST(ui2_layout_column_fill_dois_divide) {
    // DOIS Fill: (240−40−16)/2 = 92 cada — distribuição IGUAL
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* col = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(col != nullptr);
    LayoutStyle st_col = st_fixo(300.f, 260.f);
    st_col.container = ContainerKind::Column;
    st_col.padding = {10.f, 10.f, 10.f, 10.f};
    st_col.spacing = 8.f;
    motor.set_style(doc, col->id(), st_col);
    UIComponent* a = doc.add_child(col->id(), "a");
    UIComponent* f1 = doc.add_child(col->id(), "f1");
    UIComponent* f2 = doc.add_child(col->id(), "f2");
    ASSERT(a && f1 && f2);
    motor.set_style(doc, a->id(), st_fixo(100.f, 40.f));
    LayoutStyle st_f;
    st_f.width_mode  = SizeMode::Fill;
    st_f.height_mode = SizeMode::Fill;
    motor.set_style(doc, f1->id(), st_f);
    motor.set_style(doc, f2->id(), st_f);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(f1->id()), 10.f, 58.f, 280.f, 92.f);
    RECT_IGUAL(motor.rect_of(f2->id()), 10.f, 158.f, 280.f, 92.f);  // 58+92+8
}

TEST(ui2_layout_row_basico) {
    // Row 400×120, padding 10, spacing 8: X 60×60, Y 100×60, Z Hug 50×60
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* row = doc.add_child(doc.root()->id(), "linha");
    ASSERT(row != nullptr);
    LayoutStyle st_row = st_fixo(400.f, 120.f);
    st_row.container = ContainerKind::Row;
    st_row.padding = {10.f, 10.f, 10.f, 10.f};
    st_row.spacing = 8.f;
    motor.set_style(doc, row->id(), st_row);
    UIComponent* x = doc.add_child(row->id(), "x");
    UIComponent* y = doc.add_child(row->id(), "y");
    UIComponent* z = doc.add_child(row->id(), "z");
    ASSERT(x && y && z);
    motor.set_style(doc, x->id(), st_fixo(60.f, 60.f));
    motor.set_style(doc, y->id(), st_fixo(100.f, 60.f));
    LayoutStyle st_z;
    st_z.width_mode  = SizeMode::Hug;
    st_z.height_mode = SizeMode::Hug;
    motor.set_style(doc, z->id(), st_z);
    motor.set_intrinsic_size(doc, z->id(), {50.f, 60.f});
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(row->id()), 0.f, 0.f, 400.f, 120.f);
    RECT_IGUAL(motor.rect_of(x->id()), 10.f, 10.f, 60.f, 60.f);
    RECT_IGUAL(motor.rect_of(y->id()), 78.f, 10.f, 100.f, 60.f);    // 10+60+8
    RECT_IGUAL(motor.rect_of(z->id()), 186.f, 10.f, 50.f, 60.f);    // 78+100+8
}

TEST(ui2_layout_row_empacota_no_fim) {
    // Row 400×120 (conteúdo 380) com 226 de filhos: sobra 154 → o bloco
    // empacota no FIM (child_align_h = End)
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* row = doc.add_child(doc.root()->id(), "linha");
    ASSERT(row != nullptr);
    LayoutStyle st_row = st_fixo(400.f, 120.f);
    st_row.container = ContainerKind::Row;
    st_row.padding = {10.f, 10.f, 10.f, 10.f};
    st_row.spacing = 8.f;
    st_row.child_align_h = HAlign::End;
    motor.set_style(doc, row->id(), st_row);
    UIComponent* x = doc.add_child(row->id(), "x");
    UIComponent* y = doc.add_child(row->id(), "y");
    UIComponent* z = doc.add_child(row->id(), "z");
    ASSERT(x && y && z);
    motor.set_style(doc, x->id(), st_fixo(60.f, 60.f));
    motor.set_style(doc, y->id(), st_fixo(100.f, 60.f));
    LayoutStyle st_z;
    st_z.width_mode  = SizeMode::Hug;
    st_z.height_mode = SizeMode::Hug;
    motor.set_style(doc, z->id(), st_z);
    motor.set_intrinsic_size(doc, z->id(), {50.f, 60.f});
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(x->id()), 164.f, 10.f, 60.f, 60.f);    // 10+154
    RECT_IGUAL(motor.rect_of(y->id()), 232.f, 10.f, 100.f, 60.f);
    RECT_IGUAL(motor.rect_of(z->id()), 340.f, 10.f, 50.f, 60.f);    // 390=10+380
}

TEST(ui2_layout_row_fill_distribui) {
    // Row com um Fill horizontal: sobrado 380−60−8 = 312; Fill vertical
    // ocupa a altura do conteúdo (100)
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* row = doc.add_child(doc.root()->id(), "linha");
    ASSERT(row != nullptr);
    LayoutStyle st_row = st_fixo(400.f, 120.f);
    st_row.container = ContainerKind::Row;
    st_row.padding = {10.f, 10.f, 10.f, 10.f};
    st_row.spacing = 8.f;
    motor.set_style(doc, row->id(), st_row);
    UIComponent* x = doc.add_child(row->id(), "x");
    UIComponent* f = doc.add_child(row->id(), "f");
    ASSERT(x && f);
    motor.set_style(doc, x->id(), st_fixo(60.f, 60.f));
    LayoutStyle st_f;
    st_f.width_mode  = SizeMode::Fill;
    st_f.height_mode = SizeMode::Fill;
    motor.set_style(doc, f->id(), st_f);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(x->id()), 10.f, 10.f, 60.f, 60.f);
    RECT_IGUAL(motor.rect_of(f->id()), 78.f, 10.f, 312.f, 100.f);
}

TEST(ui2_layout_row_hug_largura) {
    // Row HUG na largura: 60+100+8+8 de filhos + 20 de padding = 196
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* row = doc.add_child(doc.root()->id(), "linha");
    ASSERT(row != nullptr);
    LayoutStyle st_row;
    st_row.width_mode  = SizeMode::Hug;
    st_row.height_mode = SizeMode::Fixed; st_row.fixed.h = 120.f;
    st_row.container = ContainerKind::Row;
    st_row.padding = {10.f, 10.f, 10.f, 10.f};
    st_row.spacing = 8.f;
    motor.set_style(doc, row->id(), st_row);
    UIComponent* x = doc.add_child(row->id(), "x");
    UIComponent* y = doc.add_child(row->id(), "y");
    ASSERT(x && y);
    motor.set_style(doc, x->id(), st_fixo(60.f, 60.f));
    motor.set_style(doc, y->id(), st_fixo(100.f, 60.f));
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(row->id()), 0.f, 0.f, 188.f, 120.f);   // 60+8+100+20
    RECT_IGUAL(motor.rect_of(x->id()), 10.f, 10.f, 60.f, 60.f);
    RECT_IGUAL(motor.rect_of(y->id()), 78.f, 10.f, 100.f, 60.f);
}

// ---------------------------------------------------------------------------
// 19. contentores aninhados
// ---------------------------------------------------------------------------
TEST(ui2_layout_contentores_aninhados) {
    // raiz > Column(500×400 @100,60) > Row(Stretch 480 × Fixed 200) >
    // duas folhas (Start e End no cruzado)
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* col = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(col != nullptr);
    LayoutStyle st_col = st_fixo(500.f, 400.f);
    st_col.offsets = {100.f, 0.f, 80.f, 0.f};   // posição do Column
    st_col.container = ContainerKind::Column;
    st_col.padding = {10.f, 10.f, 10.f, 10.f};
    motor.set_style(doc, col->id(), st_col);
    UIComponent* row = doc.add_child(col->id(), "linha");
    ASSERT(row != nullptr);
    LayoutStyle st_row;
    st_row.anchors = {0.f, 0.f, 1.f, 0.f};      // Stretch na largura
    st_row.width_mode  = SizeMode::Stretch;
    st_row.height_mode = SizeMode::Fixed; st_row.fixed.h = 200.f;
    st_row.container = ContainerKind::Row;
    st_row.padding = {10.f, 10.f, 10.f, 10.f};
    motor.set_style(doc, row->id(), st_row);
    UIComponent* l1 = doc.add_child(row->id(), "l1");
    UIComponent* l2 = doc.add_child(row->id(), "l2");
    ASSERT(l1 && l2);
    motor.set_style(doc, l1->id(), st_fixo(200.f, 60.f));
    motor.set_style(doc, l2->id(), st_fixo(100.f, 60.f));
    // l2 alinhado ao fundo do Row (End vertical)
    motor.style_of(row->id()).child_align_v = VAlign::End;
    motor.invalidate(doc, row->id());
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(col->id()), 100.f, 80.f, 500.f, 400.f);
    RECT_IGUAL(motor.rect_of(row->id()), 110.f, 90.f, 480.f, 200.f);
    // conteúdo do Row: (120,100,460,180) — as folhas FIXED empilham no
    // eixo horizontal (cursor) e alinham ao FUNDO no cruzado (End)
    RECT_IGUAL(motor.rect_of(l1->id()), 120.f, 220.f, 200.f, 60.f);
    RECT_IGUAL(motor.rect_of(l2->id()), 320.f, 220.f, 100.f, 60.f);
}

// ---------------------------------------------------------------------------
// 21. componentes vazios (sem conteúdo, contentores sem filhos)
// ---------------------------------------------------------------------------
TEST(ui2_layout_componentes_vazios) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    // contentor SEM filhos, Hug + padding 15 → 30×30
    UIComponent* col = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(col != nullptr);
    LayoutStyle st_col;
    st_col.width_mode  = SizeMode::Hug;
    st_col.height_mode = SizeMode::Hug;
    st_col.container = ContainerKind::Column;
    st_col.padding = {15.f, 15.f, 15.f, 15.f};
    motor.set_style(doc, col->id(), st_col);
    // folha SEM conteúdo (nada intrínseco): Hug → 0×0
    UIComponent* vazio = doc.add_child(doc.root()->id(), "vazio");
    ASSERT(vazio != nullptr);
    LayoutStyle st_v;
    st_v.width_mode  = SizeMode::Hug;
    st_v.height_mode = SizeMode::Hug;
    motor.set_style(doc, vazio->id(), st_v);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(col->id()), 0.f, 0.f, 30.f, 30.f);
    RECT_IGUAL(motor.rect_of(vazio->id()), 0.f, 0.f, 0.f, 0.f);
}

TEST(ui2_layout_documento_vazio_sem_raiz) {
    UIDocument doc;   // sem raiz
    UILayoutEngine motor;
    EXPECT(!motor.layout(doc));
    EXPECT(motor.last_error() == LayoutError::NoRoot);
}

// ---------------------------------------------------------------------------
// 22. valores inválidos (negativos, NaN, fora do intervalo)
// ---------------------------------------------------------------------------
TEST(ui2_layout_valores_invalidos) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    // Fixed NEGATIVO → 0 (nunca dimensões negativas)
    UIComponent* a = doc.add_child(doc.root()->id(), "a");
    ASSERT(a != nullptr);
    motor.set_style(doc, a->id(), st_fixo(-50.f, -30.f));
    // âncoras FORA de [0..1] → clampeadas (min −0.2→0, max 1.5→1)
    LayoutStyle st_b;
    st_b.anchors = {-0.2f, -0.5f, 1.5f, 1.2f};
    st_b.width_mode  = SizeMode::Stretch;
    st_b.height_mode = SizeMode::Stretch;
    UIComponent* b = doc.add_child(doc.root()->id(), "b");
    ASSERT(b != nullptr);
    motor.set_style(doc, b->id(), st_b);
    // NaN no Fixed → 0; espaçamento NEGATIVO → 0
    const float nan = std::nanf("");
    UIComponent* c = doc.add_child(doc.root()->id(), "c");
    ASSERT(c != nullptr);
    LayoutStyle st_c = st_fixo(nan, 50.f);
    motor.set_style(doc, c->id(), st_c);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(a->id()), 0.f, 0.f, 0.f, 0.f);
    RECT_IGUAL(motor.rect_of(b->id()), 0.f, 0.f, 1280.f, 720.f);   // clampeado
    RECT_IGUAL(motor.rect_of(c->id()), 0.f, 0.f, 0.f, 50.f);
}

TEST(ui2_layout_spacing_negativo_e_padding_negativo) {
    // espaçamento −10 → 0 (os filhos ficam COLADOS, não sobrepostos);
    // padding −5 → 0 (o conteúdo não «sai» do contentor por negativos)
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* col = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(col != nullptr);
    LayoutStyle st_col = st_fixo(200.f, 200.f);
    st_col.container = ContainerKind::Column;
    st_col.padding = {-5.f, -5.f, -5.f, -5.f};
    st_col.spacing = -10.f;
    motor.set_style(doc, col->id(), st_col);
    UIComponent* a = doc.add_child(col->id(), "a");
    UIComponent* b = doc.add_child(col->id(), "b");
    ASSERT(a && b);
    motor.set_style(doc, a->id(), st_fixo(40.f, 40.f));
    motor.set_style(doc, b->id(), st_fixo(40.f, 40.f));
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(a->id()), 0.f, 0.f, 40.f, 40.f);
    RECT_IGUAL(motor.rect_of(b->id()), 0.f, 40.f, 40.f, 40.f);   // sem vão
}

// ---------------------------------------------------------------------------
// 20. safe area (área segura configurável)
// ---------------------------------------------------------------------------
TEST(ui2_layout_safe_area) {
    ViewportResolver vp;
    vp.set_viewport(2400.f, 1080.f);
    vp.set_safe_area({100.f, 60.f, 40.f, 20.f});   // top, right, bottom, left
    // físico: x∈[20,2340], y∈[100,1040] → lógico com origem (240,0), esc 1.5
    const Rect seg = vp.safe_area_logical();
    RECT_IGUAL(seg, -146.6667f, 66.6667f, 1546.6667f, 626.6667f);

    // a raiz pode ancorar à área SEGURA (o filho cola ao canto seguro)
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    motor.viewport().set_viewport(2400.f, 1080.f);
    motor.viewport().set_safe_area({100.f, 60.f, 40.f, 20.f});
    LayoutStyle st_raiz;
    st_raiz.area = AreaRef::SafeArea;
    motor.set_style(doc, doc.root()->id(), st_raiz);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(doc.root()->id()), -146.6667f, 66.6667f,
               1546.6667f, 626.6667f);
    UIComponent* no = doc.add_child(doc.root()->id(), "folha");
    ASSERT(no != nullptr);
    motor.set_style(doc, no->id(),
                    st_preset_fixo(AnchorPreset::TopLeft, 50.f, 30.f));
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(no->id()), -146.6667f, 66.6667f, 50.f, 30.f);
}

TEST(ui2_layout_area_da_raiz) {
    // as TRÊS áreas da raiz no viewport largo 2400×1080:
    // Reference (o palco), FullViewport (o bleed), SafeArea (com insets)
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    motor.viewport().set_viewport(2400.f, 1080.f);
    motor.viewport().set_safe_area({0.f, 0.f, 120.f, 0.f});   // bottom 120px
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(doc.root()->id()), 0.f, 0.f, 1280.f, 720.f);
    LayoutStyle st_full;
    st_full.area = AreaRef::FullViewport;
    motor.set_style(doc, doc.root()->id(), st_full);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(doc.root()->id()), -160.f, 0.f, 1600.f, 720.f);
    LayoutStyle st_safe;
    st_safe.area = AreaRef::SafeArea;
    motor.set_style(doc, doc.root()->id(), st_safe);
    motor.layout(doc);
    // bottom inset 120px → lógico 80 a menos no fundo
    RECT_IGUAL(motor.rect_of(doc.root()->id()), -160.f, 0.f, 1600.f, 640.f);
}

// ---------------------------------------------------------------------------
// 23. alterações de layout e invalidação
// ---------------------------------------------------------------------------
TEST(ui2_layout_invalidacao_sem_recalculo) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* pai = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(pai != nullptr);
    LayoutStyle st_pai;
    st_pai.width_mode  = SizeMode::Fixed; st_pai.fixed.w = 300.f;
    st_pai.height_mode = SizeMode::Hug;
    st_pai.container = ContainerKind::Column;
    st_pai.padding = {10.f, 10.f, 10.f, 10.f};
    st_pai.spacing = 8.f;
    motor.set_style(doc, pai->id(), st_pai);
    UIComponent* folha = doc.add_child(pai->id(), "a");
    ASSERT(folha != nullptr);
    motor.set_style(doc, folha->id(), st_fixo(100.f, 50.f));
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(pai->id()), 0.f, 0.f, 300.f, 70.f);   // 50+20
    RECT_IGUAL(motor.rect_of(folha->id()), 10.f, 10.f, 100.f, 50.f);
    EXPECT(!motor.needs_layout());

    // BRUTO (style_of) SEM invalidate: a passagem NÃO recalcula — prova de
    // que o motor não gasta trabalho quando nada está sujo
    motor.style_of(folha->id()).fixed = {260.f, 90.f};
    EXPECT(motor.layout_if_dirty(doc));
    RECT_IGUAL(motor.rect_of(folha->id()), 10.f, 10.f, 100.f, 50.f);   // IGUAL
    RECT_IGUAL(motor.rect_of(pai->id()), 0.f, 0.f, 300.f, 70.f);

    // agora INVALIDA: o nó e os ascendentes sujam-se e o rectângulo MUDA
    motor.invalidate(doc, folha->id());
    EXPECT(motor.needs_layout());
    motor.layout_if_dirty(doc);
    RECT_IGUAL(motor.rect_of(folha->id()), 10.f, 10.f, 260.f, 90.f);
    RECT_IGUAL(motor.rect_of(pai->id()), 0.f, 0.f, 300.f, 110.f);  // 90+20

    // a passagem COMPLETA (layout) recalcula SEMPRE o ramo bruto
    motor.style_of(folha->id()).fixed = {80.f, 30.f};
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(folha->id()), 10.f, 10.f, 80.f, 30.f);
    RECT_IGUAL(motor.rect_of(pai->id()), 0.f, 0.f, 300.f, 50.f);   // 30+20
}

TEST(ui2_layout_invalida_estrutura_e_viewport) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    motor.layout(doc);

    // ADICIONAR um componente: o contador de tamanho da pau no motor força
    // a passagem completa (o novo filho ganha rectângulo)
    UIComponent* novo = doc.add_child(doc.root()->id(), "novo");
    ASSERT(novo != nullptr);
    motor.set_style(doc, novo->id(), st_fixo(120.f, 80.f));
    motor.layout_if_dirty(doc);
    RECT_IGUAL(motor.rect_of(novo->id()), 0.f, 0.f, 120.f, 80.f);

    // REORDENAR/MOVER não muda o tamanho — exige invalidate() explícito
    // (contrato do editor, documentado no relatório)
    UIComponent* outro = doc.add_child(doc.root()->id(), "outro");
    ASSERT(outro != nullptr);
    motor.set_style(doc, outro->id(), st_fixo(50.f, 50.f));
    motor.layout(doc);

    // o VIEWPORT mudou: a revisão do resolvedor força a invalidação total
    // (a raiz em FullViewport passa a cobrir o bleed todo)
    motor.set_style(doc, doc.root()->id(), LayoutStyle{});   // área Reference
    motor.viewport().set_viewport(2400.f, 1080.f);
    motor.layout_if_dirty(doc);
    RECT_IGUAL(motor.rect_of(doc.root()->id()), 0.f, 0.f, 1280.f, 720.f);
    LayoutStyle st_full;
    st_full.area = AreaRef::FullViewport;
    motor.set_style(doc, doc.root()->id(), st_full);
    motor.viewport().set_viewport(2400.f, 1080.f);
    motor.layout_if_dirty(doc);
    RECT_IGUAL(motor.rect_of(doc.root()->id()), -160.f, 0.f, 1600.f, 720.f);
}

// ---------------------------------------------------------------------------
// 25. combinações de propriedades (não só propriedades isoladas)
// ---------------------------------------------------------------------------
TEST(ui2_layout_combinacao_de_propriedades) {
    // Column Fill-altura/Stretch-largura com filhos Fixed(max)+Hug(min)+
    // Fill(max_h)+Stretch-âncoras — tudo no mesmo contentor
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* col = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(col != nullptr);
    LayoutStyle st_col;
    st_col.width_mode  = SizeMode::Stretch;   // largura = raiz (1280)
    st_col.height_mode = SizeMode::Fill;      // altura = raiz (720)
    st_col.container = ContainerKind::Column;
    st_col.padding = {10.f, 10.f, 10.f, 10.f};
    st_col.spacing = 8.f;
    motor.set_style(doc, col->id(), st_col);
    motor.layout(doc);
    RECT_IGUAL(motor.rect_of(col->id()), 0.f, 0.f, 1280.f, 720.f);
    // conteúdo (10,10,1260,700)

    UIComponent* a = doc.add_child(col->id(), "a");   // Fixed com MAX_w 80
    UIComponent* b = doc.add_child(col->id(), "b");   // Hug com MIN_w 250
    UIComponent* f = doc.add_child(col->id(), "f");   // Fill com MAX_h 40
    UIComponent* s = doc.add_child(col->id(), "s");   // Stretch âncoras 50%
    ASSERT(a && b && f && s);
    LayoutStyle st_a = st_fixo(100.f, 50.f);
    st_a.limits.max_w = 80.f;
    motor.set_style(doc, a->id(), st_a);
    LayoutStyle st_b;
    st_b.width_mode  = SizeMode::Hug;
    st_b.height_mode = SizeMode::Hug;
    st_b.limits.min_w = 250.f;
    motor.set_style(doc, b->id(), st_b);
    motor.set_intrinsic_size(doc, b->id(), {200.f, 60.f});
    LayoutStyle st_f;
    st_f.width_mode  = SizeMode::Fill;
    st_f.height_mode = SizeMode::Fill;
    st_f.limits.max_h = 40.f;
    motor.set_style(doc, f->id(), st_f);
    LayoutStyle st_s;   // Stretch nos dois eixos com vão 0..0.5
    st_s.anchors = {0.f, 0.f, 0.5f, 0.5f};
    st_s.width_mode  = SizeMode::Stretch;
    st_s.height_mode = SizeMode::Stretch;
    motor.set_style(doc, s->id(), st_s);
    motor.layout(doc);

    // empilhamento: base = 50 + 8 + 60 + 8 (A, B, F) — S é Stretch:
    //   vão 0.5·700 = 350 (o contentor resolve-o pelas âncoras)
    //   e a quota do Fill F: sobrado 700 − (50+8+60+8+350+8) = 208 → 40 (max)
    //   (ordem A,B,F,S: 50, 60, 40, 350)
    RECT_IGUAL(motor.rect_of(a->id()), 10.f, 10.f, 80.f, 50.f);
    RECT_IGUAL(motor.rect_of(b->id()), 10.f, 68.f, 250.f, 60.f);
    RECT_IGUAL(motor.rect_of(f->id()), 10.f, 136.f, 1260.f, 40.f);
    RECT_IGUAL(motor.rect_of(s->id()), 10.f, 184.f, 630.f, 350.f);
}

// ---------------------------------------------------------------------------
// limites de segurança (profundidade) — a recursão nunca explode
// ---------------------------------------------------------------------------
TEST(ui2_layout_limite_profundidade) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* no = doc.root();
    for (int i = 0; i < 69; ++i) {   // 70 níveis no total
        UIComponent* filho = doc.add_child(no->id(), "nivel");
        ASSERT(filho != nullptr);
        motor.set_style(doc, filho->id(), st_fixo(20.f, 20.f));
        no = filho;
    }
    EXPECT(!motor.layout(doc));   // passa o limite de 64
    EXPECT(motor.last_error() == LayoutError::DepthExceeded);
    // o nível 64 tem rectângulo; o nível 66 (além do corte) fica sem
    // descendentes processados
    UIComponent* n64 = doc.root();
    for (int i = 0; i < 64; ++i) n64 = n64->child_at(0);
    UIComponent* n66 = n64->child_at(0)->child_at(0);
    EXPECT(motor.find_rect(n64->id()) != nullptr);
    EXPECT(motor.find_rect(n66->id()) == nullptr);
    EXPECT(doc.validate());   // a árvore segue íntegra
}

// ---------------------------------------------------------------------------
// a FASE 1 segue intacta COM o layout montado (operações estruturais)
// ---------------------------------------------------------------------------
TEST(ui2_layout_fase1_intacta) {
    UIDocument doc("layout"); doc.add_root("painel", "raiz");
    UILayoutEngine motor;
    UIComponent* col = doc.add_child(doc.root()->id(), "coluna");
    ASSERT(col != nullptr);
    LayoutStyle st_col = st_fixo(300.f, 400.f);
    st_col.container = ContainerKind::Column;
    st_col.padding = {10.f, 10.f, 10.f, 10.f};
    motor.set_style(doc, col->id(), st_col);
    UIComponent* a = doc.add_child(col->id(), "a");
    UIComponent* b = doc.add_child(col->id(), "b");
    ASSERT(a && b);
    motor.set_style(doc, a->id(), st_fixo(100.f, 100.f));
    motor.set_style(doc, b->id(), st_fixo(100.f, 100.f));
    EXPECT(motor.layout(doc));
    EXPECT(doc.validate());

    // REMOVE uma subárvore, reordena, move — as operações da FASE 1 vivem
    const UID id_b = b->id();                  // o UID ANTES (o ponteiro
    EXPECT(doc.remove(id_b));                 // morre com a subárvore)
    motor.forget(id_b);                        // o registo sai com o componente
    motor.invalidate(doc, col->id());
    motor.layout_if_dirty(doc);
    RECT_IGUAL(motor.rect_of(col->id()), 0.f, 0.f, 300.f, 400.f);
    EXPECT(doc.find(id_b) == nullptr);
    EXPECT(motor.find_rect(id_b) == nullptr);

    // MOVE entre pais (com invalidate explícito, o contrato do editor)
    UIComponent* novo_pai = doc.add_child(doc.root()->id(), "painel");
    ASSERT(novo_pai != nullptr);
    motor.set_style(doc, novo_pai->id(), st_fixo(500.f, 500.f));
    EXPECT(doc.move(a->id(), novo_pai->id()));
    motor.invalidate(doc, a->id());
    motor.invalidate(doc, col->id());
    motor.layout_if_dirty(doc);
    RECT_IGUAL(motor.rect_of(a->id()), 0.f, 0.f, 100.f, 100.f);
    EXPECT(doc.validate());
    EXPECT(doc.size() == 4u);
}

// ---------------------------------------------------------------------------
// 26. desempenho — árvores de 101/501/1001 (tempos REGISTADOS, não
// afirmados: a regra da casa é medir e mostrar)
// ---------------------------------------------------------------------------
static double microsEntre(std::chrono::steady_clock::time_point a,
                          std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double, std::micro>(b - a).count();
}

static void caso_desempenho(int colunas, int folhas_por, const char* rotulo) {
    UIDocument doc("perf");
    UILayoutEngine motor;
    UIComponent* raiz = doc.add_root("painel", "raiz");
    ASSERT(raiz != nullptr);
    LayoutStyle st_raiz = st_fixo(1280.f, 720.f);
    st_raiz.container = ContainerKind::Column;
    motor.set_style(doc, raiz->id(), st_raiz);
    const int total = 1 + colunas + colunas * folhas_por;
    for (int c = 0; c < colunas; ++c) {
        UIComponent* col = doc.add_child(raiz->id(), "coluna");
        ASSERT(col != nullptr);
        LayoutStyle st_col;
        st_col.width_mode  = SizeMode::Stretch;
        st_col.height_mode = SizeMode::Fill;
        st_col.container = ContainerKind::Column;
        st_col.spacing = 2.f;
        motor.set_style(doc, col->id(), st_col);
        for (int f = 0; f < folhas_por; ++f) {
            UIComponent* folha = doc.add_child(col->id(), "folha");
            ASSERT(folha != nullptr);
            motor.set_style(doc, folha->id(), st_fixo(120.f, 40.f));
        }
    }
    EXPECT(motor.layout(doc));
    EXPECT(doc.size() == (std::size_t)total);

    // completa ×20
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) motor.layout(doc);
    auto t1 = std::chrono::steady_clock::now();
    const double completa = microsEntre(t0, t1) / 20.0;

    // incremental ×100: suja UMA folha e re-resolve só o caminho
    UIComponent* alvo = raiz->child_at(0)->child_at(0);
    auto t2 = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) {
        motor.style_of(alvo->id()).fixed.h = 40.f + (i % 3);   // bruto
        motor.invalidate(doc, alvo->id());
        motor.layout_if_dirty(doc);
    }
    auto t3 = std::chrono::steady_clock::now();
    const double incremental = microsEntre(t2, t3) / 100.0;

    // passagem LIMPA ×100 (nada sujo ⇒ zero trabalho)
    auto t4 = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) motor.layout_if_dirty(doc);
    auto t5 = std::chrono::steady_clock::now();
    const double limpa = microsEntre(t4, t5) / 100.0;

    // sanidade: a folha alvo existe mesmo no fim com rect válido
    const Rect r = motor.rect_of(alvo->id());
    EXPECT(r.size.w > 0.f && r.size.h > 0.f);

    std::printf("  [desempenho ui2] %-6s nós=%4d  completa=%8.1f µs  "
                "incremental=%7.1f µs  limpa=%6.2f µs\n",
                rotulo, total, completa, incremental, limpa);
}

TEST(ui2_layout_desempenho_100)  { caso_desempenho(10, 9,  "100"); }
TEST(ui2_layout_desempenho_500)  { caso_desempenho(50, 9,  "500"); }
TEST(ui2_layout_desempenho_1000) { caso_desempenho(100, 9, "1000"); }
