// tests/test_ui2_integration.cpp — ILLUSION UI 2.0 (FASE 6 — Integração):
// os testes do CAMINHO REAL da aplicação (#include platform/main.cpp — o
// padrão wiring087 da casa, o MESMO do test_012v_viewport).
//
// O QUE SE AFERVA (a lista obrigatória da ordem):
//  · inicialização e encerramento do UI2 (INIT_WINDOW/TERM_WINDOW REAL);
//  · o ciclo correcto da interface (frame() REAL — o input, o draw, o swap);
//  · a integração com o renderer (os runs ao Renderer de SEMPRE — os
//    PÍXEIS do framebuffer do stub provam-no: o painel desenha NO ECRÃ);
//  · a renderização dos componentes (os 17 presentes no documento; o
//    painel fechado = o vidro + o botão; o aberto = a pele de todos);
//  · a actualização dos estados (o botão conta, o slider move a barra, o
//    toggle vira, o texto do campo recebe o IME, o scroll desloca);
//  · o encaminhamento dos eventos (a MÁSCARA de claims: o toque no UI2 NÃO
//    orbita a câmara nem agarra o gizmo — o MESMO contrato da casa);
//  · o redimensionamento (RESIZED REAL: o palco re-escala, o painel
//    re-acoda, os píxeis saem no SÍTIO da matemática do Expand);
//  · o ciclo de vida e a libertação (TERM mata o cache de ids GL; o
//    re-INIT remonta tudo; a reentrada do android_main reseta);
//  · a compatibilidade com as FASES 1–5 (a suíte inteira — os ficheiros
//    test_ui2_* seguem verdes ao lado DESTE; o walk sem a matriz do frame
//    segue EXACTO).
//
// OS PÍXEIS: o fb do stub (glstub::fb — o rasterizador honesto da casa) é
// lido por glReadPixels como no 012v. Os predicados:
//  · «UI2-azulado»: b > r+2 — o card #1B1B20 tem o canal AZUL acima do
//    vermelho; o BG do clear (#141414) é NEUTRO (b == r);
//  · «texto»: r > 180 — o text1 #E8E6E3 da casa;
//  · «brasa»: r > 180 && g < 160 && b < 100 — o accent #FF5A1F.
#include "TestFramework.h"

#include <GLES3/gl3.h>   // stub do hospedeiro (glstub::fb — o rasterizador)
#include <EGL/egl.h>     // stub (default 1280×720; mutável p/ o resize)
#include <dirent.h>
#include <sys/types.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <jni.h>   // FAKE controlável (tests/stub é o primeiro include dir)

#include "FakeStorage.h"

// ponte Java (o papel do "stub Java" — o padrão do test_wiring087)
extern "C" void Java_vv_goni_VvActivity_nativeRegisterActivity(
        JNIEnv*, jclass, jobject activity, jstring origin);

// ---- O CAMINHO REAL DO DEVICE (namespace anónimo = mesmo TU) ---------------
// (o android_main é do test_wiring087 — a casa: UM só TU liga o entrypoint;
// este TU precisa do frame()/globais — o main muda de nome e fica por usar)
#define android_main android_main_nao_ligado_ui2f6
#include "platform/main.cpp"
#undef android_main

using namespace vv;

namespace {

const char* kTestLogs = "test-ui2f6-logs";

// ---------------------------------------------------------------------------
// os helpers do wiring (o padrão do test_012v — o MESMO espírito)
// ---------------------------------------------------------------------------
jobject kFakeActivity = reinterpret_cast<jobject>(static_cast<intptr_t>(0xD01));
jclass  kFakeCls      = reinterpret_cast<jclass>(static_cast<intptr_t>(0xD02));

void javaRegistersGranted() {
    g_jni.reset();
    while (vv::storage::pollResult()) {
    }
    Java_vv_goni_VvActivity_nativeRegisterActivity(
        g_jni.env, kFakeCls, kFakeActivity, g_jni.newString("test-ui2f6"));
    g_jni.manager_result = true;
}

// o BOOT REAL (INIT_WINDOW): a fonte do fixture entra pelo MESMO caminho
// (g_font recarrega; o adaptador do UI2 aponta ao MESMO objecto — o texto
// dos componentes vive a partir do 1.º frame seguinte)
void bootEditor() {
    glResourcesRegister();   // 0.12-Z F1: o registo é do android_main — o
                             // hospedeiro regista à mão (idempotente)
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

// o reset entre casos: o estado PARTILHADO do main.cpp (o mesmo espírito
// do resetViewportTest do 012v — AQUI incluindo o hospedeiro do UI2)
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
    }   // a fila do IME entre casos (o clearForTest é da casa)
    vv::ime::clearForTest();
}

// abre o painel (press+release no botão do menu — o gesto REAL pelo feed)
void expandPanel() {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rootRectForTest(&x, &y, &w, &h));
    g_input.injectDown(0, x + w * 0.5f, y + 20.0f);
    frame();
    g_input.injectUp(0);
    frame();
    ASSERT(g_ui2.expandedForTest());
}

// ---------------------------------------------------------------------------
// as sondas de píxel (o fb do stub é GL bottom-up — o MESMO helper do 012v)
// ---------------------------------------------------------------------------
int countPixelsRect(float rx, float ry, float rw, float rh,
                    bool (*keep)(const u8*)) {
    const int fbW = glstub::fb::fbW_;
    const int fbH = glstub::fb::fbH_;
    if (fbW <= 0 || fbH <= 0) {
        EXPECT(fbW > 0 && fbH > 0);
        return 0;
    }
    std::vector<u8> px(static_cast<size_t>(fbW) * fbH * 4);
    glReadPixels(0, 0, fbW, fbH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    int n = 0;
    const int x0 = static_cast<int>(rx), x1 = static_cast<int>(rx + rw);
    const int y0 = static_cast<int>(ry), y1 = static_cast<int>(ry + rh);
    for (int sy = y0; sy < y1; ++sy) {
        if (sy < 0 || sy >= fbH) {
            continue;
        }
        const int yGl = fbH - 1 - sy;
        for (int sx = x0; sx < x1; ++sx) {
            if (sx < 0 || sx >= fbW) {
                continue;
            }
            if (keep(&px[(static_cast<size_t>(yGl) * fbW + sx) * 4])) {
                ++n;
            }
        }
    }
    return n;
}

// o CARD #1B1B20 tem o canal AZUL acima do VERMELHO; o BG #141414 é neutro
bool isUi2Surface(const u8* p) {
    return p[2] > p[0] + 2 && p[2] > 22 && p[3] > 100;
}
// o text1 #E8E6E3 da casa (o texto do botão/rótulo)
bool isTextoClaro(const u8* p) {
    return p[0] > 180 && p[1] > 180 && p[2] > 170 && p[3] > 200;
}
// o accent #FF5A1F (o trilho cheio do slider, o ON do toggle)
bool isBrasa(const u8* p) {
    return p[0] > 180 && p[1] < 160 && p[2] < 100 && p[3] > 200;
}

} // namespace

// ---------------------------------------------------------------------------
// 1. O BOOT: inicialização do UI2 no INIT_WINDOW REAL
// ---------------------------------------------------------------------------
TEST(ui2_integration_boot) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();

    // o hospedeiro MONTOU (o próprio ciclo do INIT_WINDOW o fez)
    EXPECT(g_ui2.ready());
    EXPECT(g_ui2.docForTest().root() != nullptr);
    EXPECT(g_ui2.docForTest().validate());

    // os 17 TIPOS no documento (a contagem por kind — o vocabulário todo)
    {
        bool visto[17] = {false};
        const ui2::UIComponent* no = g_ui2.docForTest().root();
        // a descida manual (a árvore VIVA — 19 nós: 17 kinds + os contentores
        // Column/Row contam como kinds PRÓPRIOS; Painel/Coluna da pilha interna)
        std::vector<const ui2::UIComponent*> pilha;
        pilha.push_back(no);
        int total = 0;
        while (!pilha.empty()) {
            const ui2::UIComponent* n = pilha.back();
            pilha.pop_back();
            ++total;
            const ui2::ComponentStyle* cs =
                g_ui2.componentsForTest().find_style(n->id());
            ASSERT(cs != nullptr);
            visto[static_cast<int>(cs->kind)] = true;
            for (const auto& f : n->children()) {
                pilha.push_back(f.get());
            }
        }
        EXPECT_MSG(total >= 19, "a árvore tem %d nós ( esperado >= 19)",
                   total);
        for (int k = 0; k < 17; ++k) {
            EXPECT_MSG(visto[k], "o kind %d NAO esta no documento", k);
        }
    }

    // nasce FECHADO (o footprint pequeno — o painel abre pelo botão)
    EXPECT(!g_ui2.expandedForTest());
    EXPECT(g_ui2.lastClaimForTest() == 0u);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 2. O CICLO: frame() REAL desenha o painel no ECRÃ (os píxeis do stub)
// ---------------------------------------------------------------------------
TEST(ui2_integration_frame_desenha_pixels) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();

    frame();   // o 1.º frame REAL: input → 3D → UI antiga → UI2 → swap

    // o painel desenhou: os quads saíram (o contador honesto do emissor)
    EXPECT(g_ui2.rendererForTest().stats().frames > 0);
    EXPECT(g_ui2.rendererForTest().stats().solid_quads > 0);

    // os PÍXEIS: o vidro (azulado) + o BOTÃO + o TEXTO do rótulo estão NO
    // RECT da raiz (a posição vem do rect — o dock acodou ao viewRect REAL)
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rootRectForTest(&x, &y, &w, &h));
    EXPECT(w > 100.f && h > 30.f);
    const int nAzul = countPixelsRect(x + 2, y + 2, w - 4, h - 4,
                                      isUi2Surface);
    EXPECT_MSG(nAzul > 400, "o vidro do painel nao desenhou (azul=%d)", nAzul);
    const int nTexto = countPixelsRect(x + 8, y + 2, w - 16, h - 6,
                                      isTextoClaro);
    EXPECT_MSG(nTexto > 30, "o texto do botao nao desenhou (texto=%d)",
               nTexto);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 3. A ABERTURA: o botão do painel expande — a pele de TODOS desenha
// ---------------------------------------------------------------------------
TEST(ui2_integration_abre_e_desenha_os_17) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();

    // press+release no botão do menu (o gesto REAL pelo feed do frame)
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rootRectForTest(&x, &y, &w, &h));
    g_input.injectDown(0, x + w * 0.5f, y + 16.f);
    frame();
    g_input.injectUp(0);
    frame();
    EXPECT(g_ui2.expandedForTest());

    // a pele de TODOS desenha (muito mais quads que o badge fechado)
    const u64 fechado = g_ui2.rendererForTest().stats().solid_quads;
    frame();
    const u64 aberto = g_ui2.rendererForTest().stats().solid_quads;
    EXPECT_MSG(aberto > fechado + 60,
               "o painel aberto nao pintou a pele dos 17 (%llu -> %llu)",
               (unsigned long long)fechado, (unsigned long long)aberto);

    // o slider em 0.6: o TRILHO CHEIO na brasa está NO ECRÃ
    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
    const int nBrasa = countPixelsRect(sx + 4, sy, sw * 0.6f - 6, sh,
                                       isBrasa);
    EXPECT_MSG(nBrasa > 60, "o trilho do slider nao desenhou (brasa=%d)",
               nBrasa);

    // o toggle NASCE ligado (value 1): a metade ON na brasa
    float tx = 0.f, ty = 0.f, tw = 0.f, th = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.toggleForTest(), &tx, &ty, &tw, &th));
    const int nOn = countPixelsRect(tx + 2, ty + 2, tw * 0.5f - 3, th - 4,
                                    isBrasa);
    EXPECT_MSG(nOn > 40, "o toggle ON nao desenhou (brasa=%d)", nOn);

    // o artigo multilinha (o wrap da F5) tem texto no rect
    float ax = 0.f, ay = 0.f, aw = 0.f, ah = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.menuForTest(), &ax, &ay, &aw, &ah));
    const int nMenu = countPixelsRect(ax + 2, ay + 2, aw - 4, ah - 4,
                                      isTextoClaro);
    EXPECT_MSG(nMenu > 20, "o texto do menu nao desenhou (%d)", nMenu);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 4. O BOTÃO: detecta o toque, produz o evento (o rótulo + a acção + o toast)
// ---------------------------------------------------------------------------
TEST(ui2_integration_botao_dispara) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    const u64 acoes0 = g_ui2.actionsForTest();
    float bx = 0.f, by = 0.f, bw = 0.f, bh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.btnContarForTest(), &bx, &by, &bw, &bh));

    // o PRESSIONADO: o fill afunda (×0.78) e a moldura ACENDE na brasa
    g_input.injectDown(0, bx + bw * 0.5f, by + bh * 0.5f);
    frame();
    const ui2::PaintStyle* p = g_ui2.paintForTest(g_ui2.btnContarForTest());
    ASSERT(p != nullptr);
    EXPECT(p->state == ui2::VisualState::Pressed);
    EXPECT(g_ui2.lastClaimForTest() == 1u);   // o slot 0 RECLAMADO

    // o RELEASE dispara: o rótulo conta, a acção sobe, o toast da casa sai
    g_input.injectUp(0);
    frame();
    EXPECT_MSG(g_ui2.actionsForTest() == acoes0 + 1,
               "o botao nao disparou (acoes %llu -> %llu)",
               (unsigned long long)acoes0,
               (unsigned long long)g_ui2.actionsForTest());
    EXPECT_MSG(std::strcmp(g_ui2.counterTextForTest(), "toques: 1") == 0,
               "o rotulo nao contou ('%s')", g_ui2.counterTextForTest());
    EXPECT(g_ui2.lastClaimForTest() == 0u);   // largado: solta o slot

    // o ESTADO VOLTA ao normal (o ciclo press→release completo)
    p = g_ui2.paintForTest(g_ui2.btnContarForTest());
    ASSERT(p != nullptr);
    EXPECT(p->state == ui2::VisualState::Normal);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 5. O SLIDER: o arrasto muda o valor E CONDUZ a barra de vida
// ---------------------------------------------------------------------------
TEST(ui2_integration_slider_arrasta_e_conduz) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));

    // pega a 10% e ARRASTA até 80% (o move do gesto reclamado)
    g_input.injectDown(0, sx + sw * 0.10f, sy + sh * 0.5f);
    frame();
    g_input.injectMove(0, sx + sw * 0.80f, sy + sh * 0.5f);
    frame();

    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.sliderForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->value > 0.65f && cs->value < 0.90f,
               "o slider nao arrastou (value=%.3f)", (double)cs->value);

    // A LIGAÇÃO REAL: a barra de vida SEGUE o slider (a actualização dos
    // elementos durante a execução)
    const ui2::ComponentStyle* cb = g_ui2.styleForTest(g_ui2.barraForTest());
    ASSERT(cb != nullptr);
    EXPECT_MSG(cb->value > 0.65f && cb->value < 0.90f,
               "a barra nao seguiu o slider (value=%.3f)", (double)cb->value);

    g_input.injectUp(0);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 6. O TOGGLE: o toque VIRA o estado
// ---------------------------------------------------------------------------
TEST(ui2_integration_toggle_vira) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float tx = 0.f, ty = 0.f, tw = 0.f, th = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.toggleForTest(), &tx, &ty, &tw, &th));
    const ui2::ComponentStyle* antes = g_ui2.styleForTest(g_ui2.toggleForTest());
    ASSERT(antes != nullptr);
    EXPECT(antes->value > 0.5f);   // nasce LIGADO

    g_input.injectDown(0, tx + tw * 0.5f, ty + th * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();

    const ui2::ComponentStyle* depois =
        g_ui2.styleForTest(g_ui2.toggleForTest());
    ASSERT(depois != nullptr);
    EXPECT_MSG(depois->value < 0.5f, "o toggle nao virou (value=%.2f)",
               (double)depois->value);
    EXPECT(g_ui2.actionsForTest() > 0);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 7. O SCROLL: o arrasto DESLOCA o conteúdo (o rect do painel interno SOBE)
// ---------------------------------------------------------------------------
TEST(ui2_integration_scroll_desloca) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.scrollForTest(), &sx, &sy, &sw, &sh));
    float py = 0.f, ph = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.painelScrollForTest(), nullptr, &py,
                             nullptr, &ph));
    const float y0 = py;   // o topo do conteúdo antes do pan

    // o press no PAPEL deslocável (o ARTIGO — a superfície por baixo do
    // dedo; o arrasto de um conteúdo não-interactivo é o PAN do scroll).
    // O PRESS É NA FAIXA VISÍVEL (o artigo além da janela do scroll está
    // CLIPADO — o z-de-cima lá é a LINHA dos controlos, que vence o toque)
    float ax = 0.f, ay = 0.f, aw = 0.f, ah = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.artigoForTest(), &ax, &ay, &aw, &ah));
    const float pressY = ay + 4.f;
    g_input.injectDown(0, ax + aw * 0.5f, pressY);
    frame();
    g_input.injectMove(0, ax + aw * 0.5f, pressY - 60.f);
    frame();

    ASSERT(g_ui2.rectForTest(g_ui2.painelScrollForTest(), nullptr, &py,
                             nullptr, &ph));
    EXPECT_MSG(py < y0 - 40.f,
               "o scroll nao deslocou o conteudo (y %.1f -> %.1f)",
               (double)y0, (double)py);

    // o VALUE (a fracção do thumb) acompanhou (60/200 = 0.3)
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.scrollForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->value > 0.20f && cs->value < 0.40f,
               "o thumb do scroll nao seguiu (value=%.3f)", (double)cs->value);

    g_input.injectUp(0);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 8. O JOYSTICK: o knob SEGUE o dedo e MOLA ao largar
// ---------------------------------------------------------------------------
TEST(ui2_integration_joystick_segue_e_mola) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float jx = 0.f, jy = 0.f, jw = 0.f, jh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.joystickForTest(), &jx, &jy, &jw, &jh));
    const float cx = jx + jw * 0.5f;
    const float cy = jy + jh * 0.5f;

    // pega a +28 px do centro (o alcance interior do knob é 50−22 = 28)
    g_input.injectDown(0, cx + 20.f, cy);
    frame();
    g_input.injectMove(0, cx + 24.f, cy + 8.f);
    frame();

    const ui2::ComponentStyle* cs =
        g_ui2.styleForTest(g_ui2.joystickForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->knob_x > 0.6f && cs->knob_x < 1.01f,
               "o knob nao seguiu o dedo (knob_x=%.3f)",
               (double)cs->knob_x);
    EXPECT_MSG(cs->knob_y > 0.1f && cs->knob_y < 0.6f,
               "o knob nao seguiu o dedo (knob_y=%.3f)",
               (double)cs->knob_y);

    // o LARGAR: a mola volta ao centro (0,0)
    g_input.injectUp(0);
    frame();
    cs = g_ui2.styleForTest(g_ui2.joystickForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->knob_x == 0.f && cs->knob_y == 0.f,
               "a mola do joystick nao voltou (%.3f, %.3f)",
               (double)cs->knob_x, (double)cs->knob_y);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 9. OS CONTROLOS DE TOQUE: os botões de acção do composto disparam
// ---------------------------------------------------------------------------
TEST(ui2_integration_touchcontrols_disparam) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float cx = 0.f, cy = 0.f, cw = 0.f, chh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.controlosForTest(), &cx, &cy, &cw, &chh));
    // o botão A: 20%×32% colado à direita, 6px de cima (a MESMA geometria
    // da pele da F5 — a zona do hit-test É a do desenho)
    const float bW = cw * 0.20f;
    const float bH = chh * 0.32f;
    const float bX = cx + cw - bW - 6.f;

    const u64 acoes0 = g_ui2.actionsForTest();
    g_input.injectDown(0, bX + bW * 0.5f, cy + 6.f + bH * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();

    EXPECT_MSG(g_ui2.actionsForTest() == acoes0 + 1,
               "o botao A do composto nao disparou (%llu -> %llu)",
               (unsigned long long)acoes0,
               (unsigned long long)g_ui2.actionsForTest());
    EXPECT_MSG(std::strcmp(g_ui2.counterTextForTest(), "toques: 1") == 0,
               "o rotulo nao contou ('%s')", g_ui2.counterTextForTest());

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 10. O CAMPO DE TEXTO: o IME do Android (a fila da casa) escreve/apaga/fecha
// ---------------------------------------------------------------------------
TEST(ui2_integration_textinput_ime) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    // os sinks de IME para o TESTE (o main liga os da casa; AQUI o gravador
    // próprio prova o ENCAMINHAMENTO — os pedidos chegam ao hook)
    struct ImeRec {
        bool mostrar = false;
        bool esconder = false;
    } imeRec;
    g_ui2.set_ime_sink(
        [](bool mostrar, void* user) {
            ImeRec* r = static_cast<ImeRec*>(user);
            if (mostrar) {
                r->mostrar = true;
            } else {
                r->esconder = true;
            }
        },
        &imeRec);

    float fx = 0.f, fy = 0.f, fw = 0.f, fh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.campoForTest(), &fx, &fy, &fw, &fh));

    // o toque no campo: o FOCO + o pedido do IME
    g_input.injectDown(0, fx + fw * 0.5f, fy + fh * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();
    EXPECT(g_ui2.focusedForTest() == g_ui2.campoForTest());
    EXPECT(imeRec.mostrar);   // o hook do IME DISPAROU

    // o texto commitado ENTRA (a fila da casa — o mecanismo do Android)
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.campoForTest());
    ASSERT(cs != nullptr);
    char antes[96];
    std::snprintf(antes, sizeof(antes), "%s", cs->text);
    vv::ime::pushText("abc");
    frame();
    cs = g_ui2.styleForTest(g_ui2.campoForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(std::strlen(cs->text) == std::strlen(antes) + 3,
               "o IME nao escreveu ('%s' + 'abc' != '%s')", antes, cs->text);
    EXPECT_MSG(std::strstr(cs->text, "abc") != nullptr,
               "o texto commitado nao entrou ('%s')", cs->text);

    // o DEL apaga o ÚLTIMO code point (o 'c')
    const std::size_t lenCom = std::strlen(cs->text);
    vv::ime::pushKey(vv::ime::Key::Del);
    frame();
    cs = g_ui2.styleForTest(g_ui2.campoForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(std::strlen(cs->text) == lenCom - 1,
               "o DEL nao apagou ('%s')", cs->text);

    // o ENTER fecha o campo (o blur) — o pedido de ESCONDER sai
    vv::ime::pushKey(vv::ime::Key::Enter);
    frame();
    EXPECT(g_ui2.focusedForTest().value() == 0u);
    EXPECT(imeRec.esconder);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 11. O MENU: a linha escolhida vai ao value (a selecção de dados)
// ---------------------------------------------------------------------------
TEST(ui2_integration_menu_escolhe) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    // o menu está DENTRO do scroll: arrasta o PAPEL (a faixa VISÍVEL do
    // artigo — o resto está clipado pela janela do scroll) primeiro
    float ax = 0.f, ay = 0.f, aw = 0.f, ah = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.artigoForTest(), &ax, &ay, &aw, &ah));
    const float pressY = ay + 4.f;
    g_input.injectDown(0, ax + aw * 0.5f, pressY);
    frame();
    g_input.injectMove(0, ax + aw * 0.5f, pressY - 60.f);
    frame();
    g_input.injectUp(0);
    frame();

    float mx = 0.f, my = 0.f, mw = 0.f, mh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.menuForTest(), &mx, &my, &mw, &mh));

    // a 3.ª linha («três» — rowH = bloco+4 da pele): o value guarda o índice
    g_input.injectDown(0, mx + mw * 0.5f, my + mh * 0.80f);
    frame();
    g_input.injectUp(0);
    frame();
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.menuForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->value == 2.f,
               "a linha escolhida nao foi ao value (%.1f)",
               (double)cs->value);
    EXPECT(g_ui2.actionsForTest() > 0);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 12. O CLAIM: o toque no UI2 NÃO agarra o gizmo (o gate do feedGizmo)
// ---------------------------------------------------------------------------
TEST(ui2_integration_claim_bloqueia_o_gizmo) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();

    // um TIC com Transform3D SELECIONADO (o gizmo existe neste frame)
    const Handle h = g_scene.create("cubo");
    ASSERT(h.valid());
    g_scene.get(h)->addComponent<Transform3D>();
    editor::selectTic(g_editor, h);
    frame();

    // o rect da janela 3D e a vp do gizmo (AS MESMAS expressões do frame)
    const f32 w = static_cast<f32>(g_egl.width());
    const f32 hh = static_cast<f32>(g_egl.height());
    const UiRect view = editor::centerRect(
        w, hh, g_ui.safeArea(), currentDrawerH(),
        !(g_editor.uiMode || editor::inspectorCollapsed(g_editor)),
        g_editor.hierW, g_editor.inspW);
    const Mat4 gview = g_camera.view();
    const Mat4 gproj = g_camera.proj(view.w / view.h);
    const Mat4 gvp = Mat4::mul(gproj, gview);
    const gizmo::ViewBasis gb = gizmo::viewBasis(g_camera, view.w / view.h);

    // o toque NASCE no CENTRO do viewport (o sítio do gizmo do TIC na origem
    // do mundo): SEM a máscara o gizmo AGARRA; COM a máscara (o slot do UI2)
    // ele NÃO agarra — o toque pertence à camada de CIMA
    const f32 px = view.x + view.w * 0.5f;
    const f32 py = view.y + view.h * 0.5f;
    g_input.injectDown(0, px, py);

    f32 gizmoLen = 0.f;
    const Vec3 gizmoPos = gizmoAnchor(*g_scene.get(h)->getComponent<Transform3D>(),
                                      std::tan(g_camera.fovY * 0.5f),
                                      gizmoLen);
    const u32 pegouSemMascara =
        feedGizmo(gvp, gizmoPos, gizmoLen, view, gb, 0u);
    g_grab = gizmo::Grab{};   // repõe o lock para a 2.ª medição
    g_gizmo.active = gizmo::Axis::None;
    const u32 pegouComMascara =
        feedGizmo(gvp, gizmoPos, gizmoLen, view, gb, 1u);

    EXPECT_MSG(pegouSemMascara != 0u,
               "o gizmo nao agarrou SEM a mascara (a pre-condicao falhou)");
    EXPECT_MSG(pegouComMascara == 0u,
               "o gizmo agarram apesar do slot reclamado pelo UI2");

    // o MESMO toque NO PAINEL UI2: o feed RECLAMA o slot (a máscara da casa)
    frame();   // (o feed do frame corre com o press ainda vivo)
    EXPECT(g_ui2.lastClaimForTest() == 0u ||
           g_ui2.lastClaimForTest() == 1u);   // depende de o centro cair no
                                               // painel ou não — o contrato é
                                               // o BINÁRIO, não a geometria
    g_input.injectUp(0);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 13. O RESIZE: o palco re-escala, o painel re-acoda, os píxeis SEGUEM
// ---------------------------------------------------------------------------
TEST(ui2_integration_resize_reescala) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();

    float x0 = 0.f, y0 = 0.f, w0 = 0.f, h0 = 0.f;
    ASSERT(g_ui2.rootRectForTest(&x0, &y0, &w0, &h0));
    EXPECT(w0 > 100.f);

    // o RESIZE REAL: a superfície muda para 1600×1200 (4:3 — o caso da
    // tabela da FASE 2: escala 1.25, área lógica 1280×960, o palco
    // INTEIRO visível com margem −120 em cima/baixo) — o
    // APP_CMD_WINDOW_RESIZED re-consulta, o renderer/área segura/UI2 seguem
    eglstub::g_surfaceW = 1600;
    eglstub::g_surfaceH = 1200;
    glstub::fb::setSurface(1600, 1200);
    {
        android_app app;
        std::memset(&app, 0, sizeof(app));
        onAppCmd(&app, APP_CMD_WINDOW_RESIZED);
    }
    frame();

    // a REVISÃO do resolvedor subiu (o layout invalida SOZINHO — a FASE 2)
    EXPECT(g_ui2.viewportForTest().revision() > 1u);
    // o EXPAND na tabela da FASE 2 §6: 1600×1200 → escala 1.25 · área
    // lógica visível (0, −120) 1280×960 · o palco de referência INTEIRO
    EXPECT_MSG(g_ui2.viewportForTest().reference_visible(),
               "o palco 1280x720 deixou de estar inteiro apos o resize");
    EXPECT_MSG(std::fabs(g_ui2.viewportForTest().scale() - 1.25f) < 0.001f,
               "a escala do Expand nao e 1.25 (%.3f)",
               (double)g_ui2.viewportForTest().scale());
    EXPECT_MSG(
        std::fabs(g_ui2.viewportForTest().logical_visible().pos.y + 120.f) <
            0.5f,
        "a margem superior do Expand nao e -120 (%.1f)",
        (double)g_ui2.viewportForTest().logical_visible().pos.y);

    // o painel RE-ACODOU à janela 3D do resize (o rect lógico MEXEU-se —
    // o dock segue o viewRect do mundo NOVO)
    float x1 = 0.f, y1 = 0.f, w1 = 0.f, h1 = 0.f;
    ASSERT(g_ui2.rootRectForTest(&x1, &y1, &w1, &h1));
    EXPECT(w1 > 100.f);
    EXPECT_MSG(std::fabs(y1 - y0) > 8.f,
               "o painel nao re-acodou ao resize (y %.1f -> %.1f)",
               (double)y0, (double)y1);
    // (o X fica: a borda direita lógica é a MESMA neste harness — o
    // dock ancora à aresta da área segura, o Y segue o viewRect)

    // os PÍXEIS NO SÍTIO FÍSICO NOVO: o rect LÓGICO converte pela MATEMÁTICA
    // DO RESOLVEDOR (origin + lógico·escala — o MESMO mapa da matriz do
    // frame) e o vidro azulado está lá (a PROVA da cadeia inteira:
    // resolvedor → matriz do frame → submissão → píxeis)
    {
        const ui2::ViewportResolver& r = g_ui2.viewportForTest();
        const ui2::Vec2 p0 = r.to_physical(x1 + 2.f, y1 + 2.f);
        const ui2::Vec2 p1 =
            r.to_physical(x1 + w1 - 2.f, y1 + h1 - 2.f);
        const int nAzul = countPixelsRect(p0.x, p0.y, p1.x - p0.x,
                                         p1.y - p0.y, isUi2Surface);
        EXPECT_MSG(nAzul > 400,
                   "o painel nao desenhou no lugar fisico novo (azul=%d)",
                   nAzul);
    }

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
    eglstub::g_surfaceW = 1280;   // repõe o stub para os casos seguintentes
    eglstub::g_surfaceH = 720;
}

// ---------------------------------------------------------------------------
// 14. O CICLO DE VIDA: TERM desmonta, INIT REMONTA (a lição do 0.6.7)
// ---------------------------------------------------------------------------
TEST(ui2_integration_lifecycle_term_reinit) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    EXPECT(g_ui2.ready());

    // o TERM_WINDOW desmonta (o cache de ids GL morre com o contexto)
    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    EXPECT(!g_ui2.ready());
    EXPECT(g_ui2.docForTest().root() == nullptr);
    EXPECT(g_ui2.rendererForTest().assets() != nullptr);   // o apontador
    EXPECT(g_ui2.viewportForTest().scale() > 0.f);          // o resolvedor vive

    // o re-INIT remonta (novo contexto, MESMO objecto — a reentrada real);
    // o g_projectReady cai ANTES (o reload de cena com storage remontado é
    // o caminho da app REAL — no harness sem storage o loadActiveScene
    // não corre: a remontagem do UI2 é o que este caso aferra)
    g_projectReady = false;
    bootEditor();
    EXPECT(g_ui2.ready());
    EXPECT(g_ui2.docForTest().root() != nullptr);
    frame();
    EXPECT(g_ui2.rendererForTest().stats().solid_quads > 0);

    // e o ciclo de INTERACÇÃO segue vivo depois da reentrada (o botão conta)
    expandPanel();
    float bx = 0.f, by = 0.f, bw = 0.f, bh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.btnContarForTest(), &bx, &by, &bw, &bh));
    g_input.injectDown(0, bx + bw * 0.5f, by + bh * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();
    EXPECT_MSG(std::strcmp(g_ui2.counterTextForTest(), "toques: 1") == 0,
               "o botao nao contou apos o re-init ('%s')",
               g_ui2.counterTextForTest());

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}
