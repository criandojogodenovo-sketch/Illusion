// tests/test_ui2_core.cpp — ILLUSION UI 2.0 (FASE 1 — UI Core): testes.
//
// O núcleo novo (ui2/) afirvado SEM renderer: identidade (UID estável e
// único), documento vazio, raiz, filhos, níveis de hierarquia, remoção de
// componente e de subárvore, reordenação de irmãos, rejeição de ciclos e
// de referências inválidas, colisões de UID entre documentos, posse e
// ciclo de vida (destacar/reanexar), destruição do documento e operações
// inválidas — tudo independente de OpenGL/Android/JNI (a suíte do host
// compila o ui2/ directamente; o sistema antigo segue nas suas entradas).
#include "TestFramework.h"

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "ui2/UID.h"
#include "ui2/UIComponent.h"
#include "ui2/UIHierarchy.h"
#include "ui2/UIDocument.h"

using vv::ui2::LifecycleState;
using vv::ui2::OpError;
using vv::ui2::UID;
using vv::ui2::UIDGenerator;
using vv::ui2::UIComponent;
using vv::ui2::UIDocument;

// ---------------------------------------------------------------------------
// 1. documento vazio
TEST(ui2_documento_vazio) {
    UIDocument doc("teste");
    EXPECT(doc.name() == std::string("teste"));
    EXPECT(doc.root() == nullptr);
    EXPECT(doc.size() == 0u);
    EXPECT(doc.validate());

    UIDocument por_omissao;
    EXPECT(por_omissao.name() == std::string("documento"));
    EXPECT(por_omissao.root() == nullptr);
    EXPECT(por_omissao.size() == 0u);
    EXPECT(por_omissao.validate());
}

// ---------------------------------------------------------------------------
// 2. adicionar componente raiz
TEST(ui2_adicionar_raiz) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel", "Raiz");
    ASSERT(raiz != nullptr);
    EXPECT(doc.root() == raiz);
    EXPECT(raiz->type() == std::string("painel"));
    EXPECT(raiz->name() == std::string("Raiz"));
    EXPECT(raiz->id().is_valid());
    EXPECT(raiz->parent() == nullptr);
    EXPECT(raiz->is_attached());
    EXPECT(raiz->lifecycle_state() == LifecycleState::Attached);
    EXPECT(raiz->depth() == 0u);
    EXPECT(raiz->subtree_size() == 1u);
    EXPECT(doc.size() == 1u);
    EXPECT(doc.contains(raiz->id()));
    EXPECT(doc.find(raiz->id()) == raiz);
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 3. adicionar filhos
TEST(ui2_adicionar_filhos) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    UIComponent* a = doc.add_child(raiz->id(), "texto", "A");
    UIComponent* b = doc.add_child(raiz->id(), "botao", "B");
    UIComponent* c = doc.add_child(raiz->id(), "imagem", "C");
    ASSERT(a != nullptr);
    ASSERT(b != nullptr);
    ASSERT(c != nullptr);
    EXPECT(doc.size() == 4u);
    EXPECT(raiz->child_count() == 3u);
    EXPECT(raiz->child_at(0) == a);
    EXPECT(raiz->child_at(1) == b);
    EXPECT(raiz->child_at(2) == c);
    EXPECT(raiz->child_at(3) == nullptr);   // fora do intervalo
    EXPECT(a->parent() == raiz);
    EXPECT(b->parent() == raiz);
    EXPECT(c->parent() == raiz);
    EXPECT(a->index_in_parent() == 0u);
    EXPECT(b->index_in_parent() == 1u);
    EXPECT(c->index_in_parent() == 2u);
    EXPECT(a->depth() == 1u);
    EXPECT(c->depth() == 1u);
    EXPECT(raiz->subtree_size() == 4u);
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 4. vários níveis de hierarquia
TEST(ui2_hierarquia_profunda) {
    UIDocument doc;
    UIComponent* n0 = doc.add_root("painel", "n0");
    ASSERT(n0 != nullptr);
    UIComponent* n1 = doc.add_child(n0->id(), "coluna", "n1");
    ASSERT(n1 != nullptr);
    UIComponent* n2 = doc.add_child(n1->id(), "linha", "n2");
    ASSERT(n2 != nullptr);
    UIComponent* n3 = doc.add_child(n2->id(), "cartao", "n3");
    ASSERT(n3 != nullptr);
    UIComponent* n4 = doc.add_child(n3->id(), "texto", "n4");
    ASSERT(n4 != nullptr);
    EXPECT(n4->depth() == 4u);
    EXPECT(n2->depth() == 2u);
    EXPECT(n0->subtree_size() == 5u);
    EXPECT(n1->subtree_size() == 4u);
    EXPECT(n4->subtree_size() == 1u);
    EXPECT(doc.size() == 5u);
    EXPECT(doc.is_ancestor(n0->id(), n4->id()));
    EXPECT(doc.is_ancestor(n2->id(), n4->id()));
    EXPECT(!doc.is_ancestor(n4->id(), n0->id()));   // o inverso não é
    EXPECT(!doc.is_ancestor(n3->id(), n3->id()));  // ascendente É estrito
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 5. remover componente
TEST(ui2_remover_componente) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    UIComponent* a = doc.add_child(raiz->id(), "texto", "A");
    UIComponent* b = doc.add_child(raiz->id(), "texto", "B");
    ASSERT(a != nullptr);
    ASSERT(b != nullptr);
    EXPECT(doc.size() == 3u);

    const UID uid_a = a->id();
    EXPECT(doc.remove(uid_a));
    EXPECT(doc.size() == 2u);
    EXPECT(doc.find(uid_a) == nullptr);
    EXPECT(!doc.contains(uid_a));
    EXPECT(raiz->child_count() == 1u);
    EXPECT(raiz->child_at(0) == b);            // o irmão sobrevive intacto
    EXPECT(doc.find(b->id()) == b);
    EXPECT(doc.validate());

    // remover o que já não existe
    EXPECT(!doc.remove(uid_a));
    EXPECT(doc.last_error() == OpError::InvalidReference);
    EXPECT(doc.size() == 2u);                  // nada mudou
}

// ---------------------------------------------------------------------------
// 6. remover subárvore
TEST(ui2_remover_subarvore) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    UIComponent* col = doc.add_child(raiz->id(), "coluna", "col");
    ASSERT(col != nullptr);
    UIComponent* f1 = doc.add_child(col->id(), "texto", "f1");
    UIComponent* f2 = doc.add_child(col->id(), "botao", "f2");
    ASSERT(f1 != nullptr);
    ASSERT(f2 != nullptr);
    UIComponent* n3 = doc.add_child(f1->id(), "imagem", "n3");
    ASSERT(n3 != nullptr);
    UIComponent* fora = doc.add_child(raiz->id(), "texto", "fora");
    ASSERT(fora != nullptr);
    EXPECT(doc.size() == 6u);

    const UID uid_col = col->id();
    const UID uid_f1 = f1->id();
    const UID uid_f2 = f2->id();
    const UID uid_n3 = n3->id();
    EXPECT(doc.remove(uid_col));   // arrasta f1, n3 e f2 (toda a subárvore)
    EXPECT(doc.size() == 2u);      // raiz + fora
    EXPECT(doc.find(uid_col) == nullptr);
    EXPECT(doc.find(uid_f1) == nullptr);
    EXPECT(doc.find(uid_f2) == nullptr);
    EXPECT(doc.find(uid_n3) == nullptr);
    EXPECT(doc.find(fora->id()) == fora);   // o que estava fora fica
    EXPECT(raiz->child_count() == 1u);
    EXPECT(raiz->child_at(0) == fora);
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 7. reordenar irmãos
TEST(ui2_reordenar_irmaos) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    UIComponent* a = doc.add_child(raiz->id(), "texto", "A");
    UIComponent* b = doc.add_child(raiz->id(), "texto", "B");
    UIComponent* c = doc.add_child(raiz->id(), "texto", "C");
    UIComponent* d = doc.add_child(raiz->id(), "texto", "D");
    ASSERT(a != nullptr);
    ASSERT(b != nullptr);
    ASSERT(c != nullptr);
    ASSERT(d != nullptr);

    // [A B C D] -> C para 0: [C A B D]
    EXPECT(doc.reorder(c->id(), 0u));
    EXPECT(raiz->child_at(0) == c);
    EXPECT(raiz->child_at(1) == a);
    EXPECT(raiz->child_at(2) == b);
    EXPECT(raiz->child_at(3) == d);
    EXPECT(doc.validate());

    // [C A B D] -> D já está no 3: no-op válido
    EXPECT(doc.reorder(d->id(), 3u));
    EXPECT(raiz->child_at(3) == d);

    // [C A B D] -> A para 3: [C B D A]
    EXPECT(doc.reorder(a->id(), 3u));
    EXPECT(raiz->child_at(0) == c);
    EXPECT(raiz->child_at(1) == b);
    EXPECT(raiz->child_at(2) == d);
    EXPECT(raiz->child_at(3) == a);
    EXPECT(a->index_in_parent() == 3u);
    EXPECT(doc.validate());

    // índice fora dos irmãos
    EXPECT(!doc.reorder(b->id(), 4u));
    EXPECT(doc.last_error() == OpError::IndexOutOfRange);
    // a raiz não se reordena
    EXPECT(!doc.reorder(raiz->id(), 0u));
    EXPECT(doc.last_error() == OpError::IsRoot);
    // alvo desconhecido
    EXPECT(!doc.reorder(UID(9999u), 0u));
    EXPECT(doc.last_error() == OpError::InvalidReference);
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 8. rejeitar ciclos
TEST(ui2_rejeitar_ciclos) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    UIComponent* pai = doc.add_child(raiz->id(), "coluna", "pai");
    ASSERT(pai != nullptr);
    UIComponent* filho = doc.add_child(pai->id(), "texto", "filho");
    ASSERT(filho != nullptr);
    UIComponent* neto = doc.add_child(filho->id(), "botao", "neto");
    ASSERT(neto != nullptr);

    // mover o pai para DENTRO do próprio neto
    EXPECT(!doc.move(pai->id(), neto->id()));
    EXPECT(doc.last_error() == OpError::CycleDetected);
    EXPECT(pai->parent() == raiz);   // nada mudou
    EXPECT(doc.validate());

    // mover um nó para SI PRÓPRIO
    EXPECT(!doc.move(filho->id(), filho->id()));
    EXPECT(doc.last_error() == OpError::CycleDetected);

    // anexar um componente SOB si próprio (auto-referência no attach)
    std::unique_ptr<UIComponent> novo = doc.create_component("texto", "novo");
    ASSERT(novo != nullptr);
    EXPECT(doc.attach_child(novo->id(), novo) == nullptr);
    EXPECT(doc.last_error() == OpError::CycleDetected);
    EXPECT(novo != nullptr);   // a posse fica ao chamador (falha não rouba)
    EXPECT(doc.size() == 4u);

    // destacar a subárvore do pai e tentar reanexá-la sob um nó DELA
    // MESMA (o neto está destacado — referência que o documento não vê)
    std::unique_ptr<UIComponent> sub = doc.detach(pai->id());
    ASSERT(sub != nullptr);
    EXPECT(doc.size() == 1u);   // só a raiz ficou
    EXPECT(doc.attach_child(neto->id(), sub) == nullptr);
    EXPECT(doc.last_error() == OpError::InvalidReference);
    EXPECT(sub != nullptr);     // a posse continua com o chamador
    EXPECT(doc.validate());

    // devolver a subárvore ao documento (fica consistente para o fim)
    UIComponent* devolvido = doc.attach_child(raiz->id(), sub);
    EXPECT(devolvido == pai);
    EXPECT(sub == nullptr);    // a posse passou de novo para a árvore
    EXPECT(doc.size() == 4u);
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 9. rejeitar referências inválidas
TEST(ui2_referencias_invalidas) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    const UID inexistente(9999u);

    EXPECT(doc.add_child(inexistente, "texto") == nullptr);
    EXPECT(doc.last_error() == OpError::InvalidReference);
    EXPECT(doc.find(inexistente) == nullptr);
    EXPECT(!doc.contains(inexistente));
    EXPECT(!doc.remove(inexistente));
    EXPECT(doc.last_error() == OpError::InvalidReference);
    EXPECT(doc.detach(inexistente) == nullptr);
    EXPECT(!doc.move(inexistente, raiz->id()));
    EXPECT(doc.last_error() == OpError::InvalidReference);
    EXPECT(!doc.move(raiz->id(), inexistente));   // a raiz reporta IsRoot
    EXPECT(doc.last_error() == OpError::IsRoot);  // (o alvo raiz nega antes)
    EXPECT(!doc.reorder(inexistente, 0u));
    EXPECT(!doc.is_ancestor(inexistente, raiz->id()));
    EXPECT(!doc.is_ancestor(raiz->id(), inexistente));
    EXPECT(doc.size() == 1u);   // nenhuma operação tocou na árvore
    EXPECT(doc.validate());

    // o UID NULO é inválido por definição
    EXPECT(!UID::null().is_valid());
    EXPECT(doc.find(UID::null()) == nullptr);
}

// ---------------------------------------------------------------------------
// 10. identificadores únicos e estáveis
TEST(ui2_uids_unicos) {
    UIDGenerator gen;
    std::set<UID::ValueType> vistos;
    UID anterior = UID::null();
    for (int i = 0; i < 100; ++i) {
        const UID id = gen.next();
        EXPECT(id.is_valid());
        EXPECT(id != UID::null());
        EXPECT(id != anterior);                    // sempre crescente
        EXPECT(vistos.insert(id.value()).second);  // nunca repetido
        anterior = id;
    }
    EXPECT(gen.last_issued() == anterior.value());

    // num documento: únicos mesmo com remoções (o contador não recua)
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    std::set<UID::ValueType> ids_doc;
    for (int i = 0; i < 50; ++i) {
        UIComponent* filho = doc.add_child(raiz->id(), "texto");
        ASSERT(filho != nullptr);
        EXPECT(ids_doc.insert(filho->id().value()).second);
        EXPECT(filho->id() != raiz->id());
        if (i % 2 == 0) {
            doc.remove(filho->id());   // remover NÃO recicla valores
        }
    }
    UIComponent* ultimo = doc.add_child(raiz->id(), "texto");
    ASSERT(ultimo != nullptr);
    EXPECT(ids_doc.insert(ultimo->id().value()).second);   // UID NOVO
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 11. destruição do documento
TEST(ui2_destruicao_documento) {
    {
        UIDocument doc("efemero");
        UIComponent* raiz = doc.add_root("painel");
        ASSERT(raiz != nullptr);
        for (int i = 0; i < 10; ++i) {
            ASSERT(doc.add_child(doc.root()->id(), "texto") != nullptr);
        }
        EXPECT(doc.size() == 11u);

        // remover a RAIZ deixa o documento vazio E utilizável
        EXPECT(doc.remove(doc.root()->id()));
        EXPECT(doc.root() == nullptr);
        EXPECT(doc.size() == 0u);
        EXPECT(doc.validate());
        UIComponent* nova = doc.add_root("painel", "nova");
        ASSERT(nova != nullptr);
        EXPECT(doc.size() == 1u);
    }   // o documento morre AQUI — a destruição em profundidade tem de
        // ser limpa (o ASan/UBSan da suíte apanha fugas/hangs se falhar)

    UIDocument depois("depois");
    UIComponent* raiz = depois.add_root("painel");
    ASSERT(raiz != nullptr);
    EXPECT(depois.size() == 1u);
    EXPECT(depois.validate());
}

// ---------------------------------------------------------------------------
// 12. operações inválidas (e a posse nas falhas)
TEST(ui2_operacoes_invalidas) {
    UIDocument doc;

    // anexar RAIZ duas vezes
    std::unique_ptr<UIComponent> primeira = doc.create_component("painel", "r1");
    ASSERT(primeira != nullptr);
    UIComponent* ok = doc.attach_root(primeira);
    EXPECT(ok != nullptr);
    EXPECT(primeira == nullptr);   // a posse passou para a árvore
    std::unique_ptr<UIComponent> segunda = doc.create_component("painel", "r2");
    ASSERT(segunda != nullptr);
    EXPECT(doc.attach_root(segunda) == nullptr);
    EXPECT(doc.last_error() == OpError::RootExists);
    EXPECT(segunda != nullptr);             // a posse FICA ao chamador
    EXPECT(!segunda->is_attached());       // e continua destacado
    EXPECT(doc.size() == 1u);

    // anexar um componente JÁ anexado (o envoltório indevido do cru —
    // a guarda AlreadyAttached é a rede de segurança contra dupla posse)
    std::unique_ptr<UIComponent> indevido(doc.root());   // NÃO fazer isto
    EXPECT(doc.attach_child(doc.root()->id(), indevido) == nullptr);
    EXPECT(doc.last_error() == OpError::AlreadyAttached);
    indevido.release();   // não deixa o teste a duplicar a posse
    EXPECT(doc.size() == 1u);

    // unique_ptr NULO
    std::unique_ptr<UIComponent> nulo;
    EXPECT(doc.attach_root(nulo) == nullptr);
    EXPECT(doc.last_error() == OpError::NullComponent);
    EXPECT(doc.attach_child(doc.root()->id(), nulo) == nullptr);
    EXPECT(doc.last_error() == OpError::NullComponent);

    // add_child a um pai inexistente destrói o componente recém-criado
    // (nada fica órfão) e a árvore fica intacta
    EXPECT(doc.add_child(UID(9999u), "texto") == nullptr);
    EXPECT(doc.size() == 1u);

    // a raiz não se move nem se reordena
    EXPECT(!doc.move(doc.root()->id(), doc.root()->id()));
    EXPECT(doc.last_error() == OpError::IsRoot);
    EXPECT(!doc.reorder(doc.root()->id(), 0u));
    EXPECT(doc.last_error() == OpError::IsRoot);
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 13. destacar e reanexar (a base do undo/redo futuro)
TEST(ui2_desanexar_reanexar) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    UIComponent* col = doc.add_child(raiz->id(), "coluna", "col");
    ASSERT(col != nullptr);
    UIComponent* f1 = doc.add_child(col->id(), "texto", "f1");
    UIComponent* f2 = doc.add_child(col->id(), "botao", "f2");
    ASSERT(f1 != nullptr);
    ASSERT(f2 != nullptr);
    UIComponent* outro = doc.add_child(raiz->id(), "texto", "outro");
    ASSERT(outro != nullptr);
    EXPECT(doc.size() == 5u);

    std::unique_ptr<UIComponent> sub = doc.detach(col->id());
    ASSERT(sub != nullptr);
    EXPECT(sub.get() == col);
    EXPECT(doc.size() == 2u);   // raiz + outro
    EXPECT(doc.find(col->id()) == nullptr);
    EXPECT(doc.find(f1->id()) == nullptr);
    EXPECT(!doc.is_ancestor(raiz->id(), f1->id()));
    EXPECT(raiz->child_count() == 1u);

    // a subárvore existe INTEIRA destacada (posse do chamador)
    EXPECT(col->child_count() == 2u);
    EXPECT(col->child_at(0) == f1);
    EXPECT(col->child_at(1) == f2);
    EXPECT(!col->is_attached());
    EXPECT(!f1->is_attached());
    EXPECT(!f2->is_attached());
    EXPECT(col->parent() == nullptr);
    EXPECT(f1->parent() == col);   // as ligações internas vivem
    EXPECT(doc.validate());

    // reanexar: o registo volta inteiro, no fim dos filhos do pai
    UIComponent* re = doc.attach_child(raiz->id(), sub);
    EXPECT(re == col);
    EXPECT(sub == nullptr);   // a posse passou de novo para a árvore
    EXPECT(doc.size() == 5u);
    EXPECT(doc.find(f1->id()) == f1);
    EXPECT(f1->is_attached());
    EXPECT(col->parent() == raiz);
    EXPECT(raiz->child_count() == 2u);
    EXPECT(raiz->child_at(1) == col);   // foi para o fim
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 14. mover entre pais
TEST(ui2_mover_entre_pais) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    UIComponent* a = doc.add_child(raiz->id(), "coluna", "A");
    UIComponent* b = doc.add_child(raiz->id(), "coluna", "B");
    ASSERT(a != nullptr);
    ASSERT(b != nullptr);
    UIComponent* x = doc.add_child(a->id(), "texto", "x");
    UIComponent* y = doc.add_child(a->id(), "texto", "y");
    ASSERT(x != nullptr);
    ASSERT(y != nullptr);
    EXPECT(doc.size() == 5u);

    // mover A (com os filhos) para dentro de B — a subárvore vai inteira
    EXPECT(doc.move(a->id(), b->id()));
    EXPECT(a->parent() == b);
    EXPECT(b->child_count() == 1u);
    EXPECT(b->child_at(0) == a);
    EXPECT(a->child_count() == 2u);
    EXPECT(a->child_at(0) == x);
    EXPECT(a->child_at(1) == y);
    EXPECT(raiz->child_count() == 1u);   // só B ficou na raiz
    EXPECT(raiz->child_at(0) == b);
    EXPECT(x->depth() == 3u);            // raiz -> B -> A -> x
    EXPECT(doc.size() == 5u);            // ninguém nasceu nem morreu
    EXPECT(doc.validate());
    EXPECT(doc.is_ancestor(raiz->id(), x->id()));
    EXPECT(doc.is_ancestor(a->id(), x->id()));

    // mover para o PRÓPRIO descendente = ciclo recusado
    EXPECT(!doc.move(b->id(), x->id()));
    EXPECT(doc.last_error() == OpError::CycleDetected);
    EXPECT(b->parent() == raiz);   // nada mudou
    EXPECT(!doc.move(a->id(), y->id()));
    EXPECT(doc.last_error() == OpError::CycleDetected);
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 15. colisão de UIDs entre documentos (o gerador é POR documento)
TEST(ui2_colisao_uids_documentos) {
    UIDocument doc_a;
    UIComponent* raiz_a = doc_a.add_root("painel", "A");
    ASSERT(raiz_a != nullptr);
    UIDocument doc_b;   // o gerador do B começa também em 1
    std::unique_ptr<UIComponent> comp_b = doc_b.create_component("painel", "B");
    ASSERT(comp_b != nullptr);
    EXPECT(comp_b->id() == raiz_a->id());   // mesmos valores — colisão

    // anexar o componente do B no A tem de ser RECUSADO
    UIComponent* res = doc_a.attach_child(raiz_a->id(), comp_b);
    EXPECT(res == nullptr);
    EXPECT(doc_a.last_error() == OpError::IdCollision);
    EXPECT(comp_b != nullptr);   // a posse fica ao chamador
    EXPECT(doc_a.size() == 1u); // nada mudou no A
    EXPECT(doc_a.validate());
    EXPECT(doc_b.validate());   // o B intacto — nada foi destruído
}

// ---------------------------------------------------------------------------
// 16. nomes não são identidade (a identidade é o UID)
TEST(ui2_nomes_nao_sao_identidade) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel", "Mesa");
    ASSERT(raiz != nullptr);
    UIComponent* um = doc.add_child(raiz->id(), "texto", "igual");
    UIComponent* dois = doc.add_child(raiz->id(), "texto", "igual");
    ASSERT(um != nullptr);
    ASSERT(dois != nullptr);
    EXPECT(um->id() != dois->id());          // a IDENTIDADE é o UID
    EXPECT(um->name() == dois->name());      // os nomes podem repetir-se
    EXPECT(doc.find(um->id()) == um);
    EXPECT(doc.find(dois->id()) == dois);
    um->set_name("renomeado");
    EXPECT(um->name() == std::string("renomeado"));
    EXPECT(dois->name() == std::string("igual"));
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 17. travessia e métricas
TEST(ui2_travessia_e_metricas) {
    UIDocument doc;
    UIComponent* raiz = doc.add_root("painel");
    ASSERT(raiz != nullptr);
    UIComponent* a = doc.add_child(raiz->id(), "texto", "A");
    UIComponent* b = doc.add_child(raiz->id(), "texto", "B");
    ASSERT(a != nullptr);
    ASSERT(b != nullptr);
    ASSERT(doc.add_child(a->id(), "texto", "A1") != nullptr);
    ASSERT(doc.add_child(a->id(), "texto", "A2") != nullptr);
    ASSERT(doc.add_child(b->id(), "texto", "B1") != nullptr);

    // pré-ordem: o próprio primeiro; a contagem é o tamanho da árvore
    std::vector<const UIComponent*> ordem;
    raiz->for_each_in_subtree([&ordem](const UIComponent* c) {
        ordem.push_back(c);
        return true;
    });
    EXPECT(ordem.size() == doc.size());
    EXPECT(ordem.size() == 6u);
    EXPECT(ordem[0] == raiz);
    EXPECT(ordem[1] == a);
    EXPECT(ordem[2] == a->child_at(0));
    EXPECT(doc.validate());

    // interromper cedo: só a primeira visita acontece
    int contados = 0;
    raiz->for_each_in_subtree([&contados](const UIComponent*) {
        ++contados;
        return false;
    });
    EXPECT(contados == 1);
}

// ---------------------------------------------------------------------------
// 18. gerador e forma textual do UID
TEST(ui2_gerador_e_forma_textual) {
    const UID id(0x2aull);
    EXPECT(id.to_string() == std::string("0x2a"));
    EXPECT(UID::from_string("0x2a") == id);
    EXPECT(UID::from_string("0x2A") == id);     // hex maiúsculo também lê
    EXPECT(UID::from_string("0x") == UID::null());
    EXPECT(UID::from_string("lixo") == UID::null());
    EXPECT(UID::from_string("2a") == UID::null());    // sem prefixo
    EXPECT(UID::from_string("0x0") == UID::null());  // o 0 é o nulo
    EXPECT(UID::from_string("0xzz") == UID::null());
    EXPECT(UID(1u) < UID(2u));
    EXPECT(UID(1u) == UID(1u));
    EXPECT(UID(1u) != UID(2u));

    // reserve: os valores carregados nunca voltam a sair (e não recua)
    UIDGenerator gen;
    EXPECT(gen.next().value() == 1u);
    gen.reserve(100u);
    EXPECT(gen.next().value() == 101u);
    gen.reserve(50u);   // para trás não recua
    EXPECT(gen.next().value() == 102u);
    EXPECT(gen.last_issued() == 102u);
}
