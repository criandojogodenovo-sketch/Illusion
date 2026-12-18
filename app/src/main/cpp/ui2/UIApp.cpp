// ui2/UIApp.cpp — ILLUSION UI 2.0 (FASE 6 — a integração na aplicação).
//
// O HOSPEDEIRO: a montagem no INIT_WINDOW (os adaptadores sobre o atlas e o
// GpuAssets de SEMPRE), o documento dos 17 componentes VIVOS, o input pela
// MÁSCARA de slots reclamados (o MESMO contrato do claimed/gizmoClaimed do
// main.cpp), o desenho ENTRE o fim da UI antiga e o endFrame do Renderer
// (o ponto registrado no RELATORIO-UI2-FASE5 §5) e o desmonte no
// TERM_WINDOW (os ids GL morreram — o cache de refs limpa).
//
// O INPUT usa o caminho do picking contratado pela FASE 3 (try_global_to_local:
// o toque lógico → o espaço do CONTEÚDO do nó) e escreve o estado NAS
// TABELAS LATERAIS de sempre (ComponentStyle da F5 + PaintStyle da F4) —
// não há estado paralelo: o que o feed escreve é o que o draw_document lê.
//
// O SCROLL desloca o conteúdo pela TABELA do layout da F2 (o offset do
// painel interno + invalidate: a passagem incremental re-arranja em µs) —
// clipping EXACTO (o rect move no MESMO espaço lógico do clip; zero
// aproximação de matriz), sem tocar o núcleo.
//
// O TEXTINPUT recebe o IME DO SISTEMA pela fila da casa (platform/ImeQueue.h
// — o MESMO mecanismo do editor de script/texto), mostrado/escondido pelos
// hooks que o main liga à StorageBridge.
#include "ui2/UIApp.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "platform/ImeQueue.h"
#include "platform/InputState.h"

namespace vv {
namespace ui2 {

namespace {

/// O clamp simétrico ±1 (o piso determinístico da casa — a F5 usa-o na
/// pele; o feed usa-o no knob: NaN → 0 pelo mesmo contrato).
inline float clamp11_local(float v) noexcept {
    if (!(v == v)) return 0.f;
    if (v < -1.f) return -1.f;
    return (v > 1.f) ? 1.f : v;
}

/// O painel dos 17: as dimensões (unidades LÓGICAS — o palco 1280×720 da
/// FASE 2; em qualquer ecrã físico o Expand escala e CENTRA sozinho).
constexpr float kPainelW = 340.f;
constexpr float kPainelHAberto = 600.f;
constexpr float kPainelHFechado = 42.f;
constexpr float kMargem = 12.f;

/// O rótulo dos 17 do painel (o Card título).
constexpr char kTitulo[] = "UI 2.0 — integração";

/// O texto do Artigo (o wrap guloso da F5 testa o multilinha a sério).
constexpr char kArtigo[] =
    "A FASE 6 liga o UI 2.0 ao ciclo real: cada componente vive na"
    " unica arvore, o estado nas tabelas laterais e o desenho no"
    " renderer de sempre.";

/// Escreve um texto no buffer FIXO do ComponentStyle (trunca honesto).
void set_texto(ComponentStyle& st, const char* s) {
    std::snprintf(st.text, sizeof(st.text), "%s", s);
}

/// A linha N (0-based) de um texto multilinha por '\n' (o formato da F5).
int conta_linhas(const char* s) {
    int n = 1;
    for (const char* p = s; *p != '\0'; ++p) {
        if (*p == '\n') {
            ++n;
        }
    }
    return n;
}

} // namespace

// ---------------------------------------------------------------------------
// ciclo de vida
// ---------------------------------------------------------------------------
void UIApp::init(const FontAtlas* fonte, GpuAssets* gpu, std::uint32_t neutra,
                 float w, float h, const SafeAreaInsets& insets) {
    term();   // desmonte idempotente (a reentrada do android_main cai AQUI)

    fonteAdaptador_ = FontAtlasSource(fonte);
    imagensAdaptador_ = GpuAssetsSource(gpu, neutra);
    assets_.set_font(&fonteAdaptador_);
    assets_.set_images(&imagensAdaptador_);

    rend_.set_assets(&assets_);
    rend_.set_component_styles(&comps_);
    rend_.init();

    build_document_();
    resize(w, h, insets);
    layout_.layout(doc_);   // a PRIMEIRA passagem completa (o hit-test do 1.º frame)
    trans_.update(doc_, layout_);
    ready_ = true;
}

void UIApp::term() {
    ready_ = false;
    focused_ = UID{};
    // a SESSÃO morre com o desmonte (a remontagem é LIMPA: o painel volta
    // FECHADO, o contador a zero — a reentrada/TERM→INIT nunca herda o
    // estado da sessão morta; a MESMA honra do reset do android_main)
    expanded_ = false;
    taps_ = 0;
    actions_ = 0;
    lastClaim_ = 0;
    assets_.clear_cache();   // os ids GL morreram no TERM_WINDOW (a casa: cache ≠ verdade)
    // o documento e as tabelas laterais limpam para a remontagem limpa
    if (doc_.root() != nullptr) {
        doc_.remove(doc_.root()->id());
    }
    comps_.clear();
    layout_.clear();
    trans_.clear();
    rend_.clear_paints();
    for (Track& t : track_) {
        t = Track{};
    }
}

void UIApp::resize(float w, float h, const SafeAreaInsets& insets) {
    ViewportResolver& r = layout_.viewport();
    r.set_viewport(w, h);
    r.set_safe_area(insets);
    // O MAPA lógico→físico da submissão (a matriz do frame do draw):
    // físico = origem + lógico·escala — o Expand da FASE 2, a MESMA conta
    // que o resolvedor aferva nos seus 4 viewports.
    const Vec2 o = r.physical_origin();
    const float s = r.scale();
    frameMat_ = Mat2D::translation(o.x, o.y) * Mat2D::scaling(s, s);
}

void UIApp::dock(float vrX, float vrY, float vrW, float vrH) {
    dockVr_[0] = vrX;   // o rect CORRENTE (o expandir re-acoda com este)
    dockVr_[1] = vrY;
    dockVr_[2] = vrW;
    dockVr_[3] = vrH;
    dockValid_ = true;
    if (!ready_ || root_.value() == 0) {
        return;
    }
    const ViewportResolver& r = layout_.viewport();
    const Rect area = r.safe_area_logical();
    float alvoX = area.right();   // o canto inf.-dir. (o alvo físico→lógico)
    float alvoY = area.bottom();
    if (vrW > 8.f && vrH > 8.f) {
        // o canto INFERIOR direito da JANELHA 3D em lógico (o MESMO mapa
        // do draw): em BAIXO — longe do chrome do topo (toolbar + o
        // vpchrome flutuante) e das sondas do gizmo do editor (o sítio
        // calmo do viewport; a casa dos overlays que não estorvam)
        const Vec2 br = r.to_logical(vrX + vrW, vrY + vrH);
        alvoX = br.x;
        alvoY = br.y;
    }
    // a raiz é PONTO-ÂNCORA ao canto inf.-dir. da área segura: os offsets
    // são DISTÂNCIAS ÀS ARESTAS da área (a margem e a ALTURA CORRENTE do
    // painel — o dock re-avalia a cada frame: o expandir re-acoda sozinho)
    LayoutStyle& st = layout_.style_of(root_);
    const float offL =
        (alvoX - kMargem - kPainelW) - (area.pos.x + area.size.w);
    const float offT =
        (alvoY - kMargem - st.fixed.h) - (area.pos.y + area.size.h);
    if (std::fabs(st.offsets.left - offL) > 0.25f ||
        std::fabs(st.offsets.top - offT) > 0.25f) {
        st.offsets.left = offL;
        st.offsets.top = offT;
        layout_.invalidate(doc_, root_);
    }
}

// ---------------------------------------------------------------------------
// o documento dos 17 (a montagem — por OPERAÇÃO, nunca por frame)
// ---------------------------------------------------------------------------
void UIApp::build_document_() {
    // A RAIZ: o painel de VIDRO ancorado ao canto INFERIOR direito da
    // JANELHA 3D (o dock por frame segue o viewRect — em baixo: longe do
    // chrome do topo (toolbar/vpchrome flutuante) e das sondas do gizmo
    // do editor; a ÁREA SEGURA FÍSICA entra no resize)
    root_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::GlassPanel);
    {
        LayoutStyle& st = layout_.style_of(root_);
        st.anchors = Anchors::preset(AnchorPreset::BottomRight);
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {kPainelW, kPainelHFechado};
        st.offsets.left = -(kPainelW + kMargem);
        st.offsets.top = -(kPainelHFechado + kMargem);
        st.area = AreaRef::SafeArea;
        set_texto(comps_.style_of(root_), "");
    }

    // 1 — O BOTÃO QUE ABRE/FECHA (sempre visível: o footprint pequeno do
    // colapsado; o painel completo mora atrás dele)
    btnMenu_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Button, root_);
    {
        LayoutStyle& st = layout_.style_of(btnMenu_);
        st.anchors = {0.f, 0.f, 1.f, 0.f};   // x stretch · y ponto-topo
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 30.f;
        st.offsets = {8.f, 8.f, 6.f, 0.f};
        set_texto(comps_.style_of(btnMenu_), "UI 2.0 +");
    }

    // 2 — O CARTÃO do cabeçalho (título no topo + separador da F5)
    card_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Card, root_);
    {
        LayoutStyle& st = layout_.style_of(card_);
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 52.f;
        st.offsets = {10.f, 10.f, 42.f, 0.f};
        set_texto(comps_.style_of(card_), kTitulo);
    }

    // 3 — A COLUNA do conteúdo (o contentor da F2 empilha)
    coluna_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Column, root_);
    {
        LayoutStyle& st = layout_.style_of(coluna_);
        st.anchors = {0.f, 0.f, 1.f, 1.f};   // stretch x · stretch y (topo→fundo)
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Stretch;
        st.offsets = {10.f, 10.f, 102.f, 10.f};
        st.container = ContainerKind::Column;
        st.spacing = 6.f;
        st.padding = Insets{0.f, 0.f, 0.f, 0.f};
        st.child_align_h = HAlign::Start;
    }

    // 4 — O RÓTULO de estado (o alvo dos eventos do botão)
    lblEstado_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Label, coluna_);
    {
        LayoutStyle& st = layout_.style_of(lblEstado_);
        st.offsets = Offsets{};   // os offsets de NASCIMENTO saem (o achado
                                  // do teste: a re-ancoragem sem os limpar
                                  // estica à esquerda pelo offset negativo)
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 26.f;
        set_texto(comps_.style_of(lblEstado_), "toques: 0");
    }

    // 5 — O BOTÃO de acção (detecta o toque, produz o evento)
    btnContar_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Button, coluna_);
    {
        LayoutStyle& st = layout_.style_of(btnContar_);
        st.offsets = Offsets{};   // idem: o nascimento centrado sai
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 40.f;
        set_texto(comps_.style_of(btnContar_), "contar");
    }

    // 6 — O SLIDER (o trilho arrastável; conduz a barra de vida)
    slider_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Slider, coluna_);
    {
        LayoutStyle& st = layout_.style_of(slider_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 40.f;
        ComponentStyle& cs = comps_.style_of(slider_);
        cs.vmin = 0.f;
        cs.vmax = 1.f;
        cs.value = 0.6f;
    }

    // 7 — A BARRA DE VIDA (o valor SEGUE o slider — a actualização real
    // dos elementos durante a execução)
    barra_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::HealthBar, coluna_);
    {
        LayoutStyle& st = layout_.style_of(barra_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 26.f;
        comps_.style_of(barra_).value = 0.6f;
    }

    // 8 — O TOGGLE (o interruptor muda de estado)
    toggle_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Toggle, coluna_);
    {
        LayoutStyle& st = layout_.style_of(toggle_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 0.f, 0.f};   // ponto-esq (o align da coluna)
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {88.f, 44.f};
        comps_.style_of(toggle_).value = 1.f;
    }

    // 9 — O CAMPO DE TEXTO (o IME do Android pela fila da casa)
    campo_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::TextInput, coluna_);
    {
        LayoutStyle& st = layout_.style_of(campo_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 40.f;
        set_texto(comps_.style_of(campo_), "escreve…");
    }

    // 10 — O SCROLL (o clip + o thumb da F5; o CONTEÚDO desloca pela
    // tabela do layout: o offset do painel interno + invalidate)
    scroll_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Scroll, coluna_);
    {
        LayoutStyle& st = layout_.style_of(scroll_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 120.f;
        comps_.style_of(scroll_).value = 0.f;
    }

    // 11 — O PAINEL do conteúdo do scroll (o alvo do pan)
    painelScroll_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Panel, scroll_);
    {
        LayoutStyle& st = layout_.style_of(painelScroll_);
        st.offsets = Offsets{};   // o pan escreve AQUI (offsets.top = -pan)
        st.anchors = {0.f, 0.f, 1.f, 0.f};   // x stretch · y ponto-topo
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 320.f;
        st.offsets.top = 0.f;   // −pan (o feed escreve AQUI)
    }

    // 12 — A COLUNA do conteúdo scrollado
    colunaScroll_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Column, painelScroll_);
    {
        LayoutStyle& st = layout_.style_of(colunaScroll_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 1.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Stretch;
        st.container = ContainerKind::Column;
        st.spacing = 8.f;
        st.padding = Insets{8.f, 8.f, 8.f, 8.f};
        st.child_align_h = HAlign::Start;
    }

    // 13 — O MENU (as linhas; a linha escolhida vai ao value)
    menu_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Menu, colunaScroll_);
    {
        LayoutStyle& st = layout_.style_of(menu_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 96.f;
        set_texto(comps_.style_of(menu_), "um\ndois\ntrês");
        comps_.style_of(menu_).value = 0.f;
    }

    // 14 — O ARTIGO (o wrap por palavras da F5)
    artigo_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Article, colunaScroll_);
    {
        LayoutStyle& st = layout_.style_of(artigo_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 96.f;
        set_texto(comps_.style_of(artigo_), kArtigo);
    }

    // 15 — A IMAGEM (o contain da F4; a ref resolvida pelo GpuAssets de
    // SEMPRE — a inexistente fica no placeholder neutro COM cache de miss)
    imagem_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Image, colunaScroll_);
    {
        LayoutStyle& st = layout_.style_of(imagem_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 0.f, 0.f};
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {200.f, 96.f};
        std::snprintf(comps_.style_of(imagem_).image_ref,
                      sizeof(comps_.style_of(imagem_).image_ref), "%s",
                      "textures/ui2");
    }

    // 16 — A LINHA dos controlos (o contentor H da F2)
    linha_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Row, coluna_);
    {
        LayoutStyle& st = layout_.style_of(linha_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 110.f;
        st.container = ContainerKind::Row;
        st.spacing = 8.f;
        st.child_align_v = VAlign::Start;
    }

    // 17 — O JOYSTICK (a base + o knob; o knob segue o dedo)
    joystick_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Joystick, linha_);
    {
        LayoutStyle& st = layout_.style_of(joystick_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 0.f, 0.f};
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {100.f, 100.f};
        ComponentStyle& cs = comps_.style_of(joystick_);
        cs.knob_x = 0.f;
        cs.knob_y = 0.f;
    }

    // 18 — OS CONTROLOS DE TOQUE (o composto: joystick + 2 botões de acção)
    controlos_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::TouchControls, linha_);
    {
        LayoutStyle& st = layout_.style_of(controlos_);
        st.offsets = Offsets{};
        st.anchors = {1.f, 0.f, 1.f, 0.f};   // ponto-direita (fim da linha)
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {150.f, 100.f};
        set_texto(comps_.style_of(controlos_), "A\nB");
    }

    apply_expanded_state_();
    layout_.invalidate_all();   // a montagem: a próxima passagem é completa
}

void UIApp::apply_expanded_state_() {
    LayoutStyle& st = layout_.style_of(root_);
    st.fixed.h = expanded_ ? kPainelHAberto : kPainelHFechado;
    // os filhos do painel escondem-se no recolhido (o contrato da F4:
    // invisível não emite — e o hit-test da FASE 6 segue o MESMO contrato)
    const UID filhos[] = {card_, coluna_};
    for (UID f : filhos) {
        PaintStyle p = component_default_paint(ComponentKind::GlassPanel);
        const PaintStyle* cur = rend_.find_paint(f);
        if (cur != nullptr) {
            p = *cur;
        }
        p.visible = expanded_;
        rend_.set_paint(f, p);
    }
    set_texto(comps_.style_of(btnMenu_), expanded_ ? "UI 2.0 −" : "UI 2.0 +");
    layout_.invalidate_all();
    // o RE-DOCK imediato (a âncora é à aresta INFERIOR: a altura nova
    // cresce PARA CIMA no MESMO frame — sem o glitch de um frame fora do
    // sítio) + a PASSAGEM incremental AGORA (os rects novos chegam ao frame
    // corrente: o draw deste frame e o hit-test já vêem o painel aberto)
    if (dockValid_) {
        dock(dockVr_[0], dockVr_[1], dockVr_[2], dockVr_[3]);
    }
    layout_.layout_if_dirty(doc_);
    trans_.update_if_dirty(doc_, layout_);
}

// ---------------------------------------------------------------------------
// o input (o feed — os toques do glue, a máscara de claims da casa)
// ---------------------------------------------------------------------------
std::uint32_t UIApp::feed(const InputState& input) {
    std::uint32_t mask = 0;
    if (!ready_ || doc_.root() == nullptr) {
        lastClaim_ = 0;
        return mask;
    }
    // a geometria do input é a MESMA do desenho (as passagens contratadas;
    // nada sujo ⇒ zero trabalho — o atalho da F2)
    layout_.layout_if_dirty(doc_);
    trans_.update_if_dirty(doc_, layout_);

    // o IME do TextInput focado (o mecanismo do Android da casa)
    if (focused_.value() != 0) {
        ime::Event ev;
        while (ime::poll(ev)) {
            ComponentStyle& cs = comps_.style_of(focused_);
            if (ev.isText && !ev.text.empty()) {
                const std::size_t len = std::strlen(cs.text);
                const char* s = ev.text.c_str();
                std::size_t i = 0;
                while (s[i] != '\0' && len + i + 1 < sizeof(cs.text)) {
                    cs.text[len + i] = s[i];
                    ++i;
                }
                cs.text[len + i] = '\0';
            } else if (ev.key == ime::Key::Del) {
                std::size_t len = std::strlen(cs.text);
                while (len > 0 &&
                       (static_cast<unsigned char>(cs.text[len - 1]) & 0xC0u) ==
                           0x80u) {
                    --len;   // os bytes de continuação UTF-8 saem inteiros
                }
                if (len > 0) {
                    --len;
                }
                cs.text[len] = '\0';
            } else if (ev.key == ime::Key::Enter) {
                // o Enter fecha o campo (o fim da edição — o blur)
                focused_ = UID{};
                if (ime_ != nullptr) {
                    ime_(false, imeUser_);
                }
            }
        }
    }

    for (std::uint32_t slot = 0; slot < kSlots; ++slot) {
        if (input.pressed(slot)) {
            f32 px = 0.f, py = 0.f;
            input.pos(slot, px, py);
            const Vec2 pl = layout_.viewport().to_logical(px, py);
            Hit h;
            if (hit_test_(*doc_.root(), pl, &h)) {
                Track& t = track_[slot];
                t.uid = h.uid;
                t.kind = h.kind;
                t.last = pl;
                t.panBase = 0.f;
                t.joy = false;
                t.active = true;
                // a SUPERFÍCIE DESLOCÁVEL: o press num conteúdo NÃO
                // interactivo (o papel do artigo, o painel do fundo) DENTRO
                // do scroll é o PAN do contentor dono — o arrasto desloca o
                // conteúdo (a interacção natural do scroll; o menu é
                // interactivo: o toque na linha SELECCIONA, não pan)
                if (!h.interactive) {
                    for (const UIComponent* no = doc_.find(h.uid);
                         no != nullptr; no = no->parent()) {
                        if (no->id() == scroll_) {
                            t.kind = ComponentKind::Scroll;
                            t.uid = scroll_;
                            h.kind = ComponentKind::Scroll;
                            const LayoutStyle* st =
                                layout_.find_style(painelScroll_);
                            t.panBase =
                                (st != nullptr) ? -st->offsets.top : 0.f;
                            break;
                        }
                    }
                }
                // F7 — A ÂNCORA NO ESPAÇO LOCAL do alvo (o MESMO picking do
                // hit-test: o dy do pan e as fracções seguem CORRECTAS sob
                // rotação/escala do componente; sem matriz vinga o ponto
                // lógico — o degradar honesto, nunca um valor inventado)
                t.start = pl;
                Vec2 lc;
                if (trans_.try_global_to_local(t.uid, pl, &lc)) {
                    t.start = lc;
                }
                // F7 — o knob SEGUE o dedo DESDE o press (o joystick não
                // espera o 1.º move; o composto decide pela zona de
                // nascimento — a MESMA geometria da pele)
                if (t.kind == ComponentKind::Joystick) {
                    joy_atualiza_(t.uid, ComponentKind::Joystick, t.start);
                } else if (t.kind == ComponentKind::TouchControls) {
                    t.joy = joy_zona_(t.uid, t.start);
                    if (t.joy) {
                        joy_atualiza_(t.uid, ComponentKind::TouchControls,
                                      t.start);
                    }
                }
                mask |= (1u << slot);
                // o feedback visual do nascer do gesto (a pintura — F4)
                PaintStyle p = component_default_paint(h.kind);
                const PaintStyle* cur = rend_.find_paint(h.uid);
                if (cur != nullptr) {
                    p = *cur;
                }
                p.state = (h.kind == ComponentKind::Button ||
                           h.kind == ComponentKind::TouchControls)
                              ? VisualState::Pressed
                              : VisualState::Active;
                rend_.set_paint(h.uid, p);
            } else {
                track_[slot] = Track{};   // nasceu fora: NÃO reclama o slot
            }
        } else if (track_[slot].active && input.down(slot)) {
            // F7 — O CLAIM PERSISTE ENQUANTO O GESTO É NOSSO (o MESMO
            // contrato do feedTouchControls da casa: ownsSlot ⇒ reclama
            // TODOS os frames). Sem isto o updateCameraOrbit conta o dedo
            // do UI2 como LIVRE no meio do arrasto — o PINCH dispara com
            // o slider na mão (a auditoria F7 §D2 provou-o: um dedo no
            // orbit + o dedo do UI2 = zoom/pan fantasma da câmara).
            mask |= (1u << slot);
            // o MOVE do gesto reclamado
            f32 px = 0.f, py = 0.f;
            input.pos(slot, px, py);
            const Vec2 pl = layout_.viewport().to_logical(px, py);
            Track& t = track_[slot];
            t.last = pl;
            // F7 — o gesto no espaço LOCAL do alvo (insensível à
            // rotação/escala do componente — o MESMO picking do hit-test;
            // a identidade devolve o de sempre, o caminho F6 exacto)
            Vec2 lc = pl;
            (void)trans_.try_global_to_local(t.uid, pl, &lc);
            switch (t.kind) {
            case ComponentKind::Slider: {
                const Rect* r = layout_.find_rect(t.uid);
                if (r != nullptr && r->size.w > 1.f) {
                    const float frac = clamp01(lc.x / r->size.w);
                    ComponentStyle& cs = comps_.style_of(t.uid);
                    const float span = cs.vmax - cs.vmin;
                    cs.value = cs.vmin + frac * span;
                    // a LIGAÇÃO real: o slider conduz a barra (o elemento
                    // actualiza-se durante a execução)
                    comps_.style_of(barra_).value = cs.value;
                }
                break;
            }
            case ComponentKind::Joystick: {
                joy_atualiza_(t.uid, ComponentKind::Joystick, lc);
                break;
            }
            case ComponentKind::TouchControls: {
                // F7 — O JOYSTICK DO COMPOSTO SEGUE O DEDO: o press na
                // zona (t.joy) arma o knob ao arrasto — a pele da F5 já o
                // desenhava pelo knob_x/knob_y, o feed é que NUNCA o
                // escrevia (a auditoria F7 §D1: o relatório da F6 dizia
                // «segue o dedo», o código não fazia)
                if (t.joy) {
                    joy_atualiza_(t.uid, ComponentKind::TouchControls, lc);
                }
                break;
            }
            case ComponentKind::Scroll: {
                const Rect* r = layout_.find_rect(scroll_);
                const Rect* rp = layout_.find_rect(painelScroll_);
                if (r != nullptr && rp != nullptr) {
                    const float maxPan = rp->size.h - r->size.h;
                    if (maxPan > 1.f) {
                        // o arrasto SOBE o conteúdo (a âncora é o PRESS
                        // LOCAL do scroll — dy positivo = o dedo desceu = o
                        // pan diminui; F7: local ⇒ correcto sob rotação)
                        float pan = t.panBase + (t.start.y - lc.y);
                        if (pan < 0.f) {
                            pan = 0.f;
                        }
                        if (pan > maxPan) {
                            pan = maxPan;
                        }
                        layout_.style_of(painelScroll_).offsets.top = -pan;
                        layout_.invalidate(doc_, painelScroll_);
                        comps_.style_of(scroll_).value = pan / maxPan;
                        // a PASSAGEM INCREMENTAL da F2 AGORA (o pan é
                        // interactivo: o rect novo chega AO FRAME CORRENTE —
                        // o draw deste frame e o hit-test do próximo já
                        // vêem o conteúdo deslocado; a invalidação sozinha
                        // só o resolveria no frame SEGUINTE)
                        layout_.layout_if_dirty(doc_);
                        trans_.update_if_dirty(doc_, layout_);
                    }
                }
                break;
            }
            default:
                break;
            }
        } else if (track_[slot].active && input.released(slot)) {
            (void)pointer_release_(slot, input);
        } else if (!input.down(slot) && track_[slot].active &&
                   !input.released(slot)) {
            // o gesto morreu sem release (TERM/PAUSE a meio — a casa repõe
            // o input): o rasto solta sem disparar
            Track& t = track_[slot];
            if (t.kind == ComponentKind::Joystick ||
                (t.kind == ComponentKind::TouchControls && t.joy)) {
                comps_.style_of(t.uid).knob_x = 0.f;
                comps_.style_of(t.uid).knob_y = 0.f;
            }
            // F7 — só repõe a pintura QUE EXISTE (o default sem registo
            // criava pintura fantasma no fim do gesto morto)
            const PaintStyle* cur = rend_.find_paint(t.uid);
            if (cur != nullptr) {
                PaintStyle p = *cur;
                p.state = VisualState::Normal;
                rend_.set_paint(t.uid, p);
            }
            t = Track{};
        }
    }
    lastClaim_ = mask;   // a prova do contrato (os testes e o relatório lêem-na)
    return mask;
}

bool UIApp::pointer_release_(std::uint32_t slot, const InputState& input) {
    Track& t = track_[slot];
    const UID uid = t.uid;
    const ComponentKind kind = t.kind;
    const bool nasceuJoy = t.joy;   // F7: a zona de nascimento do composto
    f32 px = 0.f, py = 0.f;
    input.pos(slot, px, py);
    const Vec2 pl = layout_.viewport().to_logical(px, py);
    Hit h;
    const bool dentro = hit_test_(*doc_.root(), pl, &h) && h.uid == uid;
    // F7 — o toque no espaço LOCAL do alvo (a zona testada é a do RELEASE
    // — o dedo pode escorregar — e o local deixa-a CORRECTA sob
    // rotação/escala; a identidade devolve o de sempre, o caminho F6)
    Vec2 lc = pl;
    (void)trans_.try_global_to_local(uid, pl, &lc);

    // F7 — O FOCO DO TEXTINPUT TRATA-SE ANTES DA PINTURA: o estado visual
    // do foco (Active) chega NO MESMO release que o concede — antes a
    // pintura lia focused_ ANTES de o switch o conceder e o realce só
    // aparecia na 2.ª interacção (a auditoria F7 §D3)
    if (kind == ComponentKind::TextInput) {
        if (dentro && focused_ != uid) {
            focused_ = uid;
            if (ime_ != nullptr) {
                ime_(true, imeUser_);
            }
        } else if (!dentro && focused_ == uid) {
            focused_ = UID{};
            if (ime_ != nullptr) {
                ime_(false, imeUser_);
            }
        }
    }

    // o estado visual volta ao normal (o ciclo press→release completo)
    PaintStyle p = component_default_paint(kind);
    const PaintStyle* cur = rend_.find_paint(uid);
    if (cur != nullptr) {
        p = *cur;
        p.state = VisualState::Normal;
    }
    if (kind == ComponentKind::TextInput) {
        p.state = (dentro && focused_ == uid) ? VisualState::Active
                                              : VisualState::Normal;
    }
    rend_.set_paint(uid, p);

    bool fired = false;
    if (dentro) {
        ComponentStyle& cs = comps_.style_of(uid);
        switch (kind) {
        case ComponentKind::Button:
            if (uid == btnMenu_) {
                // o botão do MENU do painel: expande/recolhe (a SUA acção —
                // não conta no rótulo: o rótulo conta as acções de JOGO)
                expanded_ = !expanded_;
                apply_expanded_state_();
            } else {
                ++taps_;
                update_estado_label_();
            }
            fired = true;
            break;
        case ComponentKind::Toggle:
            cs.value = (cs.value > 0.5f) ? 0.f : 1.f;
            fired = true;
            break;
        case ComponentKind::Menu: {
            // a LINHA escolhida: rowH = bloco + 4 (a pele da F5); o value
            // guarda o índice (a VISUALIZAÇÃO da linha seleccionada não
            // existe na pele da F5 — a limitação documentada no relatório)
            const Rect* r = layout_.find_rect(uid);
            const float bloco = assets_.font() != nullptr
                                    ? assets_.font()->ascent() +
                                          assets_.font()->descent()
                                    : 32.f;
            const float rowH = bloco + 4.f;
            if (r != nullptr && rowH > 1.f) {
                const int linha = static_cast<int>(lc.y / rowH);
                const int total = conta_linhas(cs.text);
                // F7 — SÓ a linha REAL dispara (o release no vazio do rect
                // — abaixo da última linha — NÃO conta como escolha: era um
                // evento fantasma com o valor intacto)
                if (linha >= 0 && linha < total) {
                    cs.value = static_cast<float>(linha);
                    fired = true;
                }
            }
            break;
        }
        case ComponentKind::TextInput:
            break;   // F7: o foco/blur tratou-se ACIMA (antes da pintura)
        case ComponentKind::TouchControls: {
            // os DOIS botões de acção do composto (o rótulo pela zona):
            // a zona testada é a do RELEASE (o dedo pode escorregar) —
            // F7: em coordenadas LOCAIS do composto (a MESMA geometria
            // da pele: 20% × 32% colado à direita)
            const Rect* r = layout_.find_rect(uid);
            if (r != nullptr) {
                const float bW = r->size.w * 0.20f;
                const float bH = r->size.h * 0.32f;
                const float bX = r->size.w - bW - 6.f;
                const bool btnA = lc.x >= bX && lc.x <= bX + bW &&
                                  lc.y >= 6.f && lc.y <= 6.f + bH;
                const bool btnB =
                    lc.x >= bX && lc.x <= bX + bW &&
                    lc.y >= r->size.h - bH - 6.f &&
                    lc.y <= r->size.h - 6.f;
                if (btnA || btnB) {
                    ++taps_;
                    update_estado_label_();
                    fired = true;
                }
            }
            break;
        }
        default:
            break;
        }
    }
    // F7 — O MOLA: o knob do joystick volta ao centro ao largar (o
    // composto idem — a zona do joystick nasceu com t.joy; o botão de
    // acção nunca mola nada, o knob era 0 desde o nascimento fora da zona)
    if (kind == ComponentKind::Joystick ||
        (kind == ComponentKind::TouchControls && nasceuJoy)) {
        comps_.style_of(uid).knob_x = 0.f;
        comps_.style_of(uid).knob_y = 0.f;
    }
    if (fired) {
        fire_action_(kind, uid);
    }
    t = Track{};
    return fired;
}

bool UIApp::hit_test_(const UIComponent& no, const Vec2& p, Hit* out) const {
    // F7 — O CLIP DO SCROLL NO HIT-TEST: os filhos de um contentor que
    // recorta só são tocáveis DENTRO da janela visível dele — o MESMO
    // rect-base que o walk empurra no push_clip (o toque segue o que se
    // VÊ). Antes: um filho clipado FORA da janela recebia toques numa
    // área onde estava INVISÍVEL (a auditoria F7 §D6 — o defeito que a
    // FASE 6 documentava como «o z resolve» só quando outra camada
    // cobria; SEM cobertura o fantasma recebia o toque).
    const ComponentStyle* csNo = comps_.find_style(no.id());
    if (csNo != nullptr && component_kind_clips_children(csNo->kind)) {
        const Rect* rc = layout_.find_rect(no.id());
        if (rc == nullptr || p.x < rc->pos.x ||
            p.x > rc->pos.x + rc->size.w || p.y < rc->pos.y ||
            p.y > rc->pos.y + rc->size.h) {
            return false;   // fora da janela: nem os filhos nem o contentor
        }
    }
    // pré-ordem INVERSA dos filhos: o ÚLTIMO desenhado é o de CIMA (a ordem
    // z da FASE 1 — o mesmo lado de quem vê o ecrã)
    const auto& filhos = no.children();
    for (auto it = filhos.rbegin(); it != filhos.rend(); ++it) {
        if (hit_test_(**it, p, out)) {
            return true;
        }
    }
    // o próprio nó: invisível (o contrato da F4) NÃO hit-testa
    const PaintStyle* pint = rend_.find_paint(no.id());
    if (pint == nullptr || !pint->visible) {
        return false;
    }
    const Rect* rect = layout_.find_rect(no.id());
    if (rect == nullptr) {
        return false;
    }
    // o picking da FASE 3: o ponto do documento → o espaço do CONTEÚDO do nó
    Vec2 local;
    if (!trans_.try_global_to_local(no.id(), p, &local)) {
        return false;
    }
    const ComponentKind kind =
        (csNo != nullptr) ? csNo->kind : ComponentKind::Panel;
    const float w = rect->size.w;
    const float h = rect->size.h;

    switch (kind) {
    case ComponentKind::Button:
    case ComponentKind::TextInput:
    case ComponentKind::Slider:
    case ComponentKind::Toggle:
    case ComponentKind::Scroll:
    case ComponentKind::Menu:
        if (local.x >= 0.f && local.x <= w && local.y >= 0.f && local.y <= h) {
            *out = Hit{no.id(), kind, true, false};
            return true;
        }
        return false;
    case ComponentKind::Joystick: {
        // a BASE é um círculo (a pele desenha o QUADRO de 2·joyR; o toque
        // honesto é dentro do círculo inscrito)
        const float jx = w * 0.5f, jy = h * 0.5f;
        const float joyR = (w < h ? w : h) * 0.5f;
        const float dx = local.x - jx, dy = local.y - jy;
        if (dx * dx + dy * dy <= joyR * joyR) {
            *out = Hit{no.id(), kind, true, false};
            return true;
        }
        return false;
    }
    case ComponentKind::TouchControls: {
        // as ZONAS do composto (a MESMA geometria da pele: joystick à
        // esquerda + 2 botões à direita)
        const float joyR = h * 0.45f;
        const float jx = w * 0.22f, jy = h * 0.5f;
        const float dx = local.x - jx, dy = local.y - jy;
        if (dx * dx + dy * dy <= joyR * joyR) {
            *out = Hit{no.id(), kind, true, false};
            return true;
        }
        const float bW = w * 0.20f, bH = h * 0.32f;
        const float bX = w - bW - 6.f;
        const bool btnA = local.x >= bX && local.x <= bX + bW &&
                          local.y >= 6.f && local.y <= 6.f + bH;
        const bool btnB = local.x >= bX && local.x <= bX + bW &&
                          local.y >= h - bH - 6.f && local.y <= h - 6.f;
        if (btnA || btnB) {
            *out = Hit{no.id(), kind, true, false};
            return true;
        }
        return false;
    }
    default:
        break;   // os NÃO interactivos: reclamam só como SUPERFÍCIE visível
    }
    if (pint->fill[3] > 0.05f) {
        if (local.x >= 0.f && local.x <= w && local.y >= 0.f && local.y <= h) {
            *out = Hit{no.id(), kind, false, true};
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// os helpers do joystick (F7 — o knob por GESTO, tudo no espaço LOCAL)
// ---------------------------------------------------------------------------
bool UIApp::joy_zona_(UID uid, const Vec2& local) const {
    const Rect* r = layout_.find_rect(uid);
    if (r == nullptr) {
        return false;
    }
    // a MESMA geometria da pele: círculo joyR = h·0.45 centrado a 22%×50%
    const float joyR = r->size.h * 0.45f;
    const float cx = r->size.w * 0.22f;
    const float cy = r->size.h * 0.5f;
    const float dx = local.x - cx, dy = local.y - cy;
    return dx * dx + dy * dy <= joyR * joyR;
}

void UIApp::joy_atualiza_(UID uid, ComponentKind kind, const Vec2& local) {
    const Rect* r = layout_.find_rect(uid);
    if (r == nullptr) {
        return;
    }
    // o centro e o raio pela pele da F5: o standalone é o círculo INSCRITO
    // do rect; o composto tem o joystick a 22%×50% com joyR = h·0.45
    float cx, cy, joyR;
    if (kind == ComponentKind::TouchControls) {
        joyR = r->size.h * 0.45f;
        cx = r->size.w * 0.22f;
        cy = r->size.h * 0.5f;
    } else {
        joyR = (r->size.w < r->size.h ? r->size.w : r->size.h) * 0.5f;
        cx = r->size.w * 0.5f;
        cy = r->size.h * 0.5f;
    }
    const float alcance = joyR - 22.f;   // o knob 44/2 (a pele)
    ComponentStyle& cs = comps_.style_of(uid);
    cs.knob_x = (alcance > 1.f)
                    ? clamp11_local((local.x - cx) / alcance) : 0.f;
    cs.knob_y = (alcance > 1.f)
                    ? clamp11_local((local.y - cy) / alcance) : 0.f;
}

void UIApp::fire_action_(ComponentKind kind, UID id) {
    ++actions_;
    if (action_ != nullptr) {
        action_(kind, id, actionUser_);
    }
}

void UIApp::update_estado_label_() {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "toques: %llu",
                  static_cast<unsigned long long>(taps_));
    set_texto(comps_.style_of(lblEstado_), buf);
}

const char* UIApp::counterTextForTest() const {
    const ComponentStyle* cs = comps_.find_style(lblEstado_);
    return (cs != nullptr) ? cs->text : "";
}

bool UIApp::rootRectForTest(float* x, float* y, float* w, float* h) const {
    return rectForTest(root_, x, y, w, h);
}

bool UIApp::rectForTest(UID id, float* x, float* y, float* w, float* h) const {
    const Rect* r = layout_.find_rect(id);
    if (r == nullptr) {
        return false;
    }
    if (x != nullptr) *x = r->pos.x;
    if (y != nullptr) *y = r->pos.y;
    if (w != nullptr) *w = r->size.w;
    if (h != nullptr) *h = r->size.h;
    return true;
}

// ---------------------------------------------------------------------------
// o desenho (a passagem de sempre — o ponto registrado da FASE 5 §5)
// ---------------------------------------------------------------------------
void UIApp::draw(Renderer& renderer) {
    if (!ready_ || doc_.root() == nullptr) {
        return;
    }
    // o culling na área LÓGICA visível (o Expand da FASE 2 revela — e o
    // recorte segue a MESMA área que o resolvedor aferva)
    rend_.begin_frame(layout_.viewport());
    // a matriz do frame: lógico→físico (o espaço da SUBMISSÃO — o Renderer
    // de sempre desenha com a ortográfica física 0..w×0..h, a MESMA da UI
    // antiga; as FASES 4/5 sem matriz seguem EXACTAS)
    rend_.set_frame_matrix(&frameMat_);
    rend_.draw_document(doc_, layout_, trans_);
    rend_.set_frame_matrix(nullptr);
    rend_.submit(renderer);
}

} // namespace ui2
} // namespace vv
