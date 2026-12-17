#pragma once
// ui2/UITransformEngine.h — ILLUSION UI 2.0 (FASE 3 — Transform System): o motor.
//
// POSIÇÃO NA ARQUITECTURA (a ordem da FASE 3): um sistema de transformações
// VISUAIS independente do layout, assente nas FASES 1 e 2 (intactas). O
// rectângulo calculado pelo UILayoutEngine é a GEOMETRIA-BASE — este motor
// SÓ O LÊ (find_rect; nunca escreve uma linha do layout) e compõe por cima
// as transformações declaradas por componente. NÃO cria uma segunda árvore:
// o estado (estilo + matrizes + sujidade) vive numa TABELA LATERAL por UID,
// o MESMO padrão estrutural do UILayoutEngine da FASE 2.
//
// A FÓRMULA LOCAL (o coração da FASE 3 — Y para baixo, graus horários):
//
//     rect    = o rectângulo-base do layout (absoluto do documento)
//     l       = rect.pos − rect_do_pai.pos     (a raiz: rect.pos)
//     pv      = clamp01(pivot) · rect.size     (o pivô em coords locais)
//     M_local = T(l + pv + position) · R(θ) · S(s) · T(−pv)
//
// Aplicada a um ponto do CONTEÚDO (0..w, 0..h): primeiro o pivô vai à
// origem, depois escala, depois rotação, e por fim o resultado volta ao
// sítio do layout (l + pv) DESLOCADO por «position». Com a forma identidade
// (0, 0.5, 0, (1,1)) a matriz reduz-se a T(l) — o conteúdo coincide
// EXACTAMENTE com a geometria-base (afervado).
//
// A HIERARQUIA: M_global = M_pai_global · M_local (composição dos pais em
// cascata — a global de um descendente actualiza-se SEMPRE que a de um
// antepassado muda; a LOCAL de um nó só depende do nó e do rect-base do
// PAI imediato). As conversões local/global usam a global em cache e a sua
// inversa (com recusa determinística de matrizes não invertíveis).
//
// INVALIDAÇÃO (o paralelo invertido da FASE 2): lá, mudar um nó suja os
// ASCENDENTES (o layout sobe); aqui, mudar um nó suja os DESCENDENTES (a
// transformação DESCE — a global dos filhos é composta da do pai).
// set_transform/invalidate marcam o nó E a subárvore (uma volta O(subárvore)
// por OPERAÇÃO, nunca por frame); a passagem também propaga o «o pai
// mudou» na descida (a dupla garantia). MUDANÇAS DE LAYOUT são apanhadas
// SOZINHAS: a passagem compara o rect-base usado com o actual (o vigia do
// mundo — o layout muda, o transform segue, sem regeneração manual).
//
// DESEMPENHO (alvo Realme C33): a tabela e os scratch são membros
// reutilizados; a passagem RECOMPUTA só os ramos sujos (os limpos ficam em
// cache — contadores de stats afervam); a varredura de detecção é O(n)
// comparações de rect por PASSAGEM (nunca por frame); as consultas do
// renderer são O(1) por componente (ler a global em cache — ZERO trabalho
// por frame quando nada muda). ZERO alocação na passagem limpa.
//
// LIMITES DE SEGURANÇA: kMaxDepth (64, o MESMO piso do layout) corta a
// descida em árvores patológicas — os nós além do corte ficam com a
// transformação identidade, limpos e coerentes (sem flags penduradas).
//
// SANIDADE (contrato da FASE 3, cumprido na composição): posição/rotação
// NaN ou ±inf → 0; pivô clamp01; escala NaN/±inf → 0; negativa = espelho
// legítimo; escala zero = colapso determinístico (matriz singular). A
// rotação normaliza-se por fmod(±360) (exacto para finitos — a precisão de
// ângulos acumulados por animação não degrada). Nenhuma matriz composta
// sai infinita, nenhum NaN propaga (afervado em teste).
#include <cstddef>
#include <cstdint>
#include <unordered_map>

#include "ui2/UID.h"
#include "ui2/UIComponent.h"
#include "ui2/UIDocument.h"
#include "ui2/UILayoutEngine.h"
#include "ui2/UITransformTypes.h"

namespace vv {
namespace ui2 {

/// O motor de transformações de um documento: estilos + matrizes por UID.
class UITransformEngine {
public:
    /// Limite de profundidade da descida (o MESMO piso do layout — as
    /// árvores que o layout recusa ficam também sem transform além dele).
    static constexpr std::size_t kMaxDepth = 64;

    /// Os contadores honestos (o cache AFERIDO: «recomputes» é o número
    /// que tem de ser ZERO na passagem limpa — as provas dos testes).
    struct Stats {
        std::uint64_t updates = 0;            // passagens (update/...)
        std::uint64_t local_recomputes = 0;   // matrizes locais compostas
        std::uint64_t global_recomputes = 0;  // globais compostas
        std::uint64_t orphan_sweeps = 0;      // varreduras da tabela
    };

    UITransformEngine();
    ~UITransformEngine();

    UITransformEngine(const UITransformEngine&) = delete;
    UITransformEngine& operator=(const UITransformEngine&) = delete;

    // ---- estilos (a tabela lateral por UID — NÃO uma segunda árvore) ----
    /// Guarda o estilo e INVALIDA o nó E A SUBÁRVORE (o caminho seguro).
    void set_transform(UIDocument& doc, UID id, TransformStyle estilo);
    /// Acesso mutável BRUTO (o poder do editor — invalidate() depois, o
    /// MESMO contrato do style_of da FASE 2).
    TransformStyle& transform_of(UID id);
    /// Consulta sem criar registo (nullptr se o componente é desconhecido).
    const TransformStyle* find_transform(UID id) const;
    /// Descarta o registo (a remoção do documento não o faz sozinha — o
    /// MESMO contrato do forget da FASE 2; a passagem TAMBÉM varre os
    /// registos de UIDs que já não estão anexados).
    void forget(UID id);
    /// Esquece tudo (estilos + matrizes + sujidade).
    void clear();
    /// Registos vivos na tabela (o diagnóstico dos testes/esperanças).
    std::size_t record_count() const noexcept;

    // ---- invalidação -----------------------------------------------------
    /// Sujar o nó E A SUBÁRVORE (a transformação desce — o inverso do
    /// invalidate do layout, que sobe aos ascendentes).
    void invalidate(UIDocument& doc, UID id);
    /// Sujar tudo (a próxima passagem é completa).
    void invalidate_all();
    /// Há trabalho pendente?
    bool needs_update() const noexcept;

    // ---- execução (o layout PRIMEIRO; o transform depois — o contrato) ---
    /// Passagem COMPLETA (invalida tudo primeiro): recompõe tudo.
    /// false sse o documento está sem raiz (nada a compor).
    bool update(UIDocument& doc, UILayoutEngine& layout);
    /// Passagem INCREMENTAL: varre a árvore (detecta rects-base mudados e
    /// órfãos) e RECOMPUTA apenas os ramos sujos — os limpos ficam em cache.
    bool update_if_dirty(UIDocument& doc, UILayoutEngine& layout);

    // ---- resultados (as matrizes em cache do último update) -------------
    /// A matriz LOCAL (nullptr se nunca foi composta).
    const Mat2D* find_local_matrix(UID id) const;
    /// A matriz GLOBAL (nullptr se nunca foi composta).
    const Mat2D* find_global_matrix(UID id) const;
    /// A local ou o defeito dado (nunca inventa valor).
    Mat2D local_matrix_of(UID id, Mat2D defeito = Mat2D::identity()) const;
    /// A global ou o defeito dado (nunca inventa valor).
    Mat2D global_matrix_of(UID id, Mat2D defeito = Mat2D::identity()) const;

    // ---- o rectângulo transformado (os quatro cantos) -------------------
    /// O quad do rect-base do componente pela GLOBAL em cache (false sse
    /// não há rect-base/ matriz — o parâmetro fica intocado).
    bool try_transformed_quad(UID id, Quad* out) const;
    /// O quad ou o defeito dado (nunca inventa valor).
    Quad transformed_quad_of(UID id, Quad defeito = Quad{}) const;

    // ---- conversões de pontos (local ⇄ global; entre componentes) -------
    /// Ponto do CONTEÚDO do componente (0..w, 0..h) → coordenadas globais.
    /// Sem matriz em cache devolve o ponto DE ENTRADA (a política: sem
    /// transform conhecida o espaço é o próprio — documentada).
    Vec2 local_to_global(UID id, Vec2 ponto) const;
    /// O mesmo com recusa explícita (false sse sem matriz em cache).
    bool try_local_to_global(UID id, Vec2 ponto, Vec2* out) const;
    /// Ponto GLOBAL → coordenadas do conteúdo do componente (via inversa).
    /// Sem matriz/inversa devolve o ponto de entrada (a mesma política).
    Vec2 global_to_local(UID id, Vec2 ponto) const;
    /// O mesmo com recusa explícita (false sse sem matriz OU não
    /// invertível — a protecção de escalas zero/inválidas mora aqui).
    bool try_global_to_local(UID id, Vec2 ponto, Vec2* out) const;
    /// Ponto no conteúdo de «de» → conteúdo de «para» (ambas as globais
    /// em cache; false em qualquer falha — o caminho do picking futuro).
    bool try_convert_point(UID de, Vec2 ponto, UID para, Vec2* out) const;

    // ---- diagnóstico -------------------------------------------------------
    const Stats& stats() const noexcept { return stats_; }
    void reset_stats() noexcept { stats_ = Stats{}; }

private:
    struct TRecord {
        TransformStyle style;   // o pedido do editor (composto saneado)
        Mat2D local;            // conteúdo do nó → conteúdo do pai
        Mat2D global;           // conteúdo do nó → global do documento
        Rect base_rect{};       // o rect do layout usado na composição
        bool has_local = false;
        bool has_global = false;
        bool has_base = false;
        bool dirty_local = true;
        bool dirty_global = true;
    };

    TRecord& ensure_record(UID id);
    TRecord* find_record(UID id);
    const TRecord* find_record(UID id) const;

    /// A composição da fórmula local (a sanidade entra AQUI — a matriz
    /// composta é sempre finita, custe o que custar o estilo de entrada).
    Mat2D compose_local(const TRecord& rec, const Rect* rect_pai) const;

    /// A descida pré-ordem (o coração da passagem): detecta rect-base
    /// mudado, recompõe a local dos sujos, propaga a global e desce. O
    /// «pai_rect_mudou» transporta a dependência do «l» (a local do filho
    /// herda o rect-base do pai imediato).
    void walk(UIComponent& no, const Mat2D* m_pai, const Rect* rect_pai,
              bool pai_global_mudou, bool pai_rect_mudou,
              UILayoutEngine& layout, std::size_t prof);

    /// Marca a subárvore além do corte de profundidade como coerente
    /// (identidade + limpa — sem flags penduradas para sempre).
    void settle_beyond_depth(UIComponent& no);

    /// A varredura dos registos órfãos (UIDs já não anexados ao documento).
    void sweep_orphans(UIDocument& doc);

    std::unordered_map<UID::ValueType, TRecord> records_;
    bool any_dirty_ = true;
    Stats stats_;
};

} // namespace ui2
} // namespace vv
