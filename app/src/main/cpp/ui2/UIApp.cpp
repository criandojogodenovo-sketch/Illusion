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

// o painel do INSPECTOR (o complemento da FASE 7): à esquerda do
// viewport, longe do painel dos 17 (que acoda ao canto inf.-dir. da
// janela 3D — os dois SEM se tocarem)
constexpr float kInspW = 250.f;
constexpr float kInspH = 410.f;

// o painel de FERRAMENTAS (FASE 8): a hierarquia e a biblioteca em abas,
// ao canto INF.-ESQ. da ÁREA SEGURA — o Inspector (410 + margens) fica por
// CIMA sem sobreposição nos 720 lógicos da referência
constexpr float kFerrW = 250.f;
constexpr float kFerrH = 230.f;
constexpr int kFerrRows = 12;  // as linhas do pool (o scroll CLIPA as que
constexpr int kBibRows = 8;    // não cabem — o contrato §D6 da F7)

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
    // F7-complemento: o Inspector liga-se às MESMAS tabelas do hospedeiro
    // (o modelo por cima dos sistemas REAIS — nenhuma segunda árvore)
    inspector_.bind(&doc_, &layout_, &trans_, &comps_, &rend_);
    // F8: a vista da hierarquia nasce LIMPA com a raiz EXPANDIDA (a
    // primeira olhadela mostra o documento vivo)
    hierView_.reset();
    hierView_.expand(doc_, root_);
    // F8: a biblioteca re-escaneia com os adaptadores REAIS (o catálogo
    // pode ter chegado antes do init — a validade exigia-os)
    if (!catRefs_.empty()) {
        scan_library_();
    }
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
    // F7-complemento: o modo e a SELECÇÃO também morrem com a sessão (a
    // remontagem herda NADA — o Inspector renasce desligado e vazio)
    inspMode_ = false;
    inspDirty_ = false;
    inspector_.clear_selection();
    inspector_.bind(nullptr, nullptr, nullptr, nullptr, nullptr);
    // F8: a vista/tab/biblioteca da sessão morrem (a remontagem herda NADA)
    tabFerr_ = 0;
    hierCount_ = 0;
    hierScroll_ = 0;   // F8-audit D3: a janela virtual renasce no TOPO
    bibScroll_ = 0;
    for (int i = 0; i < kFerrRows; ++i) {   // D15: as bases/acesas limpas
        hierRowSel_[i] = false;
        for (int c = 0; c < 4; ++c) {
            hierRowBase_[i][c] = 0.f;
        }
    }
    hierView_.reset();
    hierRevelada_ = UID{};   // a auto-revelação renasce sem memória
    lib_.begin_scan();   // o vazio honesto (o catálogo re-entra pelo main)
    lib_.end_scan();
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
    if (!ready_ || painelDemo_.value() == 0) {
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
    // o painel dos 17 é PONTO-ÂNCORA ao canto inf.-dir. da área segura (o
    // conteúdo da BANCADA de sempre): os offsets são DISTÂNCIAS ÀS ARESTAS
    // da área (a margem e a ALTURA CORRENTE do painel — o dock re-avalia a
    // cada frame: o expandir re-acoda sozinho)
    LayoutStyle& st = layout_.style_of(painelDemo_);
    const float offL =
        (alvoX - kMargem - kPainelW) - (area.pos.x + area.size.w);
    const float offT =
        (alvoY - kMargem - st.fixed.h) - (area.pos.y + area.size.h);
    if (std::fabs(st.offsets.left - offL) > 0.25f ||
        std::fabs(st.offsets.top - offT) > 0.25f) {
        st.offsets.left = offL;
        st.offsets.top = offT;
        layout_.invalidate(doc_, painelDemo_);
    }

    // O PAINEL DO INSPECTOR acoda ao canto SUP.-ESQ. da mesma janela 3D
    // (o complemento da FASE 7 — à esquerda, sem tocar no painel dos 17;
    // o alvo físico→lógico pelo MESMO mapa, o PONTO-ÂNCORA topo-esq.)
    if (inspMode_ || painelInsp_.value() != 0) {
        float inspX = area.pos.x;
        float inspY = area.pos.y;
        if (vrW > 8.f && vrH > 8.f) {
            const Vec2 tl = r.to_logical(vrX, vrY);
            inspX = tl.x;
            inspY = tl.y;
        }
        LayoutStyle& si = layout_.style_of(painelInsp_);
        const float iL = (inspX + kMargem) - area.pos.x;
        const float iT = (inspY + kMargem) - area.pos.y;
        if (std::fabs(si.offsets.left - iL) > 0.25f ||
            std::fabs(si.offsets.top - iT) > 0.25f) {
            si.offsets.left = iL;
            si.offsets.top = iT;
            layout_.invalidate(doc_, painelInsp_);
        }
    }

    // F8 — O PAINEL DE FERRAMENTAS fica no canto INF.-ESQ. da ÁREA SEGURA
    // (a ancoração de NASCIMENTO é FINAL: nunca sobrepõe o Inspector — o
    // Inspector acoda ao topo da janela 3D, as ferramentas ao fundo do
    // ECRÃ; em ecrãs muito curtos podem encostar — limitação documentada)
}

// ---------------------------------------------------------------------------
// o documento dos 17 (a montagem — por OPERAÇÃO, nunca por frame)
// ---------------------------------------------------------------------------
void UIApp::build_document_() {
    // A RAIZ ganhou o papel de BANCADA invisível (o complemento da FASE 7:
    // a bancada enche a ÁREA SEGURA e os PAINÉIS — o dos 17 e o do
    // Inspector — ancoram NELA como filhos; sem pintura visível a bancada
    // NÃO emite NADA no walk e NÃO reclama toques no hit-test — os
    // painéis filhos reclamam os SEUS rects, como sempre)
    root_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Panel);
    {
        LayoutStyle& st = layout_.style_of(root_);
        st.anchors = {0.f, 0.f, 1.f, 1.f};   // stretch × stretch
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Stretch;
        st.offsets = Offsets{};   // os OFFSETS DE NASCIMENTO (o MiddleCenter
                                 // −metade do default) SAEM: a bancada enche
                                 // a área segura SEM se deslocar
        st.area = AreaRef::SafeArea;
        PaintStyle bancada = component_default_paint(ComponentKind::Panel);
        bancada.visible = false;   // o contrato da F4: invisível não emite
        rend_.set_paint(root_, bancada);
        set_texto(comps_.style_of(root_), "");
    }

    // O PAINEL DE VIDRO DOS 17 (o FILHO — a MESMA ancoração de sempre: o
    // canto inferior direito da JANELHA 3D, o dock por frame segue o
    // viewRect; a área de ancoragem é o conteúdo da BANCADA == a área
    // segura — os MESMOS números de sempre, os testes não mexem)
    painelDemo_ = add_component(doc_, layout_, comps_, rend_,
                                ComponentKind::GlassPanel, root_);
    {
        LayoutStyle& st = layout_.style_of(painelDemo_);
        st.anchors = Anchors::preset(AnchorPreset::BottomRight);
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {kPainelW, kPainelHFechado};
        st.offsets.left = -(kPainelW + kMargem);
        st.offsets.top = -(kPainelHFechado + kMargem);
        set_texto(comps_.style_of(painelDemo_), "");
    }

    // 1 — O BOTÃO QUE ABRE/FECHA (esq. da barra do topo — o footprint
    // pequeno do colapsado; o painel completo mora atrás dele)
    btnMenu_ = add_component(doc_, layout_, comps_, rend_,
                             ComponentKind::Button, painelDemo_);
    {
        LayoutStyle& st = layout_.style_of(btnMenu_);
        st.anchors = {0.f, 0.f, 0.62f, 0.f};   // x stretch até 62% · y topo
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 30.f;
        st.offsets = {8.f, 8.f, 0.f, 0.f};
        set_texto(comps_.style_of(btnMenu_), "UI 2.0 +");
    }

    // 1b — O BOTÃO DO INSPECTOR (o OPT-IN do complemento da FASE 7: sem
    // ele ligado o feed segue o caminho F6/F7 EXACTO — nenhuma selecção,
    // nenhum painel extra, nenhum claim novo nos testes de regressão)
    btnInsp_ = add_component(doc_, layout_, comps_, rend_,
                             ComponentKind::Button, painelDemo_);
    {
        LayoutStyle& st = layout_.style_of(btnInsp_);
        st.anchors = {0.62f, 0.f, 1.f, 0.f};   // o resto da barra do topo
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 30.f;
        st.offsets = {4.f, 8.f, 6.f, 0.f};
        set_texto(comps_.style_of(btnInsp_), "insp:off");
    }

    // 2 — O CARTÃO do cabeçalho (título no topo + separador da F5)
    card_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Card, painelDemo_);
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
    coluna_ = add_component(doc_, layout_, comps_, rend_, ComponentKind::Column, painelDemo_);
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

    build_inspector_panel_();
    build_tools_panel_();
    apply_expanded_state_();
    layout_.invalidate_all();   // a montagem: a próxima passagem é completa
}

// ---------------------------------------------------------------------------
// o painel do INSPECTOR (o complemento da FASE 7 — a montagem por
// OPERAÇÃO: nasce ESCONDIDO, sem selecção; os campos são TextInput da F5
// e o commit é o Enter do IME — o MESMO mecanismo do campo dos 17)
// ---------------------------------------------------------------------------
void UIApp::build_inspector_panel_() {
    // O PAINEL de vidro (o MESMO look da casa — acoda ao canto sup.-esq.
    // da janela 3D pelo dock; invisível até haver SELECÇÃO com o modo on)
    painelInsp_ = add_component(doc_, layout_, comps_, rend_,
                                ComponentKind::GlassPanel, root_);
    {
        LayoutStyle& st = layout_.style_of(painelInsp_);
        st.anchors = Anchors::preset(AnchorPreset::TopLeft);
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {kInspW, kInspH};
        st.offsets.left = kMargem;   // o dock actualiza (ao viewRect real)
        st.offsets.top = kMargem;
        set_texto(comps_.style_of(painelInsp_), "");
    }

    // O CARTÃO do título (o cabeçalho do painel)
    inspCard_ = add_component(doc_, layout_, comps_, rend_,
                              ComponentKind::Card, painelInsp_);
    {
        LayoutStyle& st = layout_.style_of(inspCard_);
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 42.f;
        st.offsets = {8.f, 8.f, 8.f, 0.f};
        set_texto(comps_.style_of(inspCard_), "INSPECTOR");
    }

    // A COLUNA das linhas (o contentor da F2 empilha as linhas)
    inspColuna_ = add_component(doc_, layout_, comps_, rend_,
                                ComponentKind::Column, painelInsp_);
    {
        LayoutStyle& st = layout_.style_of(inspColuna_);
        st.anchors = {0.f, 0.f, 1.f, 1.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Stretch;
        st.offsets = {8.f, 8.f, 52.f, 8.f};   // left·right·TOP 52·bottom
        st.container = ContainerKind::Column;
        st.spacing = 2.f;
        st.child_align_h = HAlign::Start;
    }

    // AS LINHAS: cada uma um ROW { rótulo fixo + campo } — os campos são
    // TextInput da F5 (o foco/IME/Enter o caminho REAL da F6); a linha do
    // tipo é SÓ-LEITURA (Label — nunca um campo que não escreve nada)
    const struct {
        UID* row;
        UID* campo;
        const char* etiqueta;
        bool editavel;
    } defs[] = {
        {&rowNome_,   &fldNome_,   "nome",   true },
        {&rowTipo_,   nullptr,     "tipo",   false},
        {&rowPosx_,   &fldPosx_,   "pos.x",  true },
        {&rowPosy_,   &fldPosy_,   "pos.y",  true },
        {&rowRot_,    &fldRot_,    "rot",    true },
        {&rowEscx_,   &fldEscx_,   "esc.x",  true },
        {&rowEscy_,   &fldEscy_,   "esc.y",  true },
        {&rowAlfa_,   &fldAlfa_,   "alfa",   true },
        {&rowTexto_,  &fldTexto_,  "texto",  true },
        {&rowValor_,  &fldValor_,  "valor",  true },
        {&rowImagem_, &fldImagem_, "imagem", true },
    };
    for (const auto& d : defs) {
        *d.row = add_component(doc_, layout_, comps_, rend_,
                               ComponentKind::Row, inspColuna_);
        {
            LayoutStyle& st = layout_.style_of(*d.row);
            st.offsets = Offsets{};
            st.anchors = {0.f, 0.f, 1.f, 0.f};
            st.width_mode = SizeMode::Stretch;
            st.height_mode = SizeMode::Fixed;
            st.fixed.h = 26.f;
            st.padding = Insets{};   // o padding DE NASCIMENTO (8+8 do
                                     // default do contentor) SAÍ — senão a
                                     // linha ARRANJA a 46 px e a lista
                                     // transborda o painel (a lição da F6:
                                     // o contentor precisa do padding LIMPO)
            st.container = ContainerKind::Row;
            st.spacing = 4.f;
            st.child_align_v = VAlign::Start;
        }
        // o rótulo (Label fixo à esquerda)
        const UID rot = add_component(doc_, layout_, comps_, rend_,
                                      ComponentKind::Label, *d.row);
        {
            LayoutStyle& st = layout_.style_of(rot);
            st.offsets = Offsets{};
            st.anchors = {0.f, 0.f, 0.f, 0.f};
            st.width_mode = SizeMode::Fixed;
            st.height_mode = SizeMode::Fixed;
            st.fixed = {66.f, 24.f};
            set_texto(comps_.style_of(rot), d.etiqueta);
        }
        if (d.editavel) {
            // o CAMPO (TextInput — o IME da casa escreve; o Enter COMMIT)
            *d.campo = add_component(doc_, layout_, comps_, rend_,
                                    ComponentKind::TextInput, *d.row);
            LayoutStyle& st = layout_.style_of(*d.campo);
            st.offsets = Offsets{};
            st.anchors = {0.f, 0.f, 0.f, 0.f};
            st.width_mode = SizeMode::Fixed;
            st.height_mode = SizeMode::Fixed;
            st.fixed = {150.f, 26.f};
            set_texto(comps_.style_of(*d.campo), "");
        } else {
            // a linha SÓ-LEITURA: o valor é um Label (o tipo — nunca um
            // campo falso que não escreve em lado nenhum)
            lblTipoValor_ = add_component(doc_, layout_, comps_, rend_,
                                          ComponentKind::Label, *d.row);
            LayoutStyle& st = layout_.style_of(lblTipoValor_);
            st.offsets = Offsets{};
            st.anchors = {0.f, 0.f, 0.f, 0.f};
            st.width_mode = SizeMode::Fixed;
            st.height_mode = SizeMode::Fixed;
            st.fixed = {150.f, 24.f};
            set_texto(comps_.style_of(lblTipoValor_), "—");
        }
    }

    // nasce ESCONDIDO (a subárvore inteira — o contrato da F4: invisível
    // não emite, o hit-test segue; nenhum claim, nenhum quad)
    insp_visible_(false);
}

/// A subárvore do painel do Inspector (mostrar/esconder — por OPERAÇÃO).
void UIApp::insp_visible_(bool on) {
    UIComponent* no = doc_.find(painelInsp_);
    if (no == nullptr) {
        return;
    }
    no->for_each_in_subtree([&](UIComponent* n) {
        PaintStyle p = component_default_paint(
            comps_.find_style(n->id()) != nullptr
                ? comps_.find_style(n->id())->kind
                : ComponentKind::Panel);
        const PaintStyle* cur = rend_.find_paint(n->id());
        if (cur != nullptr) {
            p = *cur;
        }
        p.visible = on;
        rend_.set_paint(n->id(), p);
        return true;
    });
}

/// O UID pertence à subárvore de um painel de FERRAMENTA (o Inspector da
/// F7c ou as Ferramentas da F8)? — as ferramentas não seleccionam a si
/// mesmas pelo viewport (o mesmo contrato do «o Inspector não se inspeciona»)
bool UIApp::is_inspector_uid_(UID id) const {
    if (id.value() == 0) {
        return false;
    }
    for (const UIComponent* no = doc_.find(id); no != nullptr;
         no = no->parent()) {
        if (no->id() == painelInsp_ || no->id() == painelFerr_) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// o painel de FERRAMENTAS (FASE 8 — a Hierarquia e a Biblioteca em ABAS;
// nasce escondido: segue o modo INSP da F7c — a sessão de edição única)
// ---------------------------------------------------------------------------
void UIApp::build_tools_panel_() {
    painelFerr_ = add_component(doc_, layout_, comps_, rend_,
                               ComponentKind::GlassPanel, root_);
    {
        LayoutStyle& st = layout_.style_of(painelFerr_);
        st.anchors = Anchors::preset(AnchorPreset::BottomLeft);
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {kFerrW, kFerrH};
        st.offsets.left = kMargem;
        st.offsets.top = -(kFerrH + kMargem);
        set_texto(comps_.style_of(painelFerr_), "");
    }

    // AS ABAS (hier | bibl) — o topo do painel
    tabsRow_ = add_component(doc_, layout_, comps_, rend_,
                             ComponentKind::Row, painelFerr_);
    {
        LayoutStyle& st = layout_.style_of(tabsRow_);
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 30.f;
        st.offsets = {6.f, 6.f, 6.f, 0.f};
        st.container = ContainerKind::Row;
        st.spacing = 4.f;
        st.child_align_v = VAlign::Start;
    }
    btnTabHier_ = add_component(doc_, layout_, comps_, rend_,
                                ComponentKind::Button, tabsRow_);
    {
        LayoutStyle& st = layout_.style_of(btnTabHier_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 0.f, 0.f};
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {70.f, 28.f};
        set_texto(comps_.style_of(btnTabHier_), "hier");
    }
    btnTabBibl_ = add_component(doc_, layout_, comps_, rend_,
                                ComponentKind::Button, tabsRow_);
    {
        LayoutStyle& st = layout_.style_of(btnTabBibl_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 0.f, 0.f};
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {70.f, 28.f};
        set_texto(comps_.style_of(btnTabBibl_), "bibl");
    }

    // A BARRA de operações (só na aba hier: + cria filho · − remove ·
    // ^/v reordena — as operações AUDITADAS da F1 expostas)
    opsRow_ = add_component(doc_, layout_, comps_, rend_,
                            ComponentKind::Row, painelFerr_);
    {
        LayoutStyle& st = layout_.style_of(opsRow_);
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 30.f;
        st.offsets = {6.f, 6.f, 38.f, 0.f};   // left·right·TOP 38·bottom
        st.container = ContainerKind::Row;
        st.spacing = 4.f;
        st.child_align_v = VAlign::Start;
    }
    const struct {
        UID* alvo;
        const char* rotulo;
    } ops[] = {
        {&btnAdd_, "+"}, {&btnDel_, "-"}, {&btnUp_, "^"}, {&btnDn_, "v"},
    };
    for (const auto& o : ops) {
        *o.alvo = add_component(doc_, layout_, comps_, rend_,
                                ComponentKind::Button, opsRow_);
        LayoutStyle& st = layout_.style_of(*o.alvo);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 0.f, 0.f};
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {50.f, 28.f};
        set_texto(comps_.style_of(*o.alvo), o.rotulo);
    }

    // O SCROLL da lista (o clip da F5: as linhas que não cabem ficam
    // FORA da janela — invisíveis E intocáveis, o contrato §D6 da F7)
    scrollFerr_ = add_component(doc_, layout_, comps_, rend_,
                                ComponentKind::Scroll, painelFerr_);
    {
        LayoutStyle& st = layout_.style_of(scrollFerr_);
        st.anchors = {0.f, 0.f, 1.f, 1.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Stretch;
        st.offsets = {6.f, 6.f, 72.f, 6.f};   // left·right·TOP 72·bottom
        comps_.style_of(scrollFerr_).value = 0.f;
    }
    painelScrollFerr_ = add_component(doc_, layout_, comps_, rend_,
                                      ComponentKind::Panel, scrollFerr_);
    {
        LayoutStyle& st = layout_.style_of(painelScrollFerr_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};   // x stretch · y ponto-topo
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 64.f;      // o refresh dimensiona pelas linhas
        st.offsets.top = 0.f;   // −pan (o feed escreve AQUI)
    }
    // AS DUAS colunas (a da hierarquia e a da biblioteca — o refresh
    // enche as linhas pelos POOLS fixos de botões)
    colunaHier_ = add_component(doc_, layout_, comps_, rend_,
                                ComponentKind::Column, painelScrollFerr_);
    {
        LayoutStyle& st = layout_.style_of(colunaHier_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 8.f;
        st.container = ContainerKind::Column;
        st.spacing = 2.f;
        st.child_align_h = HAlign::Start;
    }
    colunaBibl_ = add_component(doc_, layout_, comps_, rend_,
                                ComponentKind::Column, painelScrollFerr_);
    {
        LayoutStyle& st = layout_.style_of(colunaBibl_);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = SizeMode::Stretch;
        st.height_mode = SizeMode::Fixed;
        st.fixed.h = 8.f;
        st.container = ContainerKind::Column;
        st.spacing = 2.f;
        st.child_align_h = HAlign::Start;
    }
    for (int i = 0; i < kFerrRows; ++i) {
        hierRowPool_[i] = add_component(doc_, layout_, comps_, rend_,
                                       ComponentKind::Button, colunaHier_);
        LayoutStyle& st = layout_.style_of(hierRowPool_[i]);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 0.f, 0.f};
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {kFerrW - 28.f, 26.f};
        set_texto(comps_.style_of(hierRowPool_[i]), "");
    }
    for (int i = 0; i < kBibRows; ++i) {
        bibRowPool_[i] = add_component(doc_, layout_, comps_, rend_,
                                       ComponentKind::Button, colunaBibl_);
        LayoutStyle& st = layout_.style_of(bibRowPool_[i]);
        st.offsets = Offsets{};
        st.anchors = {0.f, 0.f, 0.f, 0.f};
        st.width_mode = SizeMode::Fixed;
        st.height_mode = SizeMode::Fixed;
        st.fixed = {kFerrW - 28.f, 26.f};
        set_texto(comps_.style_of(bibRowPool_[i]), "");
    }

    ferr_visible_(false);
}

/// A subárvore do painel de ferramentas (mostrar/esconder).
void UIApp::ferr_visible_(bool on) {
    UIComponent* no = doc_.find(painelFerr_);
    if (no == nullptr) {
        return;
    }
    no->for_each_in_subtree([&](UIComponent* n) {
        PaintStyle p = component_default_paint(
            comps_.find_style(n->id()) != nullptr
                ? comps_.find_style(n->id())->kind
                : ComponentKind::Panel);
        const PaintStyle* cur = rend_.find_paint(n->id());
        if (cur != nullptr) {
            p = *cur;
        }
        p.visible = on;
        rend_.set_paint(n->id(), p);
        return true;
    });
}

/// A linha i do POOL é de qual entrada da vista? (−1 se fora do pool)
int UIApp::hier_row_index_(UID id) const {
    for (int i = 0; i < kFerrRows; ++i) {
        if (id == hierRowPool_[i]) {
            return i;
        }
    }
    return -1;
}

/// A linha i do POOL da biblioteca?
int UIApp::bib_row_index_(UID id) const {
    for (int i = 0; i < kBibRows; ++i) {
        if (id == bibRowPool_[i]) {
            return i;
        }
    }
    return -1;
}

/// O REFRESH das ferramentas: a vista da hierarquia + as linhas ligadas
/// (por OPERAÇÃO — a selecção/toggle/op/tab/catalogo marcam o dirty).
/// A JANELA VIRTUAL (a cura da D3): as linhas do pool mostram as entradas
/// [hierScroll_ .. hierScroll_+hierVis_) — TODAS as entradas da vista
/// ficam ALCANÇÁVEIS pelo arrasto; a SELECÇÃO fora da janela AUTO-REVELA
/// (o movimento mínimo que a mostra — a sincronia da ordem §3).
void UIApp::ferr_refresh_() {
    if (!inspMode_ || painelFerr_.value() == 0) {
        ferr_visible_(false);
        return;
    }
    ferr_visible_(true);

    // ---- a HIERARQUIA: a vista achatada da árvore VIVA (F8)
    const UID sel = inspector_.selection();
    hierCount_ = hierView_.collect(doc_, comps_, sel);

    // AS LINHAS VISÍVEIS DE FACTO (D3): a janela FÍSICA do scroll cabe
    // ~5 linhas de 28 px (o painel é 230 alto com abas+operações no topo)
    // — o pool de 12 EXISTE mas só as primeiras «vis» estão no ecrã (as
    // restantes ficam invisíveis ABAIXO da janela, sem hit nem quad).
    // A JANELA VIRTUAL usa o NÚMERO REAL: TODAS as entradas ficam
    // alcançáveis pelo arrasto (o maxOff conta o que NÃO está à vista)
    {
        const Rect* rs = layout_.find_rect(scrollFerr_);
        int vis = (rs != nullptr && rs->size.h > 28.f)
                      ? static_cast<int>(rs->size.h / 28.f)
                      : 1;
        if (vis < 1) vis = 1;
        if (vis > kFerrRows) vis = kFerrRows;
        hierVis_ = vis;
        if (vis > kBibRows) vis = kBibRows;
        bibVis_ = vis;
    }

    // A AUTO-REVELAÇÃO da janela — SÓ NA MUDANÇA de selecção (nunca a
    // cada refresh: a janela NÃO cola ao seleccionado — o arrasto manual
    // navega LIVRE; a linha do NOVO seleccionado fica VISÍVEL com o
    // movimento mínimo)
    if (sel != hierRevelada_) {
        hierRevelada_ = sel;
        const int janelaH = (hierVis_ > 0) ? hierVis_ : 1;
        const int maxH = (hierCount_ > janelaH) ? (hierCount_ - janelaH) : 0;
        if (sel.value() != 0) {
            const int j = hierView_.find_uid(sel);
            if (j >= 0) {
                if (j < hierScroll_) {
                    hierScroll_ = j;
                } else if (j >= hierScroll_ + janelaH) {
                    hierScroll_ =
                        (j - janelaH + 1 > maxH) ? maxH : (j - janelaH + 1);
                }
            }
        }
    }
    {   // os limites duros da janela (a lista pode ter encolhido)
        const int janelaH2 = (hierVis_ > 0) ? hierVis_ : 1;
        const int maxHier2 =
            (hierCount_ > janelaH2) ? (hierCount_ - janelaH2) : 0;
        if (hierScroll_ < 0) {
            hierScroll_ = 0;
        }
        if (hierScroll_ > maxHier2) {
            hierScroll_ = maxHier2;
        }
    }

    // AS LINHAS: a JANELA [hierScroll_ .. +kFerrRows) sobre a vista
    for (int i = 0; i < kFerrRows; ++i) {
        ComponentStyle& cs = comps_.style_of(hierRowPool_[i]);
        PaintStyle p = component_default_paint(ComponentKind::Button);
        const PaintStyle* cur = rend_.find_paint(hierRowPool_[i]);
        if (cur != nullptr) {
            p = *cur;
        }
        const int indice = hierScroll_ + i;   // a entrada REAL da janela
        p.visible = (tabFerr_ == 0) && (i < hierVis_) &&
                     (indice < hierCount_);
        const UIHierarchyView::Entry* e =
            (indice < hierCount_) ? hierView_.entry(indice) : nullptr;
        if (e != nullptr) {
            char rot[80];
            // a indentação por profundidade + a seta nos pais
            int o = 0;
            for (int d = 0; d < e->depth && d < 8; ++d) {
                rot[o++] = ' ';
                rot[o++] = ' ';
            }
            if (e->has_children) {
                rot[o++] = e->expanded ? '-' : '+';
                rot[o++] = ' ';
            }
            std::snprintf(rot + o, sizeof(rot) - o, "%.45s", e->name);
            set_texto(cs, rot);

            // a linha SELECIONADA acende (+25% para o branco por canal —
            // a MESMA modulação do Active da F4). A CURA da D15: o realce
            // aplica-se SEMPRE sobre o fill BASE guardado da linha — o
            // cur devolvia o fill JÁ realçado da passagem anterior e o
            // +25% COMPOSTO a cada refresh (a linha derivava para o
            // branco puro ao longo da sessão)
            if (e->selected) {
                if (!hierRowSel_[i]) {
                    for (int c = 0; c < 4; ++c) {
                        hierRowBase_[i][c] = p.fill[c];   // a base da vez ANTES de acender
                    }
                }
                for (int c = 0; c < 3; ++c) {
                    p.fill[c] = hierRowBase_[i][c] +
                                (1.f - hierRowBase_[i][c]) * 0.25f;
                }
                hierRowSel_[i] = true;
            } else {
                if (hierRowSel_[i]) {
                    for (int c = 0; c < 4; ++c) {
                        p.fill[c] = hierRowBase_[i][c];   // RESTAURA o real
                    }
                } else {
                    for (int c = 0; c < 4; ++c) {
                        hierRowBase_[i][c] = p.fill[c];   // aprende o vivo (edits)
                    }
                }
                hierRowSel_[i] = false;
            }
        } else {
            // fora da janela/da vista: a base segue o vivo e o estado cai
            hierRowSel_[i] = false;
        }
        rend_.set_paint(hierRowPool_[i], p);
    }
    // o conteúdo dimensiona pelas LINHAS VISÍVEIS da janela física (o
    // conteúdo cabe no viewport — o pan NÃO move o painel: move a janela)
    {
        const int n = (hierCount_ < hierVis_) ? hierCount_ : hierVis_;
        LayoutStyle& st = layout_.style_of(colunaHier_);
        const float alto = n * 28.f + 8.f;
        if (st.fixed.h != alto) {
            st.fixed.h = alto;
            layout_.invalidate(doc_, colunaHier_);
        }
        // a posição do conteúdo fica FIXA (o pan NÃO move o painel físico —
        // move a JANELA; o thumb do scrollFerr_ marca a fracção)
        LayoutStyle& stc = layout_.style_of(painelScrollFerr_);
        if (stc.offsets.top != 0.f) {
            stc.offsets.top = 0.f;
            layout_.invalidate(doc_, painelScrollFerr_);
        }
    }

    // ---- a BIBLIOTECA: as linhas dos recursos do catálogo REAL
    // (a MESMA janela virtual — bibScroll_ sobre o total da lista)
    const int nb = lib_.count();
    const int janelaB = (bibVis_ > 0) ? bibVis_ : 1;
    const int maxBib = (nb > janelaB) ? (nb - janelaB) : 0;
    if (bibScroll_ < 0) bibScroll_ = 0;
    if (bibScroll_ > maxBib) bibScroll_ = maxBib;
    for (int i = 0; i < kBibRows; ++i) {
        ComponentStyle& cs = comps_.style_of(bibRowPool_[i]);
        PaintStyle p = component_default_paint(ComponentKind::Button);
        const PaintStyle* cur = rend_.find_paint(bibRowPool_[i]);
        if (cur != nullptr) {
            p = *cur;
        }
        const int indice = bibScroll_ + i;   // a entrada REAL da janela
        p.visible = (tabFerr_ == 1) && (i < bibVis_) && (indice < nb);
        if (indice < nb) {
            const UILibrary::Entry* e = lib_.entry(indice);
            char rot[80];
            if (e->kind == UILibrary::ResKind::Font) {
                std::snprintf(rot, sizeof(rot), "F %s %upx", e->ref, e->w);
            } else if (e->valid) {
                std::snprintf(rot, sizeof(rot), "%s %ux%u", e->ref, e->w,
                              e->h);
            } else {
                std::snprintf(rot, sizeof(rot), "%s (invalida)", e->ref);
            }
            set_texto(cs, rot);
        }
        rend_.set_paint(bibRowPool_[i], p);
    }
    {
        const int m = (nb < bibVis_) ? nb : bibVis_;
        LayoutStyle& st = layout_.style_of(colunaBibl_);
        const float alto = m * 28.f + 8.f;
        if (st.fixed.h != alto) {
            st.fixed.h = alto;
            layout_.invalidate(doc_, colunaBibl_);
        }
    }
    // as abas: o texto da ACTIVA marca (hier* | bibl)
    set_texto(comps_.style_of(btnTabHier_),
              tabFerr_ == 0 ? "hier*" : "hier");
    set_texto(comps_.style_of(btnTabBibl_),
              tabFerr_ == 1 ? "bibl*" : "bibl");
    // a barra de operações e a lista certa (a aba muda o conteúdo)
    {
        const UID esconder[] = {opsRow_, colunaHier_};
        for (UID u : esconder) {
            PaintStyle p = component_default_paint(ComponentKind::Row);
            const PaintStyle* cur = rend_.find_paint(u);
            if (cur != nullptr) {
                p = *cur;
            }
            p.visible = (tabFerr_ == 0);
            rend_.set_paint(u, p);
        }
        PaintStyle p = component_default_paint(ComponentKind::Column);
        const PaintStyle* cur = rend_.find_paint(colunaBibl_);
        if (cur != nullptr) {
            p = *cur;
        }
        p.visible = (tabFerr_ == 1);
        rend_.set_paint(colunaBibl_, p);
    }
    // o THUMB do scroll segue a janela (a fracção da posição corrente)
    {
        const bool hier = (tabFerr_ == 0);
        const int total = hier ? hierCount_ : nb;
        const int janela = hier ? hierVis_ : bibVis_;
        const int off = hier ? hierScroll_ : bibScroll_;
        const int maxOff = (total > janela) ? (total - janela) : 0;
        comps_.style_of(scrollFerr_).value =
            (maxOff > 0) ? static_cast<float>(off) / static_cast<float>(maxOff)
                         : 0.f;
    }
    layout_.layout_if_dirty(doc_);
    trans_.update_if_dirty(doc_, layout_);
}

/// O PAN VIRTUAL das ferramentas: «emLinhas» é o deslocamento pedido (em
/// linhas — o arrasto em px lógicos / 28). A janela da ABA corrente move-se
/// sobre a lista total; devolve true sse MOVEU (o refresh das linhas segue).
bool UIApp::ferr_pan_virtual_(int emLinhas) {
    const bool hier = (tabFerr_ == 0);
    const int total = hier ? hierCount_ : lib_.count();
    const int janela = hier ? hierVis_ : bibVis_;
    const int maxOff = (total > janela) ? (total - janela) : 0;
    int novo = emLinhas;
    if (novo < 0) {
        novo = 0;
    }
    if (novo > maxOff) {
        novo = maxOff;
    }
    int& off = hier ? hierScroll_ : bibScroll_;
    if (novo == off) {
        return false;
    }
    off = novo;
    comps_.style_of(scrollFerr_).value =
        (maxOff > 0) ? static_cast<float>(novo) / static_cast<float>(maxOff)
                     : 0.f;
    inspDirty_ = true;   // as linhas da janela refrescam no fim do feed
    return true;
}

/// O SCAN da biblioteca pelo catálogo REAL (o main entrega a lista; a
/// VALIDAÇÃO é a resolução de SEMPRE pela UIAsset/GpuAssets da F4).
/// O catálogo chega às vezes ANTES do init (os adaptadores ainda não
/// existem): a lista fica em STASH e o init RE-ESCANEIA com a fonte REAL.
void UIApp::set_texture_catalog(const char* const* refs, std::size_t n) {
    catRefs_.clear();
    // D3: o tecto segue a capacidade REAL da biblioteca (96 — antes o 48
    // duro deixava cair em silêncio as refs a mais do catálogo dinâmico)
    for (std::size_t i = 0; i < n && i < static_cast<std::size_t>(UILibrary::kMaxEntries); ++i) {
        catRefs_.emplace_back(refs[i] != nullptr ? refs[i] : "");
    }
    scan_library_();
    if (inspMode_) {
        inspDirty_ = true;   // o refresh da lista na próxima passagem
    }
}

/// O SCAN em si (os adaptadores de sempre — a validação REAL).
void UIApp::scan_library_() {
    lib_.begin_scan();
    for (const std::string& r : catRefs_) {
        ImageInfo info = assets_.image(r.c_str());
        lib_.add_image(r.c_str(), info.ok, info.w, info.h);
    }
    // a FONTE (o atlas de sempre — a altura do bake REAL)
    if (assets_.font() != nullptr) {
        lib_.add_font("atlas",
                     static_cast<std::uint32_t>(
                         assets_.font()->height()));
    }
    lib_.end_scan();
}

/// O UID é um CAMPO de edição do painel?
bool UIApp::is_inspector_field_(UID id) const {
    const UID campos[] = {fldNome_, fldPosx_, fldPosy_, fldRot_, fldEscx_,
                          fldEscy_, fldAlfa_, fldTexto_, fldValor_,
                          fldImagem_};
    for (UID c : campos) {
        if (id == c) {
            return true;
        }
    }
    return false;
}

/// A chave de propriedade de um campo do painel.
const char* UIApp::insp_field_key_(UID id) const {
    if (id == fldNome_) return "nome";
    if (id == fldPosx_) return "pos.x";
    if (id == fldPosy_) return "pos.y";
    if (id == fldRot_) return "rot";
    if (id == fldEscx_) return "esc.x";
    if (id == fldEscy_) return "esc.y";
    if (id == fldAlfa_) return "alfa";
    if (id == fldTexto_) return "texto";
    if (id == fldValor_) return "valor";
    if (id == fldImagem_) return "imagem";
    return "";
}

/// O COMMIT de um campo: o texto do campo → a propriedade REAL do
/// elemento SELECIONADO (pelas tabelas de sempre via UIInspector).
void UIApp::insp_commit_(UID campo) {
    if (campo.value() == 0 || !inspMode_) {
        return;
    }
    const char* chave = insp_field_key_(campo);
    if (chave[0] == '\0') {
        return;
    }
    const ComponentStyle* cs = comps_.find_style(campo);
    if (cs == nullptr) {
        return;
    }
    const char* texto = cs->text;

    // as chaves de TEXTO (nome/texto/imagem) escrevem a cadeia DIRECTA
    if (std::strcmp(chave, "nome") == 0 ||
        std::strcmp(chave, "texto") == 0 ||
        std::strcmp(chave, "imagem") == 0) {
        inspector_.set_text(chave, texto);
        inspDirty_ = true;
        return;
    }

    // as chaves FLOAT: o parse ESTRICTO (a cadeia inteira tem de ser o
    // número — o lixo recusa, o estado fica intacto, o refresh repõe)
    char* fim = nullptr;
    const float v = std::strtof(texto, &fim);
    if (fim == texto) {
        inspDirty_ = true;   // nada escrito — o refresh repõe o valor real
        return;
    }
    while (fim != nullptr && *fim != '\0') {
        if (*fim != ' ') {
            inspDirty_ = true;   // lixo no fim: recusa (a protecção da ordem)
            return;
        }
        ++fim;
    }
    inspector_.set_float(chave, v);
    inspDirty_ = true;   // o refresh mostra o valor CANÓNICO (clamps etc.)
}

/// O REFRESH do painel: recolhe as propriedades do SELECIONADO e escreve
/// os campos (o campo FOCADO fica intacto — o utilizador escreve nele).
void UIApp::insp_refresh_() {
    inspDirty_ = false;
    const int n = inspector_.collect();
    const UID sel = inspector_.selection();

    // SEM selecção (ou morta): o painel ESCONDA-SE (a sincronização: nada
    // apresentado de elemento que não seja o seleccionado)
    if (n == 0 || sel.value() == 0) {
        insp_visible_(false);
        return;
    }
    insp_visible_(true);

    // o TIPO do seleccionado (a linha só-leitura + a aplicabilidade das
    // linhas por-tipo — a lista honesta: o que o tipo não suporta ESCONDE)
    const ComponentStyle* cs = comps_.find_style(sel);
    const ComponentKind kind =
        (cs != nullptr) ? cs->kind : ComponentKind::Panel;
    set_texto(comps_.style_of(lblTipoValor_), inspector_.prop_text("tipo"));

    auto escreve = [&](UID campo, const char* chave) {
        if (campo.value() == 0 || focused_ == campo) {
            return;   // o campo focado é do utilizador (não se calça em cima)
        }
        set_texto(comps_.style_of(campo), inspector_.prop_text(chave));
    };
    escreve(fldNome_, "nome");
    escreve(fldPosx_, "pos.x");
    escreve(fldPosy_, "pos.y");
    escreve(fldRot_, "rot");
    escreve(fldEscx_, "esc.x");
    escreve(fldEscy_, "esc.y");
    escreve(fldAlfa_, "alfa");
    escreve(fldTexto_, "texto");
    escreve(fldValor_, "valor");
    escreve(fldImagem_, "imagem");

    // a aplicabilidade por tipo: as linhas que o tipo não suporta escondem
    // (texto: os portadores de texto; valor: os portadores de valor;
    // imagem: o Image — NUNCA campos falsos no painel)
    const bool temTexto =
        (cs != nullptr) &&
        (kind == ComponentKind::Label || kind == ComponentKind::Button ||
         kind == ComponentKind::Card || kind == ComponentKind::Article ||
         kind == ComponentKind::Menu || kind == ComponentKind::TextInput ||
         kind == ComponentKind::TouchControls);
    const bool temValor =
        (cs != nullptr) &&
        (kind == ComponentKind::Slider || kind == ComponentKind::Toggle ||
         kind == ComponentKind::HealthBar || kind == ComponentKind::Scroll);
    const bool temImagem = kind == ComponentKind::Image;

    const struct {
        UID row;
        bool aplicavel;
    } linhas[] = {
        {rowNome_, true},
        {rowTipo_, true},
        {rowPosx_, true},
        {rowPosy_, true},
        {rowRot_, true},
        {rowEscx_, true},
        {rowEscy_, true},
        {rowAlfa_, true},
        {rowTexto_, temTexto},
        {rowValor_, temValor},
        {rowImagem_, temImagem},
    };
    for (const auto& l : linhas) {
        UIComponent* no = doc_.find(l.row);
        if (no == nullptr) {
            continue;
        }
        no->for_each_in_subtree([&](UIComponent* filho) {
            PaintStyle p = component_default_paint(
                comps_.find_style(filho->id()) != nullptr
                    ? comps_.find_style(filho->id())->kind
                    : ComponentKind::Panel);
            const PaintStyle* cur = rend_.find_paint(filho->id());
            if (cur != nullptr) {
                p = *cur;
            }
            p.visible = l.aplicavel;
            rend_.set_paint(filho->id(), p);
            return true;
        });
    }
}

void UIApp::apply_expanded_state_() {
    LayoutStyle& st = layout_.style_of(painelDemo_);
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
                // F7-complemento: o texto do elemento SELECIONADO muda em
                // tempo real (o campo «texto» do painel segue o que se
                // escreve — a sincronização elemento→Inspector)
                if (inspMode_ && focused_ == inspector_.selection()) {
                    inspDirty_ = true;
                }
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
                if (inspMode_ && focused_ == inspector_.selection()) {
                    inspDirty_ = true;
                }
            } else if (ev.key == ime::Key::Enter) {
                // F7-complemento — O COMMIT do campo do INSPECTOR (o Enter
                // fecha a edição e ESCREVE a propriedade REAL do elemento
                // seleccionado; o caminho do campo dos 17 segue EXACTO)
                if (inspMode_ && is_inspector_field_(focused_)) {
                    insp_commit_(focused_);
                }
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

                // F7-complemento — A SELECÇÃO NO VIEWPORT: o press sobre um
                // elemento (com o modo INSP ligado) selecciona O QUE SE TOCA
                // (o Unity-tap: o alvo do gesto é o elemento inspecionado).
                // As ferramentas do PRÓPRIO painel NÃO seleccionam (o
                // Inspector não inspeciona a si mesmo) e SEM o modo ligado
                // o caminho segue o F6/F7 EXACTO (a regressão zero — os
                // testes antigos seguem verdes sem uma linha mexida)
                if (inspMode_ && !is_inspector_uid_(h.uid)) {
                    inspector_.select(h.uid);
                    hierView_.reveal(doc_, h.uid);   // F8: a hierarquia
                                                    // REFLECTE a selecção
                                                    // do viewport (a linha
                                                    // escondida REVELA-se)
                    inspDirty_ = true;
                }
                Track& t = track_[slot];
                t.uid = h.uid;
                t.kind = h.kind;
                t.last = pl;
                t.panBase = 0.f;
                t.joy = false;
                t.list = false;
                t.panY0 = 0.f;
                t.active = true;
                // F8-audit D3 — O PRESS NUMA LINHA DAS FERRAMENTAS arma o
                // PAN VIRTUAL: o arrasto (para cima/baixo) vira a JANELA
                // da lista (hierScroll_/bibScroll_) sobre a vista inteira;
                // um toque PARADO (sem arrasto ≥ 1 linha) segue o caminho
                // do BOTÃO (seleccionar/expandir — o release decide pelo
                // «dentro» do MESMO elemento, um arrasto NÃO dispara)
                if (hier_row_index_(h.uid) >= 0 || bib_row_index_(h.uid) >= 0) {
                    t.list = true;
                    t.panY0 = pl.y;
                    t.panBase = static_cast<float>(
                        (tabFerr_ == 0) ? hierScroll_ : bibScroll_);
                }
                // a SUPERFÍCIE DESLOCÁVEL: o press num conteúdo NÃO
                // interactivo (o papel do artigo, o painel do fundo) DENTRO
                // de um SCROLL é o PAN do contentor dono — o arrasto desloca
                // o conteúdo (a interacção natural do scroll; o menu é
                // interactivo: o toque na linha SELECCIONA, não pan).
                // F8 — GENERALIZADO: QUALQUER Scroll do documento (o dos 17
                // de sempre + o da hierarquia — a MESMA matemática, os
                // alvos são os do próprio gesto).
                // F8-audit D3: o scroll das FERRAMENTAS é VIRTUAL — o pan
                // vira a janela da lista, NÃO move o painel do conteúdo
                if (!h.interactive) {
                    for (const UIComponent* no = doc_.find(h.uid);
                         no != nullptr; no = no->parent()) {
                        const ComponentStyle* csPan =
                            comps_.find_style(no->id());
                        if (csPan != nullptr &&
                            csPan->kind == ComponentKind::Scroll) {
                            t.kind = ComponentKind::Scroll;
                            t.uid = no->id();
                            h.kind = ComponentKind::Scroll;
                            if (no->id() == scrollFerr_) {
                                // o VIRTUAL: a âncora é a janela corrente (em linhas)
                                t.list = true;
                                t.panY0 = pl.y;
                                t.panBase = static_cast<float>(
                                    (tabFerr_ == 0) ? hierScroll_ : bibScroll_);
                            } else {
                                const UIComponent* conteudo =
                                    doc_.find(no->id())->child_at(0);
                                const LayoutStyle* st =
                                    (conteudo != nullptr)
                                        ? layout_.find_style(conteudo->id())
                                        : nullptr;
                                t.panBase =
                                    (st != nullptr) ? -st->offsets.top : 0.f;
                            }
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
                // F7-complemento: nascer FORA (o vazio do viewport) LIMPA a
                // selecção com o modo ligado (o deselect da casa — o MESMO
                // contrato do viewportTapClearsSelection do editor velho)
                if (inspMode_ && inspector_.selection().value() != 0) {
                    inspector_.clear_selection();
                    inspDirty_ = true;
                }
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
            // F8-audit D3 — O PAN VIRTUAL DAS FERRAMENTAS: o arrasto numa
            // LINHA (ou no fundo do scroll das ferramentas) vira a JANELA
            // da lista — o deslocamento em LINHAS (28 px lógicos por linha,
            // a MESMA régua da coluna) move hierScroll_/bibScroll_ sobre a
            // lista TOTAL da aba corrente. O scroll FÍSICO do painel NÃO
            // corre (o conteúdo fica fixo — o thumb marca a fracção).
            if (t.list) {
                const float linhas =
                    t.panBase + (t.panY0 - pl.y) / 28.f;
                (void)ferr_pan_virtual_(static_cast<int>(linhas));
            } else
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
                    // F7-complemento: o valor do SELECIONADO muda ao vivo —
                    // o campo «valor» do painel segue (a sincronização)
                    if (inspMode_ && t.uid == inspector_.selection()) {
                        inspDirty_ = true;
                    }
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
                // F8 — GENERALIZADO: o alvo é o SCROLL do gesto (o dos 17
                // de sempre + o das ferramentas); o CONTEÚDO é o 1.º filho.
                // F8-audit D3: o das FERRAMENTAS é VIRTUAL (t.list tratou-o
                // ACIMA — nunca chega aqui); este caminho é o FÍSICO de sempre
                const Rect* r = layout_.find_rect(t.uid);
                const UIComponent* conteudo =
                    (doc_.find(t.uid) != nullptr)
                        ? doc_.find(t.uid)->child_at(0)
                        : nullptr;
                const Rect* rp =
                    (conteudo != nullptr)
                        ? layout_.find_rect(conteudo->id())
                        : nullptr;
                if (r != nullptr && rp != nullptr && conteudo != nullptr) {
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
                        layout_.style_of(conteudo->id()).offsets.top = -pan;
                        layout_.invalidate(doc_, conteudo->id());
                        comps_.style_of(t.uid).value = pan / maxPan;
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
    // F7-complemento — O REFRESH pendente do painel (por OPERAÇÃO: só
    // quando algo tocou a selecção/estado — nunca por frame parado; o
    // refresh é o que ACTUALIZA o Inspector: a sincronização exigida)
    if (inspDirty_) {
        insp_refresh_();
        ferr_refresh_();   // F8: as ferramentas seguem a mesma marcação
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
            // F7-complemento — o CAMPO do painel começa VAZIO ao focar (o
            // «select-all» do teclado móvel: escreve-se o valor NOVO, não
            // se apaga o antigo com 20 DELs; o blur sem Enter repõe pelo
            // refresh — o campo nunca fica a mentir)
            if (is_inspector_field_(uid)) {
                set_texto(comps_.style_of(uid), "");
            }
        } else if (!dentro && focused_ == uid) {
            focused_ = UID{};
            if (ime_ != nullptr) {
                ime_(false, imeUser_);
            }
            // o blur de um campo do painel sem commit repõe o valor REAL
            if (is_inspector_field_(uid)) {
                inspDirty_ = true;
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
            } else if (uid == btnInsp_) {
                // F7-complemento — O OPT-IN DO INSPECTOR: liga/desliga o
                // modo; ao DESLIGAR a selecção cai e o painel esconde (a
                // sessão de inspecção termina limpa). F8: o modo liga a
                // SESSÃO DE EDIÇÃO inteira (o Inspector + as ferramentas)
                inspMode_ = !inspMode_;
                set_texto(comps_.style_of(btnInsp_),
                          inspMode_ ? "insp:on" : "insp:off");
                if (!inspMode_) {
                    inspector_.clear_selection();
                }
                inspDirty_ = true;
            } else if (uid == btnTabHier_ || uid == btnTabBibl_) {
                // F8 — AS ABAS: hierarquia | biblioteca (o mesmo painel)
                tabFerr_ = (uid == btnTabBibl_) ? 1 : 0;
                inspDirty_ = true;
            } else if (uid == btnAdd_) {
                // F8 — CRIA a relação PAI-FILHO (a F1 add_child pela
                // fábrica da F5: as 4 tabelas numa operação). O pai é o
                // SELECIONADO (ou a raiz sem selecção); os painéis de
                // ferramenta não recebem filhos (a auto-preservação)
                UID pai = root_;
                if (inspector_.selection().value() != 0 &&
                    inspector_.selection_attached() &&
                    !is_inspector_uid_(inspector_.selection())) {
                    pai = inspector_.selection();
                }
                const UID novo = hier_create_child(doc_, layout_, comps_,
                                                   rend_,
                                                   ComponentKind::Label, pai);
                if (novo.value() != 0) {
                    hierView_.reveal(doc_, novo);
                    inspector_.select(novo);
                    layout_.invalidate_all();
                    layout_.layout_if_dirty(doc_);
                    trans_.update_if_dirty(doc_, layout_);
                }
                inspDirty_ = true;
            } else if (uid == btnDel_) {
                // F8 — REMOVE o seleccionado (a subárvore morre pela F1 e
                // AS TABELAS LIMPAM — o esquecimento honesto). GUARDA de
                // auto-preservação: a raiz, o painel dos 17 (a barra dos
                // botões de modo) e os painéis de ferramenta não saem
                const UID alvo = inspector_.selection();
                bool ok = false;
                if (alvo.value() != 0 && alvo != root_ &&
                    alvo != painelDemo_ && !is_inspector_uid_(alvo)) {
                    ok = hier_remove(doc_, layout_, trans_, comps_, rend_,
                                     alvo);
                }
                if (ok) {
                    // a selecção caiu com o elemento (o auto-clear da F7c
                    // apanha-o na próxima leitura — o explicito é a cura já)
                    inspector_.clear_selection();
                    layout_.invalidate_all();
                    layout_.layout_if_dirty(doc_);
                    trans_.update_if_dirty(doc_, layout_);
                }
                inspDirty_ = true;
            } else if (uid == btnUp_ || uid == btnDn_) {
                // F8 — REORDENA entre os irmãos (a ordem z da F1). O alvo
                // é o seleccionado; a raiz e as ferramentas não se movem
                const UID alvo = inspector_.selection();
                if (alvo.value() != 0 && alvo != root_ &&
                    !is_inspector_uid_(alvo)) {
                    const UIComponent* no = doc_.find(alvo);
                    const UIComponent* pai = (no != nullptr)
                                                ? no->parent()
                                                : nullptr;
                    if (pai != nullptr && pai->child_count() > 1) {
                        const std::size_t idx = no->index_in_parent();
                        const std::size_t novo =
                            (uid == btnUp_ && idx > 0)
                                ? idx - 1
                                : ((uid == btnDn_ &&
                                    idx + 1 < pai->child_count())
                                       ? idx + 1
                                       : idx);
                        if (novo != idx) {
                            doc_.reorder(alvo, novo);
                        }
                    }
                }
                inspDirty_ = true;
            } else if (hier_row_index_(uid) >= 0) {
                // F8 — A LINHA da hierarquia: a zona da SETA (à esquerda,
                // o MESMO padrão de zona do joystick da F7) expande/
                // recolhe; o resto SELECIONA o alvo da linha (a selecção
                // PARTILHADA do Inspector — a sincronização da ordem §3).
                // F8-audit D3 — a JANELA VIRTUAL: a linha i do pool mostra
                // a entrada hierScroll_+i (o arrasto moveu a janela)
                const int i = hier_row_index_(uid);
                const int indice = hierScroll_ + i;
                if (i >= 0 && indice < hierCount_) {
                    const UIHierarchyView::Entry* e =
                        hierView_.entry(indice);
                    if (e != nullptr) {
                        Vec2 lcRow;
                        if (!trans_.try_global_to_local(uid, pl, &lcRow)) {
                            lcRow = pl;
                        }
                        if (e->has_children && lcRow.x < 26.f) {
                            hierView_.toggle(doc_, e->uid);
                        } else {
                            inspector_.select(e->uid);
                            hierView_.reveal(doc_, e->uid);
                        }
                        inspDirty_ = true;
                    }
                }
            } else if (bib_row_index_(uid) >= 0) {
                // F8 — A LINHA da biblioteca: ASSOCIA o recurso ao
                // seleccionado pela via EXISTENTE (o set_text("imagem")
                // do Inspector — o MESMO caminho da F7c; recusa honesta
                // se o seleccionado não é um Image).
                // F8-audit D3 — a JANELA VIRTUAL: bibScroll_+i
                const int i = bib_row_index_(uid);
                const int indice = bibScroll_ + i;
                if (i >= 0 && indice < lib_.count()) {
                    lib_.associate(inspector_, indice);
                    inspDirty_ = true;
                }
            } else {
                ++taps_;
                update_estado_label_();
                if (inspMode_ && uid == inspector_.selection()) {
                    inspDirty_ = true;
                }
            }
            fired = true;
            break;
        case ComponentKind::Toggle:
            cs.value = (cs.value > 0.5f) ? 0.f : 1.f;
            if (inspMode_ && uid == inspector_.selection()) {
                inspDirty_ = true;   // o valor virou — o painel segue
            }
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
    // o sítio do PAINEL DOS 17 (o filho painelDemo_ — a raiz é a bancada
    // invisível do complemento; o contrato segue o MESMO: os números de
    // sempre do painel de vidro)
    return rectForTest(painelDemo_, x, y, w, h);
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
