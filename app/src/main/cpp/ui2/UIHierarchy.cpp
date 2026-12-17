// ui2/UIHierarchy.cpp — ILLUSION UI 2.0 (FASE 1): as operações da árvore.
#include "ui2/UIHierarchy.h"

#include <utility>
#include <vector>

namespace vv {
namespace ui2 {

UIComponent* UIHierarchy::find(UID id) noexcept {
    const auto it = registry_.find(id.value());
    return it != registry_.end() ? it->second : nullptr;
}

const UIComponent* UIHierarchy::find(UID id) const noexcept {
    const auto it = registry_.find(id.value());
    return it != registry_.end() ? it->second : nullptr;
}

bool UIHierarchy::contains(UID id) const noexcept {
    return registry_.find(id.value()) != registry_.end();
}

bool UIHierarchy::is_ancestor(UID ancestral, UID no) const noexcept {
    const UIComponent* alvo = find(no);
    const UIComponent* ascendente = find(ancestral);
    if (alvo == nullptr || ascendente == nullptr) {
        return false;
    }
    for (const UIComponent* p = alvo->parent(); p != nullptr; p = p->parent()) {
        if (p == ascendente) {
            return true;
        }
    }
    return false;
}

bool UIHierarchy::register_subtree(UIComponent* raiz_sub) {
    // 1.ª passagem: recolher e DETECTAR colisões antes de inserir — o
    // registo fica atómico (nunca fica meio preenchido; sem rollback).
    std::vector<UIComponent*> pendentes;
    raiz_sub->for_each_in_subtree(
        [&pendentes](UIComponent* c) { pendentes.push_back(c); return true; });
    for (const UIComponent* c : pendentes) {
        if (registry_.count(c->id().value()) != 0) {
            return false;
        }
    }
    for (UIComponent* c : pendentes) {
        registry_.emplace(c->id().value(), c);
    }
    return true;
}

void UIHierarchy::unregister_subtree(UIComponent* raiz_sub) noexcept {
    std::vector<UIComponent*> nos;
    raiz_sub->for_each_in_subtree(
        [&nos](UIComponent* c) { nos.push_back(c); return true; });
    for (UIComponent* c : nos) {
        registry_.erase(c->id().value());
    }
}

void UIHierarchy::set_subtree_state(UIComponent* raiz_sub,
                                    LifecycleState estado) noexcept {
    raiz_sub->for_each_in_subtree(
        [estado](UIComponent* c) { c->state_ = estado; return true; });
}

UIComponent* UIHierarchy::attach_root(std::unique_ptr<UIComponent>& componente) {
    if (componente == nullptr) {
        mark(OpError::NullComponent);
        return nullptr;
    }
    if (root_ != nullptr) {
        mark(OpError::RootExists);
        return nullptr;
    }
    if (componente->is_attached()) {
        mark(OpError::AlreadyAttached);
        return nullptr;
    }

    UIComponent* cru = componente.get();
    if (!register_subtree(cru)) {
        mark(OpError::IdCollision);   // defensivo: sem raiz o registo está vazio
        return nullptr;
    }
    set_subtree_state(cru, LifecycleState::Attached);
    root_ = std::move(componente);   // a posse passa para a hierarquia
    mark(OpError::None);
    return root_.get();
}

UIComponent* UIHierarchy::attach_child(UID pai,
                                       std::unique_ptr<UIComponent>& componente) {
    if (componente == nullptr) {
        mark(OpError::NullComponent);
        return nullptr;
    }
    if (componente->is_attached()) {
        mark(OpError::AlreadyAttached);
        return nullptr;
    }
    if (pai == componente->id() && !contains(pai)) {
        // anexar o componente SOB si próprio (destacado: o uid dele ainda
        // não está no registo) — auto-referência = ciclo. Se o uid JÁ existir
        // no documento é outra coisa: colisão de identidade (outro ramo).
        mark(OpError::CycleDetected);
        return nullptr;
    }
    UIComponent* pai_ptr = find(pai);
    if (pai_ptr == nullptr) {
        mark(OpError::InvalidReference);
        return nullptr;
    }

    // Ciclos por attach são estruturalmente impossíveis na FASE 1 (os UIDs
    // vêm do gerador ÚNICO do documento e uma subárvore destacada não tem
    // nenhum nó anexado); a colisão de UID abaixo é o que apanha o caso
    // de uma subárvore ESTRANHA (outro documento) trazer um UID nosso —
    // o que em árvore única se traduz em identidade colidida.
    UIComponent* cru = componente.get();
    if (!register_subtree(cru)) {
        mark(OpError::IdCollision);
        return nullptr;
    }
    set_subtree_state(cru, LifecycleState::Attached);
    cru->parent_ = pai_ptr;
    pai_ptr->children_.push_back(std::move(componente));
    mark(OpError::None);
    return cru;
}

std::unique_ptr<UIComponent> UIHierarchy::detach(UID alvo) {
    UIComponent* alvo_ptr = find(alvo);
    if (alvo_ptr == nullptr) {
        mark(OpError::InvalidReference);
        return nullptr;
    }

    if (alvo_ptr == root_.get()) {
        std::unique_ptr<UIComponent> subarvore = std::move(root_);
        unregister_subtree(subarvore.get());
        set_subtree_state(subarvore.get(), LifecycleState::Detached);
        subarvore->parent_ = nullptr;   // a raiz destacada fica SEM pai
        mark(OpError::None);
        return subarvore;
    }

    UIComponent* pai_ptr = alvo_ptr->parent();
    if (pai_ptr == nullptr) {
        mark(OpError::InvalidReference);
        return nullptr;
    }
    auto& irmaos = pai_ptr->children_;
    for (auto it = irmaos.begin(); it != irmaos.end(); ++it) {
        if (it->get() == alvo_ptr) {
            std::unique_ptr<UIComponent> subarvore = std::move(*it);
            irmaos.erase(it);
            unregister_subtree(subarvore.get());
            set_subtree_state(subarvore.get(), LifecycleState::Detached);
            subarvore->parent_ = nullptr;   // deixou de ter pai no documento
            mark(OpError::None);
            return subarvore;
        }
    }
    mark(OpError::InvalidReference);   // inconsistência — o validate() apanha
    return nullptr;
}

bool UIHierarchy::destroy(UID alvo) {
    std::unique_ptr<UIComponent> subarvore = detach(alvo);
    if (subarvore == nullptr) {
        return false;   // o motivo já ficou em last_error_
    }
    subarvore.reset();   // a subárvore morre inteira (posse em profundidade)
    return true;
}

bool UIHierarchy::reparent(UID alvo, UID novo_pai) {
    UIComponent* alvo_ptr = find(alvo);
    if (alvo_ptr == nullptr) {
        mark(OpError::InvalidReference);
        return false;
    }
    if (alvo_ptr == root_.get()) {
        mark(OpError::IsRoot);
        return false;
    }

    UIComponent* novo_pai_ptr = find(novo_pai);
    if (novo_pai_ptr == nullptr) {
        mark(OpError::InvalidReference);
        return false;
    }
    if (novo_pai == alvo) {
        mark(OpError::CycleDetected);
        return false;
    }
    if (is_ancestor(alvo, novo_pai)) {
        mark(OpError::CycleDetected);   // o novo pai vive DENTRO do alvo
        return false;
    }

    // destacar do pai actual SEM perder a posse nem mexer no registo
    // (o conjunto de componentes é o mesmo — só muda quem é o pai)
    UIComponent* pai_actual = alvo_ptr->parent();
    std::unique_ptr<UIComponent> subarvore;
    for (auto it = pai_actual->children_.begin();
         it != pai_actual->children_.end(); ++it) {
        if (it->get() == alvo_ptr) {
            subarvore = std::move(*it);
            pai_actual->children_.erase(it);
            break;
        }
    }
    if (subarvore == nullptr) {
        mark(OpError::InvalidReference);   // inconsistência — nunca deve caçar
        return false;
    }

    alvo_ptr->parent_ = novo_pai_ptr;
    novo_pai_ptr->children_.push_back(std::move(subarvore));
    mark(OpError::None);
    return true;
}

bool UIHierarchy::reorder(UID alvo, std::size_t novo_indice) {
    UIComponent* alvo_ptr = find(alvo);
    if (alvo_ptr == nullptr) {
        mark(OpError::InvalidReference);
        return false;
    }
    if (alvo_ptr == root_.get()) {
        mark(OpError::IsRoot);
        return false;
    }

    UIComponent* pai_ptr = alvo_ptr->parent();
    if (pai_ptr == nullptr) {
        mark(OpError::InvalidReference);
        return false;
    }
    auto& irmaos = pai_ptr->children_;
    if (novo_indice >= irmaos.size()) {
        mark(OpError::IndexOutOfRange);
        return false;
    }

    const std::size_t actual = alvo_ptr->index_in_parent();
    if (actual == UIComponent::npos) {
        mark(OpError::InvalidReference);
        return false;
    }
    if (actual == novo_indice) {
        mark(OpError::None);   // já está na posição pedida — no-op válido
        return true;
    }

    std::unique_ptr<UIComponent> em_mao = std::move(irmaos[actual]);
    irmaos.erase(irmaos.begin() + static_cast<std::ptrdiff_t>(actual));
    // após o destaque a lista encolheu: o índice pede-se sobre a lista
    // COM o elemento (semântica editor) — no limite insere no fim
    const std::size_t inserir =
        novo_indice < irmaos.size() ? novo_indice : irmaos.size();
    irmaos.insert(irmaos.begin() + static_cast<std::ptrdiff_t>(inserir),
                  std::move(em_mao));
    mark(OpError::None);
    return true;
}

bool UIHierarchy::validate() const noexcept {
    if (root_ == nullptr) {
        return registry_.empty();   // sem raiz não pode haver registo podre
    }
    if (root_->parent() != nullptr) {
        return false;
    }
    if (root_->lifecycle_state() != LifecycleState::Attached) {
        return false;
    }

    // DFS interativa: ligações bidireccionais, estados, registo e unicidade
    std::unordered_map<UID::ValueType, const UIComponent*> vistos;
    std::vector<const UIComponent*> pilha;
    vistos.emplace(root_->id().value(), root_.get());
    pilha.push_back(root_.get());
    while (!pilha.empty()) {
        const UIComponent* no = pilha.back();
        pilha.pop_back();
        if (no->lifecycle_state() != LifecycleState::Attached) {
            return false;
        }
        const auto reg = registry_.find(no->id().value());
        if (reg == registry_.end() || reg->second != no) {
            return false;
        }
        for (const std::unique_ptr<UIComponent>& filho : no->children()) {
            if (filho == nullptr) {
                return false;
            }
            if (filho->parent() != no) {
                return false;
            }
            if (!filho->id().is_valid()) {
                return false;
            }
            if (!vistos.emplace(filho->id().value(), filho.get()).second) {
                return false;   // UID repetido dentro da árvore
            }
            pilha.push_back(filho.get());
        }
    }
    // o registo tem exactamente os anexados: nem a mais (podres) nem a menos
    return vistos.size() == registry_.size();
}

} // namespace ui2
} // namespace vv
