#pragma once
// ui2/UIDocument.h — ILLUSION UI 2.0 (FASE 1 — UI Core): o documento.
//
// O UIDocument é o PONTO DE ENTRADA do núcleo novo: possui o gerador de
// UIDs e a hierarquia. A árvore inteira morre com ele (destruição em
// profundidade — a posse exclusiva de unique_ptr garante a ordem segura).
//
// A FÁBRICA é a ÚNICA via de criação: create_component devolve a posse ao
// chamador (unique_ptr destacado) e attach transfere-a para a árvore;
// add_* faz as duas coisas numa só operação (se o attach falhar, o
// componente recém-criado é destruído — nada fica órfão, nada vaza).
//
// FASE 1: identidade + árvore + ciclo de vida. Sem layout, sem desenho,
// sem eventos, sem input — e sem qualquer dependência do sistema antigo
// (UiCanvas/Control/TouchControls/UiRuntime seguem intocados; os
// consumidores ligam-se por adaptadores nas fases seguintes, quando
// existirem e estiverem testados).
#include <cstddef>
#include <memory>
#include <string>

#include "ui2/UIComponent.h"
#include "ui2/UIHierarchy.h"
#include "ui2/UID.h"

namespace vv {
namespace ui2 {

/// Um documento de UI: a árvore + a fábrica de componentes.
class UIDocument {
public:
    /// Cria um documento VAZIO (sem raiz; «nome» para o editor).
    explicit UIDocument(std::string nome = "documento");
    ~UIDocument();   // destrói a árvore inteira, em profundidade

    UIDocument(const UIDocument&) = delete;             // posse exclusiva
    UIDocument& operator=(const UIDocument&) = delete;
    UIDocument(UIDocument&&) = delete;
    UIDocument& operator=(UIDocument&&) = delete;

    const std::string& name() const noexcept;
    void set_name(std::string nome) noexcept;

    // ---- fábrica (a única forma de criar componentes deste documento) ----
    /// Cria um componente DESTACADO (UID único já atribuído). O chamador
    /// detém a posse até ao attach; nome vazio gera tipo#uid.
    std::unique_ptr<UIComponent> create_component(std::string tipo,
                                                  std::string nome = "");

    // ---- montagem (cria + anexa numa só operação) --------------------------
    /// A raiz do documento (falha com RootExists se já houver raiz).
    UIComponent* add_root(std::string tipo, std::string nome = "");
    /// Último filho de «pai» (falha com InvalidReference se o pai não
    /// existir — e o componente recém-criado é destruído).
    UIComponent* add_child(UID pai, std::string tipo, std::string nome = "");

    // ---- anexar componentes previamente criados/desanexados ------------------
    /// Anexa como raiz; em falha o chamador conserva a posse.
    UIComponent* attach_root(std::unique_ptr<UIComponent>& componente);
    /// Anexa como último filho de «pai»; em falha a posse fica ao chamador.
    UIComponent* attach_child(UID pai, std::unique_ptr<UIComponent>& componente);

    // ---- remoção ----------------------------------------------------------------
    /// Remove e DESTRÓI a subárvore de «alvo». false se o alvo não existe.
    bool remove(UID alvo);
    /// Remove PRESERVANDO a subárvore (a posse volta ao chamador — a base
    /// do undo/redo e do arrastar-e-soltar das fases seguintes).
    std::unique_ptr<UIComponent> detach(UID alvo);

    // ---- reorganização -------------------------------------------------------------
    /// Move «alvo» (com a subárvore) para o fim dos filhos de «novo_pai».
    bool move(UID alvo, UID novo_pai);
    /// Reordena «alvo» entre os irmãos (0..irmãos-1); o pai fica.
    bool reorder(UID alvo, std::size_t novo_indice);

    // ---- consultas -------------------------------------------------------------------
    UIComponent* root() noexcept;
    const UIComponent* root() const noexcept;
    UIComponent* find(UID id) noexcept;
    const UIComponent* find(UID id) const noexcept;
    bool contains(UID id) const noexcept;
    /// Componentes anexados (0 enquanto o documento estiver vazio).
    std::size_t size() const noexcept;
    bool is_ancestor(UID ancestral, UID no) const noexcept;

    // ---- diagnóstico ----------------------------------------------------------------------
    /// Integridade profunda da árvore (ver UIHierarchy::validate).
    bool validate() const noexcept;
    /// Motivo da última operação falhada (OpError::None após sucesso).
    OpError last_error() const noexcept;

private:
    std::string name_;
    UIDGenerator ids_;        // os UIDs deste documento (únicos)
    UIHierarchy hierarchy_;   // a posse da árvore + o registo por UID
};

} // namespace ui2
} // namespace vv
