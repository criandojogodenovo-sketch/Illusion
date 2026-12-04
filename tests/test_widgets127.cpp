// tests/test_widgets127.cpp — 1.2.7 (ADR-005 P1/P2): OS WIDGETS DE JOGO.
//
// Os pins da fase (os critérios de aceitação do ADR-005):
//   P1 (InputText): toque→focus→input→onInput do Control + serialização;
//   o teclado in-app NÃO rouba o dedo do joystick (a máscara do diálogo).
//   P2 (ScrollVert): conteúdo 3× a altura com âncora de fundo e o último
//   item ACESSÍVEL por scroll; o drag natural com clamp; o TAP num botão
//   filho re-despacha a ação (o protocolo ScrollMath).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.7.md):
//   M-Wa — o inputTextSync deixa de passar pelo writeInputText (o hook
//          nunca dispara) → pin 2 vermelho.
//   M-Wb — o placeAt ignora o e.scroll do ScrollVert → pin 5 vermelho.
//   M-Wc — o playKbClaimedSlots devolve 0 (a máscara vazia) → pin 4
//          vermelho (o joystick roubava o dedo do teclado).
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "components/Control.h"
#include "components/TouchControls.h"
#include "components/UIRoot.h"
#include "components/UiCanvas.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "platform/InputState.h"
#include "ui/UiEditor.h"    // keyboardLayout (a fonte do teclado in-app)
#include "ui/FontAtlas.h"
#include "ui/PlayWidgets.h"
#include "ui/UiContext.h"
#include "ui/UiRuntime.h"
#include "voni/Voni.h"           // Value/Type (o molde do test_voni)
#include "voni/VoniEngineHost.h"   // a prop `texto` (o molde do acao2)

using namespace vv;
using namespace vv::ui;
using voni::Value;
using voni::Type;

namespace {

constexpr f32 kSW = 1600.0f;
constexpr f32 kSH = 720.0f;
const safe::Insets kIns{};

bool nearEq(f32 a, f32 b, f32 eps = 0.001f) {
    return std::fabs(a - b) < eps;
}

// um elemento-TIC da árvore (filho do `parent`; Control do kind pedido,
// posição/tamanho no espaço de design âncora esquerda/topo)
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

// a árvore de UI de sempre (o "UI" com UIRoot)
Handle mkRoot(Scene& s) {
    const Handle h = s.create("UI");
    if (Tic* t = s.get(h)) {
        t->addComponent<UIRoot>();
    }
    return h;
}

// ---- contagem de quads dos batches (o molde do test_uicanvas) ---------------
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

// o contador do hook onInput (os pins 1/2/8)
int g_onInputCalls = 0;

} // namespace

// ---- 1. o toque foca; a escrita vive no onInput (P1) ------------------------
TEST(inputtext_o_toque_foca_e_a_escrita_chega_ao_oninput) {
    Scene s;
    const Handle root = mkRoot(s);
    const Handle campo =
        addElem(s, root, "campo", Control::Kind::InputText, 100.0f, 100.0f,
                280.0f, 52.0f);
    ASSERT(campo.valid());

    // TOQUE no campo → o foco (o hit-test da árvore devolve o TIC)
    const Handle tocado = inputTextAt(s, 150.0f, 120.0f, kSW, kSH, kIns);
    EXPECT(tocado == campo);
    // fora do campo → nenhum foco
    EXPECT(!inputTextAt(s, 900.0f, 500.0f, kSW, kSH, kIns).valid());

    // a ESCRITA ao vivo: o buffer do teclado entra tecla a tecla; cada
    // mudança passa pelo writeInputText → o hook onInput DISPARA
    Tic* t = s.get(campo);
    Control* ctl = t->getComponent<Control>();
    g_onInputCalls = 0;
    ctl->onInput = [](char*, u32, void*) {
        ++g_onInputCalls;
        return true;
    };
    std::string last;
    last = inputTextSync(s, campo, "O", last);
    EXPECT(last == "O");
    last = inputTextSync(s, campo, "OL", last);
    EXPECT(last == "OL");
    last = inputTextSync(s, campo, "OLA", last);
    EXPECT(last == "OLA");
    EXPECT(ctl->elem.text == "OLA");
    EXPECT(g_onInputCalls == 3);   // UMA chamada por tecla (ao vivo)
    // nada mudou → nada dispara
    last = inputTextSync(s, campo, "OLA", last);
    EXPECT(g_onInputCalls == 3);
    // APAGOU (a tecla APAGA do teclado) — também é escrita viva
    last = inputTextSync(s, campo, "OL", last);
    EXPECT(last == "OL");
    EXPECT(ctl->elem.text == "OL");
    EXPECT(g_onInputCalls == 4);
    ctl->onInput = nullptr;
}

// ---- 2. o hook RECUSA a tecla e FILTRA o texto (P1) -------------------------
TEST(inputtext_o_hook_recusa_e_filtra) {
    Scene s;
    const Handle root = mkRoot(s);
    const Handle campo =
        addElem(s, root, "campo", Control::Kind::InputText, 0.0f, 0.0f,
                280.0f, 52.0f);
    Tic* t = s.get(campo);
    Control* ctl = t->getComponent<Control>();

    // RECUSA: o hook devolve false → o campo fica com o ÚLTIMO aceite (a
    // tecla salta — o buffer do teclado resincroniza por `last`)
    ctl->onInput = [](char* text, u32, void*) {
        return std::strchr(text, 'X') == nullptr;   // 'X' é proibida
    };
    std::string last = "O";
    EXPECT(ctl->writeInputText("O"));
    last = inputTextSync(s, campo, "OX", last);
    EXPECT(last == "O");   // recusado — devolve o último aceite
    EXPECT(ctl->elem.text == "O");

    // FILTRA: o hook EDITA o buffer in-place (o texto aceite é o editado)
    ctl->onInput = [](char* text, u32 cap, void*) {
        for (u32 i = 0; i < cap && text[i] != '\0'; ++i) {
            if (text[i] >= 'a' && text[i] <= 'z') {
                text[i] = static_cast<char>(text[i] - 'a' + 'A');
            }
        }
        return true;
    };
    last = inputTextSync(s, campo, "ab", last);
    EXPECT(last == "AB");
    EXPECT(ctl->elem.text == "AB");
    ctl->onInput = nullptr;
}

// ---- 3. o draw do campo + o anel de foco e o caret (P1) ----------------------
TEST(inputtext_o_draw_do_campo_e_o_caret_do_foco) {
    const char* fontPath = FONT_FIXTURE;
    FontAtlas font;
    ASSERT(font.loadFromPaths(&fontPath, 1, 28.0f));
    UiContext ui;
    ui.init();
    ui.setFont(&font);

    Scene s;
    const Handle root = mkRoot(s);
    const Handle campo =
        addElem(s, root, "campo", Control::Kind::InputText, 100.0f, 100.0f,
                280.0f, 52.0f);
    s.get(campo)->getComponent<Control>()->elem.text = "OLA";

    // o CAMPO desenha (painel + moldura) com o texto — o mesmo drawCanvas
    // do Play sobre o espelho da árvore
    UiTreeView v;
    ASSERT(collectUiTree(s, kSW, kSH, kIns, v, true));
    ui.beginFrame(nullptr, nullptr, kSW, kSH);
    const u32 drawn = drawCanvas(ui, v.canvas, kSW, kSH, kIns);
    EXPECT(drawn >= 1u);
    std::vector<Rect> rs;
    collectRects(ui.solidsForTest(), rs);
    EXPECT(hasQuad(rs, 100.0f, 100.0f, 280.0f, 52.0f));   // o painel do campo

    // o ANEL + o CARET: o caret PISCA (0.6s ligado / 1s) — ligado = +1 quad
    ui.beginFrame(nullptr, nullptr, kSW, kSH);
    EXPECT(drawInputFocus(ui, s, campo, kSW, kSH, kIns, 0.3));
    std::vector<Rect> on;
    collectRects(ui.solidsForTest(), on);
    ui.beginFrame(nullptr, nullptr, kSW, kSH);
    EXPECT(drawInputFocus(ui, s, campo, kSW, kSH, kIns, 0.8));
    std::vector<Rect> off;
    collectRects(ui.solidsForTest(), off);
    EXPECT(on.size() == off.size() + 1);   // o caret quad (2px de largura)
    // o TIC morto/mudo não desenha o foco
    ui.beginFrame(nullptr, nullptr, kSW, kSH);
    EXPECT(!drawInputFocus(ui, s, Handle::invalid(), kSW, kSH, kIns, 0.3));
}

// ---- 4. o teclado NÃO rouba o dedo do joystick (P1 — critério do ADR-005) ---
TEST(inputtext_o_teclado_nao_rouba_o_dedo_do_joystick) {
    // o teclado in-app é O MESMO do editor (keyboardLayout — a fonte única)
    const editor::KeyboardLayout kb = editor::keyboardLayout(kSW, kSH, kIns);
    InputState in;
    // um dedo NASCE dentro do diálogo do teclado; outro NO JOYSTICK
    // (o default: cx=150, cy=530, r=75 → (170,550) está DENTRO)
    in.injectDown(0, kb.dialog.x + 40.0f, kb.dialog.y + 40.0f);
    in.injectDown(1, 170.0f, 550.0f);
    const u32 mask = playKbClaimedSlots(in, kSW, kSH, kIns);
    EXPECT((mask & 1u) == 1u);        // o dedo do teclado é do teclado
    EXPECT((mask & 2u) == 0u);        // o dedo do joystick NÃO é roubado
    // o dedo LIVRE segue dono do joystick (o contrato dos slots de sempre)
    TouchControls tc;
    EXPECT(tc.touchBegin(1, 170.0f, 550.0f, kSW, kSH));
    EXPECT(tc.ownsSlot(1));
    EXPECT(!tc.ownsSlot(0));   // o slot do teclado nunca começou no joystick
}

// ---- 5. o conteúdo 3× e o último item ACESSÍVEL (P2 — critério do ADR-005) ---
TEST(scroll_o_conteudo_3x_e_o_ultimo_acessivel) {
    Scene s;
    const Handle root = mkRoot(s);
    // o viewport com ÂNCORA DE FUNDO (o critério do ADR-005 P2): oy=0 →
    // y = 720 − 200 = 520 (a faixa do fundo do ecrã)
    const Handle lista =
        addElem(s, root, "lista", Control::Kind::ScrollVert, 100.0f, 0.0f,
                300.0f, 200.0f);
    Tic* lt = s.get(lista);
    Control* lc = lt->getComponent<Control>();
    lc->elem.anchorV = UiElement::AnchorV::Bottom;
    lc->elem.pad = 0.0f;
    lc->elem.spacing = 0.0f;
    // 6 filhos × 100 = 600 = 3× o viewport; o 1.º e o último são BOTÕES
    // (o clip do hit-test prova-se com um botão clipado FORA)
    for (int i = 0; i < 6; ++i) {
        char name[16];
        std::snprintf(name, sizeof(name), "item%d", i);
        const Control::Kind k = (i == 0 || i == 5) ? Control::Kind::Button
                                                   : Control::Kind::Label;
        addElem(s, lista, name, k, 0.0f, 0.0f, 280.0f, 100.0f);
    }
    const f32 vpY = kSH - 200.0f;   // 520 — o topo do viewport ancorado ao fundo

    // scroll 0: o último item está ABAIXO do viewport (fora — clipado)
    UiTreeView v;
    std::vector<CanvasLayout> L;
    auto resolve = [&]() {
        ASSERT(collectUiTree(s, kSW, kSH, kIns, v, true));
        L.assign(v.canvas.elements.size(), CanvasLayout{});
        resolveCanvasLayout(v.canvas, kSW, kSH, kIns, L.data(),
                            static_cast<u32>(v.canvas.elements.size()));
    };
    resolve();
    i32 lastIdx = -1, listIdx = -1;
    for (size_t i = 0; i < v.canvas.elements.size(); ++i) {
        if (v.canvas.elements[i].kind == UiElement::Kind::ScrollVert) {
            listIdx = static_cast<i32>(i);
        }
        if (v.canvas.elements[i].name == std::string("item5")) {
            lastIdx = static_cast<i32>(i);
        }
    }
    ASSERT(listIdx >= 0 && lastIdx >= 0);
    const UiRect vp = L[static_cast<size_t>(listIdx)].rect;
    EXPECT(nearEq(vp.y, vpY));   // âncora de FUNDO: 520
    EXPECT(nearEq(vp.h, 200.0f));   // o h do scroll é FIXO (o viewport)
    EXPECT(L[static_cast<size_t>(lastIdx)].rect.y >= vpY + 200.0f);  // fora

    // os LIMITES: conteúdo 600 = 3× o viewport; maxOffset = 400
    const ScrollView sv = scrollAt(s, 250.0f, vpY + 100.0f, kSW, kSH, kIns);
    EXPECT(sv.valid());
    EXPECT(sv.tic == lista);
    EXPECT(nearEq(sv.contentH, 600.0f));
    EXPECT(nearEq(sv.maxOff, 400.0f));

    // o hit com scroll 0: o 1.º botão VISÍVEL acerta; o 5.º (abaixo) não
    // chega ao dedo (está fora do ecrã) — o clip do hit com scroll 0 é
    // o clip da TELA; a prova do clip do SCROLL vem com o scroll a fundo
    const CanvasHit vis0 =
        hitTestUiTree(s, 250.0f, vpY + 50.0f, kSW, kSH, kIns);
    EXPECT(vis0.valid);   // o item0 (Button, 520..620) acerta

    // scroll NO FUNDO (maxOff=400): o último item fica DENTRO do viewport —
    // o ÚLTIMO ITEM ACESSÍVEL (o critério literal do ADR)
    lc->elem.scroll = 400.0f;
    resolve();
    const UiRect& lastR = L[static_cast<size_t>(lastIdx)].rect;
    EXPECT(lastR.y + lastR.h <= vpY + 200.0f + 0.5f);   // dentro/na borda
    EXPECT(lastR.y >= vpY - 0.5f);
    // o item0 (Button) rolou PARA FORA (acima do viewport): o toque NELE
    // não acerta — o clip do hit-test do scroll (o mesmo do draw)
    const CanvasHit fora =
        hitTestUiTree(s, 250.0f, vpY - 350.0f, kSW, kSH, kIns);
    EXPECT(!fora.valid);   // o item0 vive a 120..220 — clipado fora
    // o último (Button, agora 620..720) acerta — dentro do viewport
    const CanvasHit dentro =
        hitTestUiTree(s, 250.0f, vpY + 150.0f, kSW, kSH, kIns);
    EXPECT(dentro.valid);

    // o THUMB (o indicador da casa): 3px encostado à direita do viewport
    const char* fontPath = FONT_FIXTURE;
    FontAtlas font;
    ASSERT(font.loadFromPaths(&fontPath, 1, 28.0f));
    UiContext ui;
    ui.init();
    ui.setFont(&font);
    ui.beginFrame(nullptr, nullptr, kSW, kSH);
    drawCanvas(ui, v.canvas, kSW, kSH, kIns);
    std::vector<Rect> rs;
    collectRects(ui.solidsForTest(), rs);
    bool thumb = false;
    for (const Rect& r : rs) {
        if (nearEq(r.x1 - r.x0, 3.0f) &&
            nearEq(r.x0, vp.x + vp.w - 4.0f, 0.5f) &&
            r.y0 >= vp.y - 0.5f && r.y1 <= vp.y + vp.h + 0.5f) {
            thumb = true;
        }
    }
    EXPECT(thumb);
}

// ---- 6. o drag natural com clamp + o TAP re-despacha (P2) -------------------
TEST(scroll_o_drag_clampa_e_o_tap_redespacha) {
    Scene s;
    const Handle root = mkRoot(s);
    const Handle lista =
        addElem(s, root, "lista", Control::Kind::ScrollVert, 100.0f, 100.0f,
                300.0f, 200.0f);
    Tic* lt = s.get(lista);
    lt->getComponent<Control>()->elem.pad = 0.0f;
    // o painel-alvo + o botão filho (o tap do botão tem de funcionar DENTRO
    // do scroll — o protocolo ScrollMath: drag = scroll, tap = ação)
    const Handle painel =
        addElem(s, root, "painel", Control::Kind::Panel, 600.0f, 100.0f,
                200.0f, 100.0f);
    Tic* ptgt = s.get(painel);
    ptgt->getComponent<Control>()->elem.visible = false;
    const Handle botao =
        addElem(s, lista, "botao", Control::Kind::Button, 0.0f, 0.0f,
                280.0f, 100.0f);
    {
        Control* bc = s.get(botao)->getComponent<Control>();
        bc->elem.action = UiElement::Action::ShowPanel;
        bc->elem.target = "painel";
    }
    for (int i = 0; i < 4; ++i) {   // 4 × 100 + o botão = 500 de conteúdo
        char name[16];
        std::snprintf(name, sizeof(name), "item%d", i);
        addElem(s, lista, name, Control::Kind::Label, 0.0f, 0.0f, 280.0f,
                100.0f);
    }
    // O BOTÃO É O 1.º FILHO (y 100..200, dentro do viewport 100..300)

    InputState in;
    ScrollDrag drag;
    const UiActionCtx ctx{};   // ShowPanel não precisa de callbacks

    // DRAG: press no viewport → o scroll reclama o dedo (o botão NÃO arma
    // como botão — o tap re-despacha no release)
    in.injectDown(0, 250.0f, 150.0f);
    u32 claimed = feedScrollDrag(s, in, drag, kSW, kSH, kIns, ctx);
    EXPECT((claimed & 1u) == 1u);
    EXPECT(drag.armed);
    // arrasta PARA CIMA 60px → o conteúdo sobe (scroll 60 — arrasto natural)
    in.clearEdges();
    in.injectMove(0, 250.0f, 90.0f);
    claimed = feedScrollDrag(s, in, drag, kSW, kSH, kIns, ctx);
    EXPECT((claimed & 1u) == 1u);
    EXPECT(nearEq(lt->getComponent<Control>()->elem.scroll, 60.0f));
    // arrasta MUITO além do fim → o clamp severo (maxOffset = 500−200 = 300)
    in.clearEdges();
    in.injectMove(0, 250.0f, -2000.0f);
    feedScrollDrag(s, in, drag, kSW, kSH, kIns, ctx);
    EXPECT(nearEq(lt->getComponent<Control>()->elem.scroll, 300.0f));
    // volta ao TOPO (o clamp do outro extremo = 0) e LARGA o dedo
    in.clearEdges();
    in.injectMove(0, 250.0f, 5000.0f);
    feedScrollDrag(s, in, drag, kSW, kSH, kIns, ctx);
    EXPECT(nearEq(lt->getComponent<Control>()->elem.scroll, 0.0f));
    in.clearEdges();
    in.injectUp(0);
    feedScrollDrag(s, in, drag, kSW, kSH, kIns, ctx);
    EXPECT(!drag.armed);   // o gesto fechou (drag de 4850px — não foi tap)

    // TAP: press no BOTÃO filho (dentro do viewport) + release quase no
    // sítio → a AÇÃO do botão corre (o re-despacho) — e o painel ACENDE
    in.clearEdges();
    in.injectDown(0, 250.0f, 150.0f);
    feedScrollDrag(s, in, drag, kSW, kSH, kIns, ctx);
    EXPECT(drag.armed);
    in.clearEdges();
    in.injectMove(0, 251.0f, 151.0f);   // 1.4px < kTapPx (12)
    in.injectUp(0);
    feedScrollDrag(s, in, drag, kSW, kSH, kIns, ctx);
    EXPECT(!drag.armed);
    EXPECT(ptgt->getComponent<Control>()->elem.visible);   // ShowPanel!

    // DRAG sobre o botão (deslocação > kTapPx) → SEM ação (foi scroll)
    ptgt->getComponent<Control>()->elem.visible = false;
    in.clearEdges();
    in.injectDown(0, 250.0f, 150.0f);
    feedScrollDrag(s, in, drag, kSW, kSH, kIns, ctx);
    in.clearEdges();
    in.injectMove(0, 250.0f, 60.0f);   // 90px de drag
    in.injectUp(0);
    feedScrollDrag(s, in, drag, kSW, kSH, kIns, ctx);
    EXPECT(!ptgt->getComponent<Control>()->elem.visible);   // só scroll
    EXPECT(nearEq(lt->getComponent<Control>()->elem.scroll, 90.0f));
}

// ---- 7. serialização: o scroll viaja só quando != 0 (P2) --------------------
TEST(scroll_serializer_o_scroll_viaja_so_quando_nao_zero) {
    Scene s;
    const Handle root = mkRoot(s);
    const Handle lista =
        addElem(s, root, "lista", Control::Kind::ScrollVert, 10.0f, 10.0f,
                300.0f, 220.0f);
    s.get(lista)->getComponent<Control>()->elem.scroll = 80.0f;
    const std::string text = SceneSerializer::dump(s);
    EXPECT(text.find("\"kind\":\"scrollv\"") != std::string::npos);
    EXPECT(text.find("\"scroll\":80") != std::string::npos);
    // reload → o scroll viaja
    Scene s2;
    SceneSerializer::LoadCtx ctx;
    EXPECT(SceneSerializer::loadText(s2, text, ctx));
    const Tic* l2 = s2.get(s2.find("lista"));
    ASSERT(l2 != nullptr);
    const Control* c2 = l2->getComponent<Control>();
    ASSERT(c2 != nullptr);
    EXPECT(c2->kind() == Control::Kind::ScrollVert);   // o kind viaja
    EXPECT(nearEq(c2->elem.scroll, 80.0f));
    // default (0) NÃO viaja — os .goni de sempre ficam byte a byte
    Scene s3;
    addElem(s3, mkRoot(s3), "lista", Control::Kind::ScrollVert, 10.0f, 10.0f,
            300.0f, 220.0f);
    const std::string t3 = SceneSerializer::dump(s3);
    EXPECT(t3.find("\"scroll\"") == std::string::npos);
}

// ---- 8. InputText na V.ONI: a prop texto lê e escreve PELO hook (P1) --------
TEST(inputtext_a_prop_texto_le_e_escreve_pelo_hook) {
    Scene s;
    const Handle root = mkRoot(s);
    const Handle campo =
        addElem(s, root, "campo", Control::Kind::InputText, 0.0f, 0.0f,
                280.0f, 52.0f);
    Tic* t = s.get(campo);
    t->getComponent<Control>()->elem.text = "OLA";
    // um Label qualquer também lê (o texto do elemento é UM só)
    const Handle rotulo =
        addElem(s, root, "rotulo", Control::Kind::Label, 0.0f, 100.0f,
                240.0f, 44.0f);
    s.get(rotulo)->getComponent<Control>()->elem.text = "VIDAS 3";

    voni::EngineHost host(s, root, nullptr, nullptr);
    Value out;
    std::string err;
    EXPECT(host.getProp("campo", {"texto"}, out, err));
    EXPECT(out.t == Type::Txt && out.s == "OLA");
    EXPECT(host.getProp("rotulo", {"texto"}, out, err));
    EXPECT(out.s == "VIDAS 3");

    // a ESCRITA (só o InputText) passa PELO hook onInput
    g_onInputCalls = 0;
    t->getComponent<Control>()->onInput = [](char*, u32, void*) {
        ++g_onInputCalls;
        return true;
    };
    EXPECT(host.setProp("campo", {"texto"}, Value::ofTxt("NOVO"), err));
    EXPECT(t->getComponent<Control>()->elem.text == "NOVO");
    EXPECT(g_onInputCalls == 1);
    // o Label NÃO se escreve (é display — erro honesto)
    EXPECT(!host.setProp("rotulo", {"texto"}, Value::ofTxt("X"), err));
    t->getComponent<Control>()->onInput = nullptr;
}

// ---- 9. compat: a árvore de sempre re-dumpa igual (byte-compat) -------------
TEST(widgets_compat_a_arvore_de_sempre_fica_byte_a_byte) {
    Scene s;
    const Handle root = mkRoot(s);
    addElem(s, root, "col", Control::Kind::VBox, 24.0f, 48.0f, 320.0f, 180.0f);
    const Handle btn = addElem(s, root, "btn", Control::Kind::Button, 0.0f,
                               0.0f, 240.0f, 72.0f);
    Tic* bt = s.get(btn);
    bt->parent = static_cast<i32>(s.get(s.find("col"))->handle.index);
    bt->getComponent<Control>()->elem.text = "JOGAR";
    const std::string text = SceneSerializer::dump(s);
    // os campos de SEMPRE ficam (nenhum campo novo entrou: sem scroll)
    EXPECT(text.find("\"kind\":\"vbox\"") != std::string::npos);
    EXPECT(text.find("\"kind\":\"button\"") != std::string::npos);
    EXPECT(text.find("\"scroll\"") == std::string::npos);
    // reload + re-dump = ESTÁVEL (o idempotente da casa)
    Scene s2;
    SceneSerializer::LoadCtx ctx;
    EXPECT(SceneSerializer::loadText(s2, text, ctx));
    const std::string text2 = SceneSerializer::dump(s2);
    EXPECT(text == text2);
}
