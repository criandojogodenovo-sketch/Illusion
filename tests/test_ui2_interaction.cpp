// tests/test_ui2_interaction.cpp — ILLUSION UI 2.0 (FASE 7 — Interacção,
// Input Routing & Component Behaviour): os testes DETERMINÍSTICOS dos
// comportamentos corrigidos/afervados pela auditoria da FASE 7, pelo MESMO
// caminho REAL da FASE 6 (#include platform/main.cpp — o frame() REAL, o
// InputState REAL injectado, o feed/draw do hospedeiro REAL).
//
// O QUE SE AFERVA (a lista da auditoria F7 — cada defeito comprovado ganhou
// o seu pin; os comportamentos EXISTENTES corretos ganham o de regressão):
//  · O CLAIM PERSISTE DURANTE O ARRASTO (§D2): o feedTouchControls da casa
//    reclama ownsSlot TODOS os frames — o UI2 nascia só no press e o
//    updateCameraOrbit contava o dedo do UI2 como LIVRE no meio do arrasto
//    (o PINCH disparava: câmara a zoomar com o slider na mão);
//  · O JOYSTICK DO COMPOSTO SEGUE O DEDO (§D1): a pele da F5 desenhava o
//    knob_x/knob_y, o feed NUNCA o escrevia (o relatório da F6 dizia
//    «segue», o código não fazia);
//  · O FOCO DO TEXTINPUT NO 1.º TOQUE (§D3): o estado Active chegava uma
//    interacção tarde (a pintura lia o focused_ ANTES de o switch o
//    conceder);
//  · O GESTO NO ESPAÇO LOCAL DO ALVO (§D4): slider/joystick/scroll/menu em
//    coordenadas LOCAIS pelo picking da F3 — correctos sob rotação/escala
//    (antes: rect do documento, quebrado com transformação montada);
//  · O MENU SÓ DISPARA EM LINHA REAL (§D5): o release no vazio do rect não
//    conta como escolha (o endurecimento semântico);
//  · O CLIP DO SCROLL NO HIT-TEST (§D6): um filho clipado FORA da janela do
//    scroll já não recebe toques numa área onde está INVISÍVEL;
//  · o press fora + arrasto por cima do painel NÃO reclama (a regra do
//    nascimento da casa — o mesmo contrato do TouchControls);
//  · o release FORA do alvo não dispara (o gesto escapou);
//  · o gesto morto sem release (PAUSE/TERM a meio) solta SEM disparar;
//  · DOIS gestos simultâneos por slots distintos no MESMO frame;
//  · a interacção INDEPENDENTE DA RESOLUÇÃO: a mesma fracção lógica dá o
//    mesmo valor a 1280×720 e a 1600×1200 (o palco lógico da FASE 2).
#include "TestFramework.h"

#include <GLES3/gl3.h>   // stub do hospedeiro (glstub::fb)
#include <EGL/egl.h>     // stub (1280×720; mutável p/ o resize)

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <jni.h>   // FAKE controlável (tests/stub é o primeiro include dir)

#include "FakeStorage.h"

// ponte Java (o papel do "stub Java" — o padrão do test_wiring087)
extern "C" void Java_vv_goni_VvActivity_nativeRegisterActivity(
        JNIEnv*, jclass, jobject activity, jstring origin);

// ---- O CAMINHO REAL DO DEVICE (namespace anónimo = mesmo TU) ---------------
#define android_main android_main_nao_ligado_ui2f7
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
        g_jni.env, kFakeCls, kFakeActivity, g_jni.newString("test-ui2f7"));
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

// o reset entre casos (o MESMO resetUi2Test da FASE 6 — o estado partilhado
// do main.cpp + o hospedeiro do UI2 renascem limpos a cada caso)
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

// o rect LÓGICO + o rect FÍSICO da JANELA 3D corrente (AS MESMAS expressões
// do frame — o sítio onde o orbit nasce LIVRE)
UiRect viewRectCorrente() {
    const f32 w = static_cast<f32>(g_egl.width());
    const f32 h = static_cast<f32>(g_egl.height());
    return editor::centerRect(
        w, h, g_ui.safeArea(), currentDrawerH(),
        !(g_editor.uiMode || editor::inspectorCollapsed(g_editor)),
        g_editor.hierW, g_editor.inspW);
}

// o gravador do IME (o MESMO padrão do caso 10 da F6)
struct ImeRec {
    bool mostrar = false;
    bool esconder = false;
};

} // namespace

// ---------------------------------------------------------------------------
// 1. O CLAIM PERSISTE NO ARRASTO (§D2): o slot reclamado NASCE no press e
//    PERMANECE em todos os frames do gesto — o MESMO contrato do
//    feedTouchControls (ownsSlot ⇒ reclama); ao largar, solta
// ---------------------------------------------------------------------------
TEST(ui2_f7_mascara_persiste_no_arrasto) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));

    g_input.injectDown(0, sx + sw * 0.10f, sy + sh * 0.5f);
    frame();
    EXPECT_MSG(g_ui2.lastClaimForTest() == 1u,
               "o press nao reclamou o slot (claim=%u)",
               g_ui2.lastClaimForTest());

    // TRÊS frames de arrasto: o claim TEM de estar em TODOS (o defeito §D2:
    // nascia só no press — o orbit via o dedo do UI2 como LIVRE)
    for (int i = 1; i <= 3; ++i) {
        g_input.injectMove(0, sx + sw * (0.10f + 0.20f * i), sy + sh * 0.5f);
        frame();
        EXPECT_MSG(g_ui2.lastClaimForTest() == 1u,
                   "o claim caiu no arrasto (frame %d, claim=%u)", i,
                   g_ui2.lastClaimForTest());
    }

    g_input.injectUp(0);
    frame();
    EXPECT_MSG(g_ui2.lastClaimForTest() == 0u,
               "o largado nao soltou o slot (claim=%u)",
               g_ui2.lastClaimForTest());

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 2. O ARRASTO DO UI2 NÃO PINCHA A CÂMARA (§D2 ao vivo): um dedo LIVRE
//    orbita o viewport; o SEGUNDO pega no slider — a distância/target da
//    câmara NÃO MUDAM (sem a cura o PINCH contava o dedo do UI2 como
//    livre e zoomava/arrastava a câmara por baixo)
// ---------------------------------------------------------------------------
TEST(ui2_f7_arrasto_ui2_nao_pincha_a_camara) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    const UiRect view = viewRectCorrente();
    // o dedo 0 LIVRE no CENTRO da janela 3D (o orbit nasce AQUI)
    g_input.injectDown(0, view.x + view.w * 0.5f, view.y + view.h * 0.5f);
    frame();
    g_input.injectMove(0, view.x + view.w * 0.5f - 40.f,
                       view.y + view.h * 0.5f);
    frame();   // o orbit VIVE (o yaw mexeu — a pre-condição)
    const f32 yawAposOrbit = g_camera.yaw;
    EXPECT_MSG(std::fabs(yawAposOrbit - 0.60f) > 0.01f,
               "a pre-condicao falhou: o orbit nao ligou (yaw=%.3f)",
               (double)g_camera.yaw);

    // o dedo 1 pega no SLIDER (o gesto do UI2 ao lado do orbit)
    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
    const f32 dist0 = g_camera.dist;
    const Vec3 alvo0 = g_camera.target;
    g_input.injectDown(1, sx + sw * 0.20f, sy + sh * 0.5f);
    frame();
    // o arrasto do slider MEXE o dedo 1 — o PINCH (se visse os 2 dedos
    // livres) zoomaria pela distância entre eles
    g_input.injectMove(1, sx + sw * 0.75f, sy + sh * 0.5f + 60.f);
    frame();
    g_input.injectMove(1, sx + sw * 0.90f, sy + sh * 0.5f - 80.f);
    frame();

    EXPECT_MSG(std::fabs(g_camera.dist - dist0) < 0.001f,
               "a camara pinchou durante o arrasto do UI2 (dist %.3f -> "
               "%.3f)", (double)dist0, (double)g_camera.dist);
    EXPECT_MSG(std::fabs(g_camera.target.x - alvo0.x) < 0.001f &&
                   std::fabs(g_camera.target.y - alvo0.y) < 0.001f &&
                   std::fabs(g_camera.target.z - alvo0.z) < 0.001f,
               "a camara pansiu durante o arrasto do UI2 (target "
               "(%.3f,%.3f,%.3f) -> (%.3f,%.3f,%.3f))",
               (double)alvo0.x, (double)alvo0.y, (double)alvo0.z,
               (double)g_camera.target.x, (double)g_camera.target.y,
               (double)g_camera.target.z);
    // o slot 1 seguiu RECLAMADO durante todo o arrasto (o contrato §D2)
    EXPECT(g_ui2.lastClaimForTest() == 2u);

    // e o SLIDER respondeu ao dedo 1 (o gesto REAL por baixo da prova)
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.sliderForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->value > 0.7f, "o slider nao arrastou (value=%.3f)",
               (double)cs->value);

    g_input.injectUp(0);
    g_input.injectUp(1);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 3. O JOYSTICK DO COMPOSTO SEGUE O DEDO (§D1): o press na zona do
//    joystick do TouchControls arma o knob AO PRESS, o arrasto segue e o
//    largar MOLA — e a zona NÃO dispara acção de botão
// ---------------------------------------------------------------------------
TEST(ui2_f7_touchcontrols_joystick_segue) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float cx = 0.f, cy = 0.f, cw = 0.f, ch = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.controlosForTest(), &cx, &cy, &cw, &ch));
    // a zona do joystick do composto (a MESMA geometria da pele): centro a
    // 22%×50%, joyR = 0.45·h (o alcance do knob é joyR − 22)
    const float jcx = cx + cw * 0.22f;
    const float jcy = cy + ch * 0.5f;
    // o alcance do knob do composto: joyR (0.45·h) − 22 (o knob 44/2)

    const u64 acoes0 = g_ui2.actionsForTest();

    // o press +15 px à direita do centro: o knob SEGUE JÁ (§D1 — antes
    // ficava MORTO ao centro até ao 1.º move... que nunca chegava a vir)
    g_input.injectDown(0, jcx + 15.f, jcy);
    frame();
    const ui2::ComponentStyle* cs =
        g_ui2.styleForTest(g_ui2.controlosForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->knob_x > 0.55f && cs->knob_x < 0.80f,
               "o knob do composto nao seguiu no press (knob_x=%.3f)",
               (double)cs->knob_x);
    EXPECT_MSG(std::fabs(cs->knob_y) < 0.01f,
               "o knob do composto desceu sem motivo (knob_y=%.3f)",
               (double)cs->knob_y);

    // o ARRASTO: +21 px do centro (o clamp do alcance interior)
    g_input.injectMove(0, jcx + 21.f, jcy - 4.f);
    frame();
    cs = g_ui2.styleForTest(g_ui2.controlosForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->knob_x > 0.85f && cs->knob_x < 1.01f,
               "o knob do composto nao seguiu o arrasto (knob_x=%.3f)",
               (double)cs->knob_x);

    // o LARGAR: a MOLA volta ao centro
    g_input.injectUp(0);
    frame();
    cs = g_ui2.styleForTest(g_ui2.controlosForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->knob_x == 0.f && cs->knob_y == 0.f,
               "a mola do composto nao voltou (%.3f, %.3f)",
               (double)cs->knob_x, (double)cs->knob_y);

    // a zona do joystick NÃO dispara acção (o release na zona própria:
    // nenhum botão de acção conta)
    EXPECT_MSG(g_ui2.actionsForTest() == acoes0,
               "a zona do joystick disparou uma accao fantasma (%llu -> "
               "%llu)", (unsigned long long)acoes0,
               (unsigned long long)g_ui2.actionsForTest());

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 4. O JOYSTICK STANDALONE SEGUE JÁ NO PRESS (o knob não espera o 1.º move)
// ---------------------------------------------------------------------------
TEST(ui2_f7_joystick_knob_no_press) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float jx = 0.f, jy = 0.f, jw = 0.f, jh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.joystickForTest(), &jx, &jy, &jw, &jh));
    const float jc = jx + jw * 0.5f;
    const float cy = jy + jh * 0.5f;
    const float alcance = jw * 0.5f - 22.f;   // 100/2 − 22 = 28

    g_input.injectDown(0, jc + alcance * 0.5f, cy);
    frame();
    const ui2::ComponentStyle* cs =
        g_ui2.styleForTest(g_ui2.joystickForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(std::fabs(cs->knob_x - 0.5f) < 0.02f,
               "o knob nao seguiu no press (knob_x=%.3f)",
               (double)cs->knob_x);

    g_input.injectUp(0);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 5. O FOCO DO TEXTINPUT CHEGA NO 1.º TOQUE (§D3): o release que CONCEDE o
//    foco já pinta o campo ACTIVE (antes o realce só aparecia na 2.ª
//    interacção) e o IME é pedido NO MESMO gesto
// ---------------------------------------------------------------------------
TEST(ui2_f7_textinput_foco_no_primeiro_toque) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    ImeRec imeRec;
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

    g_input.injectDown(0, fx + fw * 0.5f, fy + fh * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();

    EXPECT(g_ui2.focusedForTest() == g_ui2.campoForTest());
    EXPECT(imeRec.mostrar);
    const ui2::PaintStyle* p = g_ui2.paintForTest(g_ui2.campoForTest());
    ASSERT(p != nullptr);
    EXPECT_MSG(p->state == ui2::VisualState::Active,
               "o foco nao acendeu no 1.o toque (state=%d)",
               static_cast<int>(p->state));

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 6. O TEXTINPUT PERDE O FOCO QUANDO O RELEASE CAI FORA (§D3): press no
//    campo, release LONGE — o blur + o IME esconde-se
// ---------------------------------------------------------------------------
TEST(ui2_f7_textinput_blur_ao_largar_fora) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    ImeRec imeRec;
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

    // foca…
    g_input.injectDown(0, fx + fw * 0.5f, fy + fh * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();
    ASSERT(g_ui2.focusedForTest() == g_ui2.campoForTest());

    // …e larga FORA (o centro do ecrã: nada do UI2 por lá)
    g_input.injectDown(0, fx + fw * 0.5f, fy + fh * 0.5f);
    frame();
    g_input.injectMove(0, 640.f, 300.f);
    g_input.injectUp(0);
    frame();

    EXPECT_MSG(g_ui2.focusedForTest().value() == 0u,
               "o campo nao perdeu o foco ao largar fora");
    EXPECT(imeRec.esconder);
    const ui2::PaintStyle* p = g_ui2.paintForTest(g_ui2.campoForTest());
    ASSERT(p != nullptr);
    EXPECT(p->state == ui2::VisualState::Normal);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 7. O GESTO NO ESPAÇO LOCAL DO ALVO (§D4): o slider RODADO 90° — o arrasto
//    VERTICAL no documento é o HORIZONTAL do conteúdo (a fracção vive no
//    espaço do componente pelo picking da F3; antes: rect do documento,
//    quebrado sob transformação)
// ---------------------------------------------------------------------------
TEST(ui2_f7_slider_transformado_segue_o_espaco_local) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
    const float centroX = sx + sw * 0.5f;
    const float centroY = sy + sh * 0.5f;

    // RODA 90° em volta do centro (a F3: graus positivos = HORÁRIA no ecrã
    // — o eixo x do conteúdo aponta para y do documento)
    ui2::TransformStyle tr;   // identidade por defeito
    tr.rotation_deg = 90.f;
    tr.pivot = {0.5f, 0.5f};
    g_ui2.setTransformForTest(g_ui2.sliderForTest(), tr);
    frame();

    // o press no CENTRO do slider rodado e o ARRASTO VERTICAL (+50 em y
    // doc): no espaço LOCAL é +50 em x do conteúdo ⇒ a fracção anda até
    // ~centro + 50 do trilho
    g_input.injectDown(0, centroX, centroY);
    frame();
    g_input.injectMove(0, centroX, centroY + 50.f);
    frame();

    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.sliderForTest());
    ASSERT(cs != nullptr);
    const float esperado = (sw * 0.5f + 50.f) / sw;
    EXPECT_MSG(cs->value > esperado - 0.03f && cs->value < esperado + 0.03f,
               "o slider rodado nao seguiu o espaco local (value=%.3f, "
               "esperado~%.3f)", (double)cs->value, (double)esperado);

    // o arrasto em y-DOC (que é o x-LOCAL) é o ÚNICO que mexeu: um move
    // PURO em x-doc (y preso) NÃO muda a fracção local (o eixo cruzado)
    const float valorApos = cs->value;
    g_input.injectMove(0, centroX + 40.f, centroY + 50.f);
    frame();
    cs = g_ui2.styleForTest(g_ui2.sliderForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(std::fabs(cs->value - valorApos) < 0.02f,
               "o eixo cruzado mexeu o valor (value %.3f -> %.3f)",
               (double)valorApos, (double)cs->value);

    g_input.injectUp(0);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 8. A INTERACÇÃO INDEPENDENTE DA RESOLUÇÃO: a mesma FRACÇÃO lógica do
//    trilho dá o MESMO valor a 1280×720 e a 1600×1200 (o palco lógico da
//    FASE 2 — o feed converte físico→lógico pelo resolvedor de sempre)
// ---------------------------------------------------------------------------
TEST(ui2_f7_interaccao_independente_da_resolucao) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    // A MESMA fracção (0.25 → 0.75) a 1280×720
    float v720 = 0.f;
    {
        float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
        ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
        g_input.injectDown(0, sx + sw * 0.25f, sy + sh * 0.5f);
        frame();
        g_input.injectMove(0, sx + sw * 0.75f, sy + sh * 0.5f);
        frame();
        const ui2::ComponentStyle* cs =
            g_ui2.styleForTest(g_ui2.sliderForTest());
        ASSERT(cs != nullptr);
        v720 = cs->value;
    }
    g_input.injectUp(0);
    frame();

    // o RESIZE REAL para 1600×1200 (a tabela da FASE 2: escala 1.25, a
    // área lógica (0,−120) 1280×960) e a MESMA fracção em coords FÍSICAS
    // NOVAS (o resolvedor converte: físico = origem + lógico·escala)
    eglstub::g_surfaceW = 1600;
    eglstub::g_surfaceH = 1200;
    glstub::fb::setSurface(1600, 1200);
    {
        android_app app;
        std::memset(&app, 0, sizeof(app));
        onAppCmd(&app, APP_CMD_WINDOW_RESIZED);
    }
    frame();
    EXPECT_MSG(std::fabs(g_ui2.viewportForTest().scale() - 1.25f) < 0.001f,
               "a pre-condicao falhou: escala %.3f",
               (double)g_ui2.viewportForTest().scale());

    float v1200 = 0.f;
    {
        float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
        ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
        // AS MESMAS fracções lógicas agora em coords FÍSICAS NOVAS (o inject
        // é físico; o feed converte físico→lógico pelo resolvedor — a
        // MATEMÁTICA do Expand da FASE 2 é a fonte única)
        const ui2::ViewportResolver& r = g_ui2.viewportForTest();
        const ui2::Vec2 p0 = r.to_physical(sx + sw * 0.25f, sy + sh * 0.5f);
        const ui2::Vec2 p1 = r.to_physical(sx + sw * 0.75f, sy + sh * 0.5f);
        g_input.injectDown(0, p0.x, p0.y);
        frame();
        g_input.injectMove(0, p1.x, p1.y);
        frame();
        const ui2::ComponentStyle* cs =
            g_ui2.styleForTest(g_ui2.sliderForTest());
        ASSERT(cs != nullptr);
        v1200 = cs->value;
    }
    g_input.injectUp(0);
    frame();

    EXPECT_MSG(std::fabs(v720 - v1200) < 0.01f,
               "o mesmo gesto logico deu valores diferentes por resolucao "
               "(720p=%.3f, 1200p=%.3f)", (double)v720, (double)v1200);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
    eglstub::g_surfaceW = 1280;   // repõe o stub para os casos seguintes
    eglstub::g_surfaceH = 720;
}

// ---------------------------------------------------------------------------
// 9. O CLIP DO SCROLL NO HIT-TEST (§D6): o filho clipado FORA da janela do
//    scroll NÃO recebe toques (a pressão no sítio INVISÍVEL do menu não
//    dispara a acção fantasma — o toque segue o que se VÊ)
// ---------------------------------------------------------------------------
TEST(ui2_f7_scroll_clip_bloqueia_o_filho_invisivel) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    // arrasta o scroll 60 px (o MESMO gesto do caso 7 da F6) — o conteúdo
    // SOBE: o menu passa a estar MAIORITARIAMENTE acima da janela (clipado)
    float ax = 0.f, ay = 0.f, aw = 0.f, ah = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.artigoForTest(), &ax, &ay, &aw, &ah));
    const float pressY = ay + 4.f;
    g_input.injectDown(0, ax + aw * 0.5f, pressY);
    frame();
    g_input.injectMove(0, ax + aw * 0.5f, pressY - 60.f);
    frame();
    g_input.injectUp(0);
    frame();

    // o rect do menu DEPOIS do pan (o topo sobe para FORA da janela)
    float mx = 0.f, my = 0.f, mw = 0.f, mh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.menuForTest(), &mx, &my, &mw, &mh));
    float scx = 0.f, scy = 0.f, scw = 0.f, sch = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.scrollForTest(), &scx, &scy, &scw, &sch));
    const float centroMenuY = my + mh * 0.5f;
    // a PRE-CONDICAO do caso: o CENTRO do menu está FORA da janela do
    // scroll (clipado — não se VÊ)
    EXPECT_MSG(centroMenuY < scy || centroMenuY > scy + sch,
               "a pre-condicao falhou: o centro do menu ainda esta visivel "
               "(centro=%.1f, janela=[%.1f,%.1f])",
               (double)centroMenuY, (double)scy, (double)(scy + sch));

    // o toque NO CENTRO do menu invisível: NÃO é hit do menu (o clip
    // bloqueia os filhos fora da janela) — nada dispara no release
    const u64 acoes0 = g_ui2.actionsForTest();
    g_input.injectDown(0, mx + mw * 0.5f, centroMenuY);
    frame();
    g_input.injectUp(0);
    frame();
    EXPECT_MSG(g_ui2.actionsForTest() == acoes0,
               "o filho clipado disparou uma accao fantasma (%llu -> %llu)",
               (unsigned long long)acoes0,
               (unsigned long long)g_ui2.actionsForTest());
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.menuForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->value == 0.f,
               "o filho clipado mudou o value do menu (%.1f)",
               (double)cs->value);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 10. O GESTO MORTO SEM RELEASE (PAUSE/TERM a meio): o input some sem
//     release — o rasto solta SEM disparar, o knob MOLA e a pintura Normal
// ---------------------------------------------------------------------------
TEST(ui2_f7_gesto_cancelado_sem_release) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float jx = 0.f, jy = 0.f, jw = 0.f, jh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.joystickForTest(), &jx, &jy, &jw, &jh));
    const float jc = jx + jw * 0.5f;
    const float cy = jy + jh * 0.5f;

    const u64 acoes0 = g_ui2.actionsForTest();
    g_input.injectDown(0, jc + 24.f, cy + 8.f);
    frame();
    const ui2::ComponentStyle* cs =
        g_ui2.styleForTest(g_ui2.joystickForTest());
    ASSERT(cs != nullptr);
    EXPECT(cs->knob_x > 0.5f);   // o gesto VIVO (a pre-condição)

    // o input MORRE sem release (o resetAll do PAUSE/LOST_FOCUS da casa)
    g_input.resetAll();
    frame();

    cs = g_ui2.styleForTest(g_ui2.joystickForTest());
    ASSERT(cs != nullptr);
    EXPECT_MSG(cs->knob_x == 0.f && cs->knob_y == 0.f,
               "o gesto morto nao soltou o knob (%.3f, %.3f)",
               (double)cs->knob_x, (double)cs->knob_y);
    const ui2::PaintStyle* p = g_ui2.paintForTest(g_ui2.joystickForTest());
    ASSERT(p != nullptr);
    EXPECT(p->state == ui2::VisualState::Normal);
    EXPECT_MSG(g_ui2.actionsForTest() == acoes0,
               "o gesto morto disparou uma accao (%llu -> %llu)",
               (unsigned long long)acoes0,
               (unsigned long long)g_ui2.actionsForTest());
    EXPECT_MSG(g_ui2.lastClaimForTest() == 0u,
               "o gesto morto nao largou o claim (claim=%u)",
               g_ui2.lastClaimForTest());

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 11. DOIS GESTOS SIMULTÂNEOS (slots distintos no MESMO frame): o slider
//     com o dedo 0 e o joystick com o dedo 1 — ambos respondem e o claim
//     leva os DOIS bits
// ---------------------------------------------------------------------------
TEST(ui2_f7_dois_gestos_simultaneos) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
    float jx = 0.f, jy = 0.f, jw = 0.f, jh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.joystickForTest(), &jx, &jy, &jw, &jh));
    const float jc = jx + jw * 0.5f;
    const float cy = jy + jh * 0.5f;

    g_input.injectDown(0, sx + sw * 0.20f, sy + sh * 0.5f);
    g_input.injectDown(1, jc + 20.f, cy);
    frame();
    EXPECT_MSG(g_ui2.lastClaimForTest() == 3u,
               "os 2 press nao reclamaram os 2 slots (claim=%u)",
               g_ui2.lastClaimForTest());

    // os DOIS arrastos no MESMO frame
    g_input.injectMove(0, sx + sw * 0.70f, sy + sh * 0.5f);
    g_input.injectMove(1, jc - 22.f, cy + 6.f);
    frame();
    EXPECT_MSG(g_ui2.lastClaimForTest() == 3u,
               "os 2 arrastos nao seguraram os 2 slots (claim=%u)",
               g_ui2.lastClaimForTest());

    const ui2::ComponentStyle* csl =
        g_ui2.styleForTest(g_ui2.sliderForTest());
    ASSERT(csl != nullptr);
    EXPECT_MSG(csl->value > 0.6f, "o slider nao arrastou (value=%.3f)",
               (double)csl->value);
    const ui2::ComponentStyle* csj =
        g_ui2.styleForTest(g_ui2.joystickForTest());
    ASSERT(csj != nullptr);
    EXPECT_MSG(csj->knob_x < -0.6f && csj->knob_y > 0.1f,
               "o joystick nao seguiu com 2 dedos (%.3f, %.3f)",
               (double)csj->knob_x, (double)csj->knob_y);

    g_input.injectUp(0);
    g_input.injectUp(1);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 12. O NASCE FORA NÃO RECLAMA (a regra da casa): o press fora do painel
//     arrasta POR CIMA dele — o slot NUNCA é do UI2 (o mesmo contrato do
//     nascimento do TouchControls)
// ---------------------------------------------------------------------------
TEST(ui2_f7_fora_do_painel_nao_reclama) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float rx = 0.f, ry = 0.f, rw = 0.f, rh = 0.f;
    ASSERT(g_ui2.rootRectForTest(&rx, &ry, &rw, &rh));

    // nasce no canto SUP.-ESQ. do ecrã (longe do painel, acodado ao
    // inf.-dir.) e atravessa ATÉ DENTRO do painel
    g_input.injectDown(0, 60.f, 60.f);
    frame();
    EXPECT_MSG(g_ui2.lastClaimForTest() == 0u,
               "o press fora reclamou o slot (claim=%u)",
               g_ui2.lastClaimForTest());
    g_input.injectMove(0, rx + rw * 0.5f, ry + rh * 0.5f);
    frame();
    EXPECT_MSG(g_ui2.lastClaimForTest() == 0u,
               "o arrasto por cima do painel reclamou o slot (claim=%u)",
               g_ui2.lastClaimForTest());
    g_input.injectUp(0);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 13. O RELEASE FORA DO ALVO NÃO DISPARA (o gesto escapou): press no botão,
//     release LONGE — nada conta, o estado volta ao Normal
// ---------------------------------------------------------------------------
TEST(ui2_f7_release_fora_nao_dispara) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float bx = 0.f, by = 0.f, bw = 0.f, bh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.btnContarForTest(), &bx, &by, &bw, &bh));

    const u64 acoes0 = g_ui2.actionsForTest();
    g_input.injectDown(0, bx + bw * 0.5f, by + bh * 0.5f);
    frame();
    g_input.injectMove(0, 640.f, 300.f);   // escorrega para LONGE
    g_input.injectUp(0);
    frame();

    EXPECT_MSG(g_ui2.actionsForTest() == acoes0,
               "o release fora disparou o botao (%llu -> %llu)",
               (unsigned long long)acoes0,
               (unsigned long long)g_ui2.actionsForTest());
    EXPECT_MSG(std::strcmp(g_ui2.counterTextForTest(), "toques: 0") == 0,
               "o rotulo contou um toque fantasma ('%s')",
               g_ui2.counterTextForTest());
    const ui2::PaintStyle* p =
        g_ui2.paintForTest(g_ui2.btnContarForTest());
    ASSERT(p != nullptr);
    EXPECT(p->state == ui2::VisualState::Normal);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 14. O DESEMPENHO do caminho de INPUT (a medição da casa — a MÉDIA de
//     muitas passagens, chrono steady_clock, o número impresso vai ao
//     relatório): o feed parado (o atalho da F2), o feed com UM gesto em
//     move (o caminho novo: o espaço LOCAL por move) e com DOIS gestos
//     simultâneos
// ---------------------------------------------------------------------------
TEST(ui2_f7_desempenho_do_feed) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();

    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
    float jx = 0.f, jy = 0.f, jw = 0.f, jh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.joystickForTest(), &jx, &jy, &jw, &jh));
    const float jc = jx + jw * 0.5f;
    const float cy = jy + jh * 0.5f;

    // o FEED PARADO (o atalho da F2 — nada sujo, zero toques)
    g_input.resetAll();
    const int N = 2000;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i) {
        (void)g_ui2.feed(g_input);
    }
    auto t1 = std::chrono::steady_clock::now();
    const double usParado =
        std::chrono::duration<double, std::micro>(t1 - t0).count() / N;
    std::printf("  [perf] feed parado: %.2f us/frame\n", usParado);

    // o FEED com UM gesto em MOVE (o caminho da F7: a conversão ao espaço
    // LOCAL do alvo por move + o claim persistente)
    g_input.resetAll();
    g_input.injectDown(0, sx + sw * 0.20f, sy + sh * 0.5f);
    (void)g_ui2.feed(g_input);
    auto t2 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i) {
        g_input.injectMove(0, sx + sw * (0.2f + 0.5f * (i % 100) / 100.0f),
                           sy + sh * 0.5f);
        (void)g_ui2.feed(g_input);
    }
    auto t3 = std::chrono::steady_clock::now();
    const double usUm =
        std::chrono::duration<double, std::micro>(t3 - t2).count() / N;
    std::printf("  [perf] feed 1 gesto em move: %.2f us/frame\n", usUm);
    g_input.injectUp(0);
    (void)g_ui2.feed(g_input);

    // o FEED com DOIS gestos em move (slider + joystick simultâneos)
    g_input.resetAll();
    g_input.injectDown(0, sx + sw * 0.20f, sy + sh * 0.5f);
    g_input.injectDown(1, jc, cy);
    (void)g_ui2.feed(g_input);
    auto t4 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i) {
        g_input.injectMove(0, sx + sw * (0.2f + 0.5f * (i % 100) / 100.0f),
                           sy + sh * 0.5f);
        g_input.injectMove(1, jc + 20.f * ((i % 60) - 30) / 30.0f, cy);
        (void)g_ui2.feed(g_input);
    }
    auto t5 = std::chrono::steady_clock::now();
    const double usDois =
        std::chrono::duration<double, std::micro>(t5 - t4).count() / N;
    std::printf("  [perf] feed 2 gestos em move: %.2f us/frame\n", usDois);
    g_input.injectUp(0);
    g_input.injectUp(1);
    (void)g_ui2.feed(g_input);

    // a ORDEM DE GRANDEZA honesta (µs, não ms — o orçamento de 60 fps é
    // 16667 µs; os tetos FOLGADOS valem para a build plain -O1 E para a
    // instrumentada ASan/UBSan — que infla ~10×, como as FASES 4/5/6
    // documentaram; o NÚMERO para o relatório é o da build plain acima)
    EXPECT(usParado < 60.0);
    EXPECT(usUm < 100.0);
    EXPECT(usDois < 150.0);
    EXPECT(usParado > 0.0);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}
