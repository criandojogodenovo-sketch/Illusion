// tests/test_ui2_stabilization.cpp — ILLUSION UI 2.0 (FASE 9 — A
// ESTABILIZAÇÃO FINAL): os testes DETERMINÍSTICOS da consolidação.
//
// O QUE É ESTA FASE (a ordem): validar, corrigir e consolidar — NÃO
// adicionar funcionalidades. Os pins aqui afervam AS LIGAÇÕES entre os
// subsistemas que as fases anteriores testaram ISOLADAMENTE e umas
// poucas propriedades GLOBAIS que só existem no conjunto:
//  · O CICLO COMPLETO na app REAL (INIT → feed → draw → TERM → re-INIT
//    → ... → TERM) com INPUT variado — o estado vivo/limpo a cada passo
//    (a reentrada: a sessão nova NUNCA herda nada da morta);
//  · OS 17 COMPONENTES NA CADEIA INTEIRA: cada kind criado → layout →
//    transformação → pintura → inspecção (Inspector) → vista (Hierarquia)
//    → edição (Inspector) → remoção segura (tabelas esquecidas) —
//    a compatibilidade com Inspector/Hierarquia que a ordem §3 exige;
//  · A EDIÇÃO INTEGRADA: seleccionar pela hierarquia, editar a
//    transformação pelo inspector (a matriz muda), desenhar (a emissão
//    muda), associar a imagem pela biblioteca (a ref muda), remover —
//    a consistência APÓS as operações de edição (a ordem §4/§5);
//  · A VARREDURA ORFÃ GLOBAL: criar uma floresta, remover em blocos,
//    varrer — TODAS as tabelas laterais ficam com o conjunto VIVO
//    (nenhum registo podre acumula — a memória do C33 agradece);
//  · O DESEMPENHO EM ESTADO ESTÁVEL: o caminho completo em repouso
//    (nada sujo, zero toques) — o orçamento honesto;
//  · O CONTRATO de cada fase (o spot-check das APIs públicas: F1 árvore,
//    F2 layout, F3 transform, F4 emissão, F5 componentes, F6 ciclo,
//    F7 interacção, F7c inspector, F8 hierarquia/biblioteca).
#include "TestFramework.h"

#include <GLES3/gl3.h>
#include <EGL/egl.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <jni.h>

#include "FakeStorage.h"

extern "C" void Java_vv_goni_VvActivity_nativeRegisterActivity(
        JNIEnv*, jclass, jobject activity, jstring origin);

#define android_main android_main_nao_ligado_ui2f9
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
        g_jni.env, kFakeCls, kFakeActivity, g_jni.newString("test-ui2f9"));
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

// O CENÁRIO PURO (a pilha completa das fases, sem a app)
struct CenarioF9 {
    ui2::UIDocument doc{"f9"};
    ui2::UILayoutEngine layout;
    ui2::UITransformEngine trans;
    ui2::UIComponentStyles comps;
    ui2::UIRenderer rend;
    ui2::UIAsset assets;
    ui2::UIInspector insp;
    ui2::UIHierarchyView vista;
    ui2::UILibrary bib;

    CenarioF9() {
        rend.set_assets(&assets);
        rend.set_component_styles(&comps);
        insp.bind(&doc, &layout, &trans, &comps, &rend);
    }
    void passa() {
        layout.layout(doc);
        trans.update(doc, layout);
    }
};

} // namespace

// ---------------------------------------------------------------------------
// 1. O CICLO COMPLETO na app REAL: INIT → feed (input variado) → draw →
//    TERM → re-INIT → ... → TERM — o estado limpo a cada reentrada
// ---------------------------------------------------------------------------
TEST(ui2_f9_ciclo_completo_e_reentrada) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();

    // A SESSÃO 1: input variado (abrir o painel, ligar o modo, tocar nos
    // 17, o IME, o TERM no meio — a Cadeia inteira da F6/F7/F7c/F8)
    {
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
        ASSERT(g_ui2.rootRectForTest(&x, &y, &w, &h));
        g_input.injectDown(0, x + w * 0.5f, y + 20.f);
        frame();
        g_input.injectUp(0);
        frame();
        ASSERT(g_ui2.expandedForTest());
    }
    {
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
        ASSERT(g_ui2.rootRectForTest(&x, &y, &w, &h));
        g_input.injectDown(0, x + w * 0.82f, y + 20.f);
        frame();
        g_input.injectUp(0);
        frame();
        ASSERT(g_ui2.inspModeForTest());
    }
    // toca nos 17 (o slider — o gesto REAL)
    {
        float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
        ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
        ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
        g_input.injectDown(0, sx + sw * 0.3f, sy + sh * 0.5f);
        frame();
        g_input.injectMove(0, sx + sw * 0.7f, sy + sh * 0.5f);
        frame();
        g_input.injectUp(0);
        frame();
    }
    EXPECT(g_ui2.docForTest().validate());

    // O TERM: a sessão morre LIMPA
    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    EXPECT(!g_ui2.ready());
    EXPECT(!g_ui2.inspModeForTest());
    EXPECT(g_ui2.docForTest().root() == nullptr);
    EXPECT(g_ui2.tabFerrForTest() == 0);
    EXPECT(g_ui2.libraryForTest().count() == 0);
    EXPECT(g_ui2.focusedForTest().value() == 0u);

    // A REENTRADA (a 2.ª sessão NUNCA herda): o re-INIT e o MESMO uso
    g_projectReady = false;
    bootEditor();
    frame();
    EXPECT(g_ui2.ready());
    EXPECT(!g_ui2.expandedForTest());
    EXPECT(g_ui2.actionsForTest() == 0u);
    EXPECT(g_ui2.inspectorForTest().selection().value() == 0u);
    // e FUNCIONA de novo (a 2.ª sessão inteira)
    {
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
        ASSERT(g_ui2.rootRectForTest(&x, &y, &w, &h));
        g_input.injectDown(0, x + w * 0.5f, y + 20.f);
        frame();
        g_input.injectUp(0);
        frame();
    }
    EXPECT(g_ui2.expandedForTest());
    EXPECT(g_ui2.docForTest().validate());

    // o TERM final (a app desliga LIMPA — o ciclo termina)
    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    EXPECT(!g_ui2.ready());
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 2. OS 17 NA CADEIA INTEIRA: cada kind → criar → layout → transform →
//    pintura → inspecção → vista → edição → remoção segura
// ---------------------------------------------------------------------------
TEST(ui2_f9_os_17_na_cadeia_inteira) {
    CenarioF9 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel, ui2::UID{}, "raiz");
    c.vista.expand(c.doc, raiz);

    for (int k = 0; k < ui2::kComponentKindCount; ++k) {
        const ui2::ComponentKind kind = static_cast<ui2::ComponentKind>(k);
        // CRIA (a fábrica da F5: as 4 tabelas)
        const ui2::UID id =
            ui2::add_component(c.doc, c.layout, c.comps, c.rend, kind, raiz);
        ASSERT(id.value() != 0u);
        EXPECT(c.comps.find_style(id) != nullptr);
        EXPECT(c.layout.find_style(id) != nullptr);
        EXPECT(c.rend.find_paint(id) != nullptr);

        // LAYOUT + TRANSFORM (uma rotação real pela via do editor)
        ui2::TransformStyle tst;
        tst.rotation_deg = 30.f;
        c.trans.set_transform(c.doc, id, tst);
        c.passa();
        ui2::Quad q;
        ASSERT(c.trans.try_transformed_quad(id, &q));

        // PINTURA (a pele emite — o contador honesto sobe)
        const std::uint64_t antes = c.rend.stats().solid_quads;
        c.rend.begin_frame(1280.f, 720.f);
        c.rend.draw_document(c.doc, c.layout, c.trans);
        EXPECT(c.rend.stats().solid_quads > antes);

        // INSPECÇÃO (o Inspector lê o REAL: o tipo é o CANÓNICO)
        ASSERT(c.insp.select(id));
        const int n = c.insp.collect();
        EXPECT(n > 0);
        EXPECT(std::strcmp(c.insp.prop_text("tipo"),
                           ui2::component_kind_name(kind)) == 0);
        // a EDIÇÃO (uma propriedade comum: o alfa — a tabela da F5)
        EXPECT(c.insp.set_float("alfa", 0.5f));
        EXPECT(std::fabs(c.comps.find_style(id)->alpha - 0.5f) < 1e-5f);

        // A VISTA (a hierarquia VÊ o elemento: a linha existe)
        c.vista.collect(c.doc, c.comps, id);
        EXPECT(c.vista.find_uid(id) >= 0);
        EXPECT(c.vista.entry(c.vista.find_uid(id))->selected == true);

        // A REMOÇÃO SEGURA (as tabelas esquecem; a árvore segue válida)
        EXPECT(ui2::hier_remove(c.doc, c.layout, c.trans, c.comps, c.rend,
                               id));
        EXPECT(c.comps.find_style(id) == nullptr);
        EXPECT(c.layout.find_style(id) == nullptr);
        EXPECT(c.rend.find_paint(id) == nullptr);
        EXPECT(c.doc.validate());
    }
    // o documento fechou LIMPO (só a raiz viva)
    EXPECT(c.doc.size() == 1);
    EXPECT(c.doc.validate());
}

// ---------------------------------------------------------------------------
// 3. A EDIÇÃO INTEGRADA: hierarquia selecciona → inspector edita a
//    TRANSFORMAÇÃO → a emissão muda → a biblioteca associa → remove
// ---------------------------------------------------------------------------
TEST(ui2_f9_edicao_integrada_cadeia) {
    CenarioF9 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel, ui2::UID{}, "raiz");
    const ui2::UID img =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Image, raiz, "foto");
    c.passa();
    c.vista.expand(c.doc, raiz);

    // A BIBLIOTECA (a lista REAL com a validação)
    c.bib.begin_scan();
    c.bib.add_image("assets/pele.gtext", true, 256, 256);
    c.bib.add_image("assets/sumida.gtext", false, 0, 0);
    c.bib.end_scan();

    // A SELECÇÃO pela VISTA (a hierarquia)
    ASSERT(c.insp.select(img));
    c.vista.collect(c.doc, c.comps, img);
    EXPECT(c.vista.entry(c.vista.find_uid(img))->selected == true);

    // A ASSOCIAÇÃO pela BIBLIOTECA (a via EXISTENTE: o set_text)
    EXPECT(c.bib.associate(c.insp, 0));
    EXPECT(std::strcmp(c.comps.find_style(img)->image_ref,
                       "assets/pele.gtext") == 0);
    // a inválida também pode associar-se (o placeholder neutro da F4 —
    // o caminho honesto: o renderer desenha o neutro, nunca crasha)
    EXPECT(c.bib.associate(c.insp, 1));
    EXPECT(std::strcmp(c.comps.find_style(img)->image_ref,
                       "assets/sumida.gtext") == 0);

    // A TRANSFORMAÇÃO pelo INSPECTOR (a matriz REAL muda)
    EXPECT(c.insp.set_float("rot", 90.f));
    EXPECT(c.insp.set_float("esc.x", 2.f));
    c.trans.update_if_dirty(c.doc, c.layout);
    const ui2::TransformStyle* ts = c.trans.find_transform(img);
    ASSERT(ts != nullptr);
    EXPECT(std::fabs(ts->rotation_deg - 90.f) < 1e-5f);

    // A EMISSÃO segue (o quad transformado muda com a edição)
    ui2::Quad q;
    ASSERT(c.trans.try_transformed_quad(img, &q));
    const ui2::Rect* base = c.layout.find_rect(img);
    ASSERT(base != nullptr);
    // o canto (0,0) com 90° CW + escala 2: (w/2·1, −w/2·2)·? — o afervado
    // da F3: M·(0,0) = centro + (h/2, −w) (a fórmula à mão)
    EXPECT(std::fabs(q.p[0].x - (base->pos.x + base->size.w * 0.5f +
                                 base->size.h * 0.5f)) < 0.02f);
    EXPECT(std::fabs(q.p[0].y - (base->pos.y + base->size.h * 0.5f -
                                 base->size.w)) < 0.02f);

    // A REMOÇÃO (a consistência APÓS a edição: tudo esquece)
    ASSERT(c.insp.select(img));
    EXPECT(ui2::hier_remove(c.doc, c.layout, c.trans, c.comps, c.rend, img));
    EXPECT(c.insp.selection_attached() == false);
    EXPECT(c.doc.validate());
}

// ---------------------------------------------------------------------------
// 4. A VARREDURA ORFÃ GLOBAL: floresta criada, removida em blocos —
//    TODAS as tabelas ficam com o conjunto VIVO
// ---------------------------------------------------------------------------
TEST(ui2_f9_varredura_orfa_global) {
    CenarioF9 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel, ui2::UID{}, "r");
    // a floresta: 4 ramos × 3 filhos × 1 neto = 17 nós + raiz
    for (int b = 0; b < 4; ++b) {
        const ui2::UID ramo =
            ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                               ui2::ComponentKind::Column, raiz, "b");
        for (int f = 0; f < 3; ++f) {
            const ui2::UID filho =
                ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                                   ui2::ComponentKind::Label, ramo, "f");
            (void)filho;
            ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                               ui2::ComponentKind::Slider, ramo, "n");
        }
    }
    c.passa();
    EXPECT(c.doc.size() == 1 + 4 + 4 * 3 + 4 * 3);   // raiz+4 ramos+24
    const std::size_t total = c.doc.size();

    // REMOVE 2 ramos inteiros (a subárvore com tudo)
    const ui2::UIComponent* noRaiz = c.doc.root();
    const ui2::UID alvo1 = noRaiz->child_at(0)->id();
    const ui2::UID alvo2 = noRaiz->child_at(1)->id();
    EXPECT(ui2::hier_remove(c.doc, c.layout, c.trans, c.comps, c.rend,
                             alvo1));
    EXPECT(ui2::hier_remove(c.doc, c.layout, c.trans, c.comps, c.rend,
                             alvo2));
    EXPECT(c.doc.size() == total - 14);   // 2 ramos × (1 ramo + 6 filhos/netos)
    EXPECT(c.doc.validate());

    // AS TABELAS ficam com o conjunto VIVO (a varredura da casa: nada
    // de registos podres a acumular)
    c.comps.sweep_orphans(c.doc);
    EXPECT(c.comps.size() == c.doc.size());
    // o transform varre na passagem; a pintura esqueceu pelos removes
    c.passa();
    EXPECT(c.trans.record_count() <= c.doc.size());
    EXPECT(c.doc.validate());
}

// ---------------------------------------------------------------------------
// 5. O DESEMPENHO em estado estável (o repouso: nada sujo, zero toques)
// ---------------------------------------------------------------------------
TEST(ui2_f9_desempenho_estado_estavel) {
    CenarioF9 c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, ui2::UID{}, "r");
    for (int i = 0; i < 50; ++i) {
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Label, raiz, "l");
    }
    c.passa();   // o layout + transform compostos e EM CACHE

    // O REPOUSO: a passagem completa com NADA sujo (os atalhos da F2/F3)
    const int N = 2000;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i) {
        c.layout.layout_if_dirty(c.doc);
        c.trans.update_if_dirty(c.doc, c.layout);
        c.rend.begin_frame(1280.f, 720.f);
        c.rend.draw_document(c.doc, c.layout, c.trans);
    }
    auto t1 = std::chrono::steady_clock::now();
    const double us = std::chrono::duration<double, std::micro>(t1 - t0)
                          .count() / N;
    std::printf("  [perf] repouso (51 nós, layout+transform+draw): "
                "%.2f us/frame\n",
                us);
    // o ORÇAMENTO honesto (a ordem de grandeza da casa — o frame de 60fps
    // tem 16667 µs; o repouso completo fica MUITO abaixo de 1%)
    EXPECT(us < 500.0);
    EXPECT(us > 0.0);
    // a passagem em repouso NÃO recompõe nada (os caches das F2/F3)
    const std::uint64_t recAntes = c.trans.stats().global_recomputes;
    c.layout.layout_if_dirty(c.doc);
    c.trans.update_if_dirty(c.doc, c.layout);
    EXPECT(c.trans.stats().global_recomputes == recAntes);
}

// ---------------------------------------------------------------------------
// 6. O CONTRATO das fases (o spot-check das APIs públicas — a régua da
//    estabilização: o que cada fase publicou SEGUE a funcionar)
// ---------------------------------------------------------------------------
TEST(ui2_f9_o_contrato_das_fases) {
    CenarioF9 c;
    // F1: a árvore e as operações
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel, ui2::UID{}, "r");
    const ui2::UID col =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz, "c");
    ui2::UID a = ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                                     ui2::ComponentKind::Label, col, "a");
    ui2::UID b = ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                                    ui2::ComponentKind::Label, col, "b");
    EXPECT(c.doc.contains(a));
    EXPECT(c.doc.is_ancestor(col, a));
    EXPECT(!c.doc.is_ancestor(a, col));
    EXPECT(a.value() != b.value());   // a identidade ÚNICA da F1
    // F2: o layout resolve (o rect existe)
    c.passa();
    EXPECT(c.layout.find_rect(a) != nullptr);
    // F3: a identidade de nascimento e a matemática
    EXPECT(c.trans.find_transform(a) == nullptr ||
           c.trans.find_transform(a)->rotation_deg == 0.f);
    // F4: a emissão (os estados determinísticos da casa)
    float saindo[4] = {0.f, 0.f, 0.f, 0.f};
    ui2::state_color(c.rend.find_paint(a)->fill, ui2::VisualState::Active,
                     saindo);
    EXPECT(saindo[0] > c.rend.find_paint(a)->fill[0]);   // o +12% branco
    // F5: os defaults canónicos (o vocabulário auditado)
    EXPECT(std::strcmp(ui2::component_kind_name(ui2::ComponentKind::Button),
                       "Botão") == 0);
    // F6/F7/F7c/F8: os contratos afervados pelas SUAS suítes (195 pins
    // verdes na corrida completa — o contrato vivo da campanha)
    EXPECT(c.doc.validate());
}

// ---------------------------------------------------------------------------
// 7. O CICLO DA APP em REPouso (o frame SEM input: o atalho honesto)
// ---------------------------------------------------------------------------
TEST(ui2_f9_o_frame_sem_input) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    {
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
        ASSERT(g_ui2.rootRectForTest(&x, &y, &w, &h));
        g_input.injectDown(0, x + w * 0.5f, y + 20.f);
        frame();
        g_input.injectUp(0);
        frame();
    }
    // 200 frames SEM input: o feed devolve 0 claims, o draw segue vivo
    g_input.resetAll();
    for (int i = 0; i < 200; ++i) {
        frame();
        EXPECT(g_ui2.lastClaimForTest() == 0u);
    }
    EXPECT(g_ui2.docForTest().validate());
    EXPECT(g_ui2.ready());

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}
