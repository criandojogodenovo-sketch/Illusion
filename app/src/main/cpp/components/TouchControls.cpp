// components/TouchControls.cpp — input dos controlos de toque (GL-free).
//
// 0.7.3: o layout é DERIVADO dos campos editáveis do componente (pos em
// frações da área útil, tamanho em escala do raio) — o default reproduz o
// layout fixo da 0.6.x no ecrã de referência 1600×720. A sensibilidade
// multiplica o eixo (clamp no círculo unitário). O botão jump mantém o
// ancorário à direita (o arrastável é o joystick). Tolerância de 1.3× no
// raio/rect para dedos imprecisos (touchscreen do C33).
#include "components/TouchControls.h"
#include <cmath>
#include <cstring>

namespace vv {

namespace {
// espelho do kStatusH do UiContext (40px) — aqui NÃO incluímos ui/ para
// manter o TouchControls GL-free (testes do CI Linux)
constexpr f32 kStatusHMirror = 40.0f;
}

TouchControls::Layout TouchControls::layout(f32 sw, f32 sh) {
    Layout l{};
    const f32 cy = sh - kStatusHMirror - 150.0f;   // centro vertical dos controlos
    l.joyCX = 150.0f;
    l.joyCY = cy;
    l.joyR  = 75.0f;
    l.btnW  = 110.0f;
    l.btnH  = 110.0f;
    l.btnX  = sw - 150.0f - l.btnW * 0.5f;
    l.btnY  = cy - l.btnH * 0.5f;
    l.btn2W = l.btnW;
    l.btn2H = l.btnH;
    l.btn2X = l.btnX - l.btn2W - 30.0f;   // à esquerda do jump (30px de ar)
    l.btn2Y = l.btnY;
    return l;
}

TouchControls::Layout TouchControls::layoutFor(f32 aw, f32 ah) const {
    // frações da ÁREA ÚTIL (resolução-independente); raio escala com o
    // campo `size` (base 75px); o botão jump mantém o ancorário da direita
    Layout l{};
    l.joyCX = relX * aw;
    l.joyCY = relY * ah;
    l.joyR  = 75.0f * (size > 0.05f ? size : 0.05f);
    l.btnW  = 110.0f;
    l.btnH  = 110.0f;
    l.btnX  = aw - 150.0f - l.btnW * 0.5f;
    l.btnY  = l.joyCY - l.btnH * 0.5f;   // alinhado ao joystick
    // 1.2.6: o 2.º botão — default à esquerda do jump; os campos mandam
    l.btn2W = 110.0f * (btn2Size > 0.05f ? btn2Size : 0.05f);
    l.btn2H = 110.0f * (btn2Size > 0.05f ? btn2Size : 0.05f);
    l.btn2X = btn2RelX >= 0.0f ? btn2RelX * aw
                               : l.btnX - l.btn2W - 30.0f;
    l.btn2Y = btn2RelY >= 0.0f ? btn2RelY * ah
                               : l.joyCY - l.btn2H * 0.5f;
    return l;
}

bool TouchControls::touchBegin(u32 slot, f32 x, f32 y, f32 sw, f32 sh) {
    const Layout l = layoutFor(sw, sh);   // 0.7.3: layout EDITÁVEL
    baseX_ = l.joyCX;
    baseY_ = l.joyCY;
    radius_ = l.joyR;

    // joystick (ainda livre?) — tolerância 1.3× no raio
    const f32 dx = x - l.joyCX;
    const f32 dy = y - l.joyCY;
    if (joySlot_ < 0 && std::sqrt(dx * dx + dy * dy) <= l.joyR * 1.3f) {
        joySlot_ = static_cast<i32>(slot);
        joyX_ = x;
        joyY_ = y;
        return true;
    }
    // botão jump (ainda livre?) — tolerância 1.2× no rect
    const f32 mx = l.btnW * 0.1f;
    const f32 my = l.btnH * 0.1f;
    if (!btnHeld_ && x >= l.btnX - mx && x < l.btnX + l.btnW + mx &&
        y >= l.btnY - my && y < l.btnY + l.btnH + my) {
        btnSlot_ = static_cast<i32>(slot);
        btnHeld_ = true;
        return true;
    }
    // 1.2.6: o 2.º botão (acao2) — a MESMA máquina (tolerância 1.2×)
    const f32 m2x = l.btn2W * 0.1f;
    const f32 m2y = l.btn2H * 0.1f;
    if (!btn2Held_ && x >= l.btn2X - m2x && x < l.btn2X + l.btn2W + m2x &&
        y >= l.btn2Y - m2y && y < l.btn2Y + l.btn2H + m2y) {
        btn2Slot_ = static_cast<i32>(slot);
        btn2Held_ = true;
        return true;
    }
    return false;   // toque livre → pode ir para a câmara
}

void TouchControls::touchMove(u32 slot, f32 x, f32 y) {
    if (joySlot_ >= 0 && static_cast<i32>(slot) == joySlot_) {
        joyX_ = x;
        joyY_ = y;
    }
}

void TouchControls::touchEnd(u32 slot) {
    if (joySlot_ >= 0 && static_cast<i32>(slot) == joySlot_) {
        joySlot_ = -1;
        joyX_ = baseX_;
        joyY_ = baseY_;
    }
    if (btnSlot_ >= 0 && static_cast<i32>(slot) == btnSlot_) {
        btnSlot_ = -1;
        btnHeld_ = false;
    }
    if (btn2Slot_ >= 0 && static_cast<i32>(slot) == btn2Slot_) {   // 1.2.6
        btn2Slot_ = -1;
        btn2Held_ = false;
    }
}

Vec2 TouchControls::axis() const {
    if (joySlot_ < 0) {
        return Vec2{0.0f, 0.0f};
    }
    Vec2 a{(joyX_ - baseX_) / radius_, -(joyY_ - baseY_) / radius_};   // y do ecrã cresce para baixo
    // 0.12-B (B-2) — ZONA MORTA: dedo dentro da fração `dead` do raio lê 0
    // (o default 0 = o comportamento de sempre, byte a byte)
    if (dead > 0.0f) {
        const f32 d = std::sqrt(a.x * a.x + a.y * a.y);
        if (d < dead) {
            return Vec2{0.0f, 0.0f};
        }
    }
    // 0.7.3 — SENSIBILIDADE: multiplica o vetor e volta a clamps no círculo
    // unitário (sens 1 = o comportamento 0.6.x exato)
    a.x *= sens;
    a.y *= sens;
    const f32 len = std::sqrt(a.x * a.x + a.y * a.y);
    if (len > 1.0f) {
        a.x /= len;
        a.y /= len;
    }
    return a;
}

bool TouchControls::action(const char* name) const {
    if (!name) {
        return false;
    }
    if (std::strcmp(name, "jump") == 0) {
        return btnHeld_;
    }
    if (std::strcmp(name, "acao2") == 0) {   // 1.2.6: o 2.º botão
        return btn2Held_;
    }
    return false;
}

// ---- 1.3.3 (a linha TPS — AUDITORIA-TPS §3): o controlo de OLHAR --------
// O press nasce LOOK? mode 0 → TRUE (o LIVRE de sempre — o arrasto de
// qualquer dedo não reclamado); mode 1 → só dentro do rect da zona;
// mode 2 → só dentro do círculo do stick direito (tolerância 1.3× como o
// joystick da esquerda). Fora da zona o dedo NÃO é olhar (fica morto —
// era isto que FALTAVA na §3: «qualquer dedo livre arrasta a câmara»).
bool TouchControls::lookPress(u32 slot, f32 x, f32 y, f32 aw, f32 ah) {
    if (lookSlot_ >= 0) {
        return false;   // já há UM dedo de olhar (a máquina de 1 stick)
    }
    if (lookMode <= 0) {
        return true;   // LIVRE — o de sempre (o main soma o delta cru ×1)
    }
    const f32 cx = lookX * aw;
    const f32 cy = lookY * ah;
    if (lookMode == 1) {
        const f32 hw = lookW * aw * 0.5f;
        const f32 hh = lookH * ah * 0.5f;
        if (x < cx - hw || x > cx + hw || y < cy - hh || y > cy + hh) {
            return false;   // fora da zona dedicada
        }
    } else {
        const f32 r = 75.0f * (size > 0.05f ? size : 0.05f) * 1.3f;
        const f32 dx = x - cx;
        const f32 dy = y - cy;
        if (std::sqrt(dx * dx + dy * dy) > r) {
            return false;   // fora do stick direito
        }
    }
    lookSlot_ = static_cast<i32>(slot);
    lookBaseX_ = cx;   // o knob nasce no CENTRO do stick (mode 2)
    lookBaseY_ = cy;
    lookKnobX_ = 0.0f;
    lookKnobY_ = 0.0f;
    (void)x;
    (void)y;
    return true;
}

void TouchControls::lookMove(u32 slot, f32 x, f32 y) {
    if (lookSlot_ < 0 || static_cast<i32>(slot) != lookSlot_) {
        return;
    }
    if (lookMode == 2) {
        // o knob do stick segue o dedo com clamp ao raio (o desenho do
        // OLHAR — o delta em si soma o main ao g_lookDx/Dy)
        const f32 r = 75.0f * (size > 0.05f ? size : 0.05f);
        f32 kx = x - lookBaseX_;
        f32 ky = y - lookBaseY_;
        const f32 len = std::sqrt(kx * kx + ky * ky);
        if (len > r) {
            kx *= r / len;
            ky *= r / len;
        }
        lookKnobX_ = kx;
        lookKnobY_ = ky;
    }
}

void TouchControls::lookEnd(u32 slot) {
    if (lookSlot_ >= 0 && static_cast<i32>(slot) == lookSlot_) {
        lookSlot_ = -1;
        lookKnobX_ = 0.0f;
        lookKnobY_ = 0.0f;
    }
}

// o rect/zona para o DESENHO (coords da ÁREA ÚTIL): mode 1 → o rect TOTAL
// w×h centrado em lookX/lookY; mode 2 → o círculo do stick (w=h=2×raio)
void TouchControls::lookLayoutFor(f32 aw, f32 ah, f32& cx, f32& cy,
                                   f32& w, f32& h) const {
    cx = lookX * aw;
    cy = lookY * ah;
    if (lookMode == 2) {
        const f32 r = 75.0f * (size > 0.05f ? size : 0.05f);
        w = 2.0f * r;
        h = 2.0f * r;
    } else {
        w = lookW * aw;
        h = lookH * ah;
    }
}

} // namespace vv
