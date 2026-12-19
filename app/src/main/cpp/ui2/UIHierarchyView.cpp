// ui2/UIHierarchyView.cpp — ILLUSION UI 2.0 (FASE 8 — Hierarquia e Biblioteca).
//
// A VISTA lê a árvore VIVA do UIDocument pela pré-ordem da F1, aplica a
// TABELA LATERAL de expansão (bits por UID — zero alocação) e marca a
// linha da SELECÇÃO PARTILHADA (a que o UIInspector tem). As OPERAÇÕES
// de organização são as da F1 (a auditoria da ordem §2: add_child/move/
// reorder/remove JÁ existiam com as regras de integridade — ciclo,
// raiz, referências) com a LIMPEZA das tabelas laterais que a F1 não
// faz sozinha (o contrato forget das F2/F3/F4/F5).
#include "ui2/UIHierarchyView.h"

#include <cstring>

#include "ui2/UIComponent.h"
#include "ui2/UIComponents.h"
#include "ui2/UIDocument.h"
#include "ui2/UIInspector.h"
#include "ui2/UILayoutEngine.h"
#include "ui2/UITransformEngine.h"
#include "ui2/UIRenderer.h"

namespace vv {
namespace ui2 {

namespace {

/// O bit de expansão do UID na tabela lateral (256 UIDs por era de
/// documento — a tabela LIMPA no reset; UIDs > 255: o bit de cima é o
/// módulo — a honestidade do C33: os documentos de UI cabem).
inline bool bit_do_(const std::uint64_t* era, UID id) noexcept {
    const unsigned v = static_cast<unsigned>(id.value());
    return (era[(v >> 6) & 3u] >> (v & 63u)) & 1u;
}
inline void poe_bit_(std::uint64_t* era, UID id, bool on) noexcept {
    const unsigned v = static_cast<unsigned>(id.value());
    const std::uint64_t masc = 1ull << (v & 63u);
    if (on) {
        era[(v >> 6) & 3u] |= masc;
    } else {
        era[(v >> 6) & 3u] &= ~masc;
    }
}

} // namespace

// ---------------------------------------------------------------------------
// o estado de expansão
// ---------------------------------------------------------------------------
bool UIHierarchyView::set_expanded_(const UIDocument& doc, UID id,
                                    bool valor) {
    if (doc.find(id) == nullptr) {
        return false;   // sem nó: recusa (nada pendurado em mortos)
    }
    poe_bit_(expanded_era_, id, valor);
    return true;
}

bool UIHierarchyView::expand(const UIDocument& doc, UID id) {
    ++stats_.toggles;
    return set_expanded_(doc, id, true);
}

bool UIHierarchyView::collapse(const UIDocument& doc, UID id) {
    ++stats_.toggles;
    return set_expanded_(doc, id, false);
}

bool UIHierarchyView::toggle(const UIDocument& doc, UID id) {
    ++stats_.toggles;
    return set_expanded_(doc, id, !is_expanded(id));
}

bool UIHierarchyView::is_expanded(UID id) const {
    return bit_do_(expanded_era_, id);
}

void UIHierarchyView::reset() {
    std::memset(expanded_era_, 0, sizeof(expanded_era_));
    count_ = 0;
}

// ---------------------------------------------------------------------------
// a vista (a pré-ordem da F1 com os ramos recolhidos escondidos)
// ---------------------------------------------------------------------------
int UIHierarchyView::collect(const UIDocument& doc,
                             const UIComponentStyles& comps,
                             UID seleccao) {
    count_ = 0;
    const UIComponent* raiz = doc.root();
    if (raiz == nullptr) {
        ++stats_.collects;
        return 0;
    }
    // a descida manual (a MESMA pré-ordem do for_each_in_subtree — com o
    // CORTE dos ramos recolhidos: os filhos de um recolhido não descem)
    struct Pilha {
        const UIComponent* no;
        int profundidade;
        bool descer_filhos;
    };
    Pilha pilha[kMaxEntries + 8];
    int topo = 0;
    pilha[topo++] = {raiz, 0, is_expanded(raiz->id())};
    while (topo > 0 && count_ < kMaxEntries) {
        const Pilha atual = pilha[--topo];
        {
            Entry& e = entries_[count_];
            e.uid = atual.no->id();
            e.depth = atual.profundidade;
            e.has_children = !atual.no->children().empty();
            e.expanded = is_expanded(atual.no->id());
            e.selected = (atual.no->id() == seleccao);
            const ComponentStyle* cs = comps.find_style(atual.no->id());
            e.kind_name = (cs != nullptr) ? component_kind_name(cs->kind)
                                          : atual.no->type().c_str();
            std::snprintf(e.name, sizeof(e.name), "%s",
                          atual.no->name().c_str());
        }
        ++count_;
        if (atual.descer_filhos) {
            // os filhos em ORDEM INVERSA na pilha ⇒ saem na ordem REAL
            const auto& filhos = atual.no->children();
            for (auto it = filhos.rbegin(); it != filhos.rend(); ++it) {
                if (topo >= kMaxEntries + 8) {
                    break;   // o piso de segurança (nunca rebenta)
                }
                pilha[topo++] = {it->get(), atual.profundidade + 1,
                                 is_expanded((*it)->id())};
            }
        }
    }
    ++stats_.collects;
    return count_;
}

const UIHierarchyView::Entry* UIHierarchyView::entry(int i) const noexcept {
    if (i < 0 || i >= count_) {
        return nullptr;
    }
    return &entries_[i];
}

int UIHierarchyView::find_uid(UID id) const noexcept {
    for (int i = 0; i < count_; ++i) {
        if (entries_[i].uid == id) {
            return i;
        }
    }
    return -1;
}

bool UIHierarchyView::reveal(const UIDocument& doc, UID id) {
    ++stats_.reveals;
    const UIComponent* no = doc.find(id);
    if (no == nullptr) {
        return false;
    }
    bool mexeu = false;
    for (const UIComponent* p = no->parent(); p != nullptr; p = p->parent()) {
        if (!is_expanded(p->id())) {
            poe_bit_(expanded_era_, p->id(), true);
            mexeu = true;
        }
    }
    return mexeu;
}

// ---------------------------------------------------------------------------
// as operações de organização (as da F1 com a limpeza das tabelas)
// ---------------------------------------------------------------------------
UID hier_create_child(UIDocument& doc, UILayoutEngine& layout,
                      UIComponentStyles& comps, UIRenderer& rend,
                      ComponentKind kind, UID pai) {
    // a FÁBRICA da F5: as QUATRO tabelas numa operação (F1 árvore + F2
    // estilo + F4 pintura + F5 estado) — a relação pai-filho REAL
    const UID novo = add_component(doc, layout, comps, rend, kind, pai);
    return novo;
}

bool hier_move(UIDocument& doc, UID alvo, UID novo_pai) {
    return doc.move(alvo, novo_pai);   // a F1: o ciclo/referências/recusas
}

bool hier_reorder(UIDocument& doc, UID alvo, int novo_indice) {
    return doc.reorder(alvo, static_cast<std::size_t>(novo_indice));
}

bool hier_remove(UIDocument& doc, UILayoutEngine& layout,
                 UITransformEngine& trans, UIComponentStyles& comps,
                 UIRenderer& rend, UID alvo) {
    // os UIDs da subárvore ANTES da remoção (para o esquecimento honesto)
    const UIComponent* no = doc.find(alvo);
    if (no == nullptr) {
        return false;
    }
    UID da_subarvore[UIHierarchyView::kMaxEntries + 8];
    int n = 0;
    const_cast<UIComponent*>(no)->for_each_in_subtree(
        [&](UIComponent* filho) {
            if (n < UIHierarchyView::kMaxEntries + 8) {
                da_subarvore[n++] = filho->id();
            }
            return true;
        });
    if (!doc.remove(alvo)) {
        return false;
    }
    // a LIMPEZA (o contrato forget das F2/F3/F4/F5: os registos nunca
    // ficam podres — a varredura da F2/F3 apanha-os na passagem, mas o
    // esquecimento EXPLÍCITO é o caminho limpo do editor)
    for (int i = 0; i < n; ++i) {
        const UID id = da_subarvore[i];
        layout.forget(id);
        trans.forget(id);
        comps.forget(id);
        rend.forget_paint(id);
    }
    return true;
}

} // namespace ui2
} // namespace vv
