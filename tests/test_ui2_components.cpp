// tests/test_ui2_components.cpp — ILLUSION UI 2.0 (FASE 5 — Componentes): testes.
//
// Os 17 componentes afervados SEM GPU: a criação liga TODAS as tabelas
// laterais (F1 árvore + F2 layout + F4 pintura + F5 estado); as PELES são
// lidas nos VÉRTICES dos batches EXISTENTES (o QuadBatch de sempre) com
// números CALCULADOS À MÃO — as fórmulas são as do drawElement da casa
// (a paridade auditada, na unidade lógica k=1). A cobertura segue a lista
// OBRIGATÓRIA da ordem: criação e configuração · dimensões e
// posicionamento · estados visuais (os valores EXACTOS da modulação) ·
// hierarquia e ordem de desenho (z-order) · transformações (os cantos
// contra a própria Mat2D da FASE 3) · clipping (o Scroll RECORTA os
// filhos) · visibilidade · componentes aninhados · remoção e limpeza de
// registos (a varredura de órfãos) · compatibilidade com as FASES 1–4 (a
// pintura genérica da F4 segue EXACTA sem tabela de componentes) ·
// ausência de regressões (a suíte inteira) — mais os reforços: as peles
// DOS 17 com os quads exatos, o texto com o glifo ausente (o ã de «Botão»
// avança 0.30·altura), o contain da Imagem, o wrap do Artigo (à mão), o
// thumb do Scroll, a opacidade (a cura do defeito D11 da auditoria) e as
// medições de desempenho 101/501/1001.
//
// As fontes e as imagens são as FALSAS da FASE 4 (as interfaces puras —
// zero GL, zero Android, zero JNI). O cenário e os helpers vivem em
// NAMESPACE ANÓNIMO (a lição ODR da F4: nomes únicos por TU).
#include "TestFramework.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "render/QuadBatch.h"
#include "ui2/UIAsset.h"
#include "ui2/UIComponent.h"
#include "ui2/UIComponents.h"
#include "ui2/UIDocument.h"
#include "ui2/UILayoutEngine.h"
#include "ui2/UILayoutTypes.h"
#include "ui2/UITransformEngine.h"
#include "ui2/UITransformTypes.h"
#include "ui2/UIRenderer.h"
#include "ui2/UIViewport.h"

using vv::ui2::Anchors;
using vv::ui2::AnchorPreset;
using vv::ui2::ComponentKind;
using vv::ui2::ComponentStyle;
using vv::ui2::HAlign;
using vv::ui2::LayoutStyle;
using vv::ui2::Offsets;
using vv::ui2::PaintStyle;
using vv::ui2::Quad;
using vv::ui2::Rect;
using vv::ui2::SizeMode;
using vv::ui2::Size;
using vv::ui2::TransformStyle;
using vv::ui2::UIAsset;
using vv::ui2::UIComponentStyles;
using vv::ui2::UID;
using vv::ui2::UIDocument;
using vv::ui2::UILayoutEngine;
using vv::ui2::UIRenderer;
using vv::ui2::UITransformEngine;
using vv::ui2::Vec2;
using vv::ui2::VisualState;
using vv::ui2::UIComponent;
using vv::ui2::add_component;
using vv::ui2::component_default_layout;
using vv::ui2::component_default_paint;
using vv::ui2::component_default_size;
using vv::ui2::component_default_style;
using vv::ui2::component_kind_clips_children;
using vv::ui2::component_kind_is_container;
using vv::ui2::component_kind_name;
using vv::ui2::draw_component;
using vv::QuadBatch;
using vv::QuadVertex;

// ---------------------------------------------------------------------------
// o cenário e os helpers (namespace anónimo — nomes ÚNICOS contra os TUs das
// fases anteriores; a lição ODR da F4)
// ---------------------------------------------------------------------------
namespace {

/// A fonte de mentira DETERMINÍSTICA (a MESMA da FASE 4): glifos 10×12 por
/// code point ASCII 32..126, uv do cp, avanço 11, topo a 10 px acima da
/// baseline; ascent 11, descent 3 (block 14). Textura 99.
class FonteFalsa5 final : public vv::ui2::FontSource {
public:
    static constexpr std::uint32_t kTex = 99u;
    std::uint32_t texture() const override { return kTex; }
    float height() const override { return 14.f; }
    float ascent() const override { return 11.f; }
    float descent() const override { return 3.f; }
    bool glyph(std::uint32_t cp, vv::ui2::GlyphMetrics* out) const override {
        if (cp < 32u || cp > 126u) {
            return false;   // fora do atlas (o «ã») — avança 0.30·altura
        }
        const float u = static_cast<float>(cp - 32u) / 95.f;
        const float du = 1.f / 95.f;
        out->u0 = u;
        out->v0 = 0.f;
        out->u1 = u + du;
        out->v1 = 1.f;
        out->xoff = 0.f;
        out->yoff = -10.f;
        out->xadv = 11.f;
        out->w = 10.f;
        out->h = 12.f;
        out->ok = true;
        return true;
    }
};

/// As imagens de mentira (a MESMA da FASE 4): tabela fixa + neutra (tex 1).
class ImagensFalsas5 final : public vv::ui2::ImageSource {
public:
    struct Par5 {
        const char* ref;
        std::uint32_t tex;
        std::uint32_t w;
        std::uint32_t h;
    };
    ImagensFalsas5(std::initializer_list<Par5> ps) : pares_(ps) {}
    vv::ui2::ImageInfo resolve(const char* ref) const override {
        if (ref != nullptr) {
            for (const Par5& p : pares_) {
                if (std::strcmp(p.ref, ref) == 0) {
                    vv::ui2::ImageInfo info;
                    info.tex = p.tex;
                    info.w = p.w;
                    info.h = p.h;
                    info.ok = true;
                    return info;
                }
            }
        }
        return vv::ui2::ImageInfo{};
    }
    vv::ui2::ImageInfo neutral() const override {
        vv::ui2::ImageInfo info;
        info.tex = 1u;
        info.w = 1u;
        info.h = 1u;
        info.ok = true;
        return info;
    }

private:
    std::vector<Par5> pares_;
};

/// O cenário: o renderer INICIALIZADO com a tabela de componentes LIGADA,
/// o documento com a RAIZ NUA (sem pintura, sem componente — o honesto da
/// F4: sem registo não emite) e o frame aberto 1280×720.
struct CompCenario {
    FonteFalsa5 fonte;
    ImagensFalsas5 imgs{{"valida", 7u, 100u, 50u},     // 2:1
                        {"quadrada", 8u, 100u, 100u},  // 1:1
                        {"retrato", 9u, 50u, 100u}};  // 1:2
    UIAsset assets;
    UIDocument doc{"cenário"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponentStyles comps;
    UIRenderer r;
    UID raiz = UID{};

    CompCenario() {
        assets.set_font(&fonte);
        assets.set_images(&imgs);
        r.init();
        r.set_assets(&assets);
        r.set_component_styles(&comps);
        r.begin_frame(1280.f, 720.f);
        raiz = doc.add_root("Raiz", "")->id();
        layout.set_style(doc, raiz, LayoutStyle{});   // estica a área toda
    }

    /// Cria um componente filho da raiz no canto sup-esq EXPLICITO (a
    /// posição exacta dos números à mão; a pintura com raio 0 — os testes
    /// de pele afiram os QUADS exactos; o raio default tem o caso próprio).
    UID cria(ComponentKind kind, float x, float y, float w, float h) {
        const UID id = add_component(doc, layout, comps, r, kind, raiz);
        LayoutStyle st = component_default_layout(kind);
        st.anchors = Anchors::preset(AnchorPreset::TopLeft);
        st.offsets = Offsets{x, 0.f, y, 0.f};   // left, right, top, bottom
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {w, h};
        layout.set_style(doc, id, st);
        PaintStyle p = r.find_paint(id) ? *r.find_paint(id)
                                       : component_default_paint(kind);
        p.radius = 0.f;   // QUADRADO: a matemática exacta dos testes
        r.set_paint(id, p);
        return id;
    }
};

// helpers numéricos (o padrão do test_ui2_render)
static bool peq5(float a, float b, float eps = 1e-3f) {
    float d = a - b;
    if (d < 0.f) d = -d;
    return d <= eps;
}

/// O rect do quad i (o AABB dos 6 vértices — o quad é convexo).
struct RectQ5 {
    float x, y, w, h;
};
static RectQ5 quad5(const QuadBatch& b, std::size_t i) {
    const QuadVertex* v = b.vertices() + i * 6;
    float mnX = v[0].x, mxX = v[0].x, mnY = v[0].y, mxY = v[0].y;
    for (int k = 1; k < 6; ++k) {
        if (v[k].x < mnX) mnX = v[k].x;
        if (v[k].x > mxX) mxX = v[k].x;
        if (v[k].y < mnY) mnY = v[k].y;
        if (v[k].y > mxY) mxY = v[k].y;
    }
    return RectQ5{mnX, mnY, mxX - mnX, mxY - mnY};
}

static bool rectEq5(const RectQ5& q, float x, float y, float w, float h,
                    float eps = 1e-2f) {
    return peq5(q.x, x, eps) && peq5(q.y, y, eps) && peq5(q.w, w, eps) &&
           peq5(q.h, h, eps);
}

/// A cor do primeiro vértice do quad i.
static void cor5(const QuadBatch& b, std::size_t i, float out[4]) {
    const QuadVertex* v = b.vertices() + i * 6;
    out[0] = v[0].r;
    out[1] = v[0].g;
    out[2] = v[0].b;
    out[3] = v[0].a;
}

static bool corEq5(const float a[4], float r, float g, float b, float alfa) {
    return peq5(a[0], r) && peq5(a[1], g) && peq5(a[2], b) &&
           peq5(a[3], alfa);
}

// AS CORES DA CASA (os tokens do Theme.h em floats — a disciplina R-030)
constexpr float kCard5[4] = {27.f / 255.f, 27.f / 255.f, 32.f / 255.f, 1.f};
constexpr float kBorda5[4] = {38.f / 255.f, 38.f / 255.f, 44.f / 255.f, 1.f};
constexpr float kTexto5[4] = {232.f / 255.f, 230.f / 255.f, 227.f / 255.f,
                              1.f};
constexpr float kBrasa5[4] = {255.f / 255.f, 90.f / 255.f, 31.f / 255.f, 1.f};

/// O nº de quads (6 vértices cada) de um batch.
static std::size_t quads5(const QuadBatch& b) {
    return b.vertexCount() / 6u;
}

} // namespace (o cenário e os helpers)

// A PROVA «zero alocações por frame» da FASE 4 (o contador fraco do ASan —
// na build plain a prova é a ESTRUTURAL: os MESMOS objectos por frame).
extern "C" long __sanitizer_get_current_allocated_bytes()
    __attribute__((weak));
static long heap_vivo5() {
    if (__sanitizer_get_current_allocated_bytes == nullptr) {
        return -1L;
    }
    return __sanitizer_get_current_allocated_bytes();
}

// ===========================================================================
// 1 — A CRIAÇÃO E CONFIGURAÇÃO: os 17 componentes, os defaults, a recusa
// ===========================================================================
TEST(ui2_component_criacao_os_17) {
    CompCenario c;
    EXPECT(vv::ui2::kComponentKindCount == 17);

    const ComponentKind kinds[17] = {
        ComponentKind::Panel,     ComponentKind::GlassPanel,
        ComponentKind::Label,     ComponentKind::Button,
        ComponentKind::Image,     ComponentKind::Column,
        ComponentKind::Row,       ComponentKind::Menu,
        ComponentKind::Card,     ComponentKind::Article,
        ComponentKind::TextInput, ComponentKind::Scroll,
        ComponentKind::Slider,   ComponentKind::Toggle,
        ComponentKind::HealthBar, ComponentKind::Joystick,
        ComponentKind::TouchControls};

    // os NOMES canónicos (o vocabulário da paleta auditada)
    EXPECT(std::strcmp(component_kind_name(ComponentKind::Panel), "Painel") == 0);
    EXPECT(std::strcmp(component_kind_name(ComponentKind::GlassPanel),
                       "Painel de vidro") == 0);
    EXPECT(std::strcmp(component_kind_name(ComponentKind::Button), "Botão") == 0);
    EXPECT(std::strcmp(component_kind_name(ComponentKind::Label), "Texto") == 0);
    EXPECT(std::strcmp(component_kind_name(ComponentKind::Joystick), "Joystick") == 0);
    EXPECT(std::strcmp(component_kind_name(ComponentKind::TouchControls),
                       "Controlos de toque") == 0);

    for (int i = 0; i < 17; ++i) {
        const UID id = add_component(c.doc, c.layout, c.comps, c.r, kinds[i],
                                     c.raiz);
        EXPECT_MSG(id.is_valid(), "o componente %d devia nascer", i);
        EXPECT(c.comps.find_style(id) != nullptr);
        EXPECT(c.comps.find_style(id)->kind == kinds[i]);
        EXPECT(c.layout.find_style(id) != nullptr);
        EXPECT(c.r.find_paint(id) != nullptr);
    }
    EXPECT(c.doc.size() == 18u);       // a raiz nua + os 17
    EXPECT(c.comps.size() == 17u);

    // OS TAMANHOS de nascimento (§2.6 da auditoria — defaultSize à mão)
    EXPECT(peq5(component_default_size(ComponentKind::Panel).w, 320.f));
    EXPECT(peq5(component_default_size(ComponentKind::Panel).h, 180.f));
    EXPECT(peq5(component_default_size(ComponentKind::Label).w, 240.f));
    EXPECT(peq5(component_default_size(ComponentKind::Label).h, 44.f));
    EXPECT(peq5(component_default_size(ComponentKind::Button).w, 240.f));
    EXPECT(peq5(component_default_size(ComponentKind::Button).h, 72.f));
    EXPECT(peq5(component_default_size(ComponentKind::Image).w, 256.f));
    EXPECT(peq5(component_default_size(ComponentKind::Image).h, 256.f));
    EXPECT(peq5(component_default_size(ComponentKind::Column).w, 280.f));
    EXPECT(peq5(component_default_size(ComponentKind::Column).h, 200.f));
    EXPECT(peq5(component_default_size(ComponentKind::Row).w, 360.f));
    EXPECT(peq5(component_default_size(ComponentKind::Row).h, 96.f));
    EXPECT(peq5(component_default_size(ComponentKind::Menu).w, 280.f));
    EXPECT(peq5(component_default_size(ComponentKind::Card).w, 300.f));
    EXPECT(peq5(component_default_size(ComponentKind::Card).h, 160.f));
    EXPECT(peq5(component_default_size(ComponentKind::Article).w, 360.f));
    EXPECT(peq5(component_default_size(ComponentKind::TextInput).w, 280.f));
    EXPECT(peq5(component_default_size(ComponentKind::TextInput).h, 52.f));
    EXPECT(peq5(component_default_size(ComponentKind::Scroll).w, 300.f));
    EXPECT(peq5(component_default_size(ComponentKind::Scroll).h, 220.f));
    EXPECT(peq5(component_default_size(ComponentKind::Slider).w, 320.f));
    EXPECT(peq5(component_default_size(ComponentKind::Slider).h, 48.f));
    EXPECT(peq5(component_default_size(ComponentKind::Toggle).w, 96.f));
    EXPECT(peq5(component_default_size(ComponentKind::Toggle).h, 48.f));
    EXPECT(peq5(component_default_size(ComponentKind::HealthBar).w, 280.f));
    EXPECT(peq5(component_default_size(ComponentKind::HealthBar).h, 36.f));
    EXPECT(peq5(component_default_size(ComponentKind::Joystick).w, 240.f));
    EXPECT(peq5(component_default_size(ComponentKind::Joystick).h, 240.f));
    EXPECT(peq5(component_default_size(ComponentKind::TouchControls).w, 480.f));
    EXPECT(peq5(component_default_size(ComponentKind::TouchControls).h, 240.f));

    // OS TEXTOS de nascimento (elementDefaultText à mão)
    EXPECT(std::strcmp(component_default_style(ComponentKind::Button).text,
                       "Botão") == 0);
    EXPECT(std::strcmp(component_default_style(ComponentKind::Label).text,
                       "Texto") == 0);
    EXPECT(std::strcmp(component_default_style(ComponentKind::Card).text,
                       "Texto") == 0);
    EXPECT(std::strcmp(component_default_style(ComponentKind::Article).text,
                       "Artigo com texto multilinha.") == 0);
    EXPECT(std::strcmp(component_default_style(ComponentKind::Menu).text,
                       "Jogar\nSair") == 0);
    EXPECT(std::strcmp(component_default_style(ComponentKind::TouchControls).text,
                       "JUMP\nACAO2") == 0);
    EXPECT(component_default_style(ComponentKind::Panel).text[0] == '\0');

    // AS PINTURAS de nascimento (defaultColor/elementDefaultStyles)
    EXPECT(component_default_paint(ComponentKind::Label).fill[3] == 0.f);
    EXPECT(component_default_paint(ComponentKind::Label).border_width == 0.f);
    EXPECT(peq5(component_default_paint(ComponentKind::Button).border_width, 2.f));
    EXPECT(peq5(component_default_paint(ComponentKind::Button).radius, 8.f));
    EXPECT(peq5(component_default_paint(ComponentKind::TextInput).radius, 6.f));
    EXPECT(peq5(component_default_paint(ComponentKind::Card).border_width, 2.f));
    EXPECT(component_default_paint(ComponentKind::Joystick).fill[3] == 0.f);
    EXPECT(peq5(component_default_paint(ComponentKind::Panel).border_width, 1.f));

    // O LAYOUT de nascimento: Fixed centrado (o «nascimento centrado»
    // auditado); Column/Row ganham o contentor + o pad 8
    const LayoutStyle stB = component_default_layout(ComponentKind::Button);
    EXPECT(stB.width_mode == SizeMode::Fixed);
    EXPECT(stB.height_mode == SizeMode::Fixed);
    EXPECT(peq5(stB.anchors.min_x, 0.5f) && peq5(stB.anchors.min_y, 0.5f));
    EXPECT(peq5(stB.offsets.left, -120.f));
    EXPECT(peq5(stB.offsets.top, -36.f));
    const LayoutStyle stC = component_default_layout(ComponentKind::Column);
    EXPECT(stC.container == vv::ui2::ContainerKind::Column);
    EXPECT(peq5(stC.padding.top, 8.f) && peq5(stC.padding.left, 8.f));
    EXPECT(component_default_layout(ComponentKind::Row).container ==
           vv::ui2::ContainerKind::Row);
    EXPECT(component_kind_is_container(ComponentKind::Column));
    EXPECT(component_kind_is_container(ComponentKind::Row));
    EXPECT(!component_kind_is_container(ComponentKind::Button));
    EXPECT(component_kind_clips_children(ComponentKind::Scroll));
    EXPECT(!component_kind_clips_children(ComponentKind::Panel));

    // A RECUSA honesta: pai inválido → UID nulo (o motivo em last_error)
    const UID ruim = add_component(c.doc, c.layout, c.comps, c.r,
                                   ComponentKind::Button, UID{999u});
    EXPECT(!ruim.is_valid());
    EXPECT(c.doc.last_error() == vv::ui2::OpError::InvalidReference);
}

// ===========================================================================
// 2 — DIMENSÕES E POSICIONAMENTO: o layout resolve os defaults centrados
// ===========================================================================
TEST(ui2_component_dimensoes_e_posicionamento) {
    CompCenario c;
    const UID botao = add_component(c.doc, c.layout, c.comps, c.r,
                                    ComponentKind::Button, c.raiz);
    const UID slider = add_component(c.doc, c.layout, c.comps, c.r,
                                      ComponentKind::Slider, c.raiz);
    const UID toggle = add_component(c.doc, c.layout, c.comps, c.r,
                                     ComponentKind::Toggle, c.raiz);
    (void)toggle;
    c.r.draw_document(c.doc, c.layout, c.trans);   // layout_if_dirty dentro

    // o NASCIMENTO CENTRADO no conteúdo da raiz (1280×720): x=(1280−w)/2,
    // y=(720−h)/2 — os números à mão
    const Rect* rb = c.layout.find_rect(botao);
    ASSERT(rb != nullptr);
    EXPECT(peq5(rb->pos.x, 520.f) && peq5(rb->pos.y, 324.f));
    EXPECT(peq5(rb->size.w, 240.f) && peq5(rb->size.h, 72.f));
    const Rect* rs = c.layout.find_rect(slider);
    ASSERT(rs != nullptr);
    EXPECT(peq5(rs->pos.x, 480.f) && peq5(rs->pos.y, 336.f));
    EXPECT(peq5(rs->size.w, 320.f) && peq5(rs->size.h, 48.f));

    // a MUDANÇA de estilo invalida sozinha (o contrato da F2): um Fixed
    // explícito move o botão
    LayoutStyle st = c.layout.style_of(botao);
    st.fixed = {100.f, 50.f};
    st.anchors = Anchors::preset(AnchorPreset::TopLeft);
    st.offsets = Offsets{};
    c.layout.set_style(c.doc, botao, st);
    c.r.draw_document(c.doc, c.layout, c.trans);
    const Rect* rb2 = c.layout.find_rect(botao);
    ASSERT(rb2 != nullptr);
    EXPECT(peq5(rb2->pos.x, 0.f) && peq5(rb2->pos.y, 0.f));
    EXPECT(peq5(rb2->size.w, 100.f) && peq5(rb2->size.h, 50.f));
}

// ===========================================================================
// 3 — A PELE DO BOTÃO: o fill + as 4 bandas + o texto (números à mão)
// ===========================================================================
TEST(ui2_component_pele_button) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::Button, 0.f, 0.f, 240.f, 72.f);
    std::strcpy(c.comps.style_of(id).text, "Push");
    c.r.draw_document(c.doc, c.layout, c.trans);

    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(quads5(s) == 5u);   // o fill + as 4 bandas da moldura 2px
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 240.f, 72.f));          // o fill
    EXPECT(rectEq5(quad5(s, 1), 0.f, 0.f, 240.f, 2.f));           // topo
    EXPECT(rectEq5(quad5(s, 2), 0.f, 70.f, 240.f, 2.f));          // fundo
    EXPECT(rectEq5(quad5(s, 3), 0.f, 2.f, 2.f, 68.f));            // esq
    EXPECT(rectEq5(quad5(s, 4), 238.f, 2.f, 2.f, 68.f));          // dir

    // as CORES: o fill é o card; a moldura é a borda (o estado Normal)
    float cor[4];
    cor5(s, 0, cor);
    EXPECT(corEq5(cor, kCard5[0], kCard5[1], kCard5[2], 1.f));
    cor5(s, 1, cor);
    EXPECT(corEq5(cor, kBorda5[0], kBorda5[1], kBorda5[2], 1.f));

    // O TEXTO «Push»: 4 glifos à baseline (72−14)/2+11 = 40 → topo 30
    const QuadBatch& g = c.r.glyphsForTest();
    EXPECT(quads5(g) == 4u);
    EXPECT(rectEq5(quad5(g, 0), 10.f, 30.f, 10.f, 12.f));
    EXPECT(rectEq5(quad5(g, 1), 21.f, 30.f, 10.f, 12.f));
    EXPECT(rectEq5(quad5(g, 2), 32.f, 30.f, 10.f, 12.f));
    EXPECT(rectEq5(quad5(g, 3), 43.f, 30.f, 10.f, 12.f));

    // O GLIFO AUSENTE (a regra da casa): o «ã» de «Botão» NÃO desenha —
    // avança 0.30·altura (4.2) — o «o» seguinte cai a 47.2
    CompCenario c2;
    const UID id2 = c2.cria(ComponentKind::Button, 0.f, 0.f, 240.f, 72.f);
    (void)id2;   // o texto default É «Botão»
    c2.r.draw_document(c2.doc, c2.layout, c2.trans);
    EXPECT(quads5(c2.r.glyphsForTest()) == 4u);   // B, o, t, o (o ã avança)
    EXPECT(rectEq5(quad5(c2.r.glyphsForTest(), 3), 47.2f, 30.f, 10.f, 12.f,
                   0.05f));
}

// ===========================================================================
// 4 — OS ESTADOS VISUAIS: os valores EXACTOS da modulação (a FASE 4 por
// componente; o PREMIDO acende a moldura na brasa — o Down da casa)
// ===========================================================================
TEST(ui2_component_estados_visuais) {
    const ComponentKind estados[3] = {ComponentKind::Button, ComponentKind::Panel,
                                     ComponentKind::Slider};
    for (int k = 0; k < 3; ++k) {
        CompCenario c;
        const UID id = c.cria(estados[k], 0.f, 0.f, 240.f, 72.f);
        std::strcpy(c.comps.style_of(id).text, "");

        // NORMAL: a base tal-e-qual
        c.r.draw_document(c.doc, c.layout, c.trans);
        float cor[4];
        cor5(c.r.solidsForTest(), 0, cor);
        EXPECT(corEq5(cor, kCard5[0], kCard5[1], kCard5[2], 1.f));

        // ACTIVO: +12% para o branco por canal RGB
        PaintStyle p = c.r.find_paint(id) ? *c.r.find_paint(id)
                                         : component_default_paint(estados[k]);
        p.state = VisualState::Active;
        c.r.set_paint(id, p);
        c.r.begin_frame(1280.f, 720.f);
        c.r.draw_document(c.doc, c.layout, c.trans);
        cor5(c.r.solidsForTest(), 0, cor);
        EXPECT(corEq5(cor, kCard5[0] + (1.f - kCard5[0]) * 0.12f,
                      kCard5[1] + (1.f - kCard5[1]) * 0.12f,
                      kCard5[2] + (1.f - kCard5[2]) * 0.12f, 1.f));

        // PREMIDO: RGB × 0.78 E a MOLDURA acende a BRASA (a banda 1)
        p.state = VisualState::Pressed;
        c.r.set_paint(id, p);
        c.r.begin_frame(1280.f, 720.f);
        c.r.draw_document(c.doc, c.layout, c.trans);
        cor5(c.r.solidsForTest(), 0, cor);
        EXPECT(corEq5(cor, kCard5[0] * 0.78f, kCard5[1] * 0.78f,
                      kCard5[2] * 0.78f, 1.f));
        if (estados[k] == ComponentKind::Button) {
            // o feedback da casa: o Down acende a MOLDURA na brasa (o
            // botão ARMADO responde antes do release — o MESMO Down do
            // drawElement; o Panel/Slider seguem a moldura do estado)
            cor5(c.r.solidsForTest(), 1, cor);
            EXPECT(corEq5(cor, kBrasa5[0], kBrasa5[1], kBrasa5[2], 1.f));
        } else if (component_default_paint(estados[k]).border_width > 0.f) {
            // os DEMAIS: a moldura segue a modulação do estado (×0.78)
            cor5(c.r.solidsForTest(), 1, cor);
            EXPECT(corEq5(cor, kBorda5[0] * 0.78f, kBorda5[1] * 0.78f,
                          kBorda5[2] * 0.78f, 1.f));
        }

        // DESACTIVADO: dessatura 55% para a luma; alfa × 0.38
        p.state = VisualState::Disabled;
        c.r.set_paint(id, p);
        c.r.begin_frame(1280.f, 720.f);
        c.r.draw_document(c.doc, c.layout, c.trans);
        cor5(c.r.solidsForTest(), 0, cor);
        const float luma = (kCard5[0] + kCard5[1] + kCard5[2]) / 3.f;
        EXPECT(corEq5(cor, kCard5[0] * 0.45f + luma * 0.55f,
                      kCard5[1] * 0.45f + luma * 0.55f,
                      kCard5[2] * 0.45f + luma * 0.55f, 0.38f));
    }
}

// ===========================================================================
// 5 — A PELE DO LABEL: SÓ TEXTO (o fundo transparente é o default da casa)
// ===========================================================================
TEST(ui2_component_pele_label) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::Label, 0.f, 0.f, 240.f, 44.f);
    (void)id;
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.solidsForTest()) == 0u);   // SEM fundo, SEM moldura
    EXPECT(quads5(c.r.glyphsForTest()) == 5u);   // «Texto»
    EXPECT(rectEq5(quad5(c.r.glyphsForTest(), 0), 10.f, 16.f, 10.f, 12.f));
    // baseline = (44−14)/2+11 = 26 → o glifo nasce 10 acima → y=16

    // O FUNDO OPCIONAL (a regra 0.7.4): alfa > 0 desenha o painel
    CompCenario c2;
    const UID id2 = c2.cria(ComponentKind::Label, 0.f, 0.f, 240.f, 44.f);
    PaintStyle p = *c2.r.find_paint(id2);
    p.fill[3] = 0.5f;
    c2.r.set_paint(id2, p);
    c2.r.draw_document(c2.doc, c2.layout, c2.trans);
    EXPECT(quads5(c2.r.solidsForTest()) == 1u);   // O fill com o alfa
    float cor[4];
    cor5(c2.r.solidsForTest(), 0, cor);
    EXPECT(corEq5(cor, kCard5[0], kCard5[1], kCard5[2], 0.5f));
}

// ===========================================================================
// 6 — A PELE DO SLIDER: o trilho CHEIO (brasa) + o VAZIO + o knob h/2
// ===========================================================================
TEST(ui2_component_pele_slider) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::Slider, 0.f, 0.f, 320.f, 48.f);
    ComponentStyle& st = c.comps.style_of(id);
    st.value = 0.5f;   // vmin 0, vmax 1 (os defaults)
    c.r.draw_document(c.doc, c.layout, c.trans);

    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(quads5(s) == 12u);
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 320.f, 48.f));          // o fill
    EXPECT(rectEq5(quad5(s, 1), 0.f, 0.f, 320.f, 1.f));           // moldura
    EXPECT(rectEq5(quad5(s, 2), 0.f, 47.f, 320.f, 1.f));
    EXPECT(rectEq5(quad5(s, 3), 0.f, 1.f, 1.f, 46.f));
    EXPECT(rectEq5(quad5(s, 4), 319.f, 1.f, 1.f, 46.f));
    // o TRILHO: cy=24, trackH=12 — o CHEIO [4, 4+156) na BRASA
    EXPECT(rectEq5(quad5(s, 5), 4.f, 18.f, 156.f, 12.f));
    float cor[4];
    cor5(s, 5, cor);
    EXPECT(corEq5(cor, kBrasa5[0], kBrasa5[1], kBrasa5[2], 1.f));
    // o VAZIO na borda
    EXPECT(rectEq5(quad5(s, 6), 160.f, 18.f, 156.f, 12.f));
    cor5(s, 6, cor);
    EXPECT(corEq5(cor, kBorda5[0], kBorda5[1], kBorda5[2], 1.f));
    // o KNOB: h/2 = 24 à posição 4+156−12 = 148, na cor do TEXTO + banda
    EXPECT(rectEq5(quad5(s, 7), 148.f, 12.f, 24.f, 24.f));
    cor5(s, 7, cor);
    EXPECT(corEq5(cor, kTexto5[0], kTexto5[1], kTexto5[2], 1.f));
    EXPECT(rectEq5(quad5(s, 8), 148.f, 12.f, 24.f, 1.f));
    EXPECT(rectEq5(quad5(s, 9), 148.f, 35.f, 24.f, 1.f));
    EXPECT(rectEq5(quad5(s, 10), 148.f, 13.f, 1.f, 22.f));
    EXPECT(rectEq5(quad5(s, 11), 171.f, 13.f, 1.f, 22.f));

    // A DEFESA HONESTA: span ≤ 0 → frac 0 (o knob à esquerda, nada NaN);
    // o valor FORA dos limites fica CLAMPADO
    st.vmax = st.vmin;   // span zero
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.solidsForTest()) == 10u);   // o trilho cheio morre E
    // a banda ESQUERDA do knob (x = −8..−7) sai TODA do visível — culled

    st.vmax = 1.f;
    st.value = 2.f;   // fora do máximo → clamp a 1
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 6), 304.f, 12.f, 24.f, 24.f));
    // o trilho VAZIO morre (w=0) — o knob cai ao índice 6; x = 4+312−12 ✓
}

// ===========================================================================
// 7 — A PELE DO TOGGLE: a metade ON/OFF + o knob h−8 na metade corrente
// ===========================================================================
TEST(ui2_component_pele_toggle) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::Toggle, 0.f, 0.f, 96.f, 48.f);
    ComponentStyle& st = c.comps.style_of(id);
    st.value = 1.f;   // LIGADO
    c.r.draw_document(c.doc, c.layout, c.trans);

    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(quads5(s) == 11u);
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 96.f, 48.f));
    EXPECT(rectEq5(quad5(s, 1), 0.f, 0.f, 96.f, 1.f));
    EXPECT(rectEq5(quad5(s, 2), 0.f, 47.f, 96.f, 1.f));
    EXPECT(rectEq5(quad5(s, 3), 0.f, 1.f, 1.f, 46.f));
    EXPECT(rectEq5(quad5(s, 4), 95.f, 1.f, 1.f, 46.f));
    // a METADE ON: (2,2,46,44) na BRASA
    EXPECT(rectEq5(quad5(s, 5), 2.f, 2.f, 46.f, 44.f));
    float cor[4];
    cor5(s, 5, cor);
    EXPECT(corEq5(cor, kBrasa5[0], kBrasa5[1], kBrasa5[2], 1.f));
    // o KNOB h−8 = 40 à DIREITA (ligado): x = 96−40−4 = 52
    EXPECT(rectEq5(quad5(s, 6), 52.f, 4.f, 40.f, 40.f));
    EXPECT(rectEq5(quad5(s, 7), 52.f, 4.f, 40.f, 1.f));
    EXPECT(rectEq5(quad5(s, 8), 52.f, 43.f, 40.f, 1.f));
    EXPECT(rectEq5(quad5(s, 9), 52.f, 5.f, 1.f, 38.f));
    EXPECT(rectEq5(quad5(s, 10), 91.f, 5.f, 1.f, 38.f));

    // DESLIGADO (value 0): a metade na BORDA + o knob à esquerda
    st.value = 0.f;
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    const QuadBatch& s2 = c.r.solidsForTest();
    cor5(s2, 5, cor);
    EXPECT(corEq5(cor, kBorda5[0], kBorda5[1], kBorda5[2], 1.f));
    EXPECT(rectEq5(quad5(s2, 6), 4.f, 4.f, 40.f, 40.f));

    // o valor NaN NÃO liga (NaN > 0.5 é falso — determinístico)
    st.value = std::nanf("");
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 6), 4.f, 4.f, 40.f, 40.f));
}

// ===========================================================================
// 8 — A PELE DA BARRA DE VIDA: a moldura + o fill (w−4)·frac na brasa
// ===========================================================================
TEST(ui2_component_pele_healthbar) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::HealthBar, 0.f, 0.f, 280.f, 36.f);
    ComponentStyle& st = c.comps.style_of(id);
    st.value = 0.75f;
    c.r.draw_document(c.doc, c.layout, c.trans);

    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(quads5(s) == 6u);
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 280.f, 36.f));
    EXPECT(rectEq5(quad5(s, 1), 0.f, 0.f, 280.f, 1.f));
    EXPECT(rectEq5(quad5(s, 2), 0.f, 35.f, 280.f, 1.f));
    EXPECT(rectEq5(quad5(s, 3), 0.f, 1.f, 1.f, 34.f));
    EXPECT(rectEq5(quad5(s, 4), 279.f, 1.f, 1.f, 34.f));
    // o FILL: (280−4)·0.75 = 207 na brasa, com 2 de inset
    EXPECT(rectEq5(quad5(s, 5), 2.f, 2.f, 207.f, 32.f));
    float cor[4];
    cor5(s, 5, cor);
    EXPECT(corEq5(cor, kBrasa5[0], kBrasa5[1], kBrasa5[2], 1.f));

    // o valor CLAMPADO: 2 → 1 (o fill inteiro); 0 → SEM fill
    st.value = 2.f;
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 5), 2.f, 2.f, 276.f, 32.f));
    st.value = 0.f;
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.solidsForTest()) == 5u);   // sem fill (frac 0)
}

// ===========================================================================
// 9 — A PELE DA IMAGEM: o contain (nunca deforma) + a moldura; a ref
// inválida cai na NEUTRA (o contrato da F4); sem ref: «(sem imagem)»
// ===========================================================================
TEST(ui2_component_pele_imagem) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::Image, 0.f, 0.f, 256.f, 256.f);
    std::strcpy(c.comps.style_of(id).image_ref, "valida");   // 100×50 (2:1)
    c.r.draw_document(c.doc, c.layout, c.trans);

    // o CONTAIN: 256×128 centrado (fy = (256−128)/2 = 64) — o rácio intacto
    EXPECT(c.r.imageBatchCountForTest() == 1u);
    EXPECT(quads5(c.r.imagesForTest(0)) == 1u);
    EXPECT(rectEq5(quad5(c.r.imagesForTest(0), 0), 0.f, 64.f, 256.f, 128.f));
    EXPECT(c.r.runCountForTest() >= 1u);
    EXPECT(c.r.runTexForTest(0) == 7u);   // o tex da «valida» no run
    // a MOLDURA 2px (o default do Image) à volta do rect INTEIRO
    EXPECT(quads5(c.r.solidsForTest()) == 4u);
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 0), 0.f, 0.f, 256.f, 2.f));
    EXPECT(c.r.stats().image_quads == 1u);

    // a ref INEXISTENTE: o QUAD NEUTRO na área toda + a contagem honesta
    CompCenario c2;
    const UID id2 = c2.cria(ComponentKind::Image, 0.f, 0.f, 256.f, 256.f);
    std::strcpy(c2.comps.style_of(id2).image_ref, "inexistente");
    c2.r.draw_document(c2.doc, c2.layout, c2.trans);
    EXPECT(quads5(c2.r.imagesForTest(0)) == 1u);
    EXPECT(rectEq5(quad5(c2.r.imagesForTest(0), 0), 0.f, 0.f, 256.f, 256.f));
    EXPECT(c2.r.stats().missing_images == 1u);
    float cor[4];
    cor5(c2.r.imagesForTest(0), 0, cor);
    EXPECT(corEq5(cor, 0.37f, 0.37f, 0.39f, 0.55f));   // kNeutralTint

    // SEM ref: o placeholder «(sem imagem)» centrado
    CompCenario c3;
    const UID id3 = c3.cria(ComponentKind::Image, 0.f, 0.f, 256.f, 256.f);
    (void)id3;
    c3.r.draw_document(c3.doc, c3.layout, c3.trans);
    EXPECT(quads5(c3.r.glyphsForTest()) == 12u);   // «(sem imagem)»
    // a moldura 2px: 4 bandas
    EXPECT(quads5(c3.r.solidsForTest()) == 5u);    // + o fill (4+1)
}

// ===========================================================================
// 10 — A PELE DO MENU: as linhas «Jogar/Sair», o fundo por linha, o texto
// ===========================================================================
TEST(ui2_component_pele_menu) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::Menu, 0.f, 0.f, 280.f, 200.f);
    (void)id;
    c.r.draw_document(c.doc, c.layout, c.trans);

    // rowH = block+4 = 18: as 2 linhas com fundo + moldura 1px cada
    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(quads5(s) == 10u);
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 280.f, 18.f));    // fundo linha 0
    EXPECT(rectEq5(quad5(s, 1), 0.f, 0.f, 280.f, 1.f));
    EXPECT(rectEq5(quad5(s, 2), 0.f, 17.f, 280.f, 1.f));
    EXPECT(rectEq5(quad5(s, 3), 0.f, 1.f, 1.f, 16.f));
    EXPECT(rectEq5(quad5(s, 4), 279.f, 1.f, 1.f, 16.f));
    EXPECT(rectEq5(quad5(s, 5), 0.f, 18.f, 280.f, 18.f));   // fundo linha 1
    EXPECT(rectEq5(quad5(s, 6), 0.f, 18.f, 280.f, 1.f));
    EXPECT(rectEq5(quad5(s, 7), 0.f, 35.f, 280.f, 1.f));
    EXPECT(rectEq5(quad5(s, 8), 0.f, 19.f, 1.f, 16.f));
    EXPECT(rectEq5(quad5(s, 9), 279.f, 19.f, 1.f, 16.f));

    // o TEXTO: «Jogar» à linha 0 (baseline 13 → y=3); «Sair» à linha 1
    const QuadBatch& g = c.r.glyphsForTest();
    EXPECT(quads5(g) == 9u);   // 5 + 4
    EXPECT(rectEq5(quad5(g, 0), 10.f, 3.f, 10.f, 12.f));
    EXPECT(rectEq5(quad5(g, 5), 10.f, 21.f, 10.f, 12.f));

    // O ALINHAMENTO centrado da linha (o text_align do estilo)
    c.comps.style_of(id).text_align = HAlign::Center;
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    // «Jogar» = 5×11 = 55 de largura → x = (280−55)/2 = 112.5
    EXPECT(rectEq5(quad5(c.r.glyphsForTest(), 0), 112.5f, 3.f, 10.f, 12.f,
                   0.05f));
}

// ===========================================================================
// 11 — A PELE DO CARTÃO: o título no topo + o separador (números à mão)
// ===========================================================================
TEST(ui2_component_pele_card) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::Card, 0.f, 0.f, 300.f, 160.f);
    (void)id;
    c.r.draw_document(c.doc, c.layout, c.trans);

    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(quads5(s) == 6u);
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 300.f, 160.f));   // o fill
    EXPECT(rectEq5(quad5(s, 1), 0.f, 0.f, 300.f, 2.f));      // moldura 2px
    EXPECT(rectEq5(quad5(s, 2), 0.f, 158.f, 300.f, 2.f));
    EXPECT(rectEq5(quad5(s, 3), 0.f, 2.f, 2.f, 156.f));
    EXPECT(rectEq5(quad5(s, 4), 298.f, 2.f, 2.f, 156.f));
    // O SEPARADOR: titleH = block+12 = 26 → a linha 1px a y=26
    EXPECT(rectEq5(quad5(s, 5), 0.f, 26.f, 300.f, 1.f));
    // o TÍTULO «Texto»: baseline = (26−14)/2+11 = 17 → y=7
    const QuadBatch& g = c.r.glyphsForTest();
    EXPECT(quads5(g) == 5u);
    EXPECT(rectEq5(quad5(g, 0), 10.f, 7.f, 10.f, 12.f));
}

// ===========================================================================
// 12 — A PELE DO ARTIGO: o wrap guloso por palavras (à mão) + a quebra dura
// ===========================================================================
TEST(ui2_component_pele_article) {
    // (a) o texto default (308 ≤ 340) — UMA linha à y=9 (baseline 19)
    CompCenario c;
    const UID id = c.cria(ComponentKind::Article, 0.f, 0.f, 360.f, 200.f);
    (void)id;
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.solidsForTest()) == 1u);   // só o fill (sem moldura)
    EXPECT(quads5(c.r.glyphsForTest()) == 28u);  // os 28 caracteres ASCII
    EXPECT(rectEq5(quad5(c.r.glyphsForTest(), 0), 10.f, 9.f, 10.f, 12.f));

    // (b) o WRAP: «um dois tres quatro cinco seis sete» — a linha 1 cab
    // 30·11=330 ≤ 340; com « sete» 385 > 340 → QUEBRA: linha 2 = «sete»
    std::strcpy(c.comps.style_of(id).text,
                "um dois tres quatro cinco seis sete");
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.glyphsForTest()) == 34u);   // 30 + 4
    EXPECT(rectEq5(quad5(c.r.glyphsForTest(), 0), 10.f, 9.f, 10.f, 12.f));
    EXPECT(rectEq5(quad5(c.r.glyphsForTest(), 30), 10.f, 27.f, 10.f, 12.f));
    // a linha 2 começa a cy = 8+18 = 26 → baseline 37 → y = 27

    // (c) A QUEBRA DURA ('\n'): duas linhas explícitas
    std::strcpy(c.comps.style_of(id).text, "aa\nbb");
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.glyphsForTest()) == 4u);
    EXPECT(rectEq5(quad5(c.r.glyphsForTest(), 0), 10.f, 9.f, 10.f, 12.f));
    EXPECT(rectEq5(quad5(c.r.glyphsForTest(), 2), 10.f, 27.f, 10.f, 12.f));
}

// ===========================================================================
// 13 — A PELE DO CAMPO DE TEXTO: o fundo + a moldura 2px + o VALOR
// ===========================================================================
TEST(ui2_component_pele_textinput) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::TextInput, 0.f, 0.f, 280.f, 52.f);
    std::strcpy(c.comps.style_of(id).text, "Campo");
    c.r.draw_document(c.doc, c.layout, c.trans);

    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(quads5(s) == 5u);
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 280.f, 52.f));
    EXPECT(rectEq5(quad5(s, 1), 0.f, 0.f, 280.f, 2.f));
    EXPECT(rectEq5(quad5(s, 2), 0.f, 50.f, 280.f, 2.f));
    EXPECT(rectEq5(quad5(s, 3), 0.f, 2.f, 2.f, 48.f));
    EXPECT(rectEq5(quad5(s, 4), 278.f, 2.f, 2.f, 48.f));
    // o VALOR: baseline = (52−14)/2+11 = 30 → y=20
    const QuadBatch& g = c.r.glyphsForTest();
    EXPECT(quads5(g) == 5u);
    EXPECT(rectEq5(quad5(g, 0), 10.f, 20.f, 10.f, 12.f));

    // SEM valor: o campo VAZIO desenha-se (fill+moldura), sem texto
    c.comps.style_of(id).text[0] = '\0';
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.glyphsForTest()) == 0u);
    EXPECT(quads5(c.r.solidsForTest()) == 5u);
}

// ===========================================================================
// 14 — A PELE DO SCROLL + O CLIPPING DOS FILHOS (a integração da ordem)
// ===========================================================================
TEST(ui2_component_pele_scroll_clipping) {
    CompCenario c;
    const UID sc = c.cria(ComponentKind::Scroll, 0.f, 0.f, 300.f, 220.f);
    // O FILHO: um botão a y=170 — a metade de baixo sai do scroll (172
    // pixels de 240 cabem: 220−170 = 50 de altura CLIPADA)
    const UID filho = add_component(c.doc, c.layout, c.comps, c.r,
                                    ComponentKind::Button, sc);
    LayoutStyle st;
    st.anchors = Anchors::preset(AnchorPreset::TopLeft);
    st.width_mode = SizeMode::Fixed;
    st.height_mode = SizeMode::Fixed;
    st.fixed = {240.f, 72.f};
    st.offsets = {0.f, 0.f, 170.f, 0.f};   // left, right, TOP, bottom
    c.layout.set_style(c.doc, filho, st);
    PaintStyle pfilho = c.r.find_paint(filho) ? *c.r.find_paint(filho)
                                             : component_default_paint(
                                                   ComponentKind::Button);
    pfilho.radius = 0.f;
    c.r.set_paint(filho, pfilho);
    std::strcpy(c.comps.style_of(filho).text, "Push");

    c.r.draw_document(c.doc, c.layout, c.trans);

    // o scroll: fill + 4 bandas + o THUMB (value 0 → ty=0; th = 0.35·220
    // = 77 à direita x = 300−5)
    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 300.f, 220.f));
    EXPECT(quads5(s) >= 6u);
    EXPECT(rectEq5(quad5(s, 5), 295.f, 0.f, 3.f, 77.f));

    // O FILHO CLIPADO: o fill do botão (0,170,240,72) corta em y≤220 → a
    // ALTURA emitida é 50 (a prova do clip do contentor)
    const RectQ5 qfilho = quad5(s, 6);
    EXPECT(rectEq5(qfilho, 0.f, 170.f, 240.f, 50.f));
    // o texto do filho PASSA (y 200..212 ≤ 220): 4 glifos
    EXPECT(quads5(c.r.glyphsForTest()) == 4u);

    // O FILHO FORA do scroll: um botão a y=300 NÃO emite (clip vazio)
    const UID fora = add_component(c.doc, c.layout, c.comps, c.r,
                                   ComponentKind::Button, sc);
    st.offsets = {0.f, 0.f, 300.f, 0.f};   // left, right, TOP, bottom
    c.layout.set_style(c.doc, fora, st);
    PaintStyle pfora = c.r.find_paint(fora) ? *c.r.find_paint(fora)
                                            : component_default_paint(
                                                  ComponentKind::Button);
    pfora.radius = 0.f;
    c.r.set_paint(fora, pfora);
    std::strcpy(c.comps.style_of(fora).text, "");
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(c.r.stats().clip_rejected >= 1u);
    EXPECT(quads5(c.r.glyphsForTest()) == 4u);   // só o filho de dentro

    // o THUMB pela fracção: value 0.5 → ty = (220−77)·0.5 = 71.5
    c.comps.style_of(sc).value = 0.5f;
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 5), 295.f, 71.5f, 3.f, 77.f));
}

// ===========================================================================
// 15 — AS PELES DO PAINEL/VIDRO/COLUNA/LINHA (os contentores da F2)
// ===========================================================================
TEST(ui2_component_pele_painel_vidro_colunas) {
    // o PAINEL: fill + moldura 1px (a banda 4 do fill)
    CompCenario c;
    const UID p = c.cria(ComponentKind::Panel, 0.f, 0.f, 320.f, 180.f);
    (void)p;
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.solidsForTest()) == 5u);
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 0), 0.f, 0.f, 320.f, 180.f));
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 1), 0.f, 0.f, 320.f, 1.f));
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 2), 0.f, 179.f, 320.f, 1.f));
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 3), 0.f, 1.f, 1.f, 178.f));
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 4), 319.f, 1.f, 1.f, 178.f));

    // o PAINEL COM TEXTURA (a ref no estilo): o quad texturizado + moldura
    std::strcpy(c.comps.style_of(p).image_ref, "valida");
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(c.r.stats().image_quads >= 1u);
    EXPECT(quads5(c.r.solidsForTest()) == 4u);   // só a moldura (sem fill)

    // O VIDRO: o fill translúcido α 0.55 (a determinística: o vidro é o
    // alfa, zero blur por frame)
    CompCenario c2;
    const UID vidro = c2.cria(ComponentKind::GlassPanel, 0.f, 0.f, 320.f, 180.f);
    (void)vidro;
    c2.r.draw_document(c2.doc, c2.layout, c2.trans);
    EXPECT(quads5(c2.r.solidsForTest()) == 5u);
    float cor[4];
    cor5(c2.r.solidsForTest(), 0, cor);
    EXPECT(corEq5(cor, kCard5[0], kCard5[1], kCard5[2], 0.55f));
    // com a OPACIDADE do componente: 0.5 × 0.55 = 0.275 (a cura do D11)
    c2.comps.style_of(vidro).alpha = 0.5f;
    c2.r.begin_frame(1280.f, 720.f);
    c2.r.draw_document(c2.doc, c2.layout, c2.trans);
    cor5(c2.r.solidsForTest(), 0, cor);
    EXPECT(corEq5(cor, kCard5[0], kCard5[1], kCard5[2], 0.275f));

    // a COLUNA/LINHA: o fundo dos contentores + os FILHOS empilhados pela
    // F2 (o contentor de nascimento tem padding 8)
    CompCenario c3;
    const UID col = add_component(c3.doc, c3.layout, c3.comps, c3.r,
                                  ComponentKind::Column, c3.raiz);
    (void)col;
    const UID lbl = add_component(c3.doc, c3.layout, c3.comps, c3.r,
                                   ComponentKind::Label, col);
    const UID btn = add_component(c3.doc, c3.layout, c3.comps, c3.r,
                                   ComponentKind::Button, col);
    // o texto da label e do botão desligado (a prova é o empilhamento)
    c3.comps.style_of(lbl).text[0] = '\0';
    c3.comps.style_of(btn).text[0] = '\0';
    c3.r.draw_document(c3.doc, c3.layout, c3.trans);
    // a coluna 280×200 centrada (500,260); os filhos (240 de largura)
    // ancoram ao TOPO do conteúdo (padding 8): label (508,268), botão
    // logo abaixo (268+44 = 312)
    const Rect* rl = c3.layout.find_rect(lbl);
    const Rect* rb = c3.layout.find_rect(btn);
    ASSERT(rl != nullptr && rb != nullptr);
    EXPECT(peq5(rl->pos.x, 500.f + 8.f, 0.1f));
    EXPECT(peq5(rl->pos.y, 260.f + 8.f, 0.1f));
    EXPECT(peq5(rl->size.w, 240.f) && peq5(rl->size.h, 44.f));
    EXPECT(peq5(rb->pos.x, 500.f + 8.f, 0.1f));
    EXPECT(peq5(rb->pos.y, 260.f + 8.f + 44.f, 0.1f));
    EXPECT(peq5(rb->size.h, 72.f));
}

// ===========================================================================
// 16 — AS PELES DO JOYSTICK E DOS CONTROLOS DE TOQUE (o composto)
// ===========================================================================
TEST(ui2_component_pele_joystick_touchcontrols) {
    // o JOYSTICK 240×240: a base (quadro 2R com moldura 2px) + o ponto
    // central + o knob 44 quadrado ao centro
    CompCenario c;
    const UID joy = c.cria(ComponentKind::Joystick, 0.f, 0.f, 240.f, 240.f);
    (void)joy;
    c.r.draw_document(c.doc, c.layout, c.trans);

    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(quads5(s) == 10u);
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 240.f, 2.f));     // base topo
    EXPECT(rectEq5(quad5(s, 1), 0.f, 238.f, 240.f, 2.f));    // base fundo
    EXPECT(rectEq5(quad5(s, 2), 0.f, 2.f, 2.f, 236.f));      // base esq
    EXPECT(rectEq5(quad5(s, 3), 238.f, 2.f, 2.f, 236.f));    // base dir
    EXPECT(rectEq5(quad5(s, 4), 119.f, 119.f, 2.f, 2.f));    // o ponto
    EXPECT(rectEq5(quad5(s, 5), 98.f, 98.f, 44.f, 44.f));    // o knob
    EXPECT(rectEq5(quad5(s, 6), 98.f, 98.f, 44.f, 1.f));     // knob moldura
    EXPECT(rectEq5(quad5(s, 7), 98.f, 141.f, 44.f, 1.f));
    EXPECT(rectEq5(quad5(s, 8), 98.f, 99.f, 1.f, 42.f));
    EXPECT(rectEq5(quad5(s, 9), 141.f, 99.f, 1.f, 42.f));

    // o KNOB DESLOCADO (knob_x = 1): o alcance = R − ks/2 = 98 → o knob
    // desloca-se a x = 120+98−22 = 196
    c.comps.style_of(joy).knob_x = 1.f;
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 5), 196.f, 98.f, 44.f, 44.f));
    // FORA do alcance (knob_x = 2): CLAMPADO ao mesmo sítio
    c.comps.style_of(joy).knob_x = 2.f;
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 5), 196.f, 98.f, 44.f, 44.f));

    // OS CONTROLOS DE TOQUE (480×240 a (30,50)): o joystick à esquerda
    // (joyR = 108, centro a x = 30+105.6 = 135.6) + os DOIS botões à
    // direita (96×76.8; o de cima a y=56, o de baixo a 207.2) com rótulos
    CompCenario c2;
    const UID tc = c2.cria(ComponentKind::TouchControls, 30.f, 50.f, 480.f,
                            240.f);
    (void)tc;
    c2.r.draw_document(c2.doc, c2.layout, c2.trans);
    // a base: (135.6−108, 120−108+50) = (27.6, 62) 216×216 com moldura 2px
    const QuadBatch& s2 = c2.r.solidsForTest();
    EXPECT(quads5(s2) == 18u);
    EXPECT(rectEq5(quad5(s2, 0), 27.6f, 62.f, 216.f, 2.f, 0.05f));
    EXPECT(rectEq5(quad5(s2, 4), 134.6f, 169.f, 2.f, 2.f, 0.05f));
    // o knob: (135.6−22, 170−22) = (113.6, 148) 44×44
    EXPECT(rectEq5(quad5(s2, 5), 113.6f, 148.f, 44.f, 44.f, 0.05f));
    // o 1.º BOTÃO: bX = 30+480−96−6 = 414; y = 56 — moldura 2px
    EXPECT(rectEq5(quad5(s2, 10), 408.f, 56.f, 96.f, 2.f, 0.05f));
    // os RÓTULOS: «JUMP» (4) + «ACAO2» (5) = 9 glifos
    EXPECT(quads5(c2.r.glyphsForTest()) == 9u);
}

// ===========================================================================
// 17 — A HIERARQUIA E A ORDEM DE DESENHO (o z-order é a ordem dos filhos)
// ===========================================================================
TEST(ui2_component_hierarquia_e_ordem) {
    CompCenario c;
    // três botões de texturas diferentes (o fill de cada um é o marcador)
    const float pos[3][4] = {{0.f, 0.f, 240.f, 72.f},
                              {0.f, 100.f, 100.f, 40.f},
                              {0.f, 200.f, 60.f, 30.f}};
    UID ids[3];
    for (int i = 0; i < 3; ++i) {
        ids[i] = add_component(c.doc, c.layout, c.comps, c.r,
                               ComponentKind::Button, c.raiz);
        LayoutStyle st;
        st.anchors = Anchors::preset(AnchorPreset::TopLeft);
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {pos[i][2], pos[i][3]};
        st.offsets = {pos[i][0], 0.f, pos[i][1], 0.f};  // left,right,top,bottom
        c.layout.set_style(c.doc, ids[i], st);
        PaintStyle pb = *c.r.find_paint(ids[i]);
        pb.radius = 0.f;
        c.r.set_paint(ids[i], pb);
        c.comps.style_of(ids[i]).text[0] = '\0';   // sem texto: só quads
    }
    c.r.draw_document(c.doc, c.layout, c.trans);

    // cada botão emite 5 quads (fill + 4 bandas): os FILLS caem aos
    // índices 0, 5 e 10 — a ORDEM dos filhos é a ordem do desenho
    const QuadBatch& s = c.r.solidsForTest();
    EXPECT(quads5(s) == 15u);
    EXPECT(rectEq5(quad5(s, 0), 0.f, 0.f, 240.f, 72.f));
    EXPECT(rectEq5(quad5(s, 5), 0.f, 100.f, 100.f, 40.f));
    EXPECT(rectEq5(quad5(s, 10), 0.f, 200.f, 60.f, 30.f));

    // O REORDER muda o z (o contrato da F1): o 2.º vai ao fim → desenha
    // POR ÚLTIMO
    EXPECT(c.doc.reorder(ids[1], 2));
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 0), 0.f, 0.f, 240.f, 72.f));
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 5), 0.f, 200.f, 60.f, 30.f));
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 10), 0.f, 100.f, 100.f, 40.f));
}

// ===========================================================================
// 18 — AS TRANSFORMAÇÕES: os cantos do quad pela Mat2D da FASE 3
// ===========================================================================
TEST(ui2_component_transformacoes) {
    CompCenario c;
    // a (100,100): o quad RODADO fica INTEIRO dentro da área visível (o
    // clip do frame não o corta — a comparação com a F3 é EXACTA)
    const UID id = c.cria(ComponentKind::Button, 100.f, 100.f, 240.f, 72.f);
    c.comps.style_of(id).text[0] = '\0';
    TransformStyle tst;
    tst.rotation_deg = 90.f;   // o pivô 0.5/0.5 (o default)
    c.trans.set_transform(c.doc, id, tst);
    c.r.draw_document(c.doc, c.layout, c.trans);

    // os cantos do FILL (o quad 0) contra a própria try_transformed_quad
    Quad q;
    ASSERT(c.trans.try_transformed_quad(id, &q));
    // o AABB dos 8 valores do quad da F3
    float mnX = q.p[0].x, mxX = q.p[0].x, mnY = q.p[0].y, mxY = q.p[0].y;
    for (int k = 1; k < 4; ++k) {
        if (q.p[k].x < mnX) mnX = q.p[k].x;
        if (q.p[k].x > mxX) mxX = q.p[k].x;
        if (q.p[k].y < mnY) mnY = q.p[k].y;
        if (q.p[k].y > mxY) mxY = q.p[k].y;
    }
    const RectQ5 emitido = quad5(c.r.solidsForTest(), 0);
    EXPECT(peq5(emitido.x, mnX, 0.05f));
    EXPECT(peq5(emitido.y, mnY, 0.05f));
    EXPECT(peq5(emitido.w, mxX - mnX, 0.05f));
    EXPECT(peq5(emitido.h, mxY - mnY, 0.05f));

    // a escala: 0.5 sobre o pivô — o quad encolhe ao centro
    TransformStyle t2;
    t2.scale.x = 0.5f;
    t2.scale.y = 0.5f;
    c.trans.set_transform(c.doc, id, t2);
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    Quad q2;
    ASSERT(c.trans.try_transformed_quad(id, &q2));
    const RectQ5 e2 = quad5(c.r.solidsForTest(), 0);
    EXPECT(peq5(e2.w, 120.f, 0.05f));   // 240·0.5
    EXPECT(peq5(e2.h, 36.f, 0.05f));
}

// ===========================================================================
// 19 — A VISIBILIDADE E A OPACIDADE (a cura do defeito D11 da auditoria)
// ===========================================================================
TEST(ui2_component_visibilidade_e_opacidade) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::Button, 0.f, 0.f, 240.f, 72.f);
    c.comps.style_of(id).text[0] = '\0';
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.solidsForTest()) == 5u);

    // INVISÍVEL (a pintura): NADA emite (o contrato visual da ordem)
    PaintStyle p = *c.r.find_paint(id);
    p.visible = false;
    c.r.set_paint(id, p);
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.solidsForTest()) == 0u);
    EXPECT(quads5(c.r.glyphsForTest()) == 0u);

    // A OPACIDADE (o campo MORTO no sistema antigo — AQUI desenha):
    // 0.5 multiplica o alfa de TODAS as cores
    p.visible = true;
    c.r.set_paint(id, p);
    c.comps.style_of(id).alpha = 0.5f;
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    float cor[4];
    cor5(c.r.solidsForTest(), 0, cor);
    EXPECT(corEq5(cor, kCard5[0], kCard5[1], kCard5[2], 0.5f));
    cor5(c.r.solidsForTest(), 1, cor);
    EXPECT(corEq5(cor, kBorda5[0], kBorda5[1], kBorda5[2], 0.5f));

    // NaN no alfa → 0 (o clamp01 da casa: determinístico)
    c.comps.style_of(id).alpha = std::nanf("");
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);
    cor5(c.r.solidsForTest(), 0, cor);
    EXPECT(corEq5(cor, kCard5[0], kCard5[1], kCard5[2], 0.f));
}

// ===========================================================================
// 20 — COMPONENTES ANINHADOS: o cartão > a coluna > os filhos empilhados
// ===========================================================================
TEST(ui2_component_aninhados) {
    CompCenario c;
    const UID card = c.cria(ComponentKind::Card, 0.f, 0.f, 300.f, 160.f);
    std::strcpy(c.comps.style_of(card).text, "");
    const UID col = add_component(c.doc, c.layout, c.comps, c.r,
                                  ComponentKind::Column, card);
    LayoutStyle stc;
    stc.anchors = Anchors::preset(AnchorPreset::TopLeft);
    stc.width_mode = SizeMode::Fixed;
    stc.height_mode = SizeMode::Fixed;
    stc.fixed = {280.f, 120.f};
    stc.container = vv::ui2::ContainerKind::Column;
    stc.padding = {8.f, 8.f, 8.f, 8.f};
    c.layout.set_style(c.doc, col, stc);
    const UID lbl = add_component(c.doc, c.layout, c.comps, c.r,
                                   ComponentKind::Label, col);
    const UID btn = add_component(c.doc, c.layout, c.comps, c.r,
                                   ComponentKind::Button, col);
    PaintStyle pb = *c.r.find_paint(btn);
    pb.radius = 0.f;
    c.r.set_paint(btn, pb);
    c.comps.style_of(btn).text[0] = '\0';

    c.r.draw_document(c.doc, c.layout, c.trans);

    // o empilhamento (a F2): a coluna a (0,30) do cartão... o cartão está a
    // (0,0); a coluna ancora TopLeft ao CONTEÚDO do cartão — sem padding do
    // cartão (o default do card não tem): a coluna a (0,0)+offsets 0 do
    // estilo NÃO DEFINIDO no add (o default é centrado!) — po-mo-la:
    LayoutStyle stl = c.layout.style_of(lbl);
    stl.anchors = Anchors::preset(AnchorPreset::TopLeft);
    stl.offsets = Offsets{};
    c.layout.set_style(c.doc, lbl, stl);
    LayoutStyle stb = c.layout.style_of(btn);
    stb.anchors = Anchors::preset(AnchorPreset::TopLeft);
    stb.offsets = Offsets{};
    c.layout.set_style(c.doc, btn, stb);
    c.r.begin_frame(1280.f, 720.f);
    c.r.draw_document(c.doc, c.layout, c.trans);

    // os FILHOS da coluna: label (8,8+... — a coluna está ONDE? o add
    // default pô-la centrada no cartão: (10,20) do 300×160 → os filhos
    // empilham no conteúdo dela (padding 8): (18,28) e (18,28+44)
    const Rect* rl = c.layout.find_rect(lbl);
    const Rect* rb = c.layout.find_rect(btn);
    ASSERT(rl != nullptr && rb != nullptr);
    EXPECT(peq5(rl->size.w, 240.f));
    EXPECT(peq5(rb->pos.y, rl->pos.y + 44.f, 0.1f));   // empilhados
    EXPECT(peq5(rb->pos.x, rl->pos.x, 0.1f));
    // TUDO desenhado: cartão (fill+4 bandas+separador = 6) + coluna (fill+
    // 4 = 5) + label (0 sólidos, 5 glifos) + botão (fill+4 = 5)
    EXPECT(quads5(c.r.solidsForTest()) == 16u);
    EXPECT(quads5(c.r.glyphsForTest()) == 5u);
    // a integridade da F1 segue viva com tudo montado
    EXPECT(c.doc.validate());
}

// ===========================================================================
// 21 — A REMOÇÃO E A LIMPEZA DE REGISTOS (a varredura de órfãos)
// ===========================================================================
TEST(ui2_component_remocao_limpeza) {
    CompCenario c;
    const UID a = c.cria(ComponentKind::Button, 0.f, 0.f, 240.f, 72.f);
    const UID b = c.cria(ComponentKind::Button, 100.f, 0.f, 240.f, 72.f);
    c.comps.style_of(a).text[0] = '\0';
    c.comps.style_of(b).text[0] = '\0';
    EXPECT(c.comps.size() == 2u);

    // a REMOÇÃO do documento NÃO limpa as tabelas sozinha (o contrato das
    // F2/F3/F4 — o esquecimento é do chamador ou da VARREDURA)
    EXPECT(c.doc.remove(b));
    EXPECT(c.comps.size() == 2u);
    EXPECT(c.comps.find_style(b) != nullptr);   // o registo órfão existe

    // o desenho segue HONESTO: o nó removido não está na árvore — nunca é
    // visitado (nada emite por ele)
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.solidsForTest()) == 5u);   // só o botão «a»

    // A VARREDURA: o registo do UID removido sai da tabela
    EXPECT(c.comps.sweep_orphans(c.doc) == 1u);
    EXPECT(c.comps.size() == 1u);
    EXPECT(c.comps.find_style(b) == nullptr);
    EXPECT(c.comps.stats().orphans_swept == 1u);

    // o FORGET explícito + o CLEAR (as ferramentas do editor)
    c.comps.forget(a);
    EXPECT(c.comps.size() == 0u);
    const UID d = add_component(c.doc, c.layout, c.comps, c.r,
                               ComponentKind::Label, c.raiz);
    (void)d;
    EXPECT(c.comps.size() == 1u);
    c.comps.clear();
    EXPECT(c.comps.size() == 0u);
}

// ===========================================================================
// 22 — A COMPATIBILIDADE COM AS FASES 1–4 (a pintura genérica EXACTA; as
// consultas das F1/F2/F3 intocadas pelo desenho dos componentes)
// ===========================================================================
TEST(ui2_component_compat_fases_1_4) {
    // (a) SEM tabela de componentes: o comportamento da FASE 4 EXACTO — um
    // nó com SÓ pintura emite o state_rect genérico de sempre
    CompCenario c;
    const UID id = add_component(c.doc, c.layout, c.comps, c.r,
                                 ComponentKind::Button, c.raiz);
    c.comps.forget(id);   // o nó fica SÓ com a pintura (o caminho da F4)
    LayoutStyle st;
    st.anchors = Anchors::preset(AnchorPreset::TopLeft);
    st.width_mode = SizeMode::Fixed;
    st.height_mode = SizeMode::Fixed;
    st.fixed = {100.f, 50.f};
    c.layout.set_style(c.doc, id, st);
    PaintStyle p;   // o fill vermelho da prova
    for (int i = 0; i < 3; ++i) p.fill[i] = 0.f;
    p.fill[0] = 1.f;
    p.border_width = 1.f;
    c.r.set_paint(id, p);
    c.r.draw_document(c.doc, c.layout, c.trans);
    EXPECT(quads5(c.r.solidsForTest()) == 5u);   // fill + 4 bandas da F4
    float cor[4];
    cor5(c.r.solidsForTest(), 0, cor);
    EXPECT(corEq5(cor, 1.f, 0.f, 0.f, 1.f));

    // (b) AS CONSULTAS das F1/F2/F3 SEGUEM EXACTAS com o desenho montado
    CompCenario c2;
    const UID id2 = c2.cria(ComponentKind::Button, 0.f, 0.f, 240.f, 72.f);
    std::strcpy(c2.comps.style_of(id2).text, "");
    c2.r.draw_document(c2.doc, c2.layout, c2.trans);   // o layout corre DENTRO
    const Rect* rAntes = c2.layout.find_rect(id2);
    ASSERT(rAntes != nullptr);
    const Rect antes = *rAntes;
    c2.r.begin_frame(1280.f, 720.f);
    c2.r.draw_document(c2.doc, c2.layout, c2.trans);
    const Rect* depois = c2.layout.find_rect(id2);
    ASSERT(depois != nullptr);
    EXPECT(peq5(depois->pos.x, antes.pos.x));
    EXPECT(peq5(depois->size.w, antes.size.w));
    EXPECT(c2.doc.validate());   // a F1 viva
    EXPECT(quads5(c2.r.solidsForTest()) == 5u);

    // o MOVE da F1 + o re-layout da F2 + a re-passagem da F3 funcionam com
    // os componentes montados (a coexistência afiada)
    EXPECT(c2.doc.move(id2, c2.raiz));   // já era filho: move re-anexa ao fim
    c2.layout.invalidate(c2.doc, id2);
    c2.r.begin_frame(1280.f, 720.f);
    c2.r.draw_document(c2.doc, c2.layout, c2.trans);
    EXPECT(quads5(c2.r.solidsForTest()) == 5u);
}

// ===========================================================================
// 23 — ZERO ALOCAÇÕES POR FRAME EM ESTADO ESTÁVEL (o contador do ASan; a
// build plain afere a ESTRUTURA: os MESMOS objectos por frame)
// ===========================================================================
TEST(ui2_component_zero_alocacoes_frame) {
    CompCenario c;
    const UID id = c.cria(ComponentKind::Button, 0.f, 0.f, 240.f, 72.f);
    (void)id;
    const UID id2 = c.cria(ComponentKind::Slider, 0.f, 100.f, 320.f, 48.f);
    c.comps.style_of(id2).value = 0.5f;
    (void)id2;
    const UID id3 = c.cria(ComponentKind::Article, 0.f, 200.f, 360.f, 200.f);
    (void)id3;

    c.r.draw_document(c.doc, c.layout, c.trans);   // o aquecimento
    const std::size_t quads_frio = quads5(c.r.solidsForTest());
    EXPECT(quads_frio > 0u);

    // o frame ESTÁVEL medido: a rede de bytes vivos NÃO muda
    c.r.begin_frame(1280.f, 720.f);
    const long antes = heap_vivo5();
    c.r.draw_document(c.doc, c.layout, c.trans);
    const long depois = heap_vivo5();
    if (antes >= 0L && depois >= 0L) {
        EXPECT(antes == depois);   // ZERO bytes novos no estado estável
    }
    // os MESMOS quads, o MESMO conteúdo (a determinística da pele)
    EXPECT(quads5(c.r.solidsForTest()) == quads_frio);
}

// ===========================================================================
// 24 — O RAIO DEFAULT DO BOTÃO: a escada económica (19 quads + 4 bandas)
// — o nascimento com radius 8 (kRadiusCard) é o look da casa
// ===========================================================================
TEST(ui2_component_raio_default_do_nascimento) {
    CompCenario c;
    const UID id = add_component(c.doc, c.layout, c.comps, c.r,
                                 ComponentKind::Button, c.raiz);
    (void)id;   // SEM override de raio: o default do nascimento (8)
    LayoutStyle st = component_default_layout(ComponentKind::Button);
    st.anchors = Anchors::preset(AnchorPreset::TopLeft);
    st.offsets = Offsets{};
    c.layout.set_style(c.doc, id, st);
    std::strcpy(c.comps.style_of(id).text, "");
    c.r.draw_document(c.doc, c.layout, c.trans);

    // o fill ARREDONDADO: o corpo em CRUZ (3) + 4 passos × 4 cantos = 19;
    // + a moldura 2px (4 bandas) = 23 quads no total
    EXPECT(quads5(c.r.solidsForTest()) == 23u);
    // o corpo: a coluna central (8..232) e as faixas laterais
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 0), 8.f, 0.f, 224.f, 72.f));
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 1), 0.f, 8.f, 8.f, 56.f));
    EXPECT(rectEq5(quad5(c.r.solidsForTest(), 2), 232.f, 8.f, 8.f, 56.f));
}

// ===========================================================================
// 25 — DESEMPENHO: a passagem completa com as peles 101/501/1001 (medida
// do hospedeiro, a ORDEM DE GRANDEZA — não a promessa de FPS no C33)
// ===========================================================================
static void caso_componente_perf(int colunas, int folhas, const char* rotulo) {
    UIDocument doc("perf");
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponentStyles comps;
    UIRenderer r;
    r.init();
    FonteFalsa5 fonte;
    ImagensFalsas5 imgs{{"valida", 7u, 100u, 50u}};
    UIAsset assets;
    assets.set_font(&fonte);
    assets.set_images(&imgs);
    r.set_assets(&assets);
    r.set_component_styles(&comps);
    r.begin_frame(1280.f, 720.f);

    UIComponent* raiz = doc.add_root("painel", "");
    LayoutStyle stR;
    stR.width_mode = SizeMode::Fixed;
    stR.height_mode = SizeMode::Fixed;
    stR.fixed = {1280.f, 720.f};
    layout.set_style(doc, raiz->id(), stR);
    comps.set_style(raiz->id(), component_default_style(ComponentKind::Panel));
    r.set_paint(raiz->id(), component_default_paint(ComponentKind::Panel));

    for (int cc = 0; cc < colunas; ++cc) {
        const UID col = add_component(doc, layout, comps, r,
                                      ComponentKind::Column, raiz->id());
        LayoutStyle stC;
        stC.anchors = Anchors::preset(AnchorPreset::TopLeft);
        stC.width_mode = SizeMode::Fixed;
        stC.height_mode = SizeMode::Fixed;
        stC.fixed = {200.f, 40.f};
        stC.offsets = {static_cast<float>(cc) * 8.f, 0.f, 0.f, 0.f};
        layout.set_style(doc, col, stC);
        for (int l = 0; l < folhas; ++l) {
            const UID f = add_component(doc, layout, comps, r,
                                         ComponentKind::Button, col);
            LayoutStyle stF;
            stF.anchors = Anchors::preset(AnchorPreset::TopLeft);
            stF.width_mode = SizeMode::Fixed;
            stF.height_mode = SizeMode::Fixed;
            stF.fixed = {120.f, 40.f};
            layout.set_style(doc, f, stF);
            comps.style_of(f).text[0] = '\0';   // sem texto: quads puros
        }
    }
    const int total = 1 + colunas + colunas * folhas;

    r.draw_document(doc, layout, trans);   // o aquecimento (as páginas)

    // a MÉDIA de 20 passagens (chrono steady_clock)
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) {
        r.begin_frame(1280.f, 720.f);
        r.draw_document(doc, layout, trans);
    }
    auto t1 = std::chrono::steady_clock::now();
    const double us =
        std::chrono::duration<double, std::micro>(t1 - t0).count() / 20.0;
    std::printf("  [perf] %s nós: %.1f µs/passagem completa (componentes)\n",
                rotulo, us);
    EXPECT(us > 0.0);
    EXPECT(total > 0);
}

TEST(ui2_component_desempenho_100) {
    caso_componente_perf(10, 9, "101");
}
TEST(ui2_component_desempenho_500) {
    caso_componente_perf(50, 9, "501");
}
TEST(ui2_component_desempenho_1000) {
    caso_componente_perf(100, 9, "1001");
}

