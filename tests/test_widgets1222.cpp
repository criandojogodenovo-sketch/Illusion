// tests/test_widgets1222.cpp — 1.2.22 (Bloco C · o print do dono 1.2.19:
// «Slider, Toggle, Barra de vida: em breve»): OS WIDGETS DE VALOR.
//
// Os pins da fase:
//   1. Os KINDS nascem certos (o espelho elem.kind 11..13 · os nomes
//      canónicos slider/toggle/healthbar nos DOIS sentidos · os defaults
//      de tamanho/cor);
//   2. O SERIALIZADOR transporta o payload SÓ quando != default (os
//      .goni antigos ficam byte a byte) e o round-trip devolve o valor;
//   3. O SLIDER em Play: o press ARMA e reclama o dedo; o move escreve
//      value = vmin + fração×span CLAMPada; o release desarma (o valor
//      fica); o span<=0 degrada a vmin (a defesa, nunca NaN);
//   4. O TOGGLE em Play: o press ARMA; o release NO MESMO TIC alterna
//      0↔1 (o dedo que sai NÃO dispara — o protocolo do botão);
//   5. O DRAW dos três (os quads dos batches: o trilho/a pill/a barra +
//      o preenchimento pela fração — a brasa).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.22.md):
//   M-W2a — o writeSlider deixa de clampar a fração → pin 3 vermelho
//           (o valor passa de vmax).
//   M-W2b — o toggle flipa no PRESS (não no release-no-mesmo-TIC) →
//           pin 4 vermelho (o dedo que sai dispara).
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "components/Control.h"
#include "components/UIRoot.h"
#include "components/UiCanvas.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "platform/InputState.h"
#include "ui/FontAtlas.h"
#include "ui/PlayWidgets.h"
#include "ui/UiContext.h"
#include "ui/UiRuntime.h"

using namespace vv;
using namespace vv::ui;

namespace {

constexpr f32 kSW = 1600.0f;
constexpr f32 kSH = 720.0f;
const safe::Insets kIns{};

bool nearEq(f32 a, f32 b, f32 eps = 0.001f) {
    return std::fabs(a - b) < eps;
}

Handle addElem(Scene& s, Handle parent, const char* name, Control::Kind k,
               f32 x, f32 y, f32 w, f32 h) {
    Tic* pt = s.get(parent);
    const Handle h0 =
        s.create(name, pt ? static_cast<i32>(pt->handle.index) : -1);
    Tic* t = s.get(h0);
    if (!t) {
        return Handle::invalid();
    }
    Control* ctl = t->addComponent<Control>();
    if (!ctl) {
        return Handle::invalid();
    }
    ctl->setKind(k);
    ctl->elem.name = name;
    ctl->elem.ox = x;
    ctl->elem.oy = y;
    ctl->elem.w = w;
    ctl->elem.h = h;
    ctl->elem.anchorH = UiElement::AnchorH::Left;
    ctl->elem.anchorV = UiElement::AnchorV::Top;
    return h0;
}

Handle mkRoot(Scene& s) {
    const Handle h = s.create("UI");
    if (Tic* t = s.get(h)) {
        t->addComponent<UIRoot>();
    }
    return h;
}

struct Rect { f32 x0, y0, x1, y1; };
void collectRects(const QuadBatch& b, std::vector<Rect>& out) {
    const QuadVertex* v = b.vertices();
    const u32 n = b.vertexCount();
    for (u32 i = 0; i + 5 < n; i += 6) {
        out.push_back({v[i].x, v[i].y, v[i + 2].x, v[i + 2].y});
    }
}
bool hasQuad(const std::vector<Rect>& rs, f32 x, f32 y, f32 w, f32 h) {
    for (const Rect& r : rs) {
        if (nearEq(r.x0, x) && nearEq(r.y0, y) &&
            nearEq(r.x1 - r.x0, w) && nearEq(r.y1 - r.y0, h)) {
            return true;
        }
    }
    return false;
}

} // namespace

// ---- 1. os KINDS nascem certos ----------------------------------------------
TEST(widgets1222_os_kinds_o_espelho_e_os_nomes) {
    // o espelho: Control::Kind 12..14 → UiElement::Kind 11..13 (o mapa
    // EXPLÍCITO do setKind — nunca o cast silencioso)
    Control c;
    c.setKind(Control::Kind::Slider);
    EXPECT(c.kind() == Control::Kind::Slider);
    EXPECT(c.elem.kind == UiElement::Kind::Slider);
    c.setKind(Control::Kind::Toggle);
    EXPECT(c.elem.kind == UiElement::Kind::Toggle);
    c.setKind(Control::Kind::HealthBar);
    EXPECT(c.elem.kind == UiElement::Kind::HealthBar);
    // os ids NO FIM (a ABI da casa): 11..13 no UiElement
    EXPECT(static_cast<int>(UiElement::Kind::Slider) == 11);
    EXPECT(static_cast<int>(UiElement::Kind::Toggle) == 12);
    EXPECT(static_cast<int>(UiElement::Kind::HealthBar) == 13);
    EXPECT(static_cast<int>(Control::Kind::Slider) == 12);
    EXPECT(static_cast<int>(Control::Kind::Toggle) == 13);
    EXPECT(static_cast<int>(Control::Kind::HealthBar) == 14);
    // os nomes canónicos NOS DOIS SENTIDOS (o vocabulário do .goni)
    EXPECT(std::strcmp(controlKindName(Control::Kind::Slider), "slider") == 0);
    EXPECT(std::strcmp(controlKindName(Control::Kind::Toggle), "toggle") == 0);
    EXPECT(std::strcmp(controlKindName(Control::Kind::HealthBar),
                       "healthbar") == 0);
    EXPECT(controlKindFromName("slider") == Control::Kind::Slider);
    EXPECT(controlKindFromName("toggle") == Control::Kind::Toggle);
    EXPECT(controlKindFromName("healthbar") == Control::Kind::HealthBar);
    // o desconhecido continua o Panel de sempre (a recusa honesta)
    EXPECT(controlKindFromName("coisinha") == Control::Kind::Panel);
    // os defaults de TAMANHO (a FONTE ÚNICA do UiCanvas)
    f32 w = 0.0f, h = 0.0f;
    UiCanvas::elementDefaults(UiElement::Kind::Slider, w, h, c.elem.color);
    EXPECT(nearEq(w, 320.0f) && nearEq(h, 48.0f));
    UiCanvas::elementDefaults(UiElement::Kind::Toggle, w, h, c.elem.color);
    EXPECT(nearEq(w, 96.0f) && nearEq(h, 48.0f));
    UiCanvas::elementDefaults(UiElement::Kind::HealthBar, w, h, c.elem.color);
    EXPECT(nearEq(w, 280.0f) && nearEq(h, 36.0f));
    // o payload default: vmin 0 · vmax 1 · value 0 (só viaja != default)
    Control d;
    EXPECT(nearEq(d.elem.vmin, 0.0f) && nearEq(d.elem.vmax, 1.0f) &&
           nearEq(d.elem.value, 0.0f));
}

// ---- 2. o serializer: o payload viaja SÓ quando != default -------------------
TEST(widgets1222_o_serializer_transporta_o_payload) {
    Scene s;
    const Handle root = mkRoot(s);
    const Handle vol =
        addElem(s, root, "volume", Control::Kind::Slider, 100.0f, 100.0f,
                320.0f, 48.0f);
    {
        Control* ctl = s.get(vol)->getComponent<Control>();
        ctl->elem.vmin = 0.0f;
        ctl->elem.vmax = 2.0f;
        ctl->elem.value = 0.5f;
    }
    const std::string text = SceneSerializer::dump(s);
    EXPECT(text.find("\"kind\":\"slider\"") != std::string::npos);
    EXPECT(text.find("\"vmax\":2") != std::string::npos);
    EXPECT(text.find("\"valor\":0.5") != std::string::npos);
    // o vmin 0 NÃO viaja (default) — os .goni de sempre ficam enxutos
    EXPECT(text.find("\"vmin\"") == std::string::npos);
    // o round-trip devolve o payload
    Scene s2;
    SceneSerializer::LoadCtx ctx;
    ASSERT(SceneSerializer::loadText(s2, text, ctx));
    const Tic* v2 = s2.get(s2.find("volume"));
    ASSERT(v2 != nullptr);
    const Control* c2 = v2->getComponent<Control>();
    ASSERT(c2 != nullptr);
    EXPECT(c2->kind() == Control::Kind::Slider);
    EXPECT(nearEq(c2->elem.vmin, 0.0f));   // ausente = default
    EXPECT(nearEq(c2->elem.vmax, 2.0f));
    EXPECT(nearEq(c2->elem.value, 0.5f));
    // o default NÃO gera chaves (byte a byte nos .goni de sempre)
    Scene s3;
    addElem(s3, mkRoot(s3), "vida", Control::Kind::HealthBar, 10.0f, 10.0f,
            280.0f, 36.0f);
    const std::string t3 = SceneSerializer::dump(s3);
    EXPECT(t3.find("\"kind\":\"healthbar\"") != std::string::npos);
    EXPECT(t3.find("\"vmin\"") == std::string::npos);
    EXPECT(t3.find("\"vmax\"") == std::string::npos);
    EXPECT(t3.find("\"valor\"") == std::string::npos);
    // um .goni VELHO (sem as chaves) abre com os defaults — forward-compat
    Scene s4;
    SceneSerializer::LoadCtx ctx4;
    ASSERT(SceneSerializer::loadText(s4, t3, ctx4));
    const Tic* vida4 = s4.get(s4.find("vida"));
    ASSERT(vida4 != nullptr);
    const Control* cv4 = vida4->getComponent<Control>();
    ASSERT(cv4 != nullptr);
    EXPECT(cv4->kind() == Control::Kind::HealthBar);
    EXPECT(nearEq(cv4->elem.vmin, 0.0f) && nearEq(cv4->elem.vmax, 1.0f) &&
           nearEq(cv4->elem.value, 0.0f));
}

// ---- 3. o SLIDER em Play: o drag escreve o valor ------------------------------
TEST(widgets1222_o_slider_o_drag_escreve_clampado) {
    Scene s;
    const Handle root = mkRoot(s);
    // o slider: (100..500)×(100..148) com vmin 0 · vmax 2
    const Handle vol =
        addElem(s, root, "volume", Control::Kind::Slider, 100.0f, 100.0f,
                400.0f, 48.0f);
    {
        Control* ctl = s.get(vol)->getComponent<Control>();
        ctl->elem.vmin = 0.0f;
        ctl->elem.vmax = 2.0f;
        ctl->elem.value = 0.0f;
    }
    InputState in;
    ValueWidgetDrag drag;
    // o PRESS no centro do slider (x=300 = 50%): ARMA e ESCREVE (1.0)
    in.injectDown(0, 300.0f, 124.0f);
    u32 claimed = feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    EXPECT(claimed & 1u);   // o dedo é do slider (não vai ao joystick)
    EXPECT(drag.armed);
    {
        const Control* ctl = s.get(vol)->getComponent<Control>();
        EXPECT(nearEq(ctl->elem.value, 1.0f));   // 50% de 0..2
    }
    // o MOVE para 75% (x=400): 1.5
    in.clearEdges();
    in.injectMove(0, 400.0f, 124.0f);
    claimed = feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    EXPECT(claimed & 1u);
    {
        const Control* ctl = s.get(vol)->getComponent<Control>();
        EXPECT(nearEq(ctl->elem.value, 1.5f));
    }
    // o MOVE PARA FORA (x=2000): o drag CONTINUA e CLAMPA em vmax (2.0)
    in.clearEdges();
    in.injectMove(0, 2000.0f, 124.0f);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    {
        const Control* ctl = s.get(vol)->getComponent<Control>();
        EXPECT(nearEq(ctl->elem.value, 2.0f));   // o clamp da fração
    }
    // o RELEASE: desarma e o VALOR FICA (a fonte única é o Control)
    in.clearEdges();
    in.injectUp(0);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    EXPECT(!drag.armed);
    {
        const Control* ctl = s.get(vol)->getComponent<Control>();
        EXPECT(nearEq(ctl->elem.value, 2.0f));
    }
    // o span<=0 degrada a vmin (a defesa honesta — nunca NaN)
    {
        Control* ctl = s.get(vol)->getComponent<Control>();
        ctl->elem.vmin = 5.0f;
        ctl->elem.vmax = 5.0f;   // span ZERO
    }
    in.injectDown(1, 300.0f, 124.0f);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    {
        const Control* ctl = s.get(vol)->getComponent<Control>();
        EXPECT(nearEq(ctl->elem.value, 5.0f));
    }
    in.clearEdges();
    in.injectUp(1);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    // o press FORA do slider NÃO arma (o botão segue o caminho dele)
    in.clearEdges();
    in.injectDown(2, 900.0f, 600.0f);
    claimed = feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    EXPECT((claimed & 4u) == 0u);
    in.clearEdges();
    in.injectUp(2);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
}

// ---- 4. o TOGGLE em Play: o release NO MESMO TIC alterna ---------------------
TEST(widgets1222_o_toggle_o_release_no_mesmo_tic_alternar) {
    Scene s;
    const Handle root = mkRoot(s);
    const Handle som =
        addElem(s, root, "som", Control::Kind::Toggle, 600.0f, 100.0f,
                96.0f, 48.0f);
    {
        Control* ctl = s.get(som)->getComponent<Control>();
        ctl->elem.value = 0.0f;
    }
    InputState in;
    ValueWidgetDrag drag;
    // o PRESS no toggle: ARMA e reclama o dedo (value INTACTO — o flip é
    // no RELEASE, o protocolo do botão)
    in.injectDown(0, 648.0f, 124.0f);
    u32 claimed = feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    EXPECT(claimed & 1u);
    EXPECT(drag.toggleArmed);
    {
        const Control* ctl = s.get(som)->getComponent<Control>();
        EXPECT(nearEq(ctl->elem.value, 0.0f));
    }
    // o RELEASE no MESMO sítio: alterna 0→1
    in.clearEdges();
    in.injectUp(0);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    EXPECT(!drag.toggleArmed);
    {
        const Control* ctl = s.get(som)->getComponent<Control>();
        EXPECT(nearEq(ctl->elem.value, 1.0f));
    }
    // de novo: 1→0 (o ciclo)
    in.injectDown(0, 648.0f, 124.0f);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    in.clearEdges();
    in.injectUp(0);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    {
        const Control* ctl = s.get(som)->getComponent<Control>();
        EXPECT(nearEq(ctl->elem.value, 0.0f));
    }
    // o dedo que SAI antes do release NÃO dispara (o hit-test da posição)
    in.injectDown(1, 648.0f, 124.0f);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    in.clearEdges();
    in.injectMove(1, 1500.0f, 600.0f);
    in.clearEdges();
    in.injectUp(1);
    feedValueWidgets(s, in, drag, kSW, kSH, kIns, 0);
    {
        const Control* ctl = s.get(som)->getComponent<Control>();
        EXPECT(nearEq(ctl->elem.value, 0.0f));   // NADA — o protocolo
    }
}

// ---- 5. o DRAW dos três (os quads dos batches) --------------------------------
TEST(widgets1222_o_draw_dos_tres_os_quads_da_brasa) {
    const char* fontPath = FONT_FIXTURE;
    FontAtlas font;
    ASSERT(font.loadFromPaths(&fontPath, 1, 28.0f));
    UiContext ui;
    ui.init();
    ui.setFont(&font);

    Scene s;
    const Handle root = mkRoot(s);
    const Handle vol =
        addElem(s, root, "volume", Control::Kind::Slider, 100.0f, 100.0f,
                400.0f, 48.0f);
    const Handle som =
        addElem(s, root, "som", Control::Kind::Toggle, 600.0f, 100.0f,
                96.0f, 48.0f);
    const Handle vida =
        addElem(s, root, "vida", Control::Kind::HealthBar, 100.0f, 200.0f,
                280.0f, 36.0f);
    {
        Control* c = s.get(vol)->getComponent<Control>();
        c->elem.vmax = 2.0f;
        c->elem.value = 1.0f;   // 50% do trilho
        Control* t2 = s.get(som)->getComponent<Control>();
        t2->elem.value = 1.0f;   // LIGADO (a brasa na metade esquerda)
        Control* v3 = s.get(vida)->getComponent<Control>();
        v3->elem.value = 0.75f;   // 75% prenchido
    }
    UiTreeView v;
    ASSERT(collectUiTree(s, kSW, kSH, kIns, v, true));
    ui.beginFrame(nullptr, nullptr, kSW, kSH);
    const u32 drawn = drawCanvas(ui, v.canvas, kSW, kSH, kIns);
    EXPECT(drawn >= 3u);   // os TRÊS desenham
    std::vector<Rect> rs;
    collectRects(ui.solidsForTest(), rs);
    // o corpo dos três (o fundo PANEL do rect inteiro)
    EXPECT(hasQuad(rs, 100.0f, 100.0f, 400.0f, 48.0f));   // o slider
    EXPECT(hasQuad(rs, 600.0f, 100.0f, 96.0f, 48.0f));    // o toggle
    EXPECT(hasQuad(rs, 100.0f, 200.0f, 280.0f, 36.0f));   // a barra
    // o TRILHO do slider: a metade CHEIA (a brasa) — 392*0.5=196 de largura,
    // altura 48*0.25=12 centrada (y=118)
    EXPECT(hasQuad(rs, 104.0f, 118.0f, 196.0f, 12.0f));
    // a BARRA de vida 75%: (280-4)*0.75=207 de largura desde +2
    EXPECT(hasQuad(rs, 102.0f, 202.0f, 207.0f, 32.0f));
    // o slider a ZERO (a barra de vida a ZERO): o preenchimento some —
    // a defesa honesta (fillW<=0 não emite)
    {
        Control* c = s.get(vol)->getComponent<Control>();
        c->elem.value = 0.0f;
        Control* v3 = s.get(vida)->getComponent<Control>();
        v3->elem.value = 0.0f;
    }
    ui.beginFrame(nullptr, nullptr, kSW, kSH);
    EXPECT(drawCanvas(ui, v.canvas, kSW, kSH, kIns) >= 3u);
    std::vector<Rect> rs0;
    collectRects(ui.solidsForTest(), rs0);
    EXPECT(!hasQuad(rs0, 104.0f, 118.0f, 0.001f, 12.0f));
    // os corpos SEGUEM (o fundo nunca some)
    EXPECT(hasQuad(rs0, 100.0f, 100.0f, 400.0f, 48.0f));
    EXPECT(hasQuad(rs0, 100.0f, 200.0f, 280.0f, 36.0f));
}
