// tests/test_ui2_inspector.cpp — ILLUSION UI 2.0 (FASE 7-complemento — o
// INSPECTOR): os testes DETERMINÍSTICOS da inspecção e edição REAL.
//
// DUAS ALTURAS (o padrão da casa):
//  · O MODELO PURO (a primeira metade): o UIInspector sozinho com o
//    documento/motores/tabelas próprios — a leitura vai às TABELAS REAIS
//    (F1 árvore, F2 layout, F3 transform, F4 pintura, F5 componentes), a
//    escrita pelos CAMINHOS SEGUROS (set_transform que INVALIDA, set_style,
//    set_paint, style_of) — os números EXACTOS à mão;
//  · O CAMINHO REAL (a segunda metade): o #include platform/main.cpp do
//    padrão wiring087 — o painel no hospedeiro REAL (a selecção pelo press
//    no viewport, o commit pelo Enter do IME, o refresh sincronizado, os
//    casos inválidos e as regressões de interacção com o modo ligado).
//
// O QUE SE AFERVA (a lista exigida pela ordem do complemento):
//  · a SELECÇÃO e a INSPECÇÃO (o elemento real: nome/tipo/rect/transform/
//    propriedades por tipo — SEM campos falsos: o Slider NÃO tem «texto»);
//  · a EDIÇÃO de transformações (pos/rot/escala — a matriz REAL, o cache e
//    a INVALIDAÇÃO da F3: needs_update sobe, update limpa, o QUAD sai);
//  · a EDIÇÃO das propriedades suportadas (texto/valor/alfa/raio/visivel/
//    largura só-Fixed — cada uma na tabela REAL);
//  · a SINCRONIA (selecção ↔ painel ↔ estado: o painel mostra o elemento
//    seleccionado, o gesto vivo refresca o campo, o remoído auto-limpa);
//  · os CASOS INVÁLIDOS (UID desconhecido, NaN, chaves Info/desconhecidas,
//    lixo no parse — o estado fica INTEIRO);
//  · a REGRESSÃO (o modo LIGADO não estraga o caminho F6/F7: o claim
//    persiste, o painel não rouba o arrasto, o modo desligado segue
//    EXACTO — os 28 casos antigos das F6/F7 seguem verdes sem mexer).
#include "TestFramework.h"

#include <GLES3/gl3.h>   // stub do hospedeiro (glstub::fb)
#include <EGL/egl.h>     // stub (1280×720; mutável p/ o resize)

#include <cmath>
#include <cstdio>
#include <cstring>

#include <jni.h>   // FAKE controlável (tests/stub é o primeiro include dir)

#include "FakeStorage.h"

// ponte Java (o papel do "stub Java" — o padrão do test_wiring087)
extern "C" void Java_vv_goni_VvActivity_nativeRegisterActivity(
        JNIEnv*, jclass, jobject activity, jstring origin);

// ---- O CAMINHO REAL DO DEVICE (namespace anónimo = mesmo TU) ---------------
#define android_main android_main_nao_ligado_ui2insp
#include "platform/main.cpp"
#undef android_main

using namespace vv;

// ===========================================================================
// PARTE I — O MODELO PURO (o UIInspector sozinho com os motores de sempre)
// ===========================================================================
namespace {

jobject kFakeActivity = reinterpret_cast<jobject>(static_cast<intptr_t>(0xD11));
jclass  kFakeCls      = reinterpret_cast<jclass>(static_cast<intptr_t>(0xD12));

void javaRegistersGranted() {
    g_jni.reset();
    while (vv::storage::pollResult()) {
    }
    Java_vv_goni_VvActivity_nativeRegisterActivity(
        g_jni.env, kFakeCls, kFakeActivity, g_jni.newString("test-ui2insp"));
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

// liga o modo INSP (press+release no botão REAL do painel)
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

// toca (press+release) num componente pelo rect REAL
void toca(ui2::UID id) {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rectForTest(id, &x, &y, &w, &h));
    g_input.injectDown(0, x + w * 0.5f, y + h * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();
}

// foca um CAMPO do painel (press+release no TextInput do campo)
void focaCampo(ui2::UID campo) {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    ASSERT(g_ui2.rectForTest(campo, &x, &y, &w, &h));
    g_input.injectDown(0, x + w * 0.5f, y + h * 0.5f);
    frame();
    g_input.injectUp(0);
    frame();
}

} // namespace

// ---------------------------------------------------------------------------
// PARTE I — o modelo puro: o cenário próprio (a lição ODR da F4)
// ---------------------------------------------------------------------------
namespace {

struct CenarioInsp {
    ui2::UIDocument doc{"teste-insp"};
    ui2::UILayoutEngine layout;
    ui2::UITransformEngine trans;
    ui2::UIComponentStyles comps;
    ui2::UIRenderer rend;
    ui2::UIInspector insp;

    CenarioInsp() {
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
// 1. A LEITURA das propriedades REAIS (a inspecção — cada valor à mão)
// ---------------------------------------------------------------------------
TEST(ui2_ins_leitura_das_propriedades_reais) {
    CenarioInsp c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID slid =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Slider, raiz, "o-meu-slider");
    {
        ui2::LayoutStyle& st = c.layout.style_of(slid);
        st.offsets = ui2::Offsets{};
        st.anchors = {0.f, 0.f, 1.f, 0.f};
        st.width_mode = ui2::SizeMode::Stretch;
        st.height_mode = ui2::SizeMode::Fixed;
        st.fixed.h = 40.f;
        ui2::ComponentStyle& cs = c.comps.style_of(slid);
        cs.vmin = 0.f;
        cs.vmax = 1.f;
        cs.value = 0.5f;
    }
    c.passa();

    ASSERT(c.insp.select(slid));
    const int n = c.insp.collect();
    EXPECT_MSG(n >= 24, "a lista do Slider tem %d entradas (esperado >= 24)", n);

    // a IDENTIFICAÇÃO (a F1 — o nome REAL, o tipo CANÓNICO da paleta)
    EXPECT(std::strcmp(c.insp.prop_text("nome"), "o-meu-slider") == 0);
    EXPECT(std::strcmp(c.insp.prop_text("tipo"), "Slider") == 0);
    // o PAI (o nome gerado pela F1: tipo#uid — lê-se do nó REAL)
    const ui2::UIComponent* pai = c.doc.find(raiz);
    ASSERT(pai != nullptr);
    EXPECT(std::strcmp(c.insp.prop_text("pai"), pai->name().c_str()) == 0);
    EXPECT(c.insp.prop_float("filhos") == 0.f);

    // a GEOMETRIA-BASE (a F2 — o rect ARRANJADO, derivado: Info)
    const ui2::Rect* r = c.layout.find_rect(slid);
    ASSERT(r != nullptr);
    EXPECT(std::fabs(c.insp.prop_float("rect.h") - r->size.h) < 0.01f);
    EXPECT(std::fabs(c.insp.prop_float("rect.w") - r->size.w) < 0.01f);

    // a TRANSFORMAÇÃO (a F3 — a IDENTIDADE de nascimento)
    EXPECT(std::fabs(c.insp.prop_float("pos.x") - 0.f) < 1e-5f);
    EXPECT(std::fabs(c.insp.prop_float("pos.y") - 0.f) < 1e-5f);
    EXPECT(std::fabs(c.insp.prop_float("rot") - 0.f) < 1e-5f);
    EXPECT(std::fabs(c.insp.prop_float("esc.x") - 1.f) < 1e-5f);
    EXPECT(std::fabs(c.insp.prop_float("piv.x") - 0.5f) < 1e-5f);

    // o ESTADO da F5 (o Slider é portador de VALOR)
    EXPECT(std::fabs(c.insp.prop_float("valor") - 0.5f) < 1e-5f);
    EXPECT(std::fabs(c.insp.prop_float("vmin") - 0.f) < 1e-5f);
    EXPECT(std::fabs(c.insp.prop_float("vmax") - 1.f) < 1e-5f);
    EXPECT(std::fabs(c.insp.prop_float("alfa") - 1.f) < 1e-5f);

    // a PINTURA da F4 (os defaults de nascimento do Slider)
    const ui2::PaintStyle* p = c.rend.find_paint(slid);
    ASSERT(p != nullptr);
    EXPECT(std::fabs(c.insp.prop_float("fill.a") - p->fill[3]) < 1e-5f);

    // SEM selecção: a lista é VAZIA (nada apresentado fora de contexto)
    c.insp.clear_selection();
    EXPECT(c.insp.collect() == 0);
}

// ---------------------------------------------------------------------------
// 2. A LISTA POR TIPO — sem campos falsos (o Slider NÃO tem «texto», o
//    Painel NÃO tem «valor», o Label NÃO tem «imagem»)
// ---------------------------------------------------------------------------
TEST(ui2_ins_lista_por_tipo_sem_campos_falsos) {
    CenarioInsp c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID lbl =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Label, raiz);
    const ui2::UID img =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Image, raiz);
    const ui2::UID tog =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Toggle, raiz);
    const ui2::UID joy =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Joystick, raiz);
    c.passa();

    // o Label: TEM texto, NÃO tem valor nem imagem
    ASSERT(c.insp.select(lbl));
    c.insp.collect();
    EXPECT(c.insp.find("texto") >= 0);
    EXPECT(c.insp.find("valor") < 0);
    EXPECT(c.insp.find("imagem") < 0);
    EXPECT(c.insp.find("knob.x") < 0);

    // o Image: TEM imagem (a referência REAL), NÃO tem texto
    ASSERT(c.insp.select(img));
    c.insp.collect();
    EXPECT(c.insp.find("imagem") >= 0);
    EXPECT(c.insp.find("texto") < 0);
    EXPECT(c.insp.find("valor") < 0);

    // o Toggle: TEM valor (portador), NÃO tem texto
    ASSERT(c.insp.select(tog));
    c.insp.collect();
    EXPECT(c.insp.find("valor") >= 0);
    EXPECT(c.insp.find("vmin") >= 0);
    EXPECT(c.insp.find("vmax") >= 0);
    EXPECT(c.insp.find("texto") < 0);

    // o Joystick: o knob é INFO (a leitura do estado, a edição é do gesto)
    ASSERT(c.insp.select(joy));
    c.insp.collect();
    EXPECT(c.insp.find("knob.x") >= 0);
    EXPECT(c.insp.find("knob.y") >= 0);
    EXPECT(c.insp.find("valor") < 0);
    const int kx = c.insp.find("knob.x");
    ASSERT(kx >= 0);
    EXPECT(c.insp.prop(kx)->editable == false);
    EXPECT(c.insp.prop(kx)->type == ui2::UIInspector::PropType::Info);

    // o Painel: SEM as propriedades por-tipo (o contentor vazio de estado)
    ASSERT(c.insp.select(raiz));
    c.insp.collect();
    EXPECT(c.insp.find("texto") < 0);
    EXPECT(c.insp.find("valor") < 0);
    EXPECT(c.insp.find("imagem") < 0);
}

// ---------------------------------------------------------------------------
// 3. A EDIÇÃO de transformação: a escrita chega ao TransformStyle, à
//    MATRIZ e respeita o cache/invalidação da FASE 3 (não há segundo sistema)
// ---------------------------------------------------------------------------
TEST(ui2_ins_edicao_de_transformacao_pela_real) {
    CenarioInsp c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID btn =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Button, raiz);
    {
        ui2::LayoutStyle& st = c.layout.style_of(btn);
        st.offsets = ui2::Offsets{};
        st.anchors = {0.5f, 0.5f, 0.5f, 0.5f};   // centrado (o pivô coincide)
        st.width_mode = ui2::SizeMode::Fixed;
        st.height_mode = ui2::SizeMode::Fixed;
        st.fixed = {100.f, 40.f};
    }
    c.passa();
    const ui2::Rect* base = c.layout.find_rect(btn);
    ASSERT(base != nullptr);

    ASSERT(c.insp.select(btn));
    c.insp.collect();

    // AS ESCRITAS (todas pela chave — o painel do hospedeiro usa-as)
    EXPECT(c.insp.set_float("pos.x", 40.f));
    EXPECT(c.insp.set_float("pos.y", -10.f));
    EXPECT(c.insp.set_float("rot", 90.f));
    EXPECT(c.insp.set_float("esc.x", 2.f));

    // o TransformStyle REAL guardou (a tabela lateral da F3)
    const ui2::TransformStyle* ts = c.trans.find_transform(btn);
    ASSERT(ts != nullptr);
    EXPECT(std::fabs(ts->position.x - 40.f) < 1e-5f);
    EXPECT(std::fabs(ts->position.y + 10.f) < 1e-5f);
    EXPECT(std::fabs(ts->rotation_deg - 90.f) < 1e-5f);
    EXPECT(std::fabs(ts->scale.x - 2.f) < 1e-5f);

    // A INVALIDAÇÃO (a F3 — o nó e a subárvore sujam: o set_transform é o
    // CAMINHO SEGURO que o Inspector usa; nunca style_of sem invalidate)
    EXPECT(c.trans.needs_update());
    c.trans.update_if_dirty(c.doc, c.layout);
    EXPECT(!c.trans.needs_update());

    // A MATRIZ REAL: o quad do rect-base pela global em cache — o rect
    // 100×40 rodado 90° + escala x2 + deslocado: os CANTOS à mão (o pivô
    // 0.5/0.5 do rect-base): M = T(l+pv+pos)·R(90°)·S(2,1)·T(−pv)
    ui2::Quad q;
    ASSERT(c.trans.try_transformed_quad(btn, &q));
    const ui2::Rect& b = *base;
    // o canto (0,0) do conteúdo: (−50,−20) do pivô → S → (−100,−20) →
    // R90° → (20,−100)·? : R(90° CW, Y para baixo): (x,y)→(−y,x) →
    // (20,−100) → +pv+pos → M·(0,0) = b.pos + pv + (20,−100)+ (40,−10)
    const float px = b.pos.x + b.size.w * 0.5f;
    const float py = b.pos.y + b.size.h * 0.5f;
    const float ex = px + 20.f + 40.f;   // x do canto (0,0) transformado
    const float ey = py - 100.f - 10.f;
    EXPECT(std::fabs(q.p[0].x - ex) < 0.01f);
    EXPECT(std::fabs(q.p[0].y - ey) < 0.01f);

    // a RELEITURA (a sincronização: o Inspector lê de volta o que escreveu)
    c.insp.collect();
    EXPECT(std::fabs(c.insp.prop_float("rot") - 90.f) < 1e-5f);
    EXPECT(std::fabs(c.insp.prop_float("pos.x") - 40.f) < 1e-5f);

    // o pivô CLAMPED (0..1 — o contrato da F3)
    EXPECT(c.insp.set_float("piv.x", 1.5f));
    c.trans.update_if_dirty(c.doc, c.layout);
    EXPECT(std::fabs(c.trans.find_transform(btn)->pivot.x - 1.f) < 1e-5f);
}

// ---------------------------------------------------------------------------
// 4. AS ESCRITAS INVÁLIDAS recusam e o estado fica INTEIRO (a protecção)
// ---------------------------------------------------------------------------
TEST(ui2_ins_escritas_invalidas_recusam) {
    CenarioInsp c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID tog =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Toggle, raiz);
    c.passa();
    ASSERT(c.insp.select(tog));
    EXPECT(c.insp.set_float("valor", 1.f));   // o estado inicial: 1

    // o NaN NÃO escreve (o contrato da casa — nunca lixo nas tabelas)
    const float nanv = std::nanf("");
    EXPECT(!c.insp.set_float("valor", nanv));
    EXPECT(!c.insp.set_float("rot", nanv));

    // a chave Info NÃO escreve (o tipo é de leitura)
    EXPECT(!c.insp.set_float("tipo", 5.f));
    EXPECT(!c.insp.set_float("uid", 9.f));
    EXPECT(!c.insp.set_float("rect.x", 10.f));

    // a chave DESCONHECIDA recusa; o TIPO trocado recusa
    EXPECT(!c.insp.set_float("chave-mesma", 1.f));
    EXPECT(!c.insp.set_text("valor", "um"));
    EXPECT(!c.insp.set_float("texto", 1.f));   // o Toggle não tem texto
    EXPECT(!c.insp.set_text("rot", "90"));

    // o Toggle NÃO tem «texto»: a chave nem existe na lista
    c.insp.collect();
    EXPECT(c.insp.find("texto") < 0);

    // o ESTADO fica INTEIRO (o valor ESCAPADO das recusas todas)
    const ui2::ComponentStyle* cs = c.comps.find_style(tog);
    ASSERT(cs != nullptr);
    EXPECT(std::fabs(cs->value - 1.f) < 1e-5f);
    EXPECT(c.trans.find_transform(tog) == nullptr ||
           c.trans.find_transform(tog)->rotation_deg == 0.f);

    // a SELECÇÃO morta: recusa SEM partir (o UID 999 não existe)
    EXPECT(!c.insp.select(ui2::UID{999u}));
    // e SEM selecção nenhuma escrita vinga (o modelo recusa calado)
    c.insp.clear_selection();
    EXPECT(!c.insp.set_float("valor", 0.f));
    EXPECT(!c.insp.set_text("texto", "x"));
    EXPECT(c.insp.collect() == 0);
}

// ---------------------------------------------------------------------------
// 5. AS PROPRIEDADES DOS COMPONENTES (texto/valor/alfa — a tabela da F5) e
//    as de PINTURA/LAYOUT (a F4 e a F2 — os caminhos com invalidação)
// ---------------------------------------------------------------------------
TEST(ui2_ins_edicao_de_estado_pintura_e_layout) {
    CenarioInsp c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID botao =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Button, raiz);
    const ui2::UID col =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Column, raiz);
    c.passa();

    // o TEXTO (com o TRUNCAMENTO honesto ao buffer FIXO char[96] da F5)
    ASSERT(c.insp.select(botao));
    std::string longo(200, 'A');
    EXPECT(c.insp.set_text("texto", longo.c_str()));
    const ui2::ComponentStyle* cs = c.comps.find_style(botao);
    ASSERT(cs != nullptr);
    EXPECT(std::strlen(cs->text) == 95);

    // o ALFA (clamp01 — o contrato)
    EXPECT(c.insp.set_float("alfa", 2.f));
    EXPECT(std::fabs(c.comps.find_style(botao)->alpha - 1.f) < 1e-5f);

    // o NOME (a F1 — o nó, não a tabela lateral)
    EXPECT(c.insp.set_text("nome", "botao-ola"));
    EXPECT(std::strcmp(c.doc.find(botao)->name().c_str(), "botao-ola") == 0);

    // a PINTURA (a F4 — set_paint: o raio e a borda)
    EXPECT(c.insp.set_float("raio", 6.f));
    EXPECT(c.insp.set_float("borda.px", 2.f));
    EXPECT(c.insp.set_float("fill.a", 0.5f));
    const ui2::PaintStyle* p = c.rend.find_paint(botao);
    ASSERT(p != nullptr);
    EXPECT(std::fabs(p->radius - 6.f) < 1e-5f);
    EXPECT(std::fabs(p->border_width - 2.f) < 1e-5f);
    EXPECT(std::fabs(p->fill[3] - 0.5f) < 1e-5f);

    // o VISIVEL (o contrato da F4: invisível não emite)
    EXPECT(c.insp.set_float("visivel", 0.f));
    EXPECT(c.rend.find_paint(botao)->visible == false);
    EXPECT(c.insp.set_float("visivel", 1.f));
    EXPECT(c.rend.find_paint(botao)->visible == true);

    // o LAYOUT (a F2 — espacamento do contentor): o Column nasce
    // Fixed×Fixed (o default_layout da F5) — a «largura» EXISTE e escreve
    // (com a invalidação F2); um eixo Stretch NÃO tem número (a
    // honestidade: sem «largura» em eixo não-Fixed — nada de campos falsos)
    ASSERT(c.insp.select(col));
    c.insp.collect();
    EXPECT(c.insp.find("espac") >= 0);
    EXPECT(c.insp.set_float("espac", 8.f));
    EXPECT(std::fabs(c.layout.find_style(col)->spacing - 8.f) < 1e-5f);
    EXPECT(c.insp.find("largura") >= 0);   // Fixed de nascimento
    const float antesL = c.insp.prop_float("largura");
    EXPECT(c.insp.set_float("largura", antesL + 12.f));
    EXPECT(std::fabs(c.layout.find_style(col)->fixed.w -
                     (antesL + 12.f)) < 1e-5f);
    EXPECT(c.layout.needs_layout());   // a invalidação correu
    c.passa();
    EXPECT(!c.layout.needs_layout());

    // o eixo Stretch: a «largura» SAI da lista (não há número real para
    // editar — a escrita também recusa)
    {
        ui2::LayoutStyle st = *c.layout.find_style(col);
        st.width_mode = ui2::SizeMode::Stretch;
        c.layout.set_style(c.doc, col, st);
        c.passa();
    }
    c.insp.collect();
    EXPECT(c.insp.find("largura") < 0);
    EXPECT(!c.insp.set_float("largura", 100.f));

    // o BOTÃO (Fixed de nascimento): a «altura» escreve pela chave
    c.insp.select(botao);
    c.insp.collect();
    const float antesA = c.insp.prop_float("altura");
    EXPECT(c.insp.set_float("altura", antesA + 6.f));
    EXPECT(std::fabs(c.layout.find_style(botao)->fixed.h -
                     (antesA + 6.f)) < 1e-5f);
}

// ---------------------------------------------------------------------------
// 6. A SINCRONIA da selecção: A→B mudam a lista; o REMOVIDO auto-limpa
// ---------------------------------------------------------------------------
TEST(ui2_ins_sincronia_da_seleccao) {
    CenarioInsp c;
    const ui2::UID raiz =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Panel);
    const ui2::UID a =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Label, raiz, "a-primeiro");
    const ui2::UID b =
        ui2::add_component(c.doc, c.layout, c.comps, c.rend,
                           ui2::ComponentKind::Slider, raiz, "b-segundo");
    c.passa();

    ASSERT(c.insp.select(a));
    c.insp.collect();
    EXPECT(std::strcmp(c.insp.prop_text("nome"), "a-primeiro") == 0);
    EXPECT(std::strcmp(c.insp.prop_text("tipo"), "Texto") == 0);
    EXPECT(c.insp.find("texto") >= 0);
    EXPECT(c.insp.find("valor") < 0);

    // a MUDANÇA: o painel passa a mostrar B (nada de A fica pendurado)
    ASSERT(c.insp.select(b));
    c.insp.collect();
    EXPECT(std::strcmp(c.insp.prop_text("nome"), "b-segundo") == 0);
    EXPECT(std::strcmp(c.insp.prop_text("tipo"), "Slider") == 0);
    EXPECT(c.insp.find("valor") >= 0);

    // o REMOVIDO: a selecção AUTO-LIMPA (nunca propriedades de um morto)
    c.doc.remove(b);
    EXPECT(!c.insp.selection_attached());
    EXPECT(c.insp.collect() == 0);
    EXPECT(c.insp.selection().value() == 0u);

    // depois do auto-clear: o select volta a recusar o UID morto
    EXPECT(!c.insp.select(b));
    // e SEM selecção nenhuma escrita vinga (o collect devolve 0)
    c.insp.clear_selection();
    EXPECT(!c.insp.set_float("valor", 1.f));
    EXPECT(c.insp.collect() == 0);
}

// ===========================================================================
// PARTE II — O CAMINHO REAL (o painel no hospedeiro, pelo main.cpp)
// ===========================================================================

// ---------------------------------------------------------------------------
// 7. O OPT-IN: nasce desligado e escondido; o botão liga SEM painel (não
//    há selecção); o feed segue o caminho F6/F7 EXACTO enquanto desligado
// ---------------------------------------------------------------------------
TEST(ui2_ins_optin_nasce_desligado_e_o_botao_liga) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();

    // desligado: SEM modo, SEM painel (a pintura invisível — o contrato F4)
    EXPECT(!g_ui2.inspModeForTest());
    float ix = 0.f, iy = 0.f, iw = 0.f, ih = 0.f;
    ASSERT(g_ui2.inspPanelRectForTest(&ix, &iy, &iw, &ih));
    const ui2::PaintStyle* pi = g_ui2.paintForTest(
        g_ui2.fldRotForTest());   // um nó da subárvore do painel
    ASSERT(pi != nullptr);
    EXPECT(pi->visible == false);

    // o modo desligado: um press FORA não estraga nada (o F7 teste 12)
    g_input.injectDown(0, 60.f, 60.f);
    frame();
    EXPECT(g_ui2.lastClaimForTest() == 0u);
    g_input.injectUp(0);
    frame();

    // o BOTÃO REAL liga o modo (press+release pela barra do topo)
    expandPanel();
    ligaInsp();
    EXPECT(g_ui2.inspModeForTest());
    // ligado mas SEM selecção: o painel AINDA escondido
    const ui2::PaintStyle* pi2 = g_ui2.paintForTest(g_ui2.fldRotForTest());
    ASSERT(pi2 != nullptr);
    EXPECT(pi2->visible == false);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 8. A SELECÇÃO no viewport: o toque no slider selecciona O SLIDER, o
//    painel aparece com os valores REAIS dele e as linhas por-tipo
// ---------------------------------------------------------------------------
TEST(ui2_ins_seleccao_no_viewport_e_painel_refresca) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    // o toque REAL no slider: press+release
    toca(g_ui2.sliderForTest());
    EXPECT(g_ui2.inspectorForTest().selection() == g_ui2.sliderForTest());

    // o painel APARECE (a subárvore visível)
    const ui2::PaintStyle* pi = g_ui2.paintForTest(g_ui2.fldRotForTest());
    ASSERT(pi != nullptr);
    EXPECT(pi->visible == true);

    // o TIPO mostrado é o REAL (a linha só-leitura)
    const ui2::ComponentStyle* rot = g_ui2.styleForTest(g_ui2.lblTipoForTest());
    ASSERT(rot != nullptr);
    EXPECT(std::strcmp(rot->text, "Slider") == 0);

    // os campos mostram os valores REAIS (0.6 do nascimento da F6)
    const ui2::ComponentStyle* fvalor =
        g_ui2.styleForTest(g_ui2.fldValorForTest());
    ASSERT(fvalor != nullptr);
    EXPECT(std::strcmp(fvalor->text, "0.6") == 0);
    const ui2::ComponentStyle* frot = g_ui2.styleForTest(g_ui2.fldRotForTest());
    ASSERT(frot != nullptr);
    EXPECT(std::strcmp(frot->text, "0") == 0);
    // o NOME de nascimento do slider: a montagem NÃO lhe deu nome (o vazio
    // da F1 → o tipo#uid interno — a leitura segue o nó REAL)

    // as LINHAS por-tipo: o Slider NÃO tem texto — a linha ESCONDIDA; a
    // linha do VALOR visível (a lista honesta: nada de campos falsos)
    const ui2::PaintStyle* ptexto = g_ui2.paintForTest(g_ui2.fldTextoForTest());
    ASSERT(ptexto != nullptr);
    EXPECT(ptexto->visible == false);
    const ui2::PaintStyle* pvalor = g_ui2.paintForTest(g_ui2.fldValorForTest());
    ASSERT(pvalor != nullptr);
    EXPECT(pvalor->visible == true);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 9. A EDIÇÃO de transformação pelo painel REAL: o campo foca (IME), o
//    texto entra pela fila, o Enter COMMIT — o slider RODA de verdade
// ---------------------------------------------------------------------------
TEST(ui2_ins_edicao_de_transformacao_no_painel_real) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    toca(g_ui2.sliderForTest());
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.sliderForTest());

    // o FOCO no campo «rot» (o press+release REAL; o campo começa VAZIO)
    focaCampo(g_ui2.fldRotForTest());
    EXPECT(g_ui2.focusedForTest() == g_ui2.fldRotForTest());

    // o TEXTO pela fila do IME (o mecanismo do Android da casa)
    vv::ime::pushText("90");
    frame();
    // o ENTER faz o COMMIT (a escrita na transformação REAL do slider)
    vv::ime::pushKey(vv::ime::Key::Enter);
    frame();

    // o TransformStyle REAL do slider rodou 90 graus
    const ui2::TransformStyle* ts =
        g_ui2.transForTest().find_transform(g_ui2.sliderForTest());
    ASSERT(ts != nullptr);
    EXPECT(std::fabs(ts->rotation_deg - 90.f) < 1e-4f);

    // A MATRIZ REAL (o cache da F3 recomposto — a edição chega ao quad):
    // o rect-base do slider pela global em cache, rodado 90° ao redor do
    // pivô 0.5/0.5
    ui2::Quad q;
    ASSERT(g_ui2.transForTest().try_transformed_quad(g_ui2.sliderForTest(), &q));
    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
    // o canto (0,0) do conteúdo: relativo ao pivô (−w/2,−h/2), rodado 90°
    // CW (x,y)→(−y,x): (−w/2,−h/2)→(h/2,−w/2) + o CENTRO do rect-base
    EXPECT(std::fabs(q.p[0].x - (sx + sw * 0.5f + sh * 0.5f)) < 0.02f);
    EXPECT(std::fabs(q.p[0].y - (sy + sh * 0.5f - sw * 0.5f)) < 0.02f);

    // o campo mostra o valor CANÓNICO depois do commit (o refresh)
    const ui2::ComponentStyle* frot = g_ui2.styleForTest(g_ui2.fldRotForTest());
    ASSERT(frot != nullptr);
    EXPECT(std::strcmp(frot->text, "90") == 0);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 10. A EDIÇÃO de texto/valor: o rótulo do botão muda pelo campo «texto»;
//     o valor do toggle vira pelo campo «valor» (a tabela REAL da F5)
// ---------------------------------------------------------------------------
TEST(ui2_ins_edicao_de_texto_e_valor_do_elemento) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    // o TEXTO do botão «contar»
    toca(g_ui2.btnContarForTest());
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.btnContarForTest());
    focaCampo(g_ui2.fldTextoForTest());
    EXPECT(g_ui2.focusedForTest() == g_ui2.fldTextoForTest());
    vv::ime::pushText("novo-rotulo");
    frame();
    vv::ime::pushKey(vv::ime::Key::Enter);
    frame();
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.btnContarForTest());
    ASSERT(cs != nullptr);
    EXPECT(std::strcmp(cs->text, "novo-rotulo") == 0);

    // o VALOR do toggle: o toca() VIROU-O (o release-inside da F6 — o
    // caminho REAL), o campo mostra o estado AGORA (0) e a edição do painel
    // RELIGA-O (0 → 1 pela escrita REAL na tabela da F5)
    toca(g_ui2.toggleForTest());
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.toggleForTest());
    const ui2::ComponentStyle* ct = g_ui2.styleForTest(g_ui2.toggleForTest());
    ASSERT(ct != nullptr);
    EXPECT(std::fabs(ct->value - 0.f) < 1e-5f);   // o toque virou-o a 0
    const ui2::ComponentStyle* fvt =
        g_ui2.styleForTest(g_ui2.fldValorForTest());
    ASSERT(fvt != nullptr);
    EXPECT(std::strcmp(fvt->text, "0") == 0);   // o campo mostra o REAL
    focaCampo(g_ui2.fldValorForTest());
    vv::ime::pushText("1");
    frame();
    vv::ime::pushKey(vv::ime::Key::Enter);
    frame();
    ct = g_ui2.styleForTest(g_ui2.toggleForTest());
    ASSERT(ct != nullptr);
    EXPECT(std::fabs(ct->value - 1.f) < 1e-5f);   // a edição RELIGOU-O

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 11. OS CASOS INVÁLIDOS no caminho REAL: lixo no parse recusa e o refresh
//     repõe o valor; o toque no VAZIO limpa a selecção e esconde o painel
// ---------------------------------------------------------------------------
TEST(ui2_ins_invalidos_e_a_limpeza_no_vazio) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    toca(g_ui2.sliderForTest());
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.sliderForTest());

    // o LIXO no campo «rot»: o parse recusa — nada escrito, o refresh repõe
    focaCampo(g_ui2.fldRotForTest());
    vv::ime::pushText("abc");
    frame();
    vv::ime::pushKey(vv::ime::Key::Enter);
    frame();
    const ui2::TransformStyle* ts =
        g_ui2.transForTest().find_transform(g_ui2.sliderForTest());
    // a transformação NÃO nasceu (ou segue ZERO — nunca o «abc»)
    EXPECT(ts == nullptr || std::fabs(ts->rotation_deg) < 1e-6f);
    const ui2::ComponentStyle* frot = g_ui2.styleForTest(g_ui2.fldRotForTest());
    ASSERT(frot != nullptr);
    EXPECT(std::strcmp(frot->text, "0") == 0);   // reposto pelo refresh

    // o TOQUE no VAZIO (entre os painéis, longe dos dois): a selecção cai
    // e o painel esconde (o deselect da casa — o contrato do editor)
    g_input.injectDown(0, 500.f, 550.f);
    frame();
    g_input.injectUp(0);
    frame();
    EXPECT(g_ui2.inspectorForTest().selection().value() == 0u);
    const ui2::PaintStyle* pi = g_ui2.paintForTest(g_ui2.fldRotForTest());
    ASSERT(pi != nullptr);
    EXPECT(pi->visible == false);

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 12. A SINCRONIA VIVA: o arrasto do slider muda o valor e o campo «valor»
//     do painel SEGUE (o refresh por operação — o painel não mente)
// ---------------------------------------------------------------------------
TEST(ui2_ins_sincronia_viva_durante_o_gesto) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();

    toca(g_ui2.sliderForTest());
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.sliderForTest());

    // o ARRASTO REAL (o gesto da F6): a fracção muda o valor do slider
    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
    g_input.injectDown(0, sx + sw * 0.5f, sy + sh * 0.5f);
    frame();
    g_input.injectMove(0, sx + sw * 0.75f, sy + sh * 0.5f);
    frame();
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.sliderForTest());
    ASSERT(cs != nullptr);
    EXPECT(std::fabs(cs->value - 0.75f) < 0.02f);

    // o CAMPO «valor» do painel acompanhou (o refresh ligado ao gesto)
    const ui2::ComponentStyle* fvalor =
        g_ui2.styleForTest(g_ui2.fldValorForTest());
    ASSERT(fvalor != nullptr);
    const float mostrado = std::strtof(fvalor->text, nullptr);
    EXPECT(std::fabs(mostrado - cs->value) < 0.02f);

    g_input.injectUp(0);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 13. A REGRESSÃO com o modo LIGADO: o claim persiste no arrasto, o painel
//     não rouba o gesto, e o caminho desligado segue o F6/F7 EXACTO
// ---------------------------------------------------------------------------
TEST(ui2_ins_regressao_interaccao_com_o_insp_ligado) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();
    toca(g_ui2.sliderForTest());
    ASSERT(g_ui2.inspectorForTest().selection() == g_ui2.sliderForTest());

    // o ARRASTO do slider com o modo LIGADO: o CLAIM persiste (F7 §D2 viva)
    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
    ASSERT(g_ui2.rectForTest(g_ui2.sliderForTest(), &sx, &sy, &sw, &sh));
    g_input.injectDown(0, sx + sw * 0.2f, sy + sh * 0.5f);
    frame();
    EXPECT(g_ui2.lastClaimForTest() == 1u);
    g_input.injectMove(0, sx + sw * 0.5f, sy + sh * 0.5f);
    frame();
    EXPECT(g_ui2.lastClaimForTest() == 1u);   // persiste NO MEIO do gesto
    g_input.injectUp(0);
    frame();

    // a SELECÇÃO segue o SLIDER (o painel do inspector não levou o hit)
    EXPECT(g_ui2.inspectorForTest().selection() == g_ui2.sliderForTest());

    // o MODO DESLIGADO de novo: o press fora NÃO reclama (o F7 teste 12)
    mudaInsp();   // desliga (o toggle)
    EXPECT(!g_ui2.inspModeForTest());
    // a selecção caiu com o modo (a sessão de inspecção termina limpa)
    EXPECT(g_ui2.inspectorForTest().selection().value() == 0u);
    const ui2::PaintStyle* pi = g_ui2.paintForTest(g_ui2.fldRotForTest());
    ASSERT(pi != nullptr);
    EXPECT(pi->visible == false);

    g_input.injectDown(0, 60.f, 60.f);
    frame();
    EXPECT(g_ui2.lastClaimForTest() == 0u);
    g_input.injectUp(0);
    frame();

    // o slider segue interactivíssimo com o painel visível (não roubado)
    ligaInsp();
    toca(g_ui2.sliderForTest());
    EXPECT(g_ui2.inspectorForTest().selection() == g_ui2.sliderForTest());
    g_input.injectDown(0, sx + sw * 0.2f, sy + sh * 0.5f);
    frame();
    g_input.injectMove(0, sx + sw * 0.6f, sy + sh * 0.5f);
    frame();
    EXPECT(g_ui2.lastClaimForTest() == 1u);
    const ui2::ComponentStyle* cs = g_ui2.styleForTest(g_ui2.sliderForTest());
    ASSERT(cs != nullptr);
    EXPECT(std::fabs(cs->value - 0.6f) < 0.03f);
    g_input.injectUp(0);
    frame();

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}

// ---------------------------------------------------------------------------
// 14. O CICLO DE VIDA: o TERM mata o modo e a selecção (a sessão limpa);
//     o re-INIT renasce DESLIGADO e vazio (a reentrada nunca herda nada)
// ---------------------------------------------------------------------------
TEST(ui2_ins_term_mata_a_sessao_e_o_reinit_renasce_limpo) {
    resetUi2Test();
    glstub::fb::enabled = true;
    javaRegistersGranted();
    bootEditor();
    frame();
    expandPanel();
    ligaInsp();
    toca(g_ui2.sliderForTest());
    EXPECT(g_ui2.inspectorForTest().selection().value() != 0u);

    // o TERM_WINDOW: a sessão inteira morre
    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    EXPECT(!g_ui2.inspModeForTest());
    EXPECT(g_ui2.inspectorForTest().selection().value() == 0u);

    // o re-INIT: o Inspector renasce DESLIGADO (sem herança da sessão morta)
    // (o g_projectReady cai ANTES — o MESMO padrão do teste de reentrada da
    // F6: no harness sem storage o loadActiveScene não corre)
    g_projectReady = false;
    bootEditor();
    frame();
    EXPECT(!g_ui2.inspModeForTest());
    EXPECT(g_ui2.inspectorForTest().selection().value() == 0u);
    // e FUNCIONA de novo (o botão liga, o toque selecciona)
    expandPanel();
    ligaInsp();
    toca(g_ui2.btnContarForTest());
    EXPECT(g_ui2.inspectorForTest().selection() == g_ui2.btnContarForTest());

    onAppCmd(nullptr, APP_CMD_TERM_WINDOW);
    glstub::fb::enabled = false;
    glstub::fb::resetState();
}
