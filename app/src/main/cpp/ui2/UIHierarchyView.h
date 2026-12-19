#pragma once
// ui2/UIHierarchyView.h — ILLUSION UI 2.0 (FASE 8 — Hierarquia e Biblioteca).
//
// POSIÇÃO NA ARQUITECTURA (a ordem da FASE 8): a VISTA ACHATADA da
// ÁRVORE REAL do UIDocument (F1) para o painel da Hierarquia — pre-ordem
// com os SUBTREES recolhidos escondidos. NÃO é uma segunda árvore: lê o
// documento VIVO (os nós, os nomes, os pais/filhos REAIS) e o estado de
// EXPANSÃO vive numa TABELA LATERAL por UID (o MESMO padrão estrutural de
// F2/F3/F4/F5 — valores por identidade, por OPERAÇÃO, nunca por frame).
//
// A SELECÇÃO não vive AQUI: a hierarquia LÊ a selecção do UIInspector (o
// estado PARTILHADO da FASE 7-complemento) — a linha marcada é sempre a do
// elemento SELECIONADO (Inspector/Hierarquia/Viewport vêem o MESMO estado;
// nunca duas selecções contraditórias).
//
// O REVELAR (a sincronização na direcção viewport→hierarquia): quando um
// elemento escondido dentro de um ramo recolhido é seleccionado no
// viewport, reveal() expande os ANCESTRAIS — a linha fica VISÍVEL (a
// hierarquia «reflete a alteração» da ordem §3).
//
// DESEMPENHO (Realme C33): collect() é por OPERAÇÃO (selecção/toggle/estrutural
// — nunca por frame); a lista vive num ARRAY FIXO de kMaxEntries entradas
// com os nomes em buffers char[64] — zero alocação; a travessia é a MESMA
// pré-ordem do for_each_in_subtree da F1.
#include <cstddef>
#include <cstdint>

#include "ui2/UID.h"
#include "ui2/UIComponents.h"

namespace vv {
namespace ui2 {

class UIDocument;
class UIInspector;
class UIComponentStyles;
class UILayoutEngine;
class UITransformEngine;
class UIRenderer;

/// A vista achatada da hierarquia do documento (FASE 8 — o modelo do painel).
class UIHierarchyView {
public:
    /// Uma linha da vista (o valor lido do nó REAL + o estado de expansão).
    struct Entry {
        UID uid{};
        int depth = 0;
        char name[64] = {};          // o nome REAL do nó (a F1)
        const char* kind_name = "";   // o tipo CANÓNICO da paleta (F5)
        bool has_children = false;    // o nó tem filhos (a seta ±)
        bool expanded = false;       // o estado corrente (a tabela lateral)
        bool selected = false;        // == a selecção do UIInspector
    };

    /// Capacidade da lista (o documento vivo cabe: o documento REAL da
    /// app monta ~90 nós — 128 linhas visíveis com folga; a AUDITORIA
    /// FORENSE D1/D3: os 64 antigos TRUNCAVAM o documento real).
    static constexpr int kMaxEntries = 128;

    /// Os contadores honestos (a vista é AFERVADA, não afirmada).
    struct Stats {
        std::uint64_t collects = 0;
        std::uint64_t toggles = 0;
        std::uint64_t reveals = 0;
    };

    UIHierarchyView() = default;
    ~UIHierarchyView() = default;
    UIHierarchyView(const UIHierarchyView&) = delete;
    UIHierarchyView& operator=(const UIHierarchyView&) = delete;

    // ---- o estado de expansão (a TABELA LATERAL por UID) ---------------
    /// Expande/recolhe o nó (recusado sse o nó não existe no documento —
    /// a honestidade: nada de estado pendurado em mortos).
    bool expand(const UIDocument& doc, UID id);
    bool collapse(const UIDocument& doc, UID id);
    bool toggle(const UIDocument& doc, UID id);
    /// O estado corrente (false se sem registo — os SEM filhos nunca
    /// precisam: recolhido por omissão não lhes mente).
    bool is_expanded(UID id) const;
    /// A raiz nasce EXPANDIDA (a vista inicial mostra o documento vivo).
    void reset();

    // ---- a vista (a leitura da árvore REAL, por OPERAÇÃO) --------------
    /// Recolhe a lista achatada: pré-ordem; os ramos RECOLHIDOS ficam com
    /// UMA linha (a do próprio) e os filhos escondidos. «seleccao» é o UID
    /// seleccionado (o dono lê-o do UIInspector — o estado partilhado);
    /// «comps» lê o TIPO canónico de cada nó (a tabela lateral da F5).
    /// Devolve o número de linhas (0 sse o documento está sem raiz).
    int collect(const UIDocument& doc, const UIComponentStyles& comps,
                UID seleccao);
    /// A linha i do último collect (nullptr fora do intervalo).
    const Entry* entry(int i) const noexcept;
    /// O índice da linha do UID no último collect (−1 se não visível).
    int find_uid(UID id) const noexcept;

    // ---- o revelar (a sincronização viewport→hierarquia) ----------------
    /// Expande os ANCESTRais de «id» até à raiz (a linha de «id» fica
    /// VISÍVEL na próxima collect — o «refletir a alteração» da ordem).
    bool reveal(const UIDocument& doc, UID id);

    // ---- diagnóstico ----------------------------------------------------
    const Stats& stats() const noexcept { return stats_; }
    void reset_stats() noexcept { stats_ = Stats{}; }

private:
    bool set_expanded_(const UIDocument& doc, UID id, bool valor);

    // ---- a tabela de expansão por UID INTEGRAL (a cura da D1) --------
    /// O slot do hash de endereçamento aberto (UID 0 = vazio — o UID
    /// nulo nunca é chave). A sonda é LINEAR e o apagamento por RECUO
    /// (backward-shift: sem túmulos, o encadeamento fica sempre denso).
    /// Capacidade FIXA: zero alocação, chaves por valor INTEGRAL do UID
    /// (os UIDs que diferem de 256 NÃO partilham estado — o defeito D1
    /// da auditoria: a tabela de 256 BITS antiga indexava (uid/64)%4 e
    /// (uid%64), colidindo UIDs a cada 256).
    static constexpr int kExpSlots = 256;
    struct ExpSlot {
        std::uint64_t uid = 0;   // 0 = vazio (o UID nulo nunca é chave)
        bool on = false;
    };
    ExpSlot expanded_[kExpSlots];
    int  exp_casa_(std::uint64_t uid) const noexcept;   // o slot natural
    int  exp_slot_(std::uint64_t uid) const noexcept;   // −1 se ausente
    bool exp_poe_(std::uint64_t uid, bool on) noexcept; // false = cheia
    void exp_apaga_(std::uint64_t uid) noexcept;        // o recuo da sonda
    void exp_varre_(const UIDocument& doc);              // mortos saem

    Entry entries_[kMaxEntries];
    int count_ = 0;
    Stats stats_;
};

// ---------------------------------------------------------------------------
// AS OPERAÇÕES DE ORGANIZAÇÃO (a auditoria da ordem §2: TODAS existem na
// F1 com as regras de integridade — ciclo/recusa de raiz/referências —; a
// FASE 8 EXPÕE-as sobre os SISTEMAS REAIS com a limpeza das tabelas laterais)
// ---------------------------------------------------------------------------
/// Cria um FILHO de «pai» (a relação pai-filho REAL pela fábrica da F5:
/// as QUATRO tabelas ligam numa operação — add_component). O UID novo.
UID hier_create_child(UIDocument& doc, UILayoutEngine& layout,
                      UIComponentStyles& comps, UIRenderer& rend,
                      ComponentKind kind, UID pai);

/// Move o alvo (com a subárvore) para o fim dos filhos de «novo_pai» —
/// a regra da F1: recusa CICLO (o novo pai dentro do alvo), alvo == pai,
/// referências inválidas; devolve false e o motivo em doc.last_error().
bool hier_move(UIDocument& doc, UID alvo, UID novo_pai);

/// Reordena o alvo entre os IRMÃOS (0..n-1; a ordem z segue — a F1).
bool hier_reorder(UIDocument& doc, UID alvo, int novo_indice);

/// Remove o alvo (a SUBÁRVORE inteira morre — a posse única da F1) e
/// LIMPA as tabelas laterais (o esquecimento por UID de sempre: layout/
/// transform/componentes/pintura — os registos nunca ficam podres).
/// A selecção do inspector AUTO-LIMPA na próxima leitura (o contrato F7c).
bool hier_remove(UIDocument& doc, UILayoutEngine& layout,
                 class UITransformEngine& trans, UIComponentStyles& comps,
                 UIRenderer& rend, UID alvo);

} // namespace ui2
} // namespace vv
