#pragma once
// ui2/UILayoutEngine.h — ILLUSION UI 2.0 (FASE 2 — Layout Engine): o motor.
//
// POSIÇÃO NA ARQUITECTURA (a ordem da FASE 2): um sistema de layout
// INDEPENDENTE do renderer, assente na FASE 1 (intacta) — o motor não
// cria uma segunda árvore: percorre a ÚNICA árvore do UIDocument e
// guarda o estado de layout numa TABELA LATERAL por UID (estilo medido/
// arranjado + bandeiras de sujidade). Nunca há cópias da hierarquia.
//
// O ALGORITMO — duas etapas DETERMINÍSTICAS:
//  MEASURE (top→down): cada nó recebe a disponibilidade do pai e devolve
//   o tamanho de que NECESSITA (Fixed: o explícito; Hug: o intrínseco ou
//   o conteúdo do contentor; Fill: o disponível clampeado; Stretch: a
//   distância entre âncoras estimada contra a disponibilidade). Os filhos
//   de um contentor são medidos com o eixo de EMPILHAMENTO infinito (o
//   contentor pergunta «quanto precisas?»), pelo que a medição flui
//   ESTRITAMENTE de cima para baixo — sem ciclos por construção.
//  ARRANGE (top→down): cada nó recebe o rectângulo de conteúdo do pai e
//   resolve a posição/dimensão FINAIS por eixo (modos + âncoras +
//   offsets + limites + aspecto); os contentores empilham os filhos
//   (posição e eixo de empilhamento calculados PELO MOTOR) e descem.
//
// INVALIDAÇÃO (sem regenerar a árvore): invalidate(uid) suja o nó E OS
// SEUS ASCENDENTES; layout_if_dirty salta tudo quando nada está sujo e,
// no caminho sujo, re-aproveita os valores em cache dos ramos limpos
// (mesma disponibilidade ⇒ medida em cache; mesmo rectângulo ⇒ ramo
// intocado). Adições/remoções de componentes são apanhadas pelo contador
// de tamanho do documento; mudanças de viewport pela revisão do
// resolvedor; move/reorder exigem invalidate() explícito (contrato do
// editor, documentado no relatório).
//
// LIMITES DE SEGURANÇA: kMaxDepth (64 níveis) corta a recursão em
// árvores patológicas (LayoutError::DepthExceeded) — o layout nunca
// explode em recursão descontrolada; ciclos são estruturalmente
// impossíveis na árvore da FASE 1 (validate() a cada operação).
//
// INTRÍNSECOS SEM RENDERER: set_intrinsic_provider regista uma função
// «que tamanho tem o conteúdo deste componente?» — o motor pergunta ao
// PROVEDOR, não ao renderer (a ponte de texto das fases seguintes
// implementa-a; os testes usam provedores de prova e valores manuais).
//
// DESEMPENHO (alvo Realme C33): nenhuma alocação por passagem (as tabelas
// e os scratch vectors são membros reutilizados), nenhuma cópia da
// hierarquia, zero chamadas JNI, zero GL. Afirmações de optimização só
// com MEDIÇÕES — o relatório traz as árvores de 100/500/1000.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

#include "ui2/UILayoutTypes.h"
#include "ui2/UID.h"
#include "ui2/UIComponent.h"
#include "ui2/UIDocument.h"
#include "ui2/UIViewport.h"

namespace vv {
namespace ui2 {

/// O estilo de layout de um componente (a tabela lateral do motor — mutável
/// por style_of/set_style; alterar ⇒ invalidar, ver contrato do relatório).
struct LayoutStyle {
    // ---- ancoragem ------------------------------------------------------
    Anchors anchors;         // normalizadas ao conteúdo do pai
    Offsets offsets;         // lógicas; os 4 lados independentes
    AreaRef area = AreaRef::Reference;   // SÓ a raiz (os outros: do pai)

    // ---- dimensionamento (um modo POR EIXO) --------------------------------
    SizeMode width_mode  = SizeMode::Stretch;
    SizeMode height_mode = SizeMode::Stretch;
    Size fixed {0.f, 0.f};   // FIXED: a dimensão explícita por eixo
    SizeLimits limits;       // min/máx por eixo (o mínimo vence conflitos)

    // ---- aspecto opcional ----------------------------------------------------
    bool  keep_aspect = false;
    float aspect      = 1.f;   // largura/altura — a ALTURA deriva da largura

    // ---- intrínseco manual (HUG de folha; provedor global no motor) ------
    bool  has_intrinsic = false;
    Size  intrinsic {0.f, 0.f};

    // ---- contentor (COLUMN/ROW) ------------------------------------------------
    ContainerKind container = ContainerKind::None;
    Insets padding;                       // os 4 lados
    float spacing = 0.f;                  // entre filhos (≥0)
    HAlign child_align_h = HAlign::Start; // eixo cruzado (Fixed/Hug)
    VAlign child_align_v = VAlign::Start; // eixo cruzado + empacotamento
};

/// Motivo da última falha de layout (None após sucesso).
enum class LayoutError : unsigned char {
    None = 0,
    NoRoot,         // layout sem raiz no documento
    DepthExceeded,  // a árvore passa o limite de profundidade
};

/// O motor de layout de um documento: estilos + medidas + arranjos.
class UILayoutEngine {
public:
    /// Limite de profundidade da recursão de layout (segurança).
    static constexpr std::size_t kMaxDepth = 64;

    UILayoutEngine();
    explicit UILayoutEngine(LogicalResolution ref);
    ~UILayoutEngine();

    UILayoutEngine(const UILayoutEngine&) = delete;
    UILayoutEngine& operator=(const UILayoutEngine&) = delete;

    // ---- viewport (o mundo físico; cada mudança sobe a revisão) -----------
    ViewportResolver& viewport() noexcept { return viewport_; }
    const ViewportResolver& viewport() const noexcept { return viewport_; }

    // ---- estilos (tabela lateral por UID — NÃO uma segunda árvore) --------
    /// Acesso mutável BRUTO: alterar e chamar invalidate() depois (o poder
    /// do editor; o caminho seguro é set_style, que invalida sozinho).
    LayoutStyle& style_of(UID id);
    /// Consulta sem criar registo (nullptr se o componente é desconhecido).
    const LayoutStyle* find_style(UID id) const;
    /// Guarda o estilo e INVALIDA o nó (o caminho seguro do editor).
    void set_style(UIDocument& doc, UID id, LayoutStyle estilo);
    /// Descarta o registo (a remoção do documento não o faz sozinha — ver
    /// contrato no relatório; layout_if_dirty também varre pelo tamanho).
    void forget(UID id);
    /// Esquece tudo (estilos + resultados).
    void clear();

    // ---- dimensões intrínsecas (a interface das fases futuras) -------------
    /// O provedor global: «o conteúdo deste componente mede…» — sem
    /// renderer, sem fonte, sem GL. Substitui-o ⇒ invalidação total.
    using IntrinsicFn = std::function<Size(const UIComponent&)>;
    void set_intrinsic_provider(IntrinsicFn provedor);
    /// O intrínseco MANUAL de um componente (testes/editor; vence o provedor).
    void set_intrinsic_size(UIDocument& doc, UID id, Size tamanho);

    // ---- invalidação -----------------------------------------------------------
    /// Sujar o nó E OS ASCENDENTES (o caminho da raiz até ele).
    void invalidate(UIDocument& doc, UID id);
    /// Sujar tudo (a próxima passagem é completa).
    void invalidate_all();
    /// Há trabalho pendente (nó sujo ou mundo mudou)?
    bool needs_layout() const noexcept;

    // ---- execução ----------------------------------------------------------------
    /// Passagem COMPLETA (invalida tudo primeiro): measure + arrange.
    /// false + last_error() quando falha (sem raiz / profundidade).
    bool layout(UIDocument& doc);
    /// Passagem INCREMENTAL: nada sujo ⇒ NENHUM trabalho (nem medição);
    /// caminho sujo ⇒ re-aproveita os ramos limpos em cache.
    bool layout_if_dirty(UIDocument& doc);

    // ---- resultados (coordenadas LÓGICAS absolutas do documento) ----------
    /// O rectângulo arranjado (nullptr se nunca foi arranjado).
    const Rect* find_rect(UID id) const;
    /// O rectângulo arranjado ou o defeito dado (nunca inventa valor).
    Rect rect_of(UID id, Rect defeito = Rect{}) const;
    /// O tamanho medido (nullptr se nunca foi medido).
    const Size* find_measured(UID id) const;

    // ---- diagnóstico ----------------------------------------------------------------
    LayoutError last_error() const noexcept { return last_error_; }

private:
    struct Record {
        LayoutStyle style;
        Rect  rect;        // arranjo final (lógico absoluto)
        Size  measured;     // medida da última passagem
        Size  avail;       // a disponibilidade com que foi medido
        bool  dirty = true;
        bool  has_rect = false;
        bool  has_measured = false;
    };

    Record& ensure_record(UID id);
    Record* find_record(UID id);

    // passagens
    Size  measure(UIComponent& no, float disp_w, float disp_h,
                  std::size_t profundidade);
    void  arrange(UIComponent& no, const Rect& area_do_pai,
                  std::size_t profundidade);
    void  place_child(UIComponent& filho, const Rect& novo_rect,
                      std::size_t profundidade);
    void  arrange_children(UIComponent& pai, const Rect& conteudo,
                            std::size_t profundidade);
    void  arrange_container(UIComponent& pai, Record& rec,
                             const Rect& conteudo, std::size_t profundidade);

    // resolução por eixo
    void  resolve_extent_x(const Record& rec, const Rect& area,
                            float* pos_x, float* tam_x) const;
    void  resolve_extent_y(const Record& rec, const Rect& area,
                            float* pos_y, float* tam_y) const;
    void  finalize_size(Size* tamanho, const LayoutStyle& st) const;

    // intrínseco efectivo de um nó (manual > provedor > 0)
    Size  intrinsic_of(const UIComponent& no, const LayoutStyle& st) const;

    Rect  root_area(const LayoutStyle& st_root) const;
    void  mark_dirty_chain(UIComponent* no);
    bool  full_pass(UIDocument& doc);

    std::unordered_map<UID::ValueType, Record> records_;
    ViewportResolver viewport_;
    IntrinsicFn intrinsic_provider_;

    // scratch REUTILIZADO (zero alocação por passagem — alvo C33)
    std::vector<float> scratch_pos_;
    std::vector<float> scratch_size_;

    // vigias do mundo (invalidação automática)
    std::uint64_t viewport_epoch_ = 0;
    std::size_t   last_doc_size_ = 0;
    bool any_dirty_ = true;

    LayoutError last_error_ = LayoutError::None;
};

} // namespace ui2
} // namespace vv
