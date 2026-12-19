// ui2/UIComponent.cpp — ILLUSION UI 2.0 (FASE 1): implementação do nó.
#include "ui2/UIComponent.h"

#include <utility>

namespace vv {
namespace ui2 {

UIComponent::UIComponent(UID id, std::string tipo, std::string nome)
    : id_(id), type_(std::move(tipo)), name_(std::move(nome)) {}

std::unique_ptr<UIComponent> UIComponent::make(UID id, std::string tipo,
                                               std::string nome) {
    return std::unique_ptr<UIComponent>(
        new UIComponent(id, std::move(tipo), std::move(nome)));
}

UIComponent* UIComponent::child_at(std::size_t indice) noexcept {
    return indice < children_.size() ? children_[indice].get() : nullptr;
}

const UIComponent* UIComponent::child_at(std::size_t indice) const noexcept {
    return indice < children_.size() ? children_[indice].get() : nullptr;
}

std::size_t UIComponent::index_in_parent() const noexcept {
    if (parent_ == nullptr) {
        return npos;
    }
    const auto& irmaos = parent_->children_;
    for (std::size_t i = 0; i < irmaos.size(); ++i) {
        if (irmaos[i].get() == this) {
            return i;
        }
    }
    return npos;   // inconsistência estrutural — o validate() apanha
}

std::size_t UIComponent::depth() const noexcept {
    std::size_t profundidade = 0;
    for (const UIComponent* no = parent_; no != nullptr; no = no->parent_) {
        ++profundidade;
    }
    return profundidade;
}

std::size_t UIComponent::subtree_size() const noexcept {
    std::size_t total = 1;
    for (const std::unique_ptr<UIComponent>& filho : children_) {
        total += filho->subtree_size();
    }
    return total;
}

} // namespace ui2
} // namespace vv
