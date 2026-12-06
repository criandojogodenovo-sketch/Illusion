// ui/PlayWidgets.cpp — 1.2.7 (ADR-005 P1/P2): o input dos widgets de jogo.
//
// A geometria do teclado é a do EDITOR (editor::keyboardLayout — UMA fonte;
// o Play desenha-o por cima da cena com o drawTextInput purpose 19). O
// scroll é a máquina PURA do ScrollMath de sempre. Tudo afervel no host:
// os pins injetam toques no InputState e leem a cena + os batches.
#include "ui/PlayWidgets.h"
#include <cmath>
#include <cstring>
#include "core/Scene.h"
#include "ui/UiContext.h"
#include "ui/UiEditor.h"   // keyboardLayout (a fonte única do teclado)
#include "platform/EngineLog.h"

namespace vv {
namespace ui {

namespace {

bool inRect(const UiRect& r, f32 x, f32 y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

} // namespace

// ---- InputText (P1) --------------------------------------------------------

Handle inputTextAt(const Scene& scene, f32 x, f32 y, f32 sw, f32 sh,
                   const safe::Insets& ins) {
    UiTreeView v;
    if (!collectUiTree(scene, sw, sh, ins, v, true)) {
        return Handle::invalid();
    }
    std::vector<CanvasLayout> L(v.canvas.elements.size());
    resolveCanvasLayout(v.canvas, sw, sh, ins, L.data(),
                        static_cast<u32>(v.canvas.elements.size()));
    Handle found = Handle::invalid();
    for (size_t i = 0; i < v.canvas.elements.size(); ++i) {
        if (!L[i].shown || v.canvas.elements[i].kind != UiElement::Kind::InputText) {
            continue;
        }
        if (inRect(L[i].rect, x, y)) {
            found = v.tics[i];   // o último que contém o ponto ganha (z-order)
        }
    }
    return found;
}

std::string inputTextSync(Scene& scene, Handle tic, const char* buf,
                          const std::string& lastAccepted) {
    Tic* t = scene.get(tic);
    Control* ctl = t ? t->getComponent<Control>() : nullptr;
    if (!ctl || !buf) {
        return lastAccepted;
    }
    const std::string cur(buf);
    if (cur == lastAccepted) {
        return lastAccepted;   // nada mudou neste frame
    }
    // o teclado in-app só APENDA/APAGA no fim — o buffer novo é o texto
    // TODO do campo; o writeInputText passa-o PELO hook onInput (o hook
    // pode FILTRAR o texto in-place ou RECUSAR a tecla — o campo fica com
    // o último aceite e o chamador resincroniza o buffer por ELE)
    return ctl->writeInputText(cur.c_str()) ? ctl->elem.text : lastAccepted;
}

bool drawInputFocus(UiContext& uictx, const Scene& scene, Handle tic,
                    f32 sw, f32 sh, const safe::Insets& ins, double nowS) {
    UiTreeView v;
    if (!collectUiTree(scene, sw, sh, ins, v, true)) {
        return false;
    }
    std::vector<CanvasLayout> L(v.canvas.elements.size());
    resolveCanvasLayout(v.canvas, sw, sh, ins, L.data(),
                        static_cast<u32>(v.canvas.elements.size()));
    for (size_t i = 0; i < v.canvas.elements.size(); ++i) {
        if (v.tics[i] != tic ||
            v.canvas.elements[i].kind != UiElement::Kind::InputText ||
            !L[i].shown) {
            continue;
        }
        const UiRect& r = L[i].rect;
        // o ANEL de foco (mono: ACCENT — a brasa da casa)
        uictx.frame(r.x, r.y, r.w, r.h, 2.0f, theme::ACCENT);
        // o CARET pisca (0.6s ligado por 1s) — na cauda do texto, colado à
        // margem de sempre (10px); texto maior que o campo fica ao ellipsize
        // do drawElement (o caret cola à direita — nunca sai do campo)
        const bool on = std::fmod(nowS, 1.0) < 0.6;
        if (!on) {
            return true;
        }
        const UiElement& e = v.canvas.elements[i];
        f32 tw = uictx.fontWidth(e.text.c_str());
        const f32 maxTw = r.w - 20.0f;
        if (tw > maxTw) {
            tw = maxTw;   // texto longo: o caret fica na borda do campo
        }
        const TextMetrics tm = uictx.textMetrics();
        const f32 cx = r.x + 10.0f + tw + 2.0f;
        const f32 cy = r.y + (r.h - tm.block()) * 0.5f;
        uictx.panel(cx, cy, 2.0f, tm.block(), theme::ACCENT);
        return true;
    }
    return false;
}

u32 playKbClaimedSlots(const InputState& in, f32 sw, f32 sh,
                        const safe::Insets& ins) {
    const editor::KeyboardLayout kb = editor::keyboardLayout(sw, sh, ins);
    u32 mask = 0;
    for (u32 s = 0; s < kMaxPointerSlots; ++s) {
        // SÓ o PRESS EDGE (um dedo JÁ no joystick dentro da área do diálogo
        // continua dele — o claim nunca corta um gesto a meio)
        if (!in.pressed(s)) {
            continue;
        }
        f32 x = 0.0f, y = 0.0f;
        in.pos(s, x, y);
        if (inRect(kb.dialog, x, y)) {
            mask |= (1u << s);
        }
    }
    return mask;
}

// ---- ScrollVert (P2) --------------------------------------------------------

ScrollView scrollAt(const Scene& scene, f32 x, f32 y, f32 sw, f32 sh,
                    const safe::Insets& ins) {
    ScrollView out;
    out.tic = Handle::invalid();
    UiTreeView v;
    if (!collectUiTree(scene, sw, sh, ins, v, true)) {
        return out;
    }
    std::vector<CanvasLayout> L(v.canvas.elements.size());
    resolveCanvasLayout(v.canvas, sw, sh, ins, L.data(),
                        static_cast<u32>(v.canvas.elements.size()));
    for (size_t i = 0; i < v.canvas.elements.size(); ++i) {
        const UiElement& e = v.canvas.elements[i];
        if (!L[i].shown || e.kind != UiElement::Kind::ScrollVert) {
            continue;
        }
        if (!inRect(L[i].rect, x, y)) {
            continue;
        }
        // o contentH do RESOLVER (o fundo do último filho + pad − o topo do
        // viewport + scroll — os rects dos filhos JÁ vêm deslocados por
        // −scroll, por isso o +e.scroll repõe o total; o MESMO cálculo do
        // thumb do drawCanvas — os dois lêem o MESMO resolver)
        f32 bottom = L[i].rect.y;
        for (size_t j = 0; j < v.canvas.elements.size(); ++j) {
            if (L[j].parentIdx == static_cast<i32>(i) && L[j].shown &&
                L[j].rect.y + L[j].rect.h > bottom) {
                bottom = L[j].rect.y + L[j].rect.h;
            }
        }
        out.tic = v.tics[i];
        out.viewport = L[i].rect;
        out.contentH = bottom - L[i].rect.y + e.scroll + e.pad;
        out.maxOff = scroll::maxOffset(out.contentH, out.viewport.h);
    }
    return out;   // o ÚLTIMO viewport que contém o ponto (z-order)
}

u32 feedScrollDrag(Scene& scene, const InputState& in, ScrollDrag& drag,
                   f32 sw, f32 sh, const safe::Insets& ins,
                   const UiActionCtx& ctx, u32 preClaimed) {
    u32 claimed = 0;
    for (u32 s = 0; s < kMaxPointerSlots; ++s) {
        if (preClaimed & (1u << s)) {
            continue;   // o teclado (ou outro dono) já reclamou este dedo
        }
        // ---- o gesto em curso deste slot -----------------------------------
        if (drag.armed && s == drag.slot) {
            claimed |= (1u << s);
            Tic* t = scene.get(drag.tic);
            Control* ctl = t ? t->getComponent<Control>() : nullptr;
            if (!in.down(s) || !ctl) {
                // release (ou TIC morto): o dragTo FINAL com a última pos
                // ANTES do veredicto (um flick rápido com press+move+release
                // NO MESMO frame não pode perder o arrasto — o tap-vs-drag
                // decide-se pelo movimento TOTAL do dedo); o TAP (deslocação
                // < kTapPx) RE-DESPACHA à ação do interativo sob o dedo — o
                // protocolo do ScrollMath («drag em qualquer sítio = scroll,
                // tap num item = ação»)
                f32 x = 0.0f, y = 0.0f;
                in.pos(s, x, y);
                if (ctl) {
                    scroll::dragTo(drag.st, x, y, drag.contentH,
                                   drag.viewportH);
                    ctl->elem.scroll = drag.st.offset;
                }
                const bool tap = scroll::endDrag(drag.st);
                drag.armed = false;
                if (tap && in.released(s) && ctl) {
                    const CanvasHit hit =
                        hitTestUiTree(scene, x, y, sw, sh, ins);
                    if (hit.valid) {
                        UiElement e;
                        if (uiElementFromHit(scene, hit, e)) {
                            applyUiAction(scene, e, ctx, nullptr);
                        }
                    }
                }
                continue;
            }
            f32 x = 0.0f, y = 0.0f;
            in.pos(s, x, y);
            // o drag continua MESMO com o dedo fora do viewport (os limites
            // em cache; o clamp severo do dragTo nunca deixa passar o fim)
            scroll::dragTo(drag.st, x, y, drag.contentH, drag.viewportH);
            ctl->elem.scroll = drag.st.offset;
            continue;
        }
        // ---- um press novo ARMA o gesto ------------------------------------
        if (!in.pressed(s)) {
            continue;
        }
        f32 x = 0.0f, y = 0.0f;
        in.pos(s, x, y);
        const ScrollView sv = scrollAt(scene, x, y, sw, sh, ins);
        if (!sv.valid()) {
            continue;
        }
        Tic* t = scene.get(sv.tic);
        Control* ctl = t ? t->getComponent<Control>() : nullptr;
        if (!ctl) {
            continue;
        }
        drag.st = scroll::State{};
        drag.st.offset = ctl->elem.scroll;   // o começo é o scroll ATUAL
        scroll::beginDrag(drag.st, x, y);
        drag.tic = sv.tic;
        drag.slot = s;
        drag.armed = true;
        drag.viewportH = sv.viewport.h;
        drag.contentH = sv.contentH;
        claimed |= (1u << s);
    }
    return claimed;
}

// ---- Slider/Toggle (1.2.22 · Bloco C — os widgets de VALOR) ----------------
//
// O SLIDER: o press no rect ARMA o drag (o slot é RECLAMADO — o dedo não
// vai ao joystick) e CADA move escreve elem.value pela FRAÇÃO do dedo no
// rect (vmin + frac×span, clampada 0..1 na fração — a defesa honesta; o
// vmax<=vmin degrada a vmin). O drag CONTINUA fora do rect (o molde do
// scroll: os limites em cache) e o release desarma (o valor fica).
// O TOGGLE: o press ARMA e o RELEASE NO MESMO TIC alterna value 0↔1 (o
// protocolo do botão — o dedo que sai não dispara nada).
u32 feedValueWidgets(Scene& scene, const InputState& in,
                     ValueWidgetDrag& drag, f32 sw, f32 sh,
                     const safe::Insets& ins, u32 preClaimed) {
    u32 claimed = 0;
    // o slider do TIC sob o ponto (invalid = nenhum) + o rect no ecrã —
    // SÓ para o REFRESH do rect durante o drag (o dono do gesto é o
    // drag.tic ARMADO; o z-order do PRESS vive no hitTestUiTree abaixo)
    auto sliderAt = [&](f32 x, f32 y, UiRect& outRect) -> Handle {
        UiTreeView v;
        if (!collectUiTree(scene, sw, sh, ins, v, true)) {
            return Handle::invalid();
        }
        std::vector<CanvasLayout> L(v.canvas.elements.size());
        resolveCanvasLayout(v.canvas, sw, sh, ins, L.data(),
                            static_cast<u32>(v.canvas.elements.size()));
        Handle found = Handle::invalid();
        for (size_t i = 0; i < v.canvas.elements.size(); ++i) {
            if (!L[i].shown ||
                v.canvas.elements[i].kind != UiElement::Kind::Slider) {
                continue;
            }
            if (inRect(L[i].rect, x, y)) {
                found = v.tics[i];   // o último que contém o ponto (z-order)
                outRect = L[i].rect;
            }
        }
        return found;
    };
    // escreve o valor pela fração do dedo no rect (clampada — a defesa)
    auto writeSlider = [&](Control& ctl, const UiRect& r, f32 x) {
        const f32 span = ctl.elem.vmax - ctl.elem.vmin;
        if (span <= 0.0001f || r.w <= 0.0f) {
            ctl.elem.value = ctl.elem.vmin;
            return;
        }
        f32 frac = (x - r.x) / r.w;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        ctl.elem.value = ctl.elem.vmin + frac * span;
    };
    for (u32 s = 0; s < kMaxPointerSlots; ++s) {
        if (preClaimed & (1u << s)) {
            continue;
        }
        // ---- o DRAG do slider em curso ------------------------------------
        if (drag.armed && s == drag.slot) {
            claimed |= (1u << s);
            Tic* t = scene.get(drag.tic);
            Control* ctl = t ? t->getComponent<Control>() : nullptr;
            f32 x = 0.0f, y = 0.0f;
            in.pos(s, x, y);
            if (ctl) {
                UiRect r{};
                // o rect do frame corrente (o layout pode ter mexido)
                if (sliderAt(x, y, r) == drag.tic) {
                    drag.rect = r;
                }
                writeSlider(*ctl, drag.rect, x);
            }
            if (!in.down(s)) {
                drag.armed = false;   // release: o valor fica (a fonte única)
            }
            continue;
        }
        // ---- o TOGGLE armado: o release NO MESMO TIC alterna --------------
        if (drag.toggleArmed && s == drag.toggleSlot) {
            claimed |= (1u << s);
            if (in.released(s)) {
                // o protocolo do botão: o RELEASE TEM de cair NO MESMO TIC
                // (o dedo que sai NÃO dispara — o hit-test da posição)
                f32 x = 0.0f, y = 0.0f;
                in.pos(s, x, y);
                const CanvasHit hit = hitTestUiTree(scene, x, y, sw, sh, ins);
                Tic* t = scene.get(drag.toggleTic);
                Control* ctl = t ? t->getComponent<Control>() : nullptr;
                if (ctl && hit.valid && hit.tic == drag.toggleTic) {
                    ctl->elem.value = ctl->elem.value > 0.5f ? 0.0f : 1.0f;
                }
                drag.toggleArmed = false;
            } else if (!in.down(s)) {
                drag.toggleArmed = false;   // cancel (o dedo saiu sem release)
            }
            continue;
        }
        // ---- um press novo ARMA (slider ou toggle) ------------------------
        // 1.2.22 (o z-order do C33): o hitTestUiTree é o ÁRBITRO — o
        // elemento do TOPO ganha (um toggle/botão POR CIMA de um slider
        // recebe o toque; o slider só arma quando ELE é o topo; o MESMO
        // contrato do botão de sempre). O rect nasce do ÍNDICE do hit (o
        // MESMO layout da árvore).
        if (!in.pressed(s)) {
            continue;
        }
        f32 x = 0.0f, y = 0.0f;
        in.pos(s, x, y);
        const CanvasHit hit = hitTestUiTree(scene, x, y, sw, sh, ins);
        if (!hit.valid) {
            continue;
        }
        UiElement e;
        if (!uiElementFromHit(scene, hit, e)) {
            continue;
        }
        if (e.kind == UiElement::Kind::Slider) {
            Tic* t = scene.get(hit.tic);
            Control* ctl = t ? t->getComponent<Control>() : nullptr;
            if (!ctl) {
                continue;
            }
            drag.tic = hit.tic;
            drag.slot = s;
            drag.armed = true;
            drag.rect = UiRect{};
            // o rect do ÍNDICE do hit (o layout da árvore — o MESMO)
            UiTreeView v;
            if (collectUiTree(scene, sw, sh, ins, v, true)) {
                std::vector<CanvasLayout> L(v.canvas.elements.size());
                resolveCanvasLayout(v.canvas, sw, sh, ins, L.data(),
                                    static_cast<u32>(
                                        v.canvas.elements.size()));
                if (hit.element >= 0 &&
                    static_cast<size_t>(hit.element) < L.size()) {
                    drag.rect = L[static_cast<size_t>(hit.element)].rect;
                }
            }
            writeSlider(*ctl, drag.rect, x);   // o press JÁ escreve (o dedo cai)
            claimed |= (1u << s);
        } else if (e.kind == UiElement::Kind::Toggle) {
            drag.toggleTic = hit.tic;
            drag.toggleSlot = s;
            drag.toggleArmed = true;
            claimed |= (1u << s);
        }
    }
    return claimed;
}

} // namespace ui
} // namespace vv
