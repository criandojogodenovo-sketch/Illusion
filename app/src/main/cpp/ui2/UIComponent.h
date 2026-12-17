#pragma once
// ui2/UIComponent.h — ILLUSION UI 2.0 (FASE 1 — UI Core): o nó da árvore.
//
// FASE 1 = identidade + relações pai/filho + ciclo de vida. Layout,
// transformações, desenho e eventos chegam nas fases seguintes — este nó
// NÃO conhece GL, Android, JNI ou Compose (nem o sistema antigo).
//
// POSSE (o contrato da FASE 1, cumprido por construção):
//  1. Só UIDocument::create_component cria componentes (a fábrica única).
//  2. A posse flui SEMPRE por std::unique_ptr: o documento possui a raiz
//     e cada componente possui os seus filhos (posse exclusiva, em
//     profundidade — a destruição de um nó leva a subárvore inteira).
//  3. parent() é OBSERVAÇÃO (apontador cru, sem posse): válido apenas
//     enquanto o componente estiver anexado ao documento.
//  4. Um componente anexado nunca é destruído directamente: sai da
//     árvore só pelas operações do documento (remove/detach/destruição do
//     próprio documento) — o registo da hierarquia nunca fica podre.
//  5. attach_* recusado NÃO transfere a posse: o chamador continua a
//     deter o componente (o parâmetro é referência in-out de unique_ptr).
//
// A ORDEM dos filhos é significativa (a ordem z futura) e só muda pelas
// operações da hierarquia — nunca editada à mão fora delas.
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "ui2/UID.h"

namespace vv {
namespace ui2 {

/// Estado do ciclo de vida (as regras de referência da FASE 1):
///  - Detached: existe e tem dono, mas NÃO está na árvore de nenhum
///    documento (find() não o vê; as operações recusam-no como alvo).
///  - Attached: faz parte da árvore de um documento (raiz ou descendente).
enum class LifecycleState { Detached = 0, Attached = 1 };

/// Nó genérico da árvore de UI — um por componente do documento.
class UIComponent {
public:
    /// Índice inválido (usado pelas operações de ordenação).
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

    // ---- identidade -------------------------------------------------------
    UID id() const noexcept { return id_; }
    const std::string& type() const noexcept { return type_; }
    const std::string& name() const noexcept { return name_; }
    void set_name(std::string nome) { name_ = std::move(nome); }

    // ---- relações pai/filho -------------------------------------------------
    UIComponent* parent() noexcept { return parent_; }
    const UIComponent* parent() const noexcept { return parent_; }

    const std::vector<std::unique_ptr<UIComponent>>& children() const noexcept {
        return children_;
    }
    std::size_t child_count() const noexcept { return children_.size(); }
    UIComponent* child_at(std::size_t indice) noexcept;
    const UIComponent* child_at(std::size_t indice) const noexcept;

    /// Posição entre os irmãos (0..n-1); npos se não tem pai.
    std::size_t index_in_parent() const noexcept;

    /// Profundidade até à raiz da (sub)árvore a que pertence (raiz = 0).
    std::size_t depth() const noexcept;

    /// Tamanho da subárvore incluindo o próprio (uma folha = 1).
    std::size_t subtree_size() const noexcept;

    // ---- ciclo de vida --------------------------------------------------------
    LifecycleState lifecycle_state() const noexcept { return state_; }
    bool is_attached() const noexcept { return state_ == LifecycleState::Attached; }

    /// Travessia pré-ordem (o próprio primeiro, os filhos depois, em ordem).
    /// O visitante devolve false para INTERROMPER a travessia.
    template <typename Visitante>
    void for_each_in_subtree(Visitante&& visitante) {
        if (!visitante(this)) {
            return;
        }
        for (const std::unique_ptr<UIComponent>& filho : children_) {
            filho->for_each_in_subtree(visitante);
        }
    }
    template <typename Visitante>
    void for_each_in_subtree(Visitante&& visitante) const {
        if (!visitante(this)) {
            return;
        }
        for (const std::unique_ptr<UIComponent>& filho : children_) {
            filho->for_each_in_subtree(visitante);
        }
    }

private:
    // a criação e as mutações estruturais passam SEMPRE pela fábrica do
    // documento e pela hierarquia (friends) — mais ninguém toca nas
    // ligações internas
    friend class UIDocument;
    friend class UIHierarchy;

    UIComponent(UID id, std::string tipo, std::string nome);
    static std::unique_ptr<UIComponent> make(UID id, std::string tipo,
                                             std::string nome);

    UID id_;
    std::string type_;
    std::string name_;
    UIComponent* parent_ = nullptr;                     // observação — sem posse
    std::vector<std::unique_ptr<UIComponent>> children_;  // posse exclusiva
    LifecycleState state_ = LifecycleState::Detached;
};

} // namespace ui2
} // namespace vv
