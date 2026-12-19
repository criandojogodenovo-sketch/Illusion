// ui2/UIDocument.cpp — ILLUSION UI 2.0 (FASE 1): implementação do documento.
#include "ui2/UIDocument.h"

#include <utility>

namespace vv {
namespace ui2 {

UIDocument::UIDocument(std::string nome) : name_(std::move(nome)) {}

UIDocument::~UIDocument() = default;   // a raiz morre em profundidade (posse)

const std::string& UIDocument::name() const noexcept { return name_; }

void UIDocument::set_name(std::string nome) noexcept { name_ = std::move(nome); }

std::unique_ptr<UIComponent> UIDocument::create_component(std::string tipo,
                                                          std::string nome) {
    const UID id = ids_.next();
    if (nome.empty()) {
        // nome por omissão: tipo#uid — legível no painel de hierarquia
        nome = tipo + "#" + id.to_string();
    }
    return UIComponent::make(id, std::move(tipo), std::move(nome));
}

UIComponent* UIDocument::add_root(std::string tipo, std::string nome) {
    std::unique_ptr<UIComponent> novo =
        create_component(std::move(tipo), std::move(nome));
    return attach_root(novo);
}

UIComponent* UIDocument::add_child(UID pai, std::string tipo, std::string nome) {
    std::unique_ptr<UIComponent> novo =
        create_component(std::move(tipo), std::move(nome));
    return attach_child(pai, novo);
}

UIComponent* UIDocument::attach_root(std::unique_ptr<UIComponent>& componente) {
    return hierarchy_.attach_root(componente);
}

UIComponent* UIDocument::attach_child(UID pai,
                                      std::unique_ptr<UIComponent>& componente) {
    return hierarchy_.attach_child(pai, componente);
}

bool UIDocument::remove(UID alvo) { return hierarchy_.destroy(alvo); }

std::unique_ptr<UIComponent> UIDocument::detach(UID alvo) {
    return hierarchy_.detach(alvo);
}

bool UIDocument::move(UID alvo, UID novo_pai) {
    return hierarchy_.reparent(alvo, novo_pai);
}

bool UIDocument::reorder(UID alvo, std::size_t novo_indice) {
    return hierarchy_.reorder(alvo, novo_indice);
}

UIComponent* UIDocument::root() noexcept { return hierarchy_.root(); }
const UIComponent* UIDocument::root() const noexcept { return hierarchy_.root(); }

UIComponent* UIDocument::find(UID id) noexcept { return hierarchy_.find(id); }
const UIComponent* UIDocument::find(UID id) const noexcept {
    return hierarchy_.find(id);
}

bool UIDocument::contains(UID id) const noexcept {
    return hierarchy_.contains(id);
}

std::size_t UIDocument::size() const noexcept { return hierarchy_.size(); }

bool UIDocument::is_ancestor(UID ancestral, UID no) const noexcept {
    return hierarchy_.is_ancestor(ancestral, no);
}

bool UIDocument::validate() const noexcept { return hierarchy_.validate(); }

OpError UIDocument::last_error() const noexcept {
    return hierarchy_.last_error();
}

} // namespace ui2
} // namespace vv
