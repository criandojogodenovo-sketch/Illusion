#pragma once
// ui2/UIHierarchy.h — ILLUSION UI 2.0 (FASE 1 — UI Core): a posse da árvore.
//
// O UIDocument possui UM UIHierarchy; a hierarquia possui a RAIZ (por
// unique_ptr) e o REGISTO por UID: um índice de apontadores de observação
// que dá consultas O(1) aos componentes anexados — nada de procuras O(n),
// nada de cópias da árvore (o registo é mantido por operação: anexar
// acrescenta, desanexar/destruir retira — nunca por frame).
//
// INVARIANTES (verificados a qualquer momento por validate()):
//  1. A raiz é o único nó sem pai; todos os outros anexados têm pai.
//  2. O registo contém EXACTAMENTE os componentes anexados (nem podres,
//     nem a menos).
//  3. Nunca há ciclos (attach/reparent verificam ANTES de mexer; em
//     reparent o alvo não pode cair dentro da própria subárvore).
//  4. A ordem dos filhos é preservada pelas operações.
//
// ERROS: nenhuma operação lança; as falhas devolvem nullptr/false e o
// MOTIVO fica em last_error() (OpError) — afervável sem exceções.
#include <cstddef>
#include <memory>
#include <unordered_map>

#include "ui2/UIComponent.h"
#include "ui2/UID.h"

namespace vv {
namespace ui2 {

/// Motivo da última falha estrutural (None = a última operação correu bem).
enum class OpError {
    None = 0,
    NullComponent,     // o componente passado era nulo
    InvalidReference,  // UID desconhecido / fora do documento
    AlreadyAttached,   // o componente já pertence à árvore
    RootExists,        // já há raiz — o attach_root foi recusado
    IsRoot,            // o alvo é a raiz e a operação não se lhe aplica
    CycleDetected,     // a operação criaria um ciclo
    IdCollision,       // um UID da subárvore choca com um UID existente
    IndexOutOfRange,   // índice fora dos irmãos
};

/// A árvore de um documento: raiz + registo por UID + operações validadas.
class UIHierarchy {
public:
    UIHierarchy() = default;
    ~UIHierarchy() = default;

    // a posse da árvore é exclusiva — nem cópia nem movimento
    UIHierarchy(const UIHierarchy&) = delete;
    UIHierarchy& operator=(const UIHierarchy&) = delete;

    // ---- consulta ---------------------------------------------------------
    UIComponent* root() noexcept { return root_.get(); }
    const UIComponent* root() const noexcept { return root_.get(); }
    bool has_root() const noexcept { return root_ != nullptr; }

    /// Número de componentes anexados (0 enquanto não há raiz).
    std::size_t size() const noexcept { return registry_.size(); }

    /// Consulta O(1); nullptr se o UID não estiver anexado.
    UIComponent* find(UID id) noexcept;
    const UIComponent* find(UID id) const noexcept;
    bool contains(UID id) const noexcept;

    /// true se «ancestral» é ascendente ESTRITO de «no» (false se alguma
    /// referência for inválida — nunca inventa parentesco).
    bool is_ancestor(UID ancestral, UID no) const noexcept;

    // ---- montagem -----------------------------------------------------------
    /// Anexa o componente como RAIZ (o documento tinha de estar vazio).
    /// Em caso de falha o chamador CONSERVA a posse (parâmetro in-out).
    UIComponent* attach_root(std::unique_ptr<UIComponent>& componente);

    /// Anexa o componente como ÚLTIMO filho de «pai» (valida referências,
    /// auto-referência, colisões de UID). Falha = a posse fica ao chamador.
    UIComponent* attach_child(UID pai, std::unique_ptr<UIComponent>& componente);

    // ---- desmontagem -----------------------------------------------------------
    /// Retira «alvo» (com a subárvore) da árvore e DEVOLVE a posse ao
    /// chamador (o documento fica sem raiz se o alvo for a raiz).
    std::unique_ptr<UIComponent> detach(UID alvo);

    /// Retira e DESTRÓI a subárvore de «alvo» (os filhos vão junto).
    bool destroy(UID alvo);

    // ---- reorganização -----------------------------------------------------------
    /// Move «alvo» (com a subárvore) para o fim dos filhos de «novo_pai».
    /// O registo não muda (o conjunto de componentes é o mesmo).
    bool reparent(UID alvo, UID novo_pai);

    /// Reordena «alvo» entre os seus irmãos (0..irmãos-1); o pai fica.
    bool reorder(UID alvo, std::size_t novo_indice);

    // ---- diagnóstico -----------------------------------------------------------
    /// Verificação PROFUNDA: ligações pai/filho bidireccionais, estados de
    /// ciclo de vida, registo completo sem entradas podres, unicidade de
    /// UIDs e alcançabilidade desde a raiz (sem ciclos por construção).
    bool validate() const noexcept;

    /// Motivo da última falha (None após sucesso).
    OpError last_error() const noexcept { return last_error_; }

private:
    bool register_subtree(UIComponent* raiz_sub);   // false = colisão de UID
    void unregister_subtree(UIComponent* raiz_sub) noexcept;
    void set_subtree_state(UIComponent* raiz_sub, LifecycleState estado) noexcept;
    void mark(OpError erro) noexcept { last_error_ = erro; }

    std::unique_ptr<UIComponent> root_;
    std::unordered_map<UID::ValueType, UIComponent*> registry_;  // observação
    OpError last_error_ = OpError::None;
};

} // namespace ui2
} // namespace vv
