#pragma once
// ui/ColliderGizmo.h — 1.2.31: OS COLISORES VISÍVEIS (o gizmo que a 1.2.6
// adiou — STATE §3). O pedido do dono: «desenha no viewport do editor o
// contorno (wireframe) de cada componente Collider (todos os formatos),
// respeitando offset, tamanho, rotação e transformações do pai».
//
// O MODELO (o molde do LightGizmo — o ÚNICO desenho de wireframe 3D da
// casa): a geometria de CADA Shape nasce no espaço LOCAL do TIC (o
// center/halfExtents/radius/halfHeight/rot do Collider.h), viaja pela
// matriz `world` do Transform3D (que JÁ compõe o pai — world =
// parentWorld ∘ TRS desde a 0.12-V, a FONTE ÚNICA do TransformSystem),
// projeta ao ecrã pelo `gizmo::projectPoint` e recorta pelo
// `gizmo::clipLine` (a fonte única 1.2.31 — o mesmo recorte do
// LightGizmo). As linhas entram NO BATCH DE SOLIDS da UI (o drawLine do
// UiContext — o MESMO batch dos gizmos de sempre: SEM blur por frame,
// SEM estado GL novo, SEM 2.º passe).
//
// AS REGRAS (cada uma com pin no harness):
//   · os 4 FORMATOS: caixa/OBB (12 arestas), esfera (3 anéis de 24
//     segmentos = 72), cápsula (2 anéis + 4 geradoras = 52);
//   · SÓLIDO vs TRIGGER: cores DIFERENTES (theme::COLLIDER_SOLID verde /
//     theme::COLLIDER_TRIGGER laranja — conteúdo 3D, a exceção
//     documentada dos eixos do gizmo);
//   · o TIC SELECCIONADO destaca-se (theme::COLLIDER_SELECTED ciano +
//     traço ×1.6 — o dono acha O colisor entre os da cena);
//   · SÓ no EDITOR 3D (nunca em Play, nunca no modo UI — o contrato do
//     lightgizmo::draw; «desligado no Play» é ESTRUTURAL);
//   · TIC inativo/invisível ou componente inativo NÃO desenha (o
//     contrato dos passes de sempre);
//   · o INSPECTOR à hora: o collect lê o componente VIVO a cada frame
//     (editar center/halfExtents/rot muda o gizmo NO frame seguinte —
//     o pin muda um campo e vê os segmentos mexerem).
//
// GL-free / Android-free: o `collect` é PURO (o harness conta segmentos
// e afere cores SEM GPU — os números de §provas do relatório nascem
// AQUI); o `draw` é a ligação ao UiContext (o main chama).
#include <cmath>
#include <vector>

#include "components/Collider.h"
#include "components/Transform3D.h"
#include "core/Scene.h"
#include "ui/Gizmo.h"
#include "ui/Theme.h"
#include "ui/UiContext.h"

namespace vv::collidergizmo {

// um segmento de ecrã (a saida do collect — o harness aferra SEM GPU)
struct Segment {
    f32 ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;   // ecrã (topo-esq.)
    f32 color[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    f32 stroke = 1.0f;
    bool trigger = false;
    bool selected = false;
};

// a tabela de cores por (trigger, selected) — exposta p/ os pins
inline const f32* colorOf(bool trigger, bool selected) {
    return selected ? theme::kTheme.colliderSelected
                    : (trigger ? theme::kTheme.colliderTrigger
                               : theme::kTheme.colliderSolid);
}

// o traço base (o MESMO do LightGizmo — 0.85dp; o seleccionado ×1.6)
inline f32 strokeOf(bool selected) {
    return theme::dp(0.85f) * (selected ? 1.6f : 1.0f);
}

namespace detail {

// um vértice LOCAL do shape → MUNDO (a matriz do TIC já traz o pai)
inline Vec3 worldPoint(const Mat4& world, const Vec3& local) {
    f32 out[4];
    Mat4::transformPoint4(world, local, out);
    // w != 1 só com projeção — a world é afim; a defesa é honesta
    if (out[3] != 0.0f && std::isfinite(out[3])) {
        return Vec3{out[0] / out[3], out[1] / out[3], out[2] / out[3]};
    }
    return Vec3{out[0], out[1], out[2]};
}

// as 12 ARESTAS de uma caixa (AABB local do Box; OBB aplica o rot do
// shape ANTES do offset — center + rot·(±half))
inline void boxEdges(const ColliderComp::Shape& s, const Mat4& world,
                     const Mat4& vp, const UiRect& rect, f32 pad,
                     const f32* color, f32 stroke, bool trigger,
                     bool selected, std::vector<Segment>& out) {
    const Vec3 h = s.halfExtents;
    Vec3 c[8];
    int i = 0;
    for (int sz = -1; sz <= 1; sz += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            for (int sx = -1; sx <= 1; sx += 2) {
                const Vec3 corner{s.halfExtents.x * static_cast<f32>(sx),
                                  h.y * static_cast<f32>(sy),
                                  h.z * static_cast<f32>(sz)};
                // OBB: a orientação LOCAL do shape (Quat::rotate); Box:
                // identity — a MESMA conta (o quat identity é no-op)
                c[i++] = worldPoint(
                    world, s.center + s.rot.rotate(corner));
            }
        }
    }
    // as 12 arestas: os 4 anéis (topo/fundo) + 4 verticais
    static const int pairs[12][2] = {
        {0, 1}, {1, 3}, {3, 2}, {2, 0},      // anel y- (sz=-1)
        {4, 5}, {5, 7}, {7, 6}, {6, 4},      // anel y+ (sz=+1)
        {0, 4}, {1, 5}, {2, 6}, {3, 7},      // verticais
    };
    for (const auto& pr : pairs) {
        f32 ax, ay, bx, by;
        if (gizmo::projectPoint(vp, c[pr[0]], rect.w, rect.h, ax, ay,
                                rect.x, rect.y) &&
            gizmo::projectPoint(vp, c[pr[1]], rect.w, rect.h, bx, by,
                                rect.x, rect.y) &&
            gizmo::clipLine(ax, ay, bx, by, rect, pad)) {
            Segment seg;
            seg.ax = ax; seg.ay = ay; seg.bx = bx; seg.by = by;
            seg.color[0] = color[0]; seg.color[1] = color[1];
            seg.color[2] = color[2]; seg.color[3] = color[3];
            seg.stroke = stroke;
            seg.trigger = trigger;
            seg.selected = selected;
            out.push_back(seg);
        }
    }
}

// um ANEL no plano (u,v) com centro/radius — 24 segmentos (o passo do
// LightGizmo; a esfera 3 anéis, a cápsula 2)
inline void ring(const Vec3& center, const Vec3& u, const Vec3& v,
                 f32 radius, const Mat4& world, const Mat4& vp,
                 const UiRect& rect, f32 pad, const f32* color,
                 f32 stroke, bool trigger, bool selected,
                 std::vector<Segment>& out) {
    if (!std::isfinite(radius) || radius <= 0.0f) return;
    constexpr int segments = 24;
    const auto sample = [&](int k) {
        const f32 a = 6.28318530718f * static_cast<f32>(k) / segments;
        return worldPoint(world,
                          center + (u * std::cos(a) + v * std::sin(a)) *
                                       radius);
    };
    Vec3 prev = sample(0);
    for (int k = 1; k <= segments; ++k) {
        const Vec3 next = sample(k);
        f32 ax, ay, bx, by;
        if (gizmo::projectPoint(vp, prev, rect.w, rect.h, ax, ay,
                                rect.x, rect.y) &&
            gizmo::projectPoint(vp, next, rect.w, rect.h, bx, by,
                                rect.x, rect.y) &&
            gizmo::clipLine(ax, ay, bx, by, rect, pad)) {
            Segment seg;
            seg.ax = ax; seg.ay = ay; seg.bx = bx; seg.by = by;
            seg.color[0] = color[0]; seg.color[1] = color[1];
            seg.color[2] = color[2]; seg.color[3] = color[3];
            seg.stroke = stroke;
            seg.trigger = trigger;
            seg.selected = selected;
            out.push_back(seg);
        }
        prev = next;
    }
}

} // namespace detail

// COLETA os segmentos de TODOS os colisores visíveis da cena (PURO — o
// harness pina sem GPU; o `draw` chama ISTO). `vp` = a matriz do editor,
// `rect` = o rect da viewport (o MESMO par dos gizmos de sempre).
inline void collect(const Scene& scene, Handle selected, const Mat4& vp,
                    const UiRect& rect, std::vector<Segment>& out) {
    if (rect.w <= 1.0f || rect.h <= 1.0f) return;
    const auto& cols = scene.components().colliders();
    const auto& trs = scene.components().transforms();
    for (u32 i = 0; i < cols.size(); ++i) {
        const Handle h = cols.owner(i);
        const Tic* t = scene.get(h);
        const ColliderComp& cc = cols.at(i);
        const Transform3D* tr = trs.find(h);
        // o contrato dos passes: TIC inativo/invisível não desenha (o
        // ColliderComp não tem campo «ativa» — as suas opções são POR
        // SHAPE: o trigger troca a COR, não a existência)
        if (!t || !t->active || !t->visible || !tr) {
            continue;
        }
        const bool sel = h.index == selected.index &&
                         h.generation == selected.generation;
        const f32* color = colorOf(false, sel);
        const f32 stroke = strokeOf(sel);
        const f32 pad = stroke * 0.5f;
        for (const ColliderComp::Shape& s : cc.shapes) {
            const f32* c = colorOf(s.trigger, sel);
            switch (s.form) {
                case ColliderComp::Form::Box:
                case ColliderComp::Form::OBB:
                    detail::boxEdges(s, tr->world, vp, rect, pad, c,
                                     stroke, s.trigger, sel, out);
                    break;
                case ColliderComp::Form::Sphere:
                    // 3 anéis nos planos principais (o molde da luz POINT)
                    detail::ring(s.center, {1, 0, 0}, {0, 1, 0}, s.radius,
                                 tr->world, vp, rect, pad, c, stroke,
                                 s.trigger, sel, out);
                    detail::ring(s.center, {1, 0, 0}, {0, 0, 1}, s.radius,
                                 tr->world, vp, rect, pad, c, stroke,
                                 s.trigger, sel, out);
                    detail::ring(s.center, {0, 1, 0}, {0, 0, 1}, s.radius,
                                 tr->world, vp, rect, pad, c, stroke,
                                 s.trigger, sel, out);
                    break;
                case ColliderComp::Form::Capsule: {
                    // 2 anéis nas tampas + 4 geradoras (o eixo é o Y local
                    // do shape — o MESMO do phys::Capsule)
                    const Vec3 up{0.0f, s.halfHeight, 0.0f};
                    const Vec3 a = s.center - up;
                    const Vec3 b = s.center + up;
                    detail::ring(a, {1, 0, 0}, {0, 0, 1}, s.radius,
                                 tr->world, vp, rect, pad, c, stroke,
                                 s.trigger, sel, out);
                    detail::ring(b, {1, 0, 0}, {0, 0, 1}, s.radius,
                                 tr->world, vp, rect, pad, c, stroke,
                                 s.trigger, sel, out);
                    for (const Vec3& dir :
                         {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 0, 1},
                          Vec3{0, 0, -1}}) {
                        f32 ax, ay, bx, by;
                        const Vec3 pa = detail::worldPoint(
                            tr->world, a + dir * s.radius);
                        const Vec3 pb = detail::worldPoint(
                            tr->world, b + dir * s.radius);
                        if (gizmo::projectPoint(vp, pa, rect.w, rect.h,
                                                ax, ay, rect.x, rect.y) &&
                            gizmo::projectPoint(vp, pb, rect.w, rect.h,
                                                bx, by, rect.x, rect.y) &&
                            gizmo::clipLine(ax, ay, bx, by, rect, pad)) {
                            Segment seg;
                            seg.ax = ax; seg.ay = ay;
                            seg.bx = bx; seg.by = by;
                            seg.color[0] = c[0]; seg.color[1] = c[1];
                            seg.color[2] = c[2]; seg.color[3] = c[3];
                            seg.stroke = stroke;
                            seg.trigger = s.trigger;
                            seg.selected = sel;
                            out.push_back(seg);
                        }
                    }
                    break;
                }
            }
        }
    }
}

// O DRAW (o main chama com o MESMO par vp/rect dos gizmos; as linhas
// entram NO BATCH de solids da UI — o custo é o do gizmo de sempre)
inline void draw(UiContext& ui, const Scene& scene, Handle selected,
                 const Mat4& vp, const UiRect& rect) {
    std::vector<Segment> segs;
    collect(scene, selected, vp, rect, segs);
    for (const Segment& s : segs) {
        ui.drawLine(s.ax, s.ay, s.bx, s.by, s.stroke, s.color);
    }
}

// o CONTAGEM por formato (as constantes dos pins — uma só fonte)
inline u32 boxSegmentCount() { return 12; }
inline u32 sphereSegmentCount() { return 3u * 24u; }
inline u32 capsuleSegmentCount() { return 2u * 24u + 4u; }

} // namespace vv::collidergizmo
