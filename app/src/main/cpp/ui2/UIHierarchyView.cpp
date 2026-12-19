// ui2/UIHierarchyView.cpp — ILLUSION UI 2.0 (FASE 8 — Hierarquia e Biblioteca).
//
// A VISTA lê a árvore VIVA do UIDocument pela pré-ordem da F1, aplica a
// TABELA LATERAL de expansão (por UID INTEGRAL — a cura da D1 da auditoria
// forense: zero alocação e zero colisões) e marca a linha da SELECÇÃO
// PARTILHADA (a que o UIInspector tem). As OPERAÇÕES de organização são as
// da F1 (a auditoria da ordem §2: add_child/move/reorder/remove JÁ
// existiam com as regras de integridade — ciclo, raiz, referências) com a
// LIMPEZA das tabelas laterais que a F1 não faz sozinha (o contrato forget
// das F2/F3/F4/F5).
#include "ui2/UIHierarchyView.h"

#include <cstring>
#include <vector>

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

// (A tabela de 256 BITS antiga — bit_do_/poe_bit_ com o índice (uid/64)%4 —
// SAIU na auditoria forense D1: UIDs que diferem de exactamente 256
// partilhavam o MESMO bit; o gerador monotónico da F1 cruza esse limite
// numa sessão de edição normal e DOIS NÓS VIVOS ficavam colados no mesmo
// estado. A cura é a tabela abaixo: chaves pelo valor INTEGRAL do UID.)

} // namespace

// ---------------------------------------------------------------------------
// a tabela de expansão (UID INTEGRAL — hash de endereçamento aberto fixo)
// ---------------------------------------------------------------------------
int UIHierarchyView::exp_casa_(std::uint64_t uid) const noexcept {
    // o hash multiplicativo (a constante de Fibonacci) — os 8 bits de cima
    // dão a casa em 256 slots; os UIDs monotónicos da F1 espalham-se bem
    // (a sonda linear cuida do resto)
    const std::uint64_t mistura = uid * 0x9E3779B97F4A7C15ull;
    return static_cast<int>(mistura >> 56);
}

int UIHierarchyView::exp_slot_(std::uint64_t uid) const noexcept {
    if (uid == 0) {
        return -1;   // o UID nulo nunca é chave
    }
    int i = exp_casa_(uid);
    for (int n = 0; n < kExpSlots; ++n) {
        if (expanded_[i].uid == uid) {
            return i;
        }
        if (expanded_[i].uid == 0) {
            return -1;   // o encadeamento acabou — não está lá
        }
        i = (i + 1 == kExpSlots) ? 0 : i + 1;
    }
    return -1;   // cheia SEM a chave (defensivo — exp_poe_ recusa antes)
}

bool UIHierarchyView::exp_poe_(std::uint64_t uid, bool on) noexcept {
    if (uid == 0) {
        return false;
    }
    const int existe = exp_slot_(uid);
    if (existe >= 0) {
        expanded_[existe].on = on;   // o registo existe: escreve nele
        return true;
    }
    int i = exp_casa_(uid);
    for (int n = 0; n < kExpSlots; ++n) {
        if (expanded_[i].uid == 0) {
            expanded_[i].uid = uid;
            expanded_[i].on = on;
            return true;
        }
        i = (i + 1 == kExpSlots) ? 0 : i + 1;
    }
    return false;   // cheia (256 nós com estado): a RECUSA honesta — o nó
                     // fica no defeito (recolhido) e o chamador devolve false
}

void UIHierarchyView::exp_apaga_(std::uint64_t uid) noexcept {
    const int alvo = exp_slot_(uid);
    if (alvo < 0) {
        return;
    }
    // o RECUO (backward-shift deletion): sem túmulos — o registo que
    // DEPENDE do buraco vem para ele; o encadeamento fica sempre denso
    int j = alvo;
    int k = alvo;
    for (;;) {
        expanded_[j] = ExpSlot{};   // o buraco abre em j
        for (;;) {
            k = (k + 1 == kExpSlots) ? 0 : k + 1;
            if (expanded_[k].uid == 0) {
                return;   // o agrupamento acabou — o buraco fica aberto
            }
            const int casa = exp_casa_(expanded_[k].uid);
            // a casa de k está no intervalo (j, k] cíclico? o encadeamento
            // de k NÃO passa pelo buraco → o registo fica onde está
            const bool fica = (j < k) ? (j < casa && casa <= k)
                                       : (casa > j || casa <= k);
            if (fica) {
                continue;   // o agrupamento continua — olha o próximo
            }
            break;   // o registo k depende do buraco: vem para j
        }
        expanded_[j] = expanded_[k];   // muda para o buraco…
        j = k;                            // …e o buraco passa a ser k
    }
}

void UIHierarchyView::exp_varre_(const UIDocument& doc) {
    // os mortos saem (a tabela acompanha a árvore VIVA — a memória do C33
    // não acumula estado de nós apagados; o recuo mantém a sonda densa)
    for (int i = 0; i < kExpSlots;) {
        if (expanded_[i].uid != 0 && !doc.contains(UID(expanded_[i].uid))) {
            exp_apaga_(expanded_[i].uid);
            // o recuo pode TER TRAZIDO outro registo para i — reexamina o
            // MESMO índice antes de avançar
        } else {
            ++i;
        }
    }
}

// ---------------------------------------------------------------------------
// o estado de expansão
// ---------------------------------------------------------------------------
bool UIHierarchyView::set_expanded_(const UIDocument& doc, UID id,
                                    bool valor) {
    if (doc.find(id) == nullptr) {
        return false;   // sem nó: recusa (nada pendurado em mortos)
    }
    return exp_poe_(id.value(), valor);   // a chave é o UID INTEGRAL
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
    const int i = exp_slot_(id.value());
    return (i >= 0) && expanded_[i].on;
}

void UIHierarchyView::reset() {
    for (ExpSlot& s : expanded_) {
        s = ExpSlot{};
    }
    count_ = 0;
}

// ---------------------------------------------------------------------------
// a vista (a pré-ordem da F1 com os ramos recolhidos escondidos)
// ---------------------------------------------------------------------------
int UIHierarchyView::collect(const UIDocument& doc,
                             const UIComponentStyles& comps,
                             UID seleccao) {
    count_ = 0;
    exp_varre_(doc);   // os mortos saem da tabela ANTES de a ler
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
            // os filhos em ORDEM INVERSA na pilha ⇒ saem na ordem REAL.
            // A AUDITORIA FORENSE D1/D17: o piso ANTIGO (`topo >= kMax+8 →
            // break` a meio do rbegin) empurrava só os PRIMEIROS filhos
            // EM INVERSO — o pop dava o ÚLTIMO deles PRIMEIRO: com mais de
            // 72 filhos a vista EMITIA um bloco do MEIO em ordem trocada
            // (o teste novo com 300 filhos apanhou-o: entry(1) era o filho
            // 164, não o filho 0). A CURA: empurra apenas os PRIMEIROS
            // «cabem» filhos (a truncatura HONESTA — os últimos saem), em
            // inverso ⇒ o pop devolve a pré-ordem REAL child[0] primeiro.
            const auto& filhos = atual.no->children();
            const int totalFilhos = static_cast<int>(filhos.size());
            int cabem = kMaxEntries - count_ - topo;   // o que ainda cabe
            if (cabem > totalFilhos) {
                cabem = totalFilhos;
            }
            for (int idx = cabem - 1; idx >= 0; --idx) {
                if (topo >= kMaxEntries + 8) {
                    break;   // o piso físico (defensivo — nunca rebenta)
                }
                const UIComponent* filho = filhos[static_cast<std::size_t>(idx)].get();
                pilha[topo++] = {filho, atual.profundidade + 1,
                                 is_expanded(filho->id())};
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
            (void)exp_poe_(p->id().value(), true);   // a UID INTEGRAL (D1)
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
    // os UIDs da subárvore ANTES da remoção (para o esquecimento honesto).
    // A AUDITORIA FORENSE D2: o array fixo de kMaxEntries+8 (72) TRUNCAVA
    // subárvores maiores — os nós 73+ ficavam ÓRFÃOS nas tabelas de layout/
    // componentes/pintura (a F3 auto-cura; a F2/F4/F5 NÃO). A cura: a
    // recolha é SEM TECTO — TODOS os UIDs da subárvore chegam ao forget.
    // (A alocação do vector é por OPERAÇÃO de remoção — nunca por frame;
    // libera no regresso. O honesto: a correcção antes do microcusto.)
    const UIComponent* no = doc.find(alvo);
    if (no == nullptr) {
        return false;
    }
    std::vector<UID> da_subarvore;
    da_subarvore.reserve(UIHierarchyView::kMaxEntries + 8);
    const_cast<UIComponent*>(no)->for_each_in_subtree(
        [&](UIComponent* filho) {
            da_subarvore.push_back(filho->id());
            return true;
        });
    if (!doc.remove(alvo)) {
        return false;
    }
    // a LIMPEZA COMPLETA (o contrato forget das F2/F3/F4/F5: os registos
    // nunca ficam podres — TODOS os da subárvore, sem tecto)
    for (const UID id : da_subarvore) {
        layout.forget(id);
        trans.forget(id);
        comps.forget(id);
        rend.forget_paint(id);
    }
    return true;
}

} // namespace ui2
} // namespace vv
