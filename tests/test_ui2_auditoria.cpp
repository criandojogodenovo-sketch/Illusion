// tests/test_ui2_auditoria.cpp — ILLUSION UI 2.0 — A CAMPANHA DE AUDITORIA
// FORENSE DAS FASES 1–9: os PINS das CURAS (D1–D15 de
// docs/AUDITORIA-FORENSE-UI2-FASES-1-9.md).
//
// DUAS ALTURAS (o padrão da casa):
//  · O MODELO PURO: a D1 (a colisão de expansão por módulo-256 — os UIDs
//    que diferem de 256 partilhavam o MESMO bit) e a D2 (o tecto de 72 do
//    hier_remove — subárvores maiores deixavam órfãs nas tabelas de F2/F4/
//    F5) afervadas SOBRE os sistemas puros (documento + motores + tabelas);
//  · O CAMINHO REAL: a D3 (a JANELA VIRTUAL — as entradas além da 12.ª
//    linha ficavam INALCANÇÁVEIS; o arrasto vira a janela sobre a vista
//    inteira e a selecção fora da janela AUTO-REVELA), a D15 (o realce da
//    linha seleccionada COMPOSTA a cada refresh — derivava para o branco)
//    e a D4 (a INSTRUMENTAÇÃO de alocações: INIT / OPERAÇÃO / FRAME
//    ESTÁVEL medidos com mallinfo2 — SEM ASan, a prova que a ordem pediu).
//
// AS MUTAÇÕES da casa (quebrar → vermelho → repor → verde) ficam
// documentadas no relatório da auditoria §CICLO 2 — uma por defeito.
#include "TestFramework.h"

#include <GLES3/gl3.h>
#include <EGL/egl.h>

#include <malloc.h>   // mallinfo2 — a medição SEM ASan (a D4)

#include <cmath>
#include <cstdio>
#include <cstring>

#include <jni.h>

#include "FakeStorage.h"

extern "C" void Java_vv_goni_VvActivity_nativeRegisterActivity(
        JNIEnv*, jclass, jobject activity, jstring origin);

#define android_main android_main_nao_ligado_ui2aud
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
            g_jni.env, kFakeCls, kFakeActivity, g_jni.newString("test-ui2aud"));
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

// a bytes ACTUALMENTE ALOCADAS no heap do processo (glibc mallinfo2 —
// SEM ASan; a D4: a ordem manda instrumentar, não aceitar o ASan como
// prova única). Sob ASan devolve −1 (o allocator é substituído).
long heap_vivo_mallinfo2() {
#ifndef __SANITIZE_ADDRESS__
    const struct mallinfo2 mi = mallinfo2();
    return static_cast<long>(mi.uordblks);
#else
    return -1L;
#endif
}

// sob ASan: o contador do PRÓPRIO sanitizer (o caminho da F4/F9)
extern "C" long __sanitizer_get_current_allocated_bytes()
    __attribute__((weak));

long heap_vivo() {
    if (__sanitizer_get_current_allocated_bytes != nullptr) {
        return __sanitizer_get_current_allocated_bytes();
    }
    return heap_vivo_mallinfo2();
}

} // namespace

// ===========================================================================
// PARTE I — O MODELO PURO: a D1 (a colisão) e a D2 (o tecto de 72)
// ===========================================================================
namespace {

struct CenarioAud {
    ui2::UIDocument doc{"teste-aud"};
    ui2::UILayoutEngine layout;
    ui2::UITransformEngine trans;
    ui2::UIComponentStyles comps;
    ui2::UIRenderer rend;
    ui2::UIHierarchyView vista;

    CenarioAud() { rend.set_component_styles(&comps); }

    void passa() {
        layout.layout(doc);
        trans.update(doc, layout);
    }
};

} // namespace

// ---------------------------------------------------------------------------
// D1 — A EXPANSÃO SEM COLISÕES: UIDs que diferem de 256 são INDEPENDENTES
// (a tabela antiga indexava (uid/64)%4 e (uid%64) — o UID 1 e o 257
// partilhavam o MESMO bit: expandir um «expandia» o outro)
// ---------------------------------------------------------------------------
TEST(ui2_aud_d1_expansao_sem_colisao_de_uid) {
    CenarioAud c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel, ui2::UID{}, "r");
    // 300 filhos DIRECTOS (a cadeia monotónica da F1 passa o 256): os
    // primeiros nascem com UIDs 2..301 — o 2 e o 258 diferem de 256
    ui2::UID uids[300];
    for (int i = 0; i < 300; ++i) {
        uids[i] = ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                                      ui2::ComponentKind::Label, raiz, "f");
    }
    const ui2::UID a = raiz;          // o UID 1
    const ui2::UID b = uids[256];     // o UID 258 — 257 linhas depois do «a»… e o 2+256=258
    // (o par EXACTO da colisão antiga: 1 e 257; aqui 2 e 258 — a MESMA
    // aritmética módulo-256; a raiz (1) e o filho 257 (uids[255]) formam o
    // par canónico — afervamos OS DOIS pares)
    const ui2::UID parRaiz = raiz;                 // 1
    const ui2::UID par257 = uids[255];             // 1 + 256
    EXPECT((parRaiz.value() + 256u) == par257.value());

    // EXPANDE só o PRIMEIRO do par: o SEGUNDO segue RECOLHIDO
    // (com a tabela antiga de bits: expand(parRaiz) acendia o bit de par257)
    EXPECT(c.vista.expand(c.doc, parRaiz));
    EXPECT(c.vista.is_expanded(parRaiz));
    EXPECT(!c.vista.is_expanded(par257));   // A PROVA da D1: INDEPENDENTES
    EXPECT(!c.vista.is_expanded(b));
    EXPECT(!c.vista.is_expanded(uids[0]));

    // EXPANDE o segundo: os DOIS acesos, SEM se confundirem
    EXPECT(c.vista.expand(c.doc, par257));
    EXPECT(c.vista.is_expanded(parRaiz));
    EXPECT(c.vista.is_expanded(par257));

    // RECOLHE o primeiro: o SEGUNDO segue EXPANDIDO (a independência nas
    // DUAS direcções — o bit de um NUNCA mexe no do outro)
    EXPECT(c.vista.collapse(c.doc, parRaiz));
    EXPECT(!c.vista.is_expanded(parRaiz));
    EXPECT(c.vista.is_expanded(par257));    // A PROVA (a outra direcção)

    // a VISTA segue o estado REAL de CADA um (a collect de ambos vivos)
    c.vista.expand(c.doc, raiz);   // a raiz acesa: os 300 filhos descem
    const int n = c.vista.collect(c.doc, c.comps, ui2::UID{});
    // o tecto HONESTO da vista: 128 entradas (kMaxEntries) — a lista
    // completa de 301 TRUNCA em 128 (a capacidade documentada), NUNCA em 64
    // (os antigos deixavam ~26 nós do documento real FORA da vista)
    EXPECT(n == ui2::UIHierarchyView::kMaxEntries);
    EXPECT(n > 100);
    // o par na vista: a raiz (linha 0) EXPANDIDA; o filho 0 (linha 1)
    // RECOLHIDO (o estado de CADA um é SEU — nada de colisão). A D17 (o
    // piso antigo da pilha da collect) também morre AQUI: com 300 filhos a
    // pré-ordem segue REAL (entry(1) é o PRIMEIRO filho — o código antigo
    // emitia um bloco do MEIO em ordem trocada)
    EXPECT(c.vista.entry(0)->uid == raiz);
    EXPECT(c.vista.entry(0)->expanded);
    EXPECT(c.vista.entry(1)->uid == uids[0]);
    EXPECT(!c.vista.entry(1)->expanded);

    // a RECUSA da tabela cheia é HONESTA (256 UIDs distintos com estado):
    // enche os restantes e confere que expand devolve false SEM mentir
    ui2::UIHierarchyView cheia;
    ui2::UIDocument docCheia{"cheia"};
    ui2::UILayoutEngine layC;
    ui2::UIComponentStyles compsC;
    ui2::UIRenderer rendC;
    ui2::UID extras[300];
    const ui2::UID raizC = ui2::add_component(docCheia, layC, compsC, rendC,
                                              ui2::ComponentKind::Panel,
                                              ui2::UID{}, "r");
    for (int i = 0; i < 300; ++i) {
        extras[i] = ui2::add_component(docCheia, layC, compsC, rendC,
                                       ui2::ComponentKind::Label, raizC, "e");
    }
    int aceites = 0;
    for (int i = 0; i < 300; ++i) {
        if (cheia.expand(docCheia, extras[i])) {
            ++aceites;
        }
    }
    // a capacidade (256 slots) aceita até 256 estados — depois RECUSA
    // (o expand devolve false; o nó fica no defeito RECÓLHIDO — documentado)
    EXPECT(aceites == 256);
    EXPECT(!cheia.expand(docCheia, extras[299]));   // a recusa honesta
    EXPECT(cheia.is_expanded(extras[255]));
    EXPECT(!cheia.is_expanded(extras[299]));
    // os estados aceites são INDEPENDENTES entre si (nenhum par colide)
    EXPECT(cheia.collapse(docCheia, extras[0]));
    EXPECT(!cheia.is_expanded(extras[0]));
    EXPECT(cheia.is_expanded(extras[1]));
    EXPECT(cheia.is_expanded(extras[255]));
}

// ---------------------------------------------------------------------------
// D1-b — o APAGAMENTO com recuo mantém a tabela DENSA e correcta: remoções
// e re-expansões em cadeia (a sonda linear nunca perde um registo)
// ---------------------------------------------------------------------------
TEST(ui2_aud_d1_apagamento_e_varredura_da_tabela) {
    CenarioAud c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel, ui2::UID{}, "r");
    ui2::UID filhos[40];
    for (int i = 0; i < 40; ++i) {
        filhos[i] = ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                                       ui2::ComponentKind::Label, raiz, "f");
    }
    // expande os 40 e recolhe os PARES (0, 2, 4…): a sonda recuada
    for (int i = 0; i < 40; ++i) {
        EXPECT(c.vista.expand(c.doc, filhos[i]));
    }
    for (int i = 0; i < 40; i += 2) {
        EXPECT(c.vista.collapse(c.doc, filhos[i]));
    }
    for (int i = 0; i < 40; ++i) {
        EXPECT(c.vista.is_expanded(filhos[i]) == ((i % 2) == 1));
    }

    // PADRÃO DENSO (a sonda recuada em carga): 90 chaves, apaga cada 3.ª
    // e CONFIRMA as restantes uma a uma (a propriedade: o apagamento por
    // recuo NUNCA perde um registo vivo)
    {
        ui2::UIDocument docD{"densa"};
        ui2::UILayoutEngine layD;
        ui2::UIComponentStyles compsD;
        ui2::UIRenderer rendD;
        ui2::UIHierarchyView vistaD;
        const ui2::UID raizD =
            ui2::add_component(docD, layD, compsD, rendD,
                               ui2::ComponentKind::Panel, ui2::UID{}, "r");
        ui2::UID chaves[90];
        for (int i = 0; i < 90; ++i) {
            chaves[i] = ui2::add_component(docD, layD, compsD, rendD,
                                            ui2::ComponentKind::Label, raizD,
                                            "d");
        }
        for (int i = 0; i < 90; ++i) {
            EXPECT(vistaD.expand(docD, chaves[i]));
        }
        for (int i = 0; i < 90; i += 3) {
            EXPECT(vistaD.collapse(docD, chaves[i]));
        }
        for (int i = 0; i < 90; ++i) {
            EXPECT_MSG(vistaD.is_expanded(chaves[i]) == ((i % 3) != 0),
                       "a chave %d perdeu-se no apagamento denso", i);
        }
        // re-expande as apagadas e re-confirma TUDO (a idempotência)
        for (int i = 0; i < 90; i += 3) {
            EXPECT(vistaD.expand(docD, chaves[i]));
        }
        for (int i = 0; i < 90; ++i) {
            EXPECT(vistaD.is_expanded(chaves[i]));
        }
    }

    // A VARREDURA: remove a SUBÁRVORE da raiz (tudo morre) — a collect
    // seguinte VARRE os mortos da tabela (exp_varre_) e os re-expande de
    // novo (UIDs NOVOS, chaves NOVAS — nada de fantasma do passado)
    EXPECT(ui2::hier_remove(c.doc, c.layout, c.trans, c.comps, c.rend,
                            raiz));
    c.vista.collect(c.doc, c.comps, ui2::UID{});   // a varredura dos mortos
    const ui2::UID raiz2 =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel, ui2::UID{}, "r2");
    EXPECT(!c.vista.is_expanded(raiz2));   // o NOVO não herda NADA
    EXPECT(c.vista.expand(c.doc, raiz2));
    EXPECT(c.vista.is_expanded(raiz2));
}

// ---------------------------------------------------------------------------
// D2 — A REMOÇÃO SEM TECTO: a subárvore de 100 nós sai INTEIRA das
// QUATRO tabelas (o hier_remove antigo recolhia SÓ 72 UIDs — os nós 73+
// ficavam ÓRFÃS no layout/estado/pintura)
// ---------------------------------------------------------------------------
TEST(ui2_aud_d2_remocao_subarvore_grande) {
    CenarioAud c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel, ui2::UID{}, "r");
    const ui2::UID ramo =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz, "b");
    // 100 filhos no ramo (101 nós na subárvore — MUITO acima do antigo 72)
    ui2::UID filhos[100];
    for (int i = 0; i < 100; ++i) {
        filhos[i] = ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                                       ui2::ComponentKind::Label, ramo, "f");
    }
    c.passa();   // os rects/pinturas existem nos QUATRO sítios
    EXPECT(c.doc.size() == 102u);
    EXPECT(c.layout.find_rect(filhos[80]) != nullptr);
    EXPECT(c.comps.find_style(filhos[80]) != nullptr);
    EXPECT(c.rend.find_paint(filhos[80]) != nullptr);

    // A REMOÇÃO: a subárvore INTEIRA (o 73.º+ nó era o órfão antigo)
    EXPECT(ui2::hier_remove(c.doc, c.layout, c.trans, c.comps, c.rend,
                            ramo));
    EXPECT(c.doc.size() == 1u);   // só a raiz
    EXPECT(c.doc.validate());

    // AS QUATRO TABELAS ficam SEM órfãos (o nó 80 e o 99 morreram TODOS)
    for (int i : {0, 71, 72, 80, 99}) {
        EXPECT_MSG(c.layout.find_rect(filhos[i]) == nullptr,
                   "o layout ficou com o orfao %d", i);
        EXPECT_MSG(c.comps.find_style(filhos[i]) == nullptr,
                   "os componentes ficaram com o orfao %d", i);
        EXPECT_MSG(c.rend.find_paint(filhos[i]) == nullptr,
                   "a pintura ficou com o orfao %d", i);
        EXPECT_MSG(c.trans.find_transform(filhos[i]) == nullptr,
                   "o transform ficou com o orfao %d", i);
    }
    // a F3 (que auto-cura) e as restantes (que agora esquecem) CONCORDAM:
    // a conta viva é a da raiz
    c.passa();
    EXPECT(c.trans.record_count() == 1u);
    EXPECT(c.comps.size() == 1u);
    EXPECT_MSG(c.comps.sweep_orphans(c.doc) == 0u,
               "a varredura apanhou residuos (o forget falhou)");

    // a RE-CRIAÇÃO sobre as tabelas limpas (a vida segue sem detritos)
    const ui2::UID novo =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Label, raiz, "novo");
    c.passa();
    EXPECT(c.layout.find_rect(novo) != nullptr);
    EXPECT(c.doc.validate());
}

// ===========================================================================
// PARTE II — O CAMINHO REAL (main.cpp): a D3 (a janela virtual), a D15 (o
// realce) e a D4 (as alocações)
// ===========================================================================

// ---------------------------------------------------------------------------
// D3 — A JANELA VIRTUAL: o arrasto na lista move a JANELA sobre a vista
// INTEIRA (as entradas além da 12.ª linha ficavam ALCANÇÁVEIS), a linha
// clicada SELECIONA a entrada REAL da janela e a selecção fora da janela
// AUTO-REVELA (a linha do seleccionado fica visível)
// ---------------------------------------------------------------------------
TEST(ui2_aud_d3_janela_virtual_alcanca_tudo) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    // um documento MAIOR que a janela: 16 filhos pela VIA REAL (o botão +
    // cria um filho do seleccionado — a cadeia aninhada revela os ancestrais
    // e a vista cresce acima das 12 linhas do pool)
    for (int i = 0; i < 16; ++i) {
        toca(g_ui2.btnAddForTest());
    }
    frame();
    const int total = [] {
        int n = 0;
        while (g_ui2.hierForTest().entry(n) != nullptr) {
            ++n;
        }
        return n;
    }();
    EXPECT_MSG(total > 12 + 4,
               "a vista devia ter bem mais que a janela (tem %d)", total);

    // A PROVA ISOLADA DO PAN: primeiro o arrasto para BAIXO — a janela
    // SOBE ao TOPO (a selecção segue a entrada funda: a AUTO-REVELAÇÃO
    // não a pode trazer de volta — só o PAN a move; sem o arrasto a
    // janela fica COLADA onde a revelação a deixou)
    const ui2::UID linha0 = g_ui2.hierRowForTest(0);
    float lx = 0.f, ly = 0.f, lw = 0.f, lh = 0.f;
    ASSERT(g_ui2.rectForTest(linha0, &lx, &ly, &lw, &lh));
    g_input.injectDown(0, lx + lw * 0.5f, ly + lh * 0.5f);
    frame();
    g_input.injectMove(0, lx + lw * 0.5f, ly + lh * 0.5f + 16.f * 28.f);
    frame();
    g_input.injectUp(0);
    frame();
    EXPECT_MSG(g_ui2.hierScrollForTest() == 0,
               "o arrasto para baixo nao subiu a janela ao topo (%d)",
               g_ui2.hierScrollForTest());

    // o arrasto para CIMA: 16 linhas — a janela desce ao FIM da lista
    // (hierScroll_ == maxOff: a ÚLTIMA entrada fica na última linha
    // VISÍVEL — a janela física cabe ~5 linhas, a virtual cobre TUDO)
    g_input.injectDown(0, lx + lw * 0.5f, ly + lh * 0.5f);
    frame();
    g_input.injectMove(0, lx + lw * 0.5f, ly + lh * 0.5f - 16.f * 28.f);
    frame();
    g_input.injectUp(0);
    frame();
    const int scroll = g_ui2.hierScrollForTest();
    EXPECT_MSG(scroll > 0, "o arrasto nao moveu a janela (%d)", scroll);

    // a ÚLTIMA linha VISÍVEL mostra a ÚLTIMA entrada (a prova da
    // ALCANÇABILIDADE: a entrada «total-1» está AGORA na janela VISIBLE)
    const ui2::UIHierarchyView::Entry* ultima =
        g_ui2.hierForTest().entry(total - 1);
    ASSERT(ultima != nullptr);
    // a última linha VISÍVEL: a de maior índice com pintura visível
    int linhaFimIdx = -1;
    for (int i = 0; i < 12; ++i) {
        const ui2::PaintStyle* pRow =
            g_ui2.paintForTest(g_ui2.hierRowForTest(i));
        if (pRow != nullptr && pRow->visible) {
            linhaFimIdx = i;
        }
    }
    ASSERT(linhaFimIdx >= 0);
    const ui2::UID linhaFim = g_ui2.hierRowForTest(linhaFimIdx);
    const ui2::ComponentStyle* rot = g_ui2.styleForTest(linhaFim);
    ASSERT(rot != nullptr);
    EXPECT_MSG(std::strstr(rot->text, ultima->name) != nullptr,
               "a ultima linha nao mostra a ultima entrada (%s vs %s)",
               rot->text, ultima->name);

    // o TOQUE na última linha visível SELECIONA a entrada REAL da janela
    // (o índice hierScroll_+linhaFim — a entrada mais funda, INALCANÇÁVEL
    // antes da janela virtual)
    toca(linhaFim);
    EXPECT(g_ui2.inspectorForTest().selection() == ultima->uid);

    // A AUTO-REVELAÇÃO: seleccionar no VIEWPORT um elemento FORA da janela
    // (o botão do menu do painel — a linha 2, lá em cima) traz a janela
    // até ele (o movimento mínimo: para CIMA)
    toca(g_ui2.btnMenuForTest());
    frame();
    const int scroll2 = g_ui2.hierScrollForTest();
    EXPECT_MSG(scroll2 < scroll,
               "a janela nao revelou a seleccao fora dela (%d vs %d)",
               scroll2, scroll);
    // a linha do botão está na janela e a SELECÇÃO segue acesa
    const ui2::UIInspector& insp = g_ui2.inspectorForTest();
    EXPECT(insp.selection() == g_ui2.btnMenuForTest());

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// D15 — O REALCE NÃO COMPÕE: a linha seleccionada acende +25% SOBRE a base
// — refreshes repetidos NÃO empurram o fill para o branco puro
// ---------------------------------------------------------------------------
TEST(ui2_aud_d15_realce_nao_compoe) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    // uma linha com SELECÇÃO persistente: o botão do MENU (a linha 2 da
    // vista — DENTRO da janela visível; o rótulo «contar» fica além das
    // ~5 linhas visíveis do painel — a linha dele NÃO é tocável)
    toca(g_ui2.btnMenuForTest());
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.btnMenuForTest());

    // a linha da hierarquia que mostra a selecção: o fill ACESO (só as
    // linhas VISÍVEIS têm a linha — a janela física)
    int linhaSel = -1;
    for (int i = 0; i < 12; ++i) {
        const ui2::ComponentStyle* rot =
                g_ui2.styleForTest(g_ui2.hierRowForTest(i));
        const ui2::UIHierarchyView::Entry* e =
            g_ui2.hierForTest().entry(i);
        const ui2::PaintStyle* pr =
            g_ui2.paintForTest(g_ui2.hierRowForTest(i));
        if (rot != nullptr && e != nullptr && e->selected &&
            pr != nullptr && pr->visible) {
            linhaSel = i;
            break;
        }
    }
    ASSERT(linhaSel >= 0);
    const ui2::PaintStyle* p0 =
        g_ui2.paintForTest(g_ui2.hierRowForTest(linhaSel));
    ASSERT(p0 != nullptr);
    const float aceso0[4] = {p0->fill[0], p0->fill[1], p0->fill[2],
                             p0->fill[3]};

    // CINCO refreshes SEM mudar a selecção (re-tocar a MESMA linha — o
    // refresh corre por OPERAÇÃO, a selecção fica)
    for (int k = 0; k < 5; ++k) {
        toca(g_ui2.hierRowForTest(linhaSel));   // re-selecciona o MESMO
    }
    const ui2::PaintStyle* p1 =
        g_ui2.paintForTest(g_ui2.hierRowForTest(linhaSel));
    ASSERT(p1 != nullptr);
    // o realce fica ESTÁVEL (a composição antiga subia a cada refresh:
    // base 0.11 → 0.33 → 0.50 → … até ~1.0 em 5+ refreshes)
    EXPECT_MSG(std::fabs(p1->fill[0] - aceso0[0]) < 0.005f,
               "o realce compoe a cada refresh (%.4f -> %.4f)",
               (double)aceso0[0], (double)p1->fill[0]);
    EXPECT_MSG(p1->fill[0] < 0.5f,
               "o fill subiu demais (composicao): %.4f",
               (double)p1->fill[0]);

    // a MATEMÁTICA documentada: o fill acendido é a base+25% ao branco
    // (o painel default Button: card 27/255 ≈ 0.1059 → aceso ≈ 0.3294)
    const float esperado = (27.f / 255.f) + (1.f - 27.f / 255.f) * 0.25f;
    EXPECT_MSG(std::fabs(aceso0[0] - esperado) < 0.02f,
               "o realce nao e a base+25%% (%.4f vs %.4f)",
               (double)aceso0[0], (double)esperado);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// D4 — A INSTRUMENTAÇÃO das alocações (a ordem manda distinguir): o INIT
// ALoca (a montagem), a OPERAÇÃO pode alocar (as tabelas crescem) e o
// FRAME ESTÁVEL NÃO ALOCA (o feed+draw da UI2 em repouso: bytes vivos
// CONSTANTES ao longo de centenas de frames — medido com mallinfo2 SEM
// ASan, o contador do ASan quando existir)
// ---------------------------------------------------------------------------
TEST(ui2_aud_d4_alocacoes_init_operacao_frame_estavel) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();

    // ---- o INIT mede (a montagem aloca — as tabelas e os buffers)
    const long antesInit = heap_vivo();
    bootEditor();
    frame();
    const long depoisInit = heap_vivo();
    std::printf("  [aloc] INIT: %ld bytes\n", depoisInit - antesInit);
    EXPECT_MSG(antesInit < 0L || depoisInit >= antesInit,
               "o INIT devia alocar (malloinfo2: %ld -> %ld)",
               antesInit, depoisInit);

    // ---- o AQUECIMENTO: o primeiro CICLO de app estabiliza (os caches das
    // tabelas aquecem, o layout/transform compostos, a capacidade do
    // subs_ do renderer de sempre cobre o frame-tipo — o ciclo REAL da
    // app: feed → draw → END FRAME (o endFrame limpa as submissões e
    // devolve as estatísticas — SEM ele o subs_ acumula e a capacidade
    // cresce sem parar: o artifact que a medição encontrou na 1.ª volta)
    for (int i = 0; i < 10; ++i) {
        (void)g_ui2.feed(g_input);
        g_ui2.draw(g_renderer);
        (void)g_renderer.endFrame();
    }

    // ---- o FRAME ESTÁVEL: 300 CICLOS COMPLETOS SEM input — o heap vivo
    // NÃO MUDA (a prova da afirmação «zero alocação por frame em estado
    // estável», AGORA instrumentada fora do ASan — mallinfo2 no build
    // plain, o contador do ASan quando existir)
    const long antesFrames = heap_vivo();
    for (int i = 0; i < 300; ++i) {
        (void)g_ui2.feed(g_input);
        g_ui2.draw(g_renderer);
        (void)g_renderer.endFrame();
    }
    const long depoisFrames = heap_vivo();
    std::printf("  [aloc] 300 frames em repouso: %ld bytes\n",
                depoisFrames - antesFrames);
    EXPECT_MSG(antesFrames < 0L || depoisFrames == antesFrames,
               "o frame estavel aloca (%ld bytes em 300 frames — mallinfo2)",
               depoisFrames - antesFrames);

    // ---- a OPERAÇÃO pode alocar (o expandir do painel: as tabelas
    // laterais/pinturas crescem por operação — medida HONESTA, não zero)
    const long antesOp = heap_vivo();
    expandPanel();
    frame();
    const long depoisOp = heap_vivo();
    std::printf("  [aloc] OPERACAO (expandir): %ld bytes\n",
                depoisOp - antesOp);

    // ---- e o repouso VOLTA A SER ZERO depois da operação (a curva em
    // degraus: as operações sobem, os frames ESTICAM plano)
    for (int i = 0; i < 3; ++i) {
        (void)g_ui2.feed(g_input);
        g_ui2.draw(g_renderer);
        (void)g_renderer.endFrame();
    }
    const long antes2 = heap_vivo();
    for (int i = 0; i < 300; ++i) {
        (void)g_ui2.feed(g_input);
        g_ui2.draw(g_renderer);
        (void)g_renderer.endFrame();
    }
    const long depois2 = heap_vivo();
    std::printf("  [aloc] 300 frames pos-operacao: %ld bytes\n",
                depois2 - antes2);
    EXPECT_MSG(antes2 < 0L || depois2 == antes2,
               "o frame estavel (pos-operacao) aloca (%ld bytes)",
               depois2 - antes2);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}
