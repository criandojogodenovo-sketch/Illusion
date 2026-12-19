// tests/test_ui2_hierarchy.cpp — ILLUSION UI 2.0 (FASE 8 — HIERARQUIA e
// BIBLIOTECA): os testes DETERMINÍSTICOS da árvore VIVA e dos recursos REAIS.
//
// DUAS ALTURAS (o padrão da casa):
//  · O MODELO PURO: o UIHierarchyView sozinho (a vista achatada da árvore
//    REAL do UIDocument — pre-ordem, profundidades, expandir/recolher por
//    UID, a REVELAÇÃO da selecção) + as OPERAÇÕES de organização (as da F1
//    — criar/mover/reordenar/remover — com a limpeza honesta das tabelas
//    laterais) + o UILibrary (a lista dos recursos do catálogo com a
//    validade pela resolução REAL, a associação pela via EXISTENTE do
//    Inspector);
//  · O CAMINHO REAL: o #include platform/main.cpp — o painel de
//    ferramentas da app (as linhas da hierarquia ligadas à árvore viva, a
//    seta ± pela ZONA à esquerda — o padrão de zona da F7, as abas, as
//    operações +/−/^/v, a biblioteca do catálogo REAL do main e a
//    ASSOCIAÇÃO pelo toque, a SELECÇÃO PARTILHADA com o Inspector da F7c
//    e a sincronia inteira: viewport→hierarquia (o reveal) e hierarquia→
//    inspector (o painel muda com a linha).
//
// O QUE SE AFERVA (a lista obrigatória da ordem §7):
//  · a visualização da hierarquia (as linhas da árvore REAL);
//  · as relações pai-filho (a criação pela F1/F5 e as profundidades);
//  · a selecção e a sincronia (hierarquia ↔ inspector ↔ viewport);
//  · a reorganização suportada (reordenar entre irmãos; mover com as
//    REGRAS da F1 — o ciclo recusado; a guarda de auto-preservação);
//  · a remoção SEGURA (as tabelas esquecem; a árvore segue);
//  · os recursos disponíveis e indisponíveis (a validade REAL);
//  · a associação de recursos (a escrita da «imagem» pela via do
//    Inspector; a recusa honesta para quem não é Image);
//  · a actualização da biblioteca (o catálogo que muda);
//  · a integridade do documento (validate() após cada operação).
#include "TestFramework.h"

#include <GLES3/gl3.h>
#include <EGL/egl.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include <jni.h>

#include "FakeStorage.h"

extern "C" void Java_vv_goni_VvActivity_nativeRegisterActivity(
        JNIEnv*, jclass, jobject activity, jstring origin);

#define android_main android_main_nao_ligado_ui2f8
#include "platform/main.cpp"
#undef android_main

using namespace vv;

namespace {

jobject kFakeActivity = reinterpret_cast<jobject>(static_cast<intptr_t>(0xD11));
jclass  kFakeCls      = reinterpret_cast<jclass>(static_cast<intptr_t>(0xD12));

void javaRegistersGranted() {
    g_jni.reset();
    while (vv::storage::pollResult()) {
    }
    Java_vv_goni_VvActivity_nativeRegisterActivity(
        g_jni.env, kFakeCls, kFakeActivity, g_jni.newString("test-ui2f8"));
    g_jni.manager_result = true;
}

void bootEditor() {
    glResourcesRegister();
    android_app app;
    std::memset(&app, 0, sizeof(app));
    onAppCmd(&app, APP_CMD_INIT_WINDOW);
    if (!g_font.ok()) {
        const char* paths[] = {FONT_FIXTURE};
        ASSERT(g_font.loadFromPaths(paths, 1, 28.0f));
    }
    g_ui.setFont(&g_font);
    g_projectReady = true;
}

void resetUi2Test() {
    g_scene.clear();
    editor::EditorState editorFresh;
    g_editor = editorFresh;
    g_browser = FileBrowserState{};
    g_applyAsk = ApplyAskState{};
    g_primOwners.clear();
    g_primGrave.clear();
    g_catalog.meshes.clear();
    g_catalog.textures.clear();
    g_catalog.audio.clear();
    g_prevAssetMenu = 0;
    g_projectReady = false;
    g_storage.reset();
    g_gpu.releaseAll();
    g_resources.setStorage(nullptr);
    g_toast[0] = '\0';
    g_toastT = 0.0f;
    g_input.resetAll();
    g_gizmo = gizmo::GizmoState{};
    g_grab = gizmo::Grab{};
    g_gizmoBeforeValid = false;
    g_camera = Camera{};
    glstub::fb::resetState();
    vv::ime::Event ev;
    while (vv::ime::poll(ev)) {
    }
    vv::ime::clearForTest();
}

void expandPanel() {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rootRectForTest(&x, &y, &w, &h));
    g_input.injectDown(0, x + w * 0.5f, y + 20.0f);
    frame();
    g_input.injectUp(0);
    frame();
    ASSERT(g_ui2.expandedForTest());
}

void mudaInsp() {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rootRectForTest(&x, &y, &w, &h));
    g_input.injectDown(0, x + w * 0.82f, y + 20.0f);
    frame();
    g_input.injectUp(0);
    frame();
}

void ligaInsp() {
    mudaInsp();
    ASSERT(g_ui2.inspModeForTest());
}

// press+release no centro de um componente pelo rect REAL
void toca(ui2::UID id) {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rectForTest(id, &x, &y, &w, &h));
    g_input.injectDown(0, x + w * 0.5f, y + h * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();
}

// press+release na ZONA DA SETA (a esquerda da linha — o padrão de zona
// do joystick da F7: a MESMA geometria que a pele reserva ao indicador)
void tocaZeta(ui2::UID id) {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rectForTest(id, &x, &y, &w, &h));
    g_input.injectDown(0, x + 8.f, y + h * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();
}

// quantas entradas VISÍVEIS tem a vista corrente (até ao pool)
int linhasVisiveis() {
    int n = 0;
    for (int i = 0; i < 12; ++i) {
        if (g_ui2.hierForTest().entry(i) != nullptr) {
            ++n;
        }
    }
    return n;
}

// arrasta a lista das ferramentas para o TOPO (a JANELA VIRTUAL da
// auditoria D3: o arrasto para BAIXO puxa a janela ao índice 0 — a
// lista inteira fica alcançável pelo arrasto nas DUAS direcções)
void listaAoTopo() {
    const ui2::UID linha0 = g_ui2.hierRowForTest(0);
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rectForTest(linha0, &x, &y, &w, &h));
    g_input.injectDown(0, x + w * 0.5f, y + h * 0.5f);
    frame();
    g_input.injectMove(0, x + w * 0.5f, y + h * 0.5f + 16.f * 28.f);
    frame();
    g_input.injectUp(0);
    frame();
}

} // namespace

// ===========================================================================
// PARTE I — O MODELO PURO (a vista + as operações + a biblioteca)
// ===========================================================================
namespace {

struct CenarioF8 {
    ui2::UIDocument doc{"teste-f8"};
    ui2::UILayoutEngine layout;
    ui2::UITransformEngine trans;
    ui2::UIComponentStyles comps;
    ui2::UIRenderer rend;
    ui2::UIInspector insp;
    ui2::UIHierarchyView vista;
    ui2::UILibrary bib;

    CenarioF8() {
        rend.set_component_styles(&comps);
        insp.bind(&doc, &layout, &trans, &comps, &rend);
    }
};

} // namespace

// ---------------------------------------------------------------------------
// 1. A VISTA: a pré-ordem da árvore REAL com as profundidades e os tipos
// ---------------------------------------------------------------------------
TEST(ui2_hier_vista_pre_ordem_e_profundidade) {
    CenarioF8 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel, ui2::UID{}, "raiz");
    const ui2::UID col =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz, "coluna");
    ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                       ui2::ComponentKind::Label, col, "a");
    const ui2::UID b =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Slider, col, "b");
    ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                       ui2::ComponentKind::Label, b, "neto");
    c.vista.expand(c.doc, raiz);
    c.vista.expand(c.doc, col);

    // raiz(0) · coluna(1) · a(2) · b(3, RECOLHIDO esconde o neto)
    const int n = c.vista.collect(c.doc, c.comps, ui2::UID{});
    EXPECT(n == 4);
    EXPECT(std::strcmp(c.vista.entry(0)->name, "raiz") == 0);
    EXPECT(c.vista.entry(0)->depth == 0);
    EXPECT(std::strcmp(c.vista.entry(1)->name, "coluna") == 0);
    EXPECT(c.vista.entry(1)->depth == 1);
    EXPECT(std::strcmp(c.vista.entry(2)->name, "a") == 0);
    EXPECT(c.vista.entry(2)->depth == 2);
    EXPECT(std::strcmp(c.vista.entry(3)->name, "b") == 0);
    EXPECT(c.vista.entry(3)->depth == 2);
    EXPECT(c.vista.entry(3)->has_children == true);
    EXPECT(c.vista.entry(3)->expanded == false);

    // os TIPOS canónicos da paleta (a tabela da F5 REAL)
    EXPECT(std::strcmp(c.vista.entry(3)->kind_name, "Slider") == 0);
    EXPECT(std::strcmp(c.vista.entry(2)->kind_name, "Texto") == 0);

    // o documento INTEIRO válido (a integridade da F1)
    EXPECT(c.doc.validate());
}

// ---------------------------------------------------------------------------
// 2. EXPANDIR/RECOLHER: o ramo esconde os filhos (a vista segue a tabela)
// ---------------------------------------------------------------------------
TEST(ui2_hier_expandir_e_recolher) {
    CenarioF8 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID pai =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz, "pai");
    ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                       ui2::ComponentKind::Label, pai, "f1");
    ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                       ui2::ComponentKind::Label, pai, "f2");

    c.vista.expand(c.doc, raiz);
    EXPECT(c.vista.collect(c.doc, c.comps, ui2::UID{}) == 2);

    EXPECT(c.vista.toggle(c.doc, pai));
    const int n = c.vista.collect(c.doc, c.comps, ui2::UID{});
    EXPECT(n == 4);
    EXPECT(std::strcmp(c.vista.entry(2)->name, "f1") == 0);
    EXPECT(std::strcmp(c.vista.entry(3)->name, "f2") == 0);

    EXPECT(c.vista.toggle(c.doc, pai));
    EXPECT(c.vista.collect(c.doc, c.comps, ui2::UID{}) == 2);

    // a recusa honesta: o UID desconhecido não deixa estado pendurado
    EXPECT(!c.vista.expand(c.doc, ui2::UID{999u}));
    EXPECT(!c.vista.toggle(c.doc, ui2::UID{999u}));
}

// ---------------------------------------------------------------------------
// 3. A REVELAÇÃO: a selecção do viewport APARECE na hierarquia (§3 da ordem)
// ---------------------------------------------------------------------------
TEST(ui2_hier_revela_a_seleccao) {
    CenarioF8 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID pai =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz, "pai");
    const ui2::UID neto =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Label, pai, "neto");
    c.vista.expand(c.doc, raiz);
    EXPECT(c.vista.collect(c.doc, c.comps, ui2::UID{}) == 2);

    // o REVEAL: os ANCESTRais expandem — a linha fica VISÍVEL e MARCADA
    EXPECT(c.vista.reveal(c.doc, neto));
    const int n = c.vista.collect(c.doc, c.comps, neto);
    EXPECT(n == 3);
    EXPECT(c.vista.entry(2)->uid == neto);
    EXPECT(c.vista.entry(2)->selected == true);

    // a LINHA marcada segue a SELECÇÃO (o estado PARTILHADO — a hierarquia
    // nunca tem uma selecção própria: lê a do Inspector)
    c.insp.select(pai);
    c.vista.collect(c.doc, c.comps, pai);
    EXPECT(c.vista.entry(1)->selected == true);
    EXPECT(c.vista.entry(2)->selected == false);

    EXPECT(!c.vista.reveal(c.doc, ui2::UID{999u}));
}

// ---------------------------------------------------------------------------
// 4. CRIAR a relação pai-filho + REORDENAR (a ordem z da árvore segue)
// ---------------------------------------------------------------------------
TEST(ui2_hier_ops_criar_e_reordenar) {
    CenarioF8 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID col =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz, "col");
    ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                       ui2::ComponentKind::Label, col, "a");
    const ui2::UID b =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Label, col, "b");
    const std::size_t antes = c.doc.size();

    // CRIA: as QUATRO tabelas ligam numa operação (a fábrica da F5)
    const ui2::UID novo = ui2::hier_create_child(
        c.doc, c.layout, c.comps, c.rend, ui2::ComponentKind::Slider, col);
    EXPECT(novo.value() != 0u);
    EXPECT(c.doc.size() == antes + 1);
    EXPECT(c.doc.find(novo)->parent()->id() == col);
    EXPECT(c.comps.find_style(novo) != nullptr);
    EXPECT(c.layout.find_style(novo) != nullptr);
    EXPECT(c.rend.find_paint(novo) != nullptr);
    EXPECT(c.doc.validate());

    // REORDENA: o «b» sobe ao índice 0 — a ordem da ÁRVORE segue
    EXPECT(ui2::hier_reorder(c.doc, b, 0));
    c.vista.expand(c.doc, raiz);
    c.vista.expand(c.doc, col);
    c.vista.collect(c.doc, c.comps, ui2::UID{});
    EXPECT(std::strcmp(c.vista.entry(2)->name, "b") == 0);
    EXPECT(std::strcmp(c.vista.entry(3)->name, "a") == 0);
    EXPECT(c.doc.validate());

    // a raiz NÃO se reordena (a regra da F1)
    EXPECT(!ui2::hier_reorder(c.doc, raiz, 0));
}

// ---------------------------------------------------------------------------
// 5. O MOVER com as REGRAS da F1 (o ciclo NUNCA passa; as referências
//    inválidas recusam; a árvore fica inteira)
// ---------------------------------------------------------------------------
TEST(ui2_hier_ops_mover_com_as_regras) {
    CenarioF8 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID col1 =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz, "c1");
    const ui2::UID col2 =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz, "c2");
    const ui2::UID filho =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Label, col1, "f");

    EXPECT(ui2::hier_move(c.doc, filho, col2));
    EXPECT(c.doc.find(filho)->parent()->id() == col2);
    EXPECT(c.doc.validate());

    // o CICLO: mover o contentor PARA DENTRO de si próprio — recusado
    EXPECT(!ui2::hier_move(c.doc, col2, filho));
    EXPECT(c.doc.last_error() == ui2::OpError::CycleDetected);
    EXPECT(c.doc.find(filho)->parent()->id() == col2);
    EXPECT(c.doc.validate());
    EXPECT(!ui2::hier_move(c.doc, col2, col2));   // o alvo == o pai

    EXPECT(!ui2::hier_move(c.doc, filho, ui2::UID{999u}));
    EXPECT(!ui2::hier_move(c.doc, ui2::UID{999u}, col1));
}

// ---------------------------------------------------------------------------
// 6. A REMOÇÃO SEGURA: a subárvore morre E AS TABELAS ESQUECEM
// ---------------------------------------------------------------------------
TEST(ui2_hier_ops_remocao_segura) {
    CenarioF8 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID pai =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz, "pai");
    const ui2::UID filho =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Label, pai, "f");
    const ui2::UID neto =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Slider, filho, "n");
    c.layout.layout(c.doc);
    c.trans.update(c.doc, c.layout);
    EXPECT(c.comps.find_style(neto) != nullptr);
    EXPECT(c.layout.find_style(neto) != nullptr);
    EXPECT(c.rend.find_paint(neto) != nullptr);

    ASSERT(c.insp.select(neto));
    EXPECT(c.insp.collect() > 0);

    EXPECT(ui2::hier_remove(c.doc, c.layout, c.trans, c.comps, c.rend, pai));
    EXPECT(c.doc.find(pai) == nullptr);
    EXPECT(c.doc.find(filho) == nullptr);
    EXPECT(c.doc.find(neto) == nullptr);
    EXPECT(c.doc.validate());

    // AS TABELAS esqueceram (o contrato honesto — nada de registos podres)
    EXPECT(c.comps.find_style(neto) == nullptr);
    EXPECT(c.layout.find_style(neto) == nullptr);
    EXPECT(c.rend.find_paint(neto) == nullptr);

    // a SELECÇÃO auto-limpou (o inspector nunca inspeciona um morto)
    EXPECT(c.insp.selection_attached() == false);
    EXPECT(c.insp.collect() == 0);

    EXPECT(!ui2::hier_remove(c.doc, c.layout, c.trans, c.comps, c.rend,
                             ui2::UID{999u}));
}

// ---------------------------------------------------------------------------
// 7. A BIBLIOTECA: a lista com a validade REAL + a associação pela via
//    EXISTENTE (a escrita da «imagem» do Inspector — nada de paralelo)
// ---------------------------------------------------------------------------
TEST(ui2_bib_modelo_lista_validade_e_associacao) {
    CenarioF8 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID img =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Image, raiz, "i");
    const ui2::UID lbl =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Label, raiz, "l");

    c.bib.begin_scan();
    c.bib.add_image("assets/bois.gtext", true, 512, 512);
    c.bib.add_image("assets/ausente.gtext", false, 0, 0);
    c.bib.add_font("atlas", 28u);
    c.bib.end_scan();
    EXPECT(c.bib.count() == 3);

    EXPECT(c.bib.entry(0)->valid == true);
    EXPECT(c.bib.entry(0)->w == 512u);
    EXPECT(c.bib.entry(1)->valid == false);
    EXPECT(std::strcmp(c.bib.ref_of(1), "assets/ausente.gtext") == 0);
    EXPECT(c.bib.find("assets/bois.gtext") == 0);
    EXPECT(c.bib.find("assets/nao-esta") == -1);

    // a ASSOCIAÇÃO ao Image SELECIONADO (a via EXISTENTE do Inspector)
    ASSERT(c.insp.select(img));
    EXPECT(c.bib.associate(c.insp, 0));
    const ui2::ComponentStyle* cs = c.comps.find_style(img);
    ASSERT(cs != nullptr);
    EXPECT(std::strcmp(cs->image_ref, "assets/bois.gtext") == 0);

    // a recusa: o Label NÃO tem «imagem» (a honestidade por tipo)
    ASSERT(c.insp.select(lbl));
    EXPECT(!c.bib.associate(c.insp, 0));
    EXPECT(!c.bib.associate(c.insp, 99));

    c.insp.clear_selection();
    EXPECT(!c.bib.associate(c.insp, 0));

    // o RE-SCAN actualiza (o catálogo mudou — a apresentação segue)
    c.bib.begin_scan();
    c.bib.add_image("assets/novo.gtext", true, 256, 128);
    c.bib.end_scan();
    EXPECT(c.bib.count() == 1);
    EXPECT(c.bib.find("assets/bois.gtext") == -1);
}

// ===========================================================================
// PARTE II — O CAMINHO REAL (o painel de ferramentas na app)
// ===========================================================================

// ---------------------------------------------------------------------------
// 8. O PAINEL abre com o modo (a sessão de edição única da F7c); as ABAS
//    trocam; a primeira linha é a RAIZ REAL do documento
// ---------------------------------------------------------------------------
TEST(ui2_hier_painel_abre_com_o_modo) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();

    // desligado: o painel de ferramentas ESCONDIDO (o contrato da F4)
    EXPECT(!g_ui2.inspModeForTest());
    const ui2::PaintStyle* pf = g_ui2.paintForTest(g_ui2.hierRowForTest(0));
    ASSERT(pf != nullptr);
    EXPECT(pf->visible == false);

    expandPanel();
    ligaInsp();
    EXPECT(g_ui2.inspModeForTest());

    // o painel APARECE com a ÁRVORE REAL (a raiz expandida por omissão)
    pf = g_ui2.paintForTest(g_ui2.hierRowForTest(0));
    ASSERT(pf != nullptr);
    EXPECT(pf->visible == true);
    EXPECT(g_ui2.docForTest().root()->id() ==
           g_ui2.hierForTest().entry(0)->uid);

    // AS ABAS: a troca para a biblioteca e de volta
    toca(g_ui2.btnTabBiblForTest());
    EXPECT(g_ui2.tabFerrForTest() == 1);
    toca(g_ui2.btnTabHierForTest());
    EXPECT(g_ui2.tabFerrForTest() == 0);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 9. A SINCRONIA INTEIRA: o viewport selecciona e a hierarquia REVELA; a
//    LINHA selecciona e o INSPECTOR segue (a selecção PARTILHADA)
// ---------------------------------------------------------------------------
TEST(ui2_hier_sincronia_hierarquia_inspector_viewport) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    // o VIEWPORT selecciona o slider (o ramo recolhido): a hierarquia
    // REVELA a linha (a sincronia §3 da ordem)
    toca(g_ui2.sliderForTest());
    EXPECT(g_ui2.inspectorForTest().selection() == g_ui2.sliderForTest());
    bool achou = false;
    for (int i = 0; i < 12; ++i) {
        const ui2::UIHierarchyView::Entry* e = g_ui2.hierForTest().entry(i);
        if (e != nullptr && e->uid == g_ui2.sliderForTest()) {
            achou = true;
        }
    }
    EXPECT_MSG(achou, "a linha do slider NAO esta visivel (o reveal falhou)");

    // A LINHA VISÍVEL (a janela do scroll mostra as primeiras ~5; as
    // demais estão CLIPADAS — o contrato §D6 da F7: o toque segue o que
    // se VÊ). A JANELA VIRTUAL (a auditoria D3): a AUTO-REVELAÇÃO da
    // selecção do slider MOVEU a janela (a linha do seleccionado fica
    // VISÍVEL) — a linha 4 mostra a entrada hierScroll_+4 e o toque
    // selecciona O ALVO DELA (o inspector segue — o tipo mostrado muda)
    const int janela = g_ui2.hierScrollForTest();
    const ui2::UIHierarchyView::Entry* e4 =
        g_ui2.hierForTest().entry(janela + 4);
    ASSERT(e4 != nullptr);
    const ui2::UID linha4 = g_ui2.hierRowForTest(4);
    ASSERT(linha4.value() != 0u);
    toca(linha4);
    EXPECT(g_ui2.inspectorForTest().selection() == e4->uid);
    const ui2::ComponentStyle* rot = g_ui2.styleForTest(g_ui2.lblTipoForTest());
    ASSERT(rot != nullptr);
    // o INSPECTOR segue a selecção da HIERARQUIA: o tipo mostrado é o do
    // ALVO seleccionado (a entrada REAL da janela na linha tocada)
    EXPECT(std::strcmp(rot->text, e4->kind_name) == 0);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 10. EXPANDIR/RECOLHER no painel: a SETA (a zona à esquerda) manda; o
//     corpo da linha SELECIONA o alvo (nunca a própria ferramenta)
// ---------------------------------------------------------------------------
TEST(ui2_hier_expandir_recolher_no_painel) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    // a linha 1: o primeiro FILHO da raiz com filhos (a vista: a raiz
    // expandida por omissão mostra os painéis)
    const ui2::UIHierarchyView::Entry* e1 = g_ui2.hierForTest().entry(1);
    ASSERT(e1 != nullptr);
    ASSERT(e1->has_children);
    const ui2::UID linha17 = g_ui2.hierRowForTest(1);

    // EXPANDE o ramo (a seta): os filhos APARECEM (a conta de linhas sobe)
    const int antes = linhasVisiveis();
    tocaZeta(linha17);
    const int aberto = linhasVisiveis();
    EXPECT_MSG(aberto > antes,
               "a seta nao abriu o ramo (%d -> %d)", antes, aberto);

    // RECOLHE: os filhos escondem-se
    tocaZeta(linha17);
    EXPECT_MSG(linhasVisiveis() < aberto,
               "a seta nao fechou o ramo (%d -> %d)", aberto,
               linhasVisiveis());

    // o CORPO da linha (fora da zona da seta) SELECIONA o ALVO (o
    // inspector muda — nunca a ferramenta se selecciona a si própria)
    toca(linha17);
    EXPECT(g_ui2.inspectorForTest().selection() == e1->uid);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 11. AS OPERAÇÕES no painel: + CRIA a relação pai-filho REAL (o filho
//     nasce e é SELECIONADO), − REMOVE com a GUARDA (a raiz e as próprias
//     ferramentas não saem), ^/v REORDENAM entre os irmãos
// ---------------------------------------------------------------------------
TEST(ui2_hier_ops_no_painel_real) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();
    toca(g_ui2.btnContarForTest());   // o seleccionado: o botão «contar»
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.btnContarForTest());
    const std::size_t tamanho = g_ui2.docSizeForTest();

    // + CRIA um filho do SELECIONADO (a F1 add_child + a fábrica da F5):
    // o documento CRESCE, o novo é SELECIONADO e a árvore mostra a linha
    toca(g_ui2.btnAddForTest());
    EXPECT(g_ui2.docSizeForTest() == tamanho + 1);
    const ui2::UID novo = g_ui2.inspectorForTest().selection();
    EXPECT(novo != g_ui2.btnContarForTest());
    EXPECT(g_ui2.docForTest().find(novo) != nullptr);
    EXPECT(g_ui2.docForTest().find(novo)->parent()->id() ==
           g_ui2.btnContarForTest());
    EXPECT(g_ui2.docForTest().validate());

    // − REMOVE o seleccionado (o filho recém-criado — a selecção do +
    // JÁ o aponta): o documento ENCOLHE e a árvore segue
    toca(g_ui2.btnDelForTest());
    EXPECT(g_ui2.docSizeForTest() == tamanho);
    EXPECT(g_ui2.docForTest().find(novo) == nullptr);
    EXPECT(g_ui2.docForTest().validate());

    // ^/v REORDENAM entre os irmãos: RE-SELECIONA o botão «contar» e sobe
    toca(g_ui2.btnContarForTest());
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.btnContarForTest());
    const std::size_t idxAntes = g_ui2.docForTest()
                                     .find(g_ui2.btnContarForTest())
                                     ->index_in_parent();
    toca(g_ui2.btnUpForTest());
    const std::size_t idxDepois = g_ui2.docForTest()
                                      .find(g_ui2.btnContarForTest())
                                      ->index_in_parent();
    EXPECT(idxDepois == idxAntes - 1);
    EXPECT(g_ui2.docForTest().validate());
    toca(g_ui2.btnDnForTest());   // volta (a simetria)
    EXPECT(g_ui2.docForTest()
               .find(g_ui2.btnContarForTest())
               ->index_in_parent() == idxAntes);

    // A GUARDA: a raiz e o painel dos 17 NÃO saem (auto-preservação das
    // ferramentas: o seleccionado é o painel dos 17 → recusa) — a
    // SELECÇÃO pela LINHA da hierarquia (a lista AO TOPO primeiro: a
    // janela virtual da D3 moveu com as selecções fundas — a linha 1 do
    // painel dos 17 fica na janela)
    listaAoTopo();
    ASSERT(g_ui2.hierScrollForTest() == 0);
    toca(g_ui2.hierRowForTest(1));
    ASSERT(g_ui2.inspectorForTest().selection() ==
           g_ui2.hierForTest().entry(1)->uid);
    ASSERT(g_ui2.hierForTest().entry(1)->uid == g_ui2.painelDemoForTest());
    const std::size_t antes = g_ui2.docSizeForTest();
    toca(g_ui2.btnDelForTest());
    EXPECT(g_ui2.docSizeForTest() == antes);   // NADA saiu (a guarda vive)
    EXPECT(g_ui2.docForTest().find(g_ui2.painelDemoForTest()) != nullptr);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 12. A BIBLIOTECA no painel: o catálogo REAL chega (as linhas com a
//     validade), a FONTE do atlas, e a ASSOCIAÇÃO pelo toque no IMAGE
//     seleccionado (a recusa honesta nos outros tipos)
// ---------------------------------------------------------------------------
TEST(ui2_bib_painel_e_associacao_pelo_toque) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    // o CATÁLOGO chega pelo main (a app REAL): o teste entrega refs como
    // o refreshCatalog faria (a validação pela resolução de sempre)
    const char* refs[] = {"assets/bois.gtext", "assets/ausente.gtext"};
    g_ui2.set_texture_catalog(refs, 2);
    frame();   // o feed processa o refresh pendente
    EXPECT(g_ui2.libraryForTest().count() == 3);   // 2 imgs + a fonte

    // a ABA da biblioteca: as linhas mostram as refs (a inválida MARCADA)
    toca(g_ui2.btnTabBiblForTest());
    const ui2::ComponentStyle* r0 = g_ui2.styleForTest(g_ui2.bibRowForTest(0));
    ASSERT(r0 != nullptr);
    EXPECT(std::strstr(r0->text, "bois.gtext") != nullptr);
    const ui2::ComponentStyle* r1 = g_ui2.styleForTest(g_ui2.bibRowForTest(1));
    ASSERT(r1 != nullptr);
    EXPECT(std::strstr(r1->text, "ausente.gtext") != nullptr);
    EXPECT(std::strstr(r1->text, "invalida") != nullptr);

    // a ASSOCIAÇÃO: selecciona o IMAGE pelo VIEWPORT REAL — a imagem vive
    // DENTRO do scroll do painel dos 17 (a F6: o PAN do papel a revela — o
    // MESMO gesto do teste do scroll da F6/F7: press no ARTIGO + arrasto)
    {
        // o PAN do scroll dos 17 (o gesto da F6: o press na FAIXA VISÍVEL
        // do artigo — o resto está clipado pela janela do scroll)
        float ax = 0.f, ay = 0.f, aw = 0.f, ah = 0.f;
        ASSERT(g_ui2.rectForTest(g_ui2.artigoForTest(), &ax, &ay, &aw, &ah));
        g_input.injectDown(0, ax + aw * 0.5f, ay + 4.f);
        frame();
        g_input.injectMove(0, ax + aw * 0.5f, ay + 4.f - 220.f);
        frame();
        g_input.injectUp(0);
        frame();
    }
    toca(g_ui2.imagemForTest());
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.imagemForTest());

    toca(g_ui2.btnTabBiblForTest());
    toca(g_ui2.bibRowForTest(0));
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.imagemForTest());
    ASSERT(cs != nullptr);
    EXPECT(std::strcmp(cs->image_ref, "assets/bois.gtext") == 0);

    // a recusa honesta: um SLIDER seleccionado não associa (a ref INTACTA)
    toca(g_ui2.sliderForTest());
    toca(g_ui2.btnTabBiblForTest());
    toca(g_ui2.bibRowForTest(0));
    cs = g_ui2.styleForTest(g_ui2.imagemForTest());
    ASSERT(cs != nullptr);
    EXPECT(std::strcmp(cs->image_ref, "assets/bois.gtext") == 0);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 13. A REGRESSÃO com as ferramentas LIGADAS: o caminho de interacção F6/F7
//     segue EXACTO (o claim persiste, o slider segue o dedo, o painel não
//     rouba o gesto) e o TERM mata a sessão inteira
// ---------------------------------------------------------------------------
TEST(ui2_hier_regressao_e_term) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();
    toca(g_ui2.sliderForTest());

    // o ARRASTO do slider com as ferramentas LIGADAS: o CLAIM persiste
    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
    g_input.injectDown(0, sx + sw * 0.2f, sy + sh * 0.5f);
    frame();
    EXPECT(g_ui2.lastClaimForTest() == 1u);
    g_input.injectMove(0, sx + sw * 0.5f, sy + sh * 0.5f);
    frame();
    EXPECT(g_ui2.lastClaimForTest() == 1u);
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.sliderForTest());
    ASSERT(cs != nullptr);
    EXPECT(std::fabs(cs->value - 0.5f) < 0.03f);
    g_input.injectUp(0);
    frame();

    // o documento segue VÁLIDO com as ferramentas montadas
    EXPECT(g_ui2.docForTest().validate());

    // o TERM mata a sessão inteira (a tab, a vista, a biblioteca)
    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    EXPECT(!g_ui2.inspModeForTest());
    EXPECT(g_ui2.tabFerrForTest() == 0);
    EXPECT(g_ui2.libraryForTest().count() == 0);

    // o re-INIT: as ferramentas renascem LIMPAS e FUNCIONAM
    g_projectReady = false;
    bootEditor();
    frame();
    EXPECT(g_ui2.docForTest().root() != nullptr);
    expandPanel();
    ligaInsp();
    EXPECT(g_ui2.paintForTest(g_ui2.hierRowForTest(0))->visible == true);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}
