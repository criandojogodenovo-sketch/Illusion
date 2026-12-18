#pragma once
// ui2/UIComponents.h — ILLUSION UI 2.0 (FASE 5 — Componentes visuais).
//
// POSIÇÃO NA ARQUICTECTURA (a ordem da FASE 5): os 17 COMPONENTES VISUAIS
// da UI 2.0 sobre a infra-estrutura das FASES 1–4 — a ÚNICA árvore do
// UIDocument (F1), o layout do UILayoutEngine (F2), as matrizes do
// UITransformEngine (F3) e a emissão do UIRenderer (F4). NÃO há segunda
// árvore, NÃO há segundo renderer, NÃO há segundo sistema de assets: o
// estado de cada componente vive numa TABELA LATERAL por UID (o MESMO
// padrão estrutural de F2/F3/F4 — LayoutStyle/TransformStyle/PaintStyle),
// a pele é emitida pelas PRIMITIVAS PÚBLICAS do UIRenderer (fill/frame/
// rounded/text/image) e o input fica para a FASE do editor.
//
// A LISTA DOS 17 (o vocabulário CANÓNICO auditado em AUDITORIA-UIJOGO
// §6.5.8 — «os 16 tipos da paleta + o joystick»): a paleta publicada do
// sistema antigo (Botão, Texto, Imagem, Painel, Painel de vidro, Coluna,
// Linha, Menu, Cartão, Artigo, Campo de texto, Scroll, Slider, Toggle,
// Barra de vida) + o Joystick + o bloco TouchControls (base+knob+2 botões
// — o composto do jogo). Cada componente mapeia a UM tipo do sistema
// antigo (nada inventado; a derivada documentada no RELATÓRIO-UI2-FASE5).
//
// O FLUXO CONTRATADO (a integração da ordem):
//   layout.layout_if_dirty  (F2 — a geometria-base)
//   trans.update_if_dirty  (F3 — as matrizes globais)
//   UIRenderer::draw_document → walk: por nó COM ComponentStyle a pele do
//   SEU tipo é emitida no rect-base com a matriz global O(1) (o Scroll
//   EMPURRA CLIP para os filhos — a passagem abre/fecha no walk);
//   submit(renderer)  (F4 — o GL do Renderer de sempre)
//
// DESEMPENHO (Realme C33): as peles desenham pelas primitivas do F4 (os
// buffers MEMBRO com capacidade reservada — zero alocação por frame em
// estado estável); o texto itera os buffers FIXOS char[96]/char[64] (o
// wrap do Article usa buffers de PILHA como a casa — sem std::string no
// caminho por frame); a tabela lateral é consultada O(1) por nó. As
// peles são DETERMINÍSTICAS: os mesmos inputs ⇒ os mesmos quads (os
// testes afervam os números à mão).
//
// SANIDADE: value/vmin/vmax/knob/inset passam por sane0/clamp01 no uso
// (NaN → 0; o span ≤ 0 do Slider degrada a frac 0 — a defesa honesta da
// casa, nunca NaN). UIDs removidos são varridos por sweep_orphans (a
// remoção do documento NÃO o faz sozinha — o MESMO contrato forget das
// F2/F3/F4).
#include <cstddef>
#include <cstdint>
#include <unordered_map>

#include "ui2/UID.h"
#include "ui2/UILayoutEngine.h"   // LayoutStyle (o default por tipo)
#include "ui2/UIRenderer.h"       // PaintStyle + as primitivas da pele

namespace vv {
namespace ui2 {

class UIDocument;

// ---------------------------------------------------------------------------
// OS 17 COMPONENTES (a ordem da paleta auditada; 17 = os 16 publicados +
// o bloco TouchControls — a derivada no RELATORIO-UI2-FASE5 §2)
// ---------------------------------------------------------------------------
enum class ComponentKind : unsigned char {
    Panel = 0,        // o rectângulo de fundo (0.7.0)
    GlassPanel = 1,   // o painel translúcido («Painel de vidro» da paleta)
    Label = 2,       // o texto de uma linha
    Button = 3,      // o botão com estados
    Image = 4,       // a imagem (contain — nunca deforma)
    Column = 5,      // a coluna (VBox 0.7.4)
    Row = 6,         // a linha (HBox 0.7.4)
    Menu = 7,        // a lista vertical de opções
    Card = 8,        // o painel com título no topo
    Article = 9,      // o texto multilinha com wrap
    TextInput = 10,   // o campo de texto (o valor no text)
    Scroll = 11,      // o contentor com clip + thumb
    Slider = 12,     // o controlo de valor contínuo
    Toggle = 13,     // o interruptor
    HealthBar = 14,   // a barra de valor (HUD)
    Joystick = 15,    // a base + knob (o input do jogo)
    TouchControls = 16,  // o composto: joystick + 2 botões de acção
};

constexpr int kComponentKindCount = 17;

/// O nome CANÓNICO do tipo (o vocabulário da paleta auditada — PT).
const char* component_kind_name(ComponentKind k) noexcept;

/// Column/Row organizam os filhos pelo contentor da FASE 2.
bool component_kind_is_container(ComponentKind k) noexcept;

/// O Scroll CLIPA os filhos ao seu rect (a passagem empurra o clip).
bool component_kind_clips_children(ComponentKind k) noexcept;

// ---------------------------------------------------------------------------
// O ESTADO DE UM COMPONENTE (a TABELA LATERAL por UID — o paralelo do
// LayoutStyle/TransformStyle/PaintStyle: valores por identidade, NÃO uma
// segunda árvore; por OPERAÇÃO, nunca por frame)
// ---------------------------------------------------------------------------
struct ComponentStyle {
    ComponentKind kind = ComponentKind::Panel;

    /// O texto/valor UTF-8 (Button/Label/Card: uma linha; Article/Menu:
    /// multilinha por '\n'; TextInput: o VALOR; TouchControls: os rótulos
    /// dos 2 botões por '\n'). Buffer FIXO (zero alocação no caminho).
    char text[96] = {};

    /// A referência de imagem (Image; Panel/Button: textura opcional).
    char image_ref[64] = {};

    /// O valor (Slider: vmin..vmax; Toggle: >0.5 = ligado; HealthBar/
    /// Scroll: a fracção 0..1 do thumb).
    float value = 0.f;
    float vmin = 0.f;
    float vmax = 1.f;

    /// A posição VISUAL do knob do joystick (−1..1 por eixo; 0,0 = centro).
    float knob_x = 0.f;
    float knob_y = 0.f;

    /// A OPACIDADE (0..1 — multiplica o alfa das cores na emissão; a cura
    /// honesta do defeito D11 da auditoria: o campo MORTO do sistema
    /// antigo AQUI desenha de verdade).
    float alpha = 1.f;

    /// O inset do texto (px lógicos; o default 10 é o gramado da casa).
    float inset = 10.f;

    /// A escala da fonte (o multiplicador da base do atlas).
    float font_scale = 1.f;

    /// O alinhamento do texto (Menu/Label/TextInput).
    HAlign text_align = HAlign::Start;
};

// ---------------------------------------------------------------------------
// UIComponentStyles — a tabela lateral dos componentes (o padrão da casa)
// ---------------------------------------------------------------------------
class UIComponentStyles {
public:
    /// Os contadores honestos (a tabela é AFERVADA, não afirmada).
    struct Stats {
        std::uint64_t lookups = 0;        // find_style executados
        std::uint64_t misses = 0;         // find_style sem registo
        std::uint64_t orphan_sweeps = 0;  // varreduras executadas
        std::uint64_t orphans_swept = 0;  // registos varridos
    };

    UIComponentStyles() = default;
    ~UIComponentStyles() = default;
    UIComponentStyles(const UIComponentStyles&) = delete;
    UIComponentStyles& operator=(const UIComponentStyles&) = delete;

    /// Guarda o estilo (cria/substitui o registo). Por OPERAÇÃO.
    void set_style(UID id, const ComponentStyle& estilo);
    /// Acesso mutável BRUTO (o poder do editor; SEM invalidação própria —
    /// o estado é puro valor visual, sem caches dependentes).
    ComponentStyle& style_of(UID id);
    /// Consulta sem criar registo (nullptr se desconhecido; contado).
    const ComponentStyle* find_style(UID id) const;
    /// Descarta o registo (a remoção do documento NÃO o faz sozinha — o
    /// MESMO contrato forget de F2/F3/F4).
    void forget(UID id);
    /// Esquece tudo.
    void clear();
    /// Registos vivos na tabela.
    std::size_t size() const noexcept;

    /// VARRE os órfãos: registo de UIDs que JÁ NÃO estão no documento
    /// (removidos/destruídos) sai da tabela — a memória do C33 não acumula
    /// detritos de ciclos criar/destruir. Devolve quantos varreu.
    std::size_t sweep_orphans(const UIDocument& doc);

    const Stats& stats() const noexcept { return stats_; }
    void reset_stats() noexcept { stats_ = Stats{}; }

private:
    std::unordered_map<UID::ValueType, ComponentStyle> table_;
    mutable Stats stats_;
};

// ---------------------------------------------------------------------------
// OS DEFAULTS POR TIPO (os números da auditoria — §2.6 do doc 2)
// ---------------------------------------------------------------------------
/// O tamanho de nascimento (px lógicos; defaultSize do sistema antigo).
Size component_default_size(ComponentKind k) noexcept;

/// A pintura de nascimento (fill/borda/raio por tipo — o paralelo do
/// defaultColor/defaultStyles auditado).
PaintStyle component_default_paint(ComponentKind k) noexcept;

/// O estado de nascimento (textos/valores por tipo — o elementDefaultText).
ComponentStyle component_default_style(ComponentKind k) noexcept;

/// O layout de nascimento: Fixed do tamanho default, ancorado ao CENTRO
/// do pai com offsets negativos (o «nascimento centrado» auditado);
/// Column/Row ganham o contentor + padding 8 (o «pad» da casa).
LayoutStyle component_default_layout(ComponentKind k) noexcept;

// ---------------------------------------------------------------------------
// A CRIAÇÃO — UMA operação liga TODAS as tabelas laterais (F1 fábrica +
// F2 estilo + F4 pintura + F5 componente). Devolve o UID criado (0 em
// falha: sem pai válido ou attach recusado — o motivo em doc.last_error()).
// ---------------------------------------------------------------------------
UID add_component(UIDocument& doc, UILayoutEngine& layout,
                  UIComponentStyles& componentes, UIRenderer& rend,
                  ComponentKind kind, UID pai = UID{},
                  const char* nome = nullptr);

// ---------------------------------------------------------------------------
// A PELE — o desenho por tipo, EMITIDO pelas primitivas PÚBLICAS do
// UIRenderer (a integração consumida pelo walk da F4: cada nó COM
// ComponentStyle chama-a no SEU rect-base com a SUA matriz global
// corrente). false sse nada foi emitido (rect degenerado).
// ---------------------------------------------------------------------------
bool draw_component(UIRenderer& rend, const ComponentStyle& c,
                    const PaintStyle& pintura, const Rect& rect);

} // namespace ui2
} // namespace vv
