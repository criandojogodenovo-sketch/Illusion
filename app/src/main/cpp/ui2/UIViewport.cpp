// ui2/UIViewport.cpp — ILLUSION UI 2.0 (FASE 2): o resolvedor de viewport.
//
// AS FÓRMULAS (a matemática do Expand, afervada nos testes com 16:9,
// 20:9-ish largo, 4:3 e 9:16 alto):
//   scale       = min(viewportW / refW, viewportH / refH)          (uniforme)
//   visibleW/H  = viewportW/H ÷ scale                             (lógico)
//   origin físico= ((viewportW − refW·scale)/2, (viewportH − refH·scale)/2)
//   to_logical  = (físico − origem) ÷ escala
//   to_physical = origem + lógico · escala
// O palco fica CENTRADO no viewport: no eixo estreito cola exactamente
// nas margens; no eixo largo SOBRA área lógica (dos dois lados, simétrica)
// — o Expand revela mundo, nunca deforma nem corta o 1280×720.
#include "ui2/UIViewport.h"

namespace vv {
namespace ui2 {

ViewportResolver::ViewportResolver(LogicalResolution ref) noexcept {
    set_reference(ref);
    set_viewport(ref.width, ref.height);   // até nova ordem: 1:1 com o palco
}

void ViewportResolver::set_reference(LogicalResolution ref) noexcept {
    if (ref.width > 0.f && ref.height > 0.f) {
        ref_ = ref;
    }
    bump();
    recompute();
}

void ViewportResolver::set_viewport(float largura, float altura) noexcept {
    if (largura > 0.f) viewport_w_ = largura;
    if (altura  > 0.f) viewport_h_ = altura;
    bump();
    recompute();
}

void ViewportResolver::set_safe_area(const SafeAreaInsets& insets) noexcept {
    safe_.top    = sane0(insets.top);
    safe_.right  = sane0(insets.right);
    safe_.bottom = sane0(insets.bottom);
    safe_.left   = sane0(insets.left);
    bump();   // sem recompute: os insets não mexem na escala/origem
}

void ViewportResolver::recompute() noexcept {
    const float ref_w = ref_.width;
    const float ref_h = ref_.height;
    if (!(viewport_w_ > 0.f) || !(viewport_h_ > 0.f)) {
        scale_ = 1.f;
        origin_ = {0.f, 0.f};
        visible_w_ = ref_w;
        visible_h_ = ref_h;
        return;
    }
    // Expand: a escala uniforme que CABE o palco inteiro — o mínimo dos
    // dois eixos (o outro eixo fica com folga, não com distorção).
    const float sx = viewport_w_ / ref_w;
    const float sy = viewport_h_ / ref_h;
    scale_ = (sx < sy) ? sx : sy;
    if (!(scale_ > 0.f) || scale_ != scale_) {
        scale_ = 1.f;
        origin_ = {0.f, 0.f};
        visible_w_ = ref_w;
        visible_h_ = ref_h;
        return;
    }
    // A área lógica visível e a origem física do palco (centrado).
    visible_w_ = viewport_w_ / scale_;
    visible_h_ = viewport_h_ / scale_;
    origin_.x = (viewport_w_ - ref_w * scale_) * 0.5f;
    origin_.y = (viewport_h_ - ref_h * scale_) * 0.5f;
}

Rect ViewportResolver::reference() const noexcept {
    Rect r;
    r.pos = {0.f, 0.f};
    r.size = {ref_.width, ref_.height};
    return r;
}

Rect ViewportResolver::logical_visible() const noexcept {
    Rect r;
    // o canto físico (0,0) em lógico — dá a margem negativa do Expand
    r.pos = to_logical(0.f, 0.f);
    r.size = {visible_w_, visible_h_};
    return r;
}

Rect ViewportResolver::safe_area_logical() const noexcept {
    // a caixa física segura, convertida para o frame lógico
    const float pl = safe_.left;
    const float pr = (viewport_w_ > safe_.right) ? (viewport_w_ - safe_.right)
                                                 : viewport_w_;
    const float pt = safe_.top;
    const float pb = (viewport_h_ > safe_.bottom) ? (viewport_h_ - safe_.bottom)
                                                  : viewport_h_;
    const Vec2 sup = to_logical(pl, pt);
    const Vec2 inf = to_logical(pr, pb);
    Rect r;
    r.pos = sup;
    r.size.w = (inf.x > sup.x) ? (inf.x - sup.x) : 0.f;
    r.size.h = (inf.y > sup.y) ? (inf.y - sup.y) : 0.f;
    return r;
}

bool ViewportResolver::reference_visible() const noexcept {
    const Rect vis = logical_visible();
    const Rect ref = reference();
    return ref.left() >= vis.left() && ref.right() <= vis.right() &&
           ref.top() >= vis.top() && ref.bottom() <= vis.bottom();
}

Vec2 ViewportResolver::to_logical(float px, float py) const noexcept {
    return {(px - origin_.x) / scale_, (py - origin_.y) / scale_};
}

Vec2 ViewportResolver::to_physical(float lx, float ly) const noexcept {
    return {origin_.x + lx * scale_, origin_.y + ly * scale_};
}

} // namespace ui2
} // namespace vv
