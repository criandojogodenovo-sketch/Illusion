// ui2/UIComponents.cpp — ILLUSION UI 2.0 (FASE 5 — Componentes visuais).
//
// A implementação dos 17 componentes: os defaults por tipo (os números
// da AUDITORIA-UIJOGO §2.6 — defaultSize/defaultColor/elementDefaultText
// do sistema antigo), a tabela lateral UIComponentStyles (o padrão F2/F3/
// F4), a criação add_component (liga F1 fábrica + F2 layout + F4 pintura
// + F5 estado em UMA operação) e a PELE draw_component — o desenho por
// tipo EMITIDO pelas primitivas PÚBLICAS do UIRenderer (fill/frame/
// rounded/text/image/clip): NENHUMA chamada GL aqui (o GL vive no
// render/), nenhuma segunda árvore (a única é a do UIDocument), nenhuma
// alocação no caminho por frame (buffers FIXOS de texto na PILHA, como o
// drawElement da casa).
//
// AS FÓRMULAS DAS PELES são as do drawElement de sempre (a paridade
// visual com o sistema antigo, na unidade LÓGICA da FASE 2 — k=1):
//   Button: fill + moldura 2px + texto centrado (baseline = y + (h−b)/2
//           + ascent, com b = ascent+descent); o estado PREMIDO acende a
//           MOLDURA na brasa (o feedback Down da casa);
//   Slider: trilho central (h/4) dividido em CHEIO (brasa) + VAZIO
//           (borda) pela fracção clampada; knob quadrado h/2 na posição;
//   Toggle: a metade ON/OFF (brasa/borda) + o knob h−8 deslocado;
//   HealthBar: a moldura + o fill (w−4)·frac na brasa;
//   Joystick: a base (quadro 2·joyR, moldura 2px + ponto central) + o
//           knob 44px quadrado (mono brutalist da casa);
//   Menu/Card/Article/Scroll/TextInput: as fórmulas por linha no sítio.
//
// A OPACIDADE (ComponentStyle::alpha) multiplica o alfa de TODAS as
// cores emitidas — a cura honesta do defeito D11 da auditoria (o campo
// MORTO no desenho do sistema antigo desenha AQUI de verdade).
#include "ui2/UIComponents.h"

#include <cstdio>
#include <cstring>

#include "ui2/UIComponent.h"
#include "ui2/UIDocument.h"
#include "ui2/UIViewport.h"

namespace vv {
namespace ui2 {

// ---------------------------------------------------------------------------
// os nomes e as classificações (o vocabulário da paleta auditada)
// ---------------------------------------------------------------------------
const char* component_kind_name(ComponentKind k) noexcept {
    switch (k) {
    case ComponentKind::Panel:         return "Painel";
    case ComponentKind::GlassPanel:    return "Painel de vidro";
    case ComponentKind::Label:         return "Texto";
    case ComponentKind::Button:        return "Botão";
    case ComponentKind::Image:         return "Imagem";
    case ComponentKind::Column:        return "Coluna";
    case ComponentKind::Row:           return "Linha";
    case ComponentKind::Menu:          return "Menu";
    case ComponentKind::Card:          return "Cartão";
    case ComponentKind::Article:       return "Artigo";
    case ComponentKind::TextInput:     return "Campo de texto";
    case ComponentKind::Scroll:        return "Scroll";
    case ComponentKind::Slider:        return "Slider";
    case ComponentKind::Toggle:         return "Toggle";
    case ComponentKind::HealthBar:     return "Barra de vida";
    case ComponentKind::Joystick:      return "Joystick";
    case ComponentKind::TouchControls: return "Controlos de toque";
    }
    return "?";
}

bool component_kind_is_container(ComponentKind k) noexcept {
    return k == ComponentKind::Column || k == ComponentKind::Row;
}

bool component_kind_clips_children(ComponentKind k) noexcept {
    return k == ComponentKind::Scroll;
}

// ---------------------------------------------------------------------------
// a tabela lateral (o padrão F2/F3/F4 — por OPERAÇÃO, nunca por frame)
// ---------------------------------------------------------------------------
void UIComponentStyles::set_style(UID id, const ComponentStyle& estilo) {
    table_[id.value()] = estilo;
}

ComponentStyle& UIComponentStyles::style_of(UID id) {
    return table_[id.value()];
}

const ComponentStyle* UIComponentStyles::find_style(UID id) const {
    ++stats_.lookups;
    const auto it = table_.find(id.value());
    if (it == table_.end()) {
        ++stats_.misses;
        return nullptr;
    }
    return &it->second;
}

void UIComponentStyles::forget(UID id) {
    table_.erase(id.value());
}

void UIComponentStyles::clear() {
    table_.clear();
}

std::size_t UIComponentStyles::size() const noexcept {
    return table_.size();
}

std::size_t UIComponentStyles::sweep_orphans(const UIDocument& doc) {
    ++stats_.orphan_sweeps;
    std::size_t varridos = 0;
    for (auto it = table_.begin(); it != table_.end();) {
        if (!doc.contains(UID(it->first))) {
            it = table_.erase(it);
            ++varridos;
        } else {
            ++it;
        }
    }
    stats_.orphans_swept += varridos;
    return varridos;
}

// ---------------------------------------------------------------------------
// OS DEFAULTS POR TIPO (§2.6 da auditoria — defaultSize do UiCanvas.cpp)
// ---------------------------------------------------------------------------
Size component_default_size(ComponentKind k) noexcept {
    switch (k) {
    case ComponentKind::Panel:         return {320.f, 180.f};
    case ComponentKind::GlassPanel:    return {320.f, 180.f};
    case ComponentKind::Label:         return {240.f, 44.f};
    case ComponentKind::Button:        return {240.f, 72.f};
    case ComponentKind::Image:         return {256.f, 256.f};
    case ComponentKind::Column:        return {280.f, 200.f};
    case ComponentKind::Row:           return {360.f, 96.f};
    case ComponentKind::Menu:          return {280.f, 200.f};
    case ComponentKind::Card:          return {300.f, 160.f};
    case ComponentKind::Article:      return {360.f, 200.f};
    case ComponentKind::TextInput:     return {280.f, 52.f};
    case ComponentKind::Scroll:        return {300.f, 220.f};
    case ComponentKind::Slider:        return {320.f, 48.f};
    case ComponentKind::Toggle:        return {96.f, 48.f};
    case ComponentKind::HealthBar:    return {280.f, 36.f};
    case ComponentKind::Joystick:      return {240.f, 240.f};
    case ComponentKind::TouchControls: return {480.f, 240.f};
    }
    return {0.f, 0.f};
}

namespace {

// AS CORES DA CASA em floats (a disciplina R-030: sem hex no fonte — os
// valores são os tokens do ui/Theme.h: card #1B1B20, border #26262C,
// text1 #E8E6E3, accent #FF5A1F — a brasa).
constexpr float kCorCard[4]   = {27.f / 255.f, 27.f / 255.f, 32.f / 255.f, 1.f};
constexpr float kCorBorda[4]  = {38.f / 255.f, 38.f / 255.f, 44.f / 255.f, 1.f};
constexpr float kCorTexto[4]  = {232.f / 255.f, 230.f / 255.f, 227.f / 255.f, 1.f};
constexpr float kCorBrasa[4]  = {255.f / 255.f, 90.f / 255.f, 31.f / 255.f, 1.f};

} // namespace

PaintStyle component_default_paint(ComponentKind k) noexcept {
    PaintStyle p;   // fill card + border #26262C (os defaults da FASE 4)
    for (int i = 0; i < 4; ++i) {
        p.fill[i] = kCorCard[i];
        p.border[i] = kCorBorda[i];
    }
    p.border_width = 1.f;   // a moldura fina da casa
    p.radius = 0.f;
    switch (k) {
    case ComponentKind::Panel:
    case ComponentKind::GlassPanel:
    case ComponentKind::Column:
    case ComponentKind::Row:
    case ComponentKind::Menu:
    case ComponentKind::Article:
        break;                      // fill card + moldura 1px (o painel de sempre)
    case ComponentKind::Label:
        p.fill[3] = 0.f;            // SÓ TEXTO por defeito (o fundo transparente)
        p.border_width = 0.f;       // da casa desde 0.7.4
        break;
    case ComponentKind::Button:
    case ComponentKind::Image:
    case ComponentKind::TextInput:
        p.border_width = 2.f;       // a moldura 2px dos interactivos
        p.radius = (k == ComponentKind::TextInput) ? 6.f : 8.f;  // audit §2.6
        break;
    case ComponentKind::Card:
        p.border_width = 2.f;
        p.radius = 8.f;             // kRadiusCard da casa
        break;
    case ComponentKind::Scroll:
    case ComponentKind::Slider:
    case ComponentKind::Toggle:
    case ComponentKind::HealthBar:
        break;                      // fill card + moldura 1px
    case ComponentKind::Joystick:
    case ComponentKind::TouchControls:
        p.fill[3] = 0.f;            // a base É a moldura (o mono brutalist)
        p.border_width = 2.f;
        break;
    }
    return p;
}

ComponentStyle component_default_style(ComponentKind k) noexcept {
    ComponentStyle c;
    c.kind = k;
    switch (k) {
    case ComponentKind::Button:
        std::memcpy(c.text, "Botão", 5 + 1);
        break;
    case ComponentKind::Label:
    case ComponentKind::Card:
        std::memcpy(c.text, "Texto", 5 + 1);
        break;
    case ComponentKind::Article:
        // o default multilinha do sistema antigo (a wrap de 2 linhas)
        std::memcpy(c.text, "Artigo com texto multilinha.", 28 + 1);
        break;
    case ComponentKind::Menu:
        std::memcpy(c.text, "Jogar\nSair", 10 + 1);
        break;
    case ComponentKind::TouchControls:
        std::memcpy(c.text, "JUMP\nACAO2", 10 + 1);  // os rótulos do jogo
        break;
    default:
        c.text[0] = '\0';
        break;
    }
    return c;
}

LayoutStyle component_default_layout(ComponentKind k) noexcept {
    LayoutStyle st;
    const Size sz = component_default_size(k);
    st.width_mode = SizeMode::Fixed;
    st.height_mode = SizeMode::Fixed;
    st.fixed = sz;
    // O NASCIMENTO CENTRADO (a auditoria §2.6: «posição de nascimento:
    // centrado» — a âncora pontual ao centro do pai com offsets negativos
    // leva o rect a nascer centrado no conteúdo do pai).
    st.anchors = Anchors::preset(AnchorPreset::MiddleCenter);
    st.offsets.left = -sz.w * 0.5f;
    st.offsets.top = -sz.h * 0.5f;
    if (component_kind_is_container(k)) {
        st.container = (k == ComponentKind::Column) ? ContainerKind::Column
                                                    : ContainerKind::Row;
        st.padding = Insets{8.f, 8.f, 8.f, 8.f};   // o «pad» da casa
    }
    return st;
}

// ---------------------------------------------------------------------------
// A CRIAÇÃO — UMA operação, TODAS as tabelas (F1 + F2 + F4 + F5)
// ---------------------------------------------------------------------------
UID add_component(UIDocument& doc, UILayoutEngine& layout,
                  UIComponentStyles& componentes, UIRenderer& rend,
                  ComponentKind kind, UID pai, const char* nome) {
    UIComponent* no = nullptr;
    if (pai.value() == 0) {
        if (doc.root() != nullptr) {
            // sem pai explícito com raiz já existente: anexa À RAIZ (o
            // comportamento do editor — a paleta desenha para dentro)
            no = doc.add_child(doc.root()->id(),
                               component_kind_name(kind),
                               nome != nullptr ? nome : "");
        } else {
            no = doc.add_root(component_kind_name(kind),
                              nome != nullptr ? nome : "");
        }
    } else {
        no = doc.add_child(pai, component_kind_name(kind),
                           nome != nullptr ? nome : "");
    }
    if (no == nullptr) {
        return UID{};   // a recusa honesta (o motivo em doc.last_error())
    }
    layout.set_style(doc, no->id(), component_default_layout(kind));
    componentes.set_style(no->id(), component_default_style(kind));
    rend.set_paint(no->id(), component_default_paint(kind));
    return no->id();
}

// ---------------------------------------------------------------------------
// A PELE — os helpers comuns (namespace anónimo: a lição ODR da F4)
// ---------------------------------------------------------------------------
namespace {

/// A cor com a opacidade do componente aplicada (a cura do D11).
inline void cor_alpha(const float in[4], float alpha, float out[4]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = in[i];
    }
    out[3] = in[3] * clamp01(alpha);
}

/// A cor COM O ESTADO da pintura E a opacidade (a ordem: o estado modula
/// a cor base; a opacidade multiplica o alfa final).
inline void cor_estado_alpha(const float in[4], VisualState estado,
                             float alpha, float out[4]) {
    float tmp[4];
    state_color(in, estado, tmp);
    cor_alpha(tmp, alpha, out);
}

/// A métrica do bloco de texto (ascent + descent) da fonte ligada; 0 sem
/// fonte (o no-op honesto — os helpers saltam o texto).
inline void fontes_metricas(const UIRenderer& r, float* block,
                            float* ascent) {
    *block = 0.f;
    *ascent = 0.f;
    const UIAsset* a = r.assets();
    if (a != nullptr && a->font() != nullptr && a->font()->height() > 0.f) {
        *block = a->font()->ascent() + a->font()->descent();
        *ascent = a->font()->ascent();
    }
}

/// O texto ELLIPSIZADO (o contrato do TextFit da casa): o maior prefixo
/// (em bytes ASCII do buffer) cujo prefixo + "..." caiba em maxW; nem o
/// "..." cabendo, fica VAZIO (não desenha nada). Determinístico, SEM
/// alocação — tudo em buffers de pilha.
void texto_fitted(const UIRenderer& r, const char* texto, float escala,
                  float maxW, char* out, std::size_t cap) {
    out[0] = '\0';
    const UIAsset* a = r.assets();
    if (a == nullptr || texto == nullptr || !(maxW > 0.f)) {
        return;
    }
    const float tw = a->text_width(texto) * escala;
    if (tw <= maxW) {
        std::snprintf(out, cap, "%s", texto);
        return;
    }
    // a largura do "..." (3 pontos do atlas — a mesma regra)
    const float wRetic = a->text_width("...") * escala;
    if (wRetic > maxW) {
        return;   // nem os pontos cabem — o vazio honesto
    }
    const std::size_t len = std::strlen(texto);
    std::size_t corte = len;
    while (corte > 0) {
        // o corte recua por BYTES; os bytes UTF-8 de continuação (0b10xx)
        // nunca ficam no meio de um code point
        while (corte > 0 &&
               (static_cast<unsigned char>(texto[corte - 1]) & 0xC0u) ==
                   0x80u) {
            --corte;
        }
        char tmp[96];
        const std::size_t n = corte < sizeof(tmp) - 1 ? corte : sizeof(tmp) - 1;
        std::memcpy(tmp, texto, n);
        tmp[n] = '\0';
        if (a->text_width(tmp) * escala + wRetic <= maxW) {
            std::snprintf(out, cap, "%s...", tmp);
            return;
        }
        --corte;
    }
}

/// O texto CENTRADO VERTICALMENTE na altura h (a fórmula da casa:
/// baseline = y + (h − block)·0.5 + ascent), fitted à largura.
void texto_centrado(UIRenderer& r, float x, float y, float w, float h,
                    const char* texto, const float cor[4], float escala,
                    float inset) {
    float block = 0.f, ascent = 0.f;
    fontes_metricas(r, &block, &ascent);
    if (block <= 0.f) {
        return;   // sem fonte: o no-op honesto
    }
    char buf[96];
    texto_fitted(r, texto, escala, w - 2.f * inset, buf, sizeof(buf));
    if (buf[0] == '\0') {
        return;
    }
    const float baseline = y + (h - block) * 0.5f + ascent;
    r.text(x + inset, baseline, buf, cor, escala);
}

/// A fracção de valor clampada (a defesa honesta: span ≤ 0 → 0; nunca NaN).
inline float frac_valor(float value, float vmin, float vmax) {
    const float span = vmax - vmin;
    if (!(span > 0.0001f)) {
        return 0.f;
    }
    const float f = (value - vmin) / span;
    if (!(f > 0.f)) {
        return 0.f;   // negativo ou NaN → 0
    }
    return (f > 1.f) ? 1.f : f;
}

/// O clamp ±1 (a posição do knob do joystick: −1..1 por eixo).
inline float clamp11(float v) {
    if (!(v > -1.f)) return -1.f;   // NaN → −1 (o piso determinístico)
    return (v > 1.f) ? 1.f : v;
}

/// O número de linhas de um texto (contagem de '\n' + 1).
int conta_linhas(const char* texto) {
    if (texto == nullptr || texto[0] == '\0') {
        return 0;
    }
    int n = 1;
    for (const char* s = texto; *s != '\0'; ++s) {
        if (*s == '\n') {
            ++n;
        }
    }
    return n;
}

/// A linha i de um texto multilinha (copia para o buffer de pilha).
void linha_em(const char* texto, int i, char* out, std::size_t cap) {
    out[0] = '\0';
    const char* s = texto;
    for (int k = 0; k < i && *s != '\0';) {
        if (*s == '\n') {
            ++k;
        }
        ++s;
    }
    std::size_t n = 0;
    while (*s != '\0' && *s != '\n' && n + 1 < cap) {
        out[n++] = *s++;
    }
    out[n] = '\0';
}

/// A MOLDURA DE BANDAS com a cor dita (o atalho das peles).
void molde(UIRenderer& r, float x, float y, float w, float h, float t,
           const float cor[4]) {
    r.frame_rect(x, y, w, h, t, cor);
}

/// O fundo com RAIO (a escada económica da F4) ou o rect cru.
void fundo(UIRenderer& r, float x, float y, float w, float h, float raio,
           const float cor[4]) {
    if (raio >= 1.f) {
        r.rounded_rect(x, y, w, h, raio, cor);
    } else {
        r.fill_rect(x, y, w, h, cor);
    }
}

} // namespace

// ---------------------------------------------------------------------------
// A PELE — o dispatch por tipo (as fórmulas do drawElement, k=1 lógico)
// ---------------------------------------------------------------------------
bool draw_component(UIRenderer& r, const ComponentStyle& c,
                    const PaintStyle& pintura, const Rect& rect) {
    const float x = rect.pos.x;
    const float y = rect.pos.y;
    const float w = sane0(rect.size.w);
    const float h = sane0(rect.size.h);
    if (!(w > 0.f) || !(h > 0.f)) {
        return false;   // rect degenerado — NADA (o honesto)
    }
    const float alpha = clamp01(c.alpha);
    const float escala = (c.font_scale > 0.f && c.font_scale == c.font_scale)
                             ? c.font_scale
                             : 1.f;

    // as cores do estado + opacidade (a ordem: estado modula, alfa multiplica)
    float fill[4], borda[4], texto[4], brasa[4];
    cor_estado_alpha(pintura.fill, pintura.state, alpha, fill);
    cor_estado_alpha(pintura.border, pintura.state, alpha, borda);
    cor_alpha(kCorTexto, alpha, texto);
    cor_alpha(kCorBrasa, alpha, brasa);
    const float raio = pintura.radius;
    const float bw = pintura.border_width;
    bool emitiu = false;

    switch (c.kind) {
    case ComponentKind::Panel: {
        // 0.7.4: textura de fundo OPCIONAL (ref em image_ref) — com
        // textura: quad + moldura; sem: fill + moldura (o painel de sempre)
        if (c.image_ref[0] != '\0' && r.image(x, y, w, h, c.image_ref, fill)) {
            emitiu = true;
        } else {
            fundo(r, x, y, w, h, raio, fill);
            emitiu = true;
        }
        if (bw > 0.f) {
            molde(r, x, y, w, h, bw, borda);
        }
        break;
    }

    case ComponentKind::GlassPanel: {
        // O VIDRO da paleta: o fill translúcido (α × 0.55) + a moldura
        // fina — o «Painel de vidro» publicado (a determinística da casa:
        // zero blur por frame, o vidro é o ALFA)
        float vidro[4];
        cor_estado_alpha(pintura.fill, pintura.state, alpha * 0.55f, vidro);
        fundo(r, x, y, w, h, raio, vidro);
        emitiu = true;
        if (bw > 0.f) {
            molde(r, x, y, w, h, bw, borda);
        }
        break;
    }

    case ComponentKind::Label: {
        // SÓ TEXTO por defeito (fill α 0); o fundo OPCIONAL quando o alfa
        // do fill > 0 (a regra 0.7.4 do C33) — o texto centrado e fitted
        if (fill[3] > 0.001f) {
            fundo(r, x, y, w, h, raio, fill);
            if (bw > 0.f) {
                molde(r, x, y, w, h, bw, borda);
            }
            emitiu = true;
        }
        texto_centrado(r, x, y, w, h, c.text, texto, escala, c.inset);
        emitiu = true;   // o rótulo é emitido (com fonte ligada)
        break;
    }

    case ComponentKind::Button: {
        // o fill (COM ESTADO) + a moldura 2px (PREMIDO acende a BRASA —
        // o feedback Down da casa) + o texto centrado
        fundo(r, x, y, w, h, raio, fill);
        emitiu = true;
        const float* molduraCor =
            (pintura.state == VisualState::Pressed) ? brasa : borda;
        if (bw > 0.f) {
            molde(r, x, y, w, h, bw, molduraCor);
        }
        texto_centrado(r, x, y, w, h, c.text, texto, escala, c.inset);
        break;
    }

    case ComponentKind::Image: {
        // a imagem CONTAIN (nunca deforma — o contrato da F4) + a moldura
        // 1px; SEM ref/carga: o placeholder honesto «(sem imagem)»
        if (c.image_ref[0] != '\0' &&
            r.image_contain(x, y, w, h, c.image_ref, fill)) {
            if (bw > 0.f) {
                molde(r, x, y, w, h, bw, borda);
            }
            emitiu = true;
            break;
        }
        fundo(r, x, y, w, h, raio, fill);
        if (bw > 0.f) {
            molde(r, x, y, w, h, bw, borda);
        }
        char rotulo[32];
        if (c.image_ref[0] == '\0') {
            std::memcpy(rotulo, "(sem imagem)", 12 + 1);
        } else {
            // a carga falhou: mostra a REF (sabe-se O QUE faltou carregar)
            std::snprintf(rotulo, sizeof(rotulo), "%s", c.image_ref);
        }
        texto_centrado(r, x, y, w, h, rotulo, texto, escala, 8.f);
        emitiu = true;
        break;
    }

    case ComponentKind::Column:
    case ComponentKind::Row: {
        // os contentores: fundo OPCIONAL (α > 0) + moldura fina — os
        // FILHOS vêm pela passagem (o layout da F2 dispôs, o walk desenha)
        if (fill[3] > 0.001f) {
            fundo(r, x, y, w, h, raio, fill);
            if (bw > 0.f) {
                molde(r, x, y, w, h, bw, borda);
            }
            emitiu = true;
        }
        break;
    }

    case ComponentKind::Menu: {
        // a lista vertical: uma linha por item do texto; o fundo das
        // linhas ON quando o alfa do fill > 0 (a regra 0.7.4) + a moldura
        // 1px por linha (PREMIDO acende a brasa — o menu ARMADO)
        const int n = conta_linhas(c.text);
        float block = 0.f, ascent = 0.f;
        fontes_metricas(r, &block, &ascent);
        const float rowH = block + 4.f;
        const bool rowBg = fill[3] > 0.001f;
        const float* molduraCor =
            (pintura.state == VisualState::Pressed) ? brasa : borda;
        for (int i = 0; i < n; ++i) {
            char linha[96];
            linha_em(c.text, i, linha, sizeof(linha));
            const float ry = y + static_cast<float>(i) * rowH;
            if (ry + rowH > y + h) {
                break;   // o rect acaba — as linhas de fora não desenham
            }
            if (rowBg) {
                r.fill_rect(x, ry, w, rowH, fill);
                if (bw > 0.f) {
                    molde(r, x, ry, w, rowH, bw, molduraCor);
                }
            }
            if (block > 0.f && linha[0] != '\0') {
                char buf[96];
                texto_fitted(r, linha, escala, w - 2.f * c.inset, buf,
                             sizeof(buf));
                if (buf[0] != '\0') {
                    const float baseline = ry + (rowH - block) * 0.5f + ascent;
                    float tx = x + c.inset;
                    const float tw = r.assets() != nullptr
                                         ? r.assets()->text_width(buf) * escala
                                         : 0.f;
                    if (c.text_align == HAlign::Center) {
                        tx = x + (w - tw) * 0.5f;
                    } else if (c.text_align == HAlign::End) {
                        tx = x + w - c.inset - tw;
                    }
                    r.text(tx, baseline, buf, texto, escala);
                }
            }
            emitiu = true;
        }
        break;
    }

    case ComponentKind::Card: {
        // painel + moldura 2px + o TÍTULO no topo + o separador (o card
        // de sempre: titleH = block + 12, a linha 1px sob o título)
        float block = 0.f, ascent = 0.f;
        fontes_metricas(r, &block, &ascent);
        fundo(r, x, y, w, h, raio, fill);
        emitiu = true;
        if (bw > 0.f) {
            molde(r, x, y, w, h, bw, borda);
        }
        const float titleH = block + 12.f;
        r.fill_rect(x, y + titleH, w, 1.f, borda);
        if (block > 0.f && c.text[0] != '\0') {
            char buf[96];
            texto_fitted(r, c.text, escala, w - 2.f * c.inset, buf,
                         sizeof(buf));
            if (buf[0] != '\0') {
                const float baseline = y + (titleH - block) * 0.5f + ascent;
                r.text(x + c.inset, baseline, buf, texto, escala);
            }
        }
        break;
    }

    case ComponentKind::Article: {
        // o texto multilinha com WRAP GULOSO pela largura (por palavras; o
        // '\n' quebra dura; corta no fundo do rect) sobre o fundo opaco
        float block = 0.f, ascent = 0.f;
        fontes_metricas(r, &block, &ascent);
        fundo(r, x, y, w, h, raio, fill);
        emitiu = true;
        if (block <= 0.f || c.text[0] == '\0') {
            break;
        }
        const float rowH = block + 4.f;
        const float maxW = w - 2.f * c.inset;
        const UIAsset* a = r.assets();
        float cy = y + 8.f;
        const char* p = c.text;
        char word[96];
        char lineBuf[128];
        lineBuf[0] = '\0';
        while (*p != '\0' && cy + block <= y + h) {
            int wl = 0;
            while (*p != '\0' && *p != ' ' && *p != '\n' && wl < 95) {
                word[wl++] = *p++;
            }
            word[wl] = '\0';
            const bool hardBreak = (*p == '\n');
            while (*p == ' ' || *p == '\n') {
                ++p;
            }
            char candidate[128];
            if (lineBuf[0] != '\0') {
                std::snprintf(candidate, sizeof(candidate), "%s %s",
                              lineBuf, word);
            } else {
                std::snprintf(candidate, sizeof(candidate), "%s", word);
            }
            const float cw = (a != nullptr ? a->text_width(candidate) * escala
                                           : 0.f);
            if (lineBuf[0] != '\0' && cw > maxW) {
                // a linha cheia → emite e começa nova com a palavra
                r.text(x + c.inset, cy + ascent, lineBuf, texto, escala);
                cy += rowH;
                std::snprintf(lineBuf, sizeof(lineBuf), "%s", word);
            } else {
                std::snprintf(lineBuf, sizeof(lineBuf), "%s", candidate);
            }
            if (hardBreak) {
                r.text(x + c.inset, cy + ascent, lineBuf, texto, escala);
                cy += rowH;
                lineBuf[0] = '\0';
            }
        }
        if (lineBuf[0] != '\0' && cy + block <= y + h) {
            r.text(x + c.inset, cy + ascent, lineBuf, texto, escala);
        }
        break;
    }

    case ComponentKind::TextInput: {
        // o campo: fundo + moldura 2px + o VALOR centrado (o caret/foco
        // são do Play — aqui o draw é puro do elemento, como na casa)
        fundo(r, x, y, w, h, raio, fill);
        emitiu = true;
        if (bw > 0.f) {
            molde(r, x, y, w, h, bw, borda);
        }
        if (c.text[0] != '\0') {
            texto_centrado(r, x, y, w, h, c.text, texto, escala, c.inset);
        }
        break;
    }

    case ComponentKind::Scroll: {
        // o viewport: fundo opcional + moldura fina + o THUMB (3px, a
        // posição pela fracção value 0..1 — o indicador honesto); os
        // FILHOS desenham CLIPADOS (o walk empurra o clip deste rect)
        if (fill[3] > 0.001f) {
            fundo(r, x, y, w, h, raio, fill);
            if (bw > 0.f) {
                molde(r, x, y, w, h, bw, borda);
            }
            emitiu = true;
        }
        {
            // o THUMB: altura fixa 35% do rect, deslocado pela fracção
            const float frac = clamp01(c.value);
            const float th = h * 0.35f;
            const float ty = y + (h - th) * frac;
            r.fill_rect(x + w - 5.f, ty, 3.f, th, borda);
            emitiu = true;
        }
        break;
    }

    case ComponentKind::Slider: {
        // o TRILHO (h/4 central) dividido em CHEIO (brasa) + VAZIO
        // (borda) pela fracção clampada; o KNOB quadrado h/2 na posição
        fundo(r, x, y, w, h, raio, fill);
        emitiu = true;
        if (bw > 0.f) {
            molde(r, x, y, w, h, bw, borda);
        }
        const float frac = frac_valor(c.value, c.vmin, c.vmax);
        const float cy = y + h * 0.5f;
        const float trackH = h * 0.25f;
        const float fillW = (w - 8.f) * frac;
        r.fill_rect(x + 4.f, cy - trackH * 0.5f, fillW, trackH, brasa);
        r.fill_rect(x + 4.f + fillW, cy - trackH * 0.5f,
                    (w - 8.f) - fillW, trackH, borda);
        // o knob h/2 (a moldura da casa; pill se o raio o pedir)
        const float knobS = h * 0.5f;
        const float knobX = x + 4.f + fillW - knobS * 0.5f;
        if (raio >= 1.f) {
            r.rounded_rect(knobX, cy - knobS * 0.5f, knobS, knobS,
                          knobS * 0.5f, texto);
        } else {
            r.fill_rect(knobX, cy - knobS * 0.5f, knobS, knobS, texto);
            molde(r, knobX, cy - knobS * 0.5f, knobS, knobS, 1.f, borda);
        }
        break;
    }

    case ComponentKind::Toggle: {
        // o interruptor: a metade ON/OFF (brasa quando value > 0.5, senão
        // borda) + o KNOB h−8 na metade corrente
        fundo(r, x, y, w, h, raio, fill);
        emitiu = true;
        if (bw > 0.f) {
            molde(r, x, y, w, h, bw, borda);
        }
        const bool on = c.value > 0.5f;
        const float halfW = w * 0.5f;
        r.fill_rect(x + 2.f, y + 2.f, halfW - 2.f, h - 4.f,
                    on ? brasa : borda);
        const float knobS = h - 8.f;
        const float knobX = on ? x + w - knobS - 4.f : x + 4.f;
        if (raio >= 1.f) {
            r.rounded_rect(knobX, y + (h - knobS) * 0.5f, knobS, knobS,
                          knobS * 0.5f, texto);
        } else {
            r.fill_rect(knobX, y + (h - knobS) * 0.5f, knobS, knobS, texto);
            molde(r, knobX, y + (h - knobS) * 0.5f, knobS, knobS, 1.f, borda);
        }
        break;
    }

    case ComponentKind::HealthBar: {
        // a barra: a moldura + o fill (w−4)·frac na brasa (a clássica do
        // HUD; o valor clampado 0..1 — a defesa honesta)
        fundo(r, x, y, w, h, raio, fill);
        emitiu = true;
        if (bw > 0.f) {
            molde(r, x, y, w, h, bw, borda);
        }
        const float frac = clamp01(c.value);
        const float fillW = (w - 4.f) * frac;
        if (fillW > 0.f) {
            if (raio >= 1.f) {
                r.rounded_rect(x + 2.f, y + 2.f, fillW, h - 4.f, raio * 0.5f,
                               brasa);
            } else {
                r.fill_rect(x + 2.f, y + 2.f, fillW, h - 4.f, brasa);
            }
        }
        break;
    }

    case ComponentKind::Joystick: {
        // a base em QUADRO (2·joyR, moldura 2px + o ponto central) + o
        // KNOB 44px quadrado (o mono brutalist da casa; o knob segue o
        // estado VISUAL knob_x/knob_y clampado ao raio interior)
        const float joyR = (w < h ? w : h) * 0.5f;
        const float jx = x + w * 0.5f;
        const float jy = y + h * 0.5f;
        molde(r, jx - joyR, jy - joyR, 2.f * joyR, 2.f * joyR, 2.f, borda);
        r.fill_rect(jx - 1.f, jy - 1.f, 2.f, 2.f, borda);
        emitiu = true;
        // o knob: 44px (o palmo da casa), centrado no deslocamento visual
        const float ks = 44.f;
        const float alcance = joyR - ks * 0.5f;
        const float kx = clamp11(c.knob_x) * alcance;
        const float ky = clamp11(c.knob_y) * alcance;
        r.fill_rect(jx + kx - ks * 0.5f, jy + ky - ks * 0.5f, ks, ks, texto);
        molde(r, jx + kx - ks * 0.5f, jy + ky - ks * 0.5f, ks, ks, 1.f,
              borda);
        break;
    }

    case ComponentKind::TouchControls: {
        // O COMPOSTO do jogo: o JOYSTICK à esquerda (a base joyR = h·0.45
        // centrada a 22% da largura) + os DOIS botões de acção empilhados
        // à direita (20% × 32% do rect; os rótulos pelas 2 linhas do text)
        const float joyR = h * 0.45f;
        const float jx = x + w * 0.22f;
        const float jy = y + h * 0.5f;
        molde(r, jx - joyR, jy - joyR, 2.f * joyR, 2.f * joyR, 2.f, borda);
        r.fill_rect(jx - 1.f, jy - 1.f, 2.f, 2.f, borda);
        emitiu = true;
        const float ks = 44.f;
        const float alcance = joyR - ks * 0.5f;
        const float kx = clamp11(c.knob_x) * alcance;
        const float ky = clamp11(c.knob_y) * alcance;
        r.fill_rect(jx + kx - ks * 0.5f, jy + ky - ks * 0.5f, ks, ks, texto);
        molde(r, jx + kx - ks * 0.5f, jy + ky - ks * 0.5f, ks, ks, 1.f,
              borda);
        // os DOIS botões: 20% × 32%, colados à direita (o layout for do
        // jogo: a mão direita nos botões, a esquerda no joystick)
        const float bW = w * 0.20f;
        const float bH = h * 0.32f;
        const float bX = x + w - bW - 6.f;
        char rotulo[96];
        for (int i = 0; i < 2; ++i) {
            const float bY = (i == 0) ? y + 6.f : y + h - bH - 6.f;
            linha_em(c.text, i, rotulo, sizeof(rotulo));
            molde(r, bX, bY, bW, bH, 2.f, borda);
            texto_centrado(r, bX, bY, bW, bH, rotulo, texto, 1.f, 6.f);
        }
        break;
    }
    }
    return emitiu;
}

} // namespace ui2
} // namespace vv
