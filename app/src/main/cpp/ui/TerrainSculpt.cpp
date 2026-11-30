// ui/TerrainSculpt.cpp — a ESCULTURA DO TERRENO (fase/terreno T2) — as
// funções com estado/implementação real (o molde ui/CamGizmo.cpp).
#include "ui/TerrainSculpt.h"

#include "core/Scene.h"
#include "core/UndoStack.h"   // nextUndoSeq (o relógio partilhado)
#include "ui/EditorUi.h"      // UiContext + drawLine + projectPoint
#include "ui/Gizmo.h"
#include "ui/Theme.h"
#include "platform/EngineLog.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace vv {
namespace terrain {

// ---- o raio do pixel ---------------------------------------------------------
void viewportRay(const Camera& cam, f32 px, f32 py, f32 vw, f32 vh, Vec3& outO,
                 Vec3& outD) {
    outO = cam.eye();
    const f32 aspect = (vw > 0.0f && vh > 0.0f) ? vw / vh : 1.0f;
    const f32 ndcX = (vw > 0.0f) ? (px / vw) * 2.0f - 1.0f : 0.0f;
    const f32 ndcY = (vh > 0.0f) ? 1.0f - (py / vh) * 2.0f : 0.0f;
    const f32 tanF = std::tan(cam.fovY * 0.5f);
    // forward = normalize(target − eye); right/up da base pura da casa
    Vec3 fwd{cam.target.x - outO.x, cam.target.y - outO.y,
             cam.target.z - outO.z};
    const f32 fl = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y + fwd.z * fwd.z);
    if (fl > 1e-6f) {
        fwd.x /= fl;
        fwd.y /= fl;
        fwd.z /= fl;
    } else {
        fwd = Vec3{0.0f, 0.0f, -1.0f};
    }
    const Vec3 right = camRightVec(cam.yaw);
    const Vec3 up = camUpVec(cam.yaw, cam.pitch);
    outD = Vec3{fwd.x + right.x * ndcX * tanF * aspect +
                    up.x * ndcY * tanF,
                fwd.y + right.y * ndcX * tanF * aspect + up.y * ndcY * tanF,
                fwd.z + right.z * ndcX * tanF * aspect +
                    up.z * ndcY * tanF};
    const f32 dl = std::sqrt(outD.x * outD.x + outD.y * outD.y +
                            outD.z * outD.z);
    if (dl > 1e-6f) {
        outD.x /= dl;
        outD.y /= dl;
        outD.z /= dl;
    }
}

// ---- o raycast contra o heightfield -------------------------------------------
SculptHit raycastLocal(const TerrainComp& tc, const Transform3D& tr,
                        const Vec3& rayO, const Vec3& rayD) {
    SculptHit out;
    if (!tc.gridOk()) {
        return out;
    }
    // MUNDO → LOCAL: v_local = conjRot((v − pos)/scale) — o world é T·R·S.
    // (o Quat da casa é {x,y,z,w} — o conjugado nega os EIXOS, não o escalar;
    // a lição do pin: a ordem errada era uma rotação de 180° silenciosa)
    const Quat conj{-tr.rot.x, -tr.rot.y, -tr.rot.z, tr.rot.w};
    const Vec3 o{
        conj.rotate(Vec3{rayO.x - tr.pos.x, rayO.y - tr.pos.y,
                         rayO.z - tr.pos.z})
            .x /
            (tr.scale.x != 0.0f ? tr.scale.x : 1.0f),
        conj.rotate(Vec3{rayO.x - tr.pos.x, rayO.y - tr.pos.y,
                         rayO.z - tr.pos.z})
            .y /
            (tr.scale.y != 0.0f ? tr.scale.y : 1.0f),
        conj.rotate(Vec3{rayO.x - tr.pos.x, rayO.y - tr.pos.y,
                         rayO.z - tr.pos.z})
            .z /
            (tr.scale.z != 0.0f ? tr.scale.z : 1.0f)};
    const Vec3 dr = conj.rotate(rayD);
    const Vec3 d{dr.x / (tr.scale.x != 0.0f ? tr.scale.x : 1.0f),
                 dr.y / (tr.scale.y != 0.0f ? tr.scale.y : 1.0f),
                 dr.z / (tr.scale.z != 0.0f ? tr.scale.z : 1.0f)};
    const f32 dl = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (!(dl > 1e-6f)) {
        return out;
    }
    const Vec3 dn{d.x / dl, d.y / dl, d.z / dl};

    // o SLAB do AABB local (o t-range do raio dentro da caixa)
    f32 mn[3], mx[3];
    tc.localAABB(mn, mx);
    f32 tEnter = 0.0f;
    f32 tExit = 1e30f;
    const f32 oArr[3] = {o.x, o.y, o.z};
    const f32 dArr[3] = {dn.x, dn.y, dn.z};
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(dArr[i]) < 1e-8f) {
            if (oArr[i] < mn[i] || oArr[i] > mx[i]) {
                return out;   // paralelo e fora — MISS barato
            }
            continue;
        }
        f32 t0 = (mn[i] - oArr[i]) / dArr[i];
        f32 t1 = (mx[i] - oArr[i]) / dArr[i];
        if (t0 > t1) {
            const f32 tmp = t0;
            t0 = t1;
            t1 = tmp;
        }
        if (t0 > tEnter) tEnter = t0;
        if (t1 < tExit) tExit = t1;
        if (tEnter > tExit) {
            return out;   // fora da caixa — MISS
        }
    }
    if (tEnter < 0.0f) tEnter = 0.0f;
    if (tExit < tEnter) {
        return out;
    }

    // o olho JÁ por baixo da superfície → acerto imediato em t=0
    const f32 h0 = tc.heightAtLocal(o.x, o.z);
    if (o.y - h0 <= 0.0f && o.x >= mn[0] && o.x <= mx[0] && o.z >= mn[2] &&
        o.z <= mx[2]) {
        out.hit = true;
        out.lx = o.x;
        out.lz = o.z;
        out.h = h0;
        return out;
    }

    // a MARCHA (passo step()/2 — nunca salta uma célula) + BISSEÇÃO 8.
    // A janela ganha ±1 passo de MARGEM: o AABB do terreno FLAT é
    // DEGENERADO em Y (mn.y == mx.y) e o cruzamento cai EXATAMENTE na
    // fronteira do slab — a margem cobre o arredondamento do float (o
    // pin do raio inclinado apanhou o fio da navalha).
    const f32 step = std::max(tc.step() * 0.5f, 1e-3f);
    const f32 tEnd = tExit + step * 2.0f;
    f32 tPrev = tEnter;
    f32 prevDelta = 1e30f;
    for (f32 t = (tEnter > step ? tEnter - step : 0.0f); t <= tEnd;
         t += step) {
        const f32 px = o.x + dn.x * t;
        const f32 pz = o.z + dn.z * t;
        if (px < mn[0] || px > mx[0] || pz < mn[2] || pz > mx[2]) {
            tPrev = t;
            prevDelta = 1e30f;
            continue;
        }
        const f32 delta = (o.y + dn.y * t) - tc.heightAtLocal(px, pz);
        if (delta <= 0.0f) {
            // cruzou: bisseção em [tPrev, t]
            f32 a = tPrev;
            f32 b = t;
            if (prevDelta <= 1e29f) {
                for (int it = 0; it < 8; ++it) {
                    const f32 m = (a + b) * 0.5f;
                    const f32 mxp = o.x + dn.x * m;
                    const f32 mzp = o.z + dn.z * m;
                    const f32 md =
                        (o.y + dn.y * m) - tc.heightAtLocal(mxp, mzp);
                    if (md <= 0.0f) {
                        b = m;
                    } else {
                        a = m;
                    }
                }
            }
            const f32 tt = (a + b) * 0.5f;
            out.hit = true;
            out.lx = o.x + dn.x * tt;
            out.lz = o.z + dn.z * tt;
            out.h = tc.heightAtLocal(out.lx, out.lz);
            return out;
        }
        tPrev = t;
        prevDelta = delta;
    }
    return out;
}

// ---- o undo POR RECT ----------------------------------------------------------
namespace {

// copia o rect [x0..x1]×[z0..z1] da grelha (row-major por [z*W+x]) —
// fase/terreno T3: as ALTURAS e os PESOS (o vazio = intocado, pula o undo)
void copyRegion(const TerrainComp& tc, u32 x0, u32 z0, u32 x1, u32 z1,
                SculptGrid& out) {
    const u32 w = (x1 >= x0) ? (x1 - x0 + 1) : 0;
    const u32 h = (z1 >= z0) ? (z1 - z0 + 1) : 0;
    if (w == 0 || h == 0 || x1 >= tc.gridX() || z1 >= tc.gridZ()) {
        out = SculptGrid{};
        return;
    }
    out.h.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
    for (u32 z = z0; z <= z1; ++z) {
        std::memcpy(&out.h[static_cast<size_t>(z - z0) * w],
                    &tc.heights[static_cast<size_t>(z) * tc.gridX() + x0],
                    static_cast<size_t>(w) * sizeof(f32));
    }
    for (u32 k = 0; k < TerrainComp::kTexLayers - 1; ++k) {
        if (tc.w[k].size() != tc.heights.size()) {
            out.w[k].clear();
            continue;
        }
        out.w[k].resize(static_cast<size_t>(w) * static_cast<size_t>(h));
        for (u32 z = z0; z <= z1; ++z) {
            std::memcpy(&out.w[k][static_cast<size_t>(z - z0) * w],
                        &tc.w[k][static_cast<size_t>(z) * tc.gridX() + x0],
                        static_cast<size_t>(w) * sizeof(f32));
        }
    }
}

// escreve o rect de volta (só com o tamanho EXATO — nunca fora da grelha)
bool applyRegion(TerrainComp& tc, const char* why, u32 x0, u32 z0, u32 x1,
                 u32 z1, const SculptGrid& g) {
    const u32 w = (x1 >= x0) ? (x1 - x0 + 1) : 0;
    const u32 h = (z1 >= z0) ? (z1 - z0 + 1) : 0;
    const size_t want = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (w == 0 || h == 0 || x1 >= tc.gridX() || z1 >= tc.gridZ()) {
        elog::warn("terreno: undo %s RECUSADO (rect %u×%u fora da grelha "
                   "%u×%u)",
                   why, x1 - x0 + 1u, z1 - z0 + 1u, tc.gridX(), tc.gridZ());
        return false;
    }
    bool touched = false;
    if (g.h.size() == want) {
        for (u32 z = z0; z <= z1; ++z) {
            for (u32 x = x0; x <= x1; ++x) {
                // setHeight (marca os chunks vizinhos — as NORMAIS mudam)
                tc.setHeight(x, z,
                            g.h[static_cast<size_t>(z - z0) * w +
                                  static_cast<size_t>(x - x0)]);
            }
        }
        touched = true;
    }
    for (u32 k = 0; k < TerrainComp::kTexLayers - 1; ++k) {
        if (g.w[k].size() != want ||
            tc.w[k].size() != tc.heights.size()) {
            continue;
        }
        for (u32 z = z0; z <= z1; ++z) {
            for (u32 x = x0; x <= x1; ++x) {
                tc.setWeight(k + 1, x, z,
                             g.w[k][static_cast<size_t>(z - z0) * w +
                                    static_cast<size_t>(x - x0)]);
            }
        }
        touched = true;
    }
    if (!touched) {
        elog::warn("terreno: undo %s RECUSADO (rect %u×%u não bate com os "
                   "dados)",
                   why, w, h);
        return false;
    }
    return true;
}

// resolve o TIC da op (handle VIVO primeiro, senão o NOME — o padrão
// restoreTic do UndoStack)
Tic* resolveTic(Scene& scene, const SculptUndoOp& op) {
    if (Tic* t = scene.get(op.handle)) {
        return t;
    }
    const Handle h = scene.find(op.name);
    return h.valid() ? scene.get(h) : nullptr;
}

} // namespace

bool SculptUndoStack::push(Handle tic, const char* ticName, u32 x0, u32 z0,
                            u32 x1, u32 z1, const SculptGrid& before,
                            const SculptGrid& after) {
    if (before.empty() || before.floats() != after.floats()) {
        return false;
    }
    const size_t need = before.floats() * sizeof(f32) * 2u;
    if (need > kMaxBytes) {
        elog::warn("terreno: a pincelada de %zu KB não cabe no orçamento "
                   "do undo (%zu KB) — fica SEM undo",
                   need / 1024u, kMaxBytes / 1024u);
        return false;
    }
    // come a cauda do redo
    while (count_ > cursor_) {
        bytes_ -= (ops_[count_ - 1].before.floats() +
                   ops_[count_ - 1].after.floats()) * sizeof(f32);
        ops_[count_ - 1] = SculptUndoOp{};
        --count_;
    }
    // expulsa os mais velhos até caber (o ring honesto por BYTES)
    while (count_ > 0 && bytes_ + need > kMaxBytes) {
        bytes_ -= (ops_[0].before.floats() + ops_[0].after.floats()) *
                  sizeof(f32);
        for (u32 i = 1; i < count_; ++i) {
            ops_[i - 1] = std::move(ops_[i]);
        }
        ops_[count_ - 1] = SculptUndoOp{};
        --count_;
        if (cursor_ > 0) --cursor_;
    }
    if (count_ >= kCap) {
        bytes_ -= (ops_[0].before.floats() + ops_[0].after.floats()) *
                  sizeof(f32);
        for (u32 i = 1; i < count_; ++i) {
            ops_[i - 1] = std::move(ops_[i]);
        }
        ops_[count_ - 1] = SculptUndoOp{};
        --count_;
        if (cursor_ > 0) --cursor_;
    }
    SculptUndoOp& op = ops_[count_];
    op.handle = tic;
    std::snprintf(op.name, sizeof(op.name), "%s",
                  ticName ? ticName : "");
    op.x0 = x0;
    op.z0 = z0;
    op.x1 = x1;
    op.z1 = z1;
    op.before = before;
    op.after = after;
    op.seq = editor::nextUndoSeq();
    op.valid = true;
    ++count_;
    ++cursor_;
    bytes_ += need;
    return true;
}

Handle SculptUndoStack::undo(Scene& scene) {
    if (!canUndo()) {
        return Handle::invalid();
    }
    SculptUndoOp& op = ops_[cursor_ - 1];
    Tic* t = resolveTic(scene, op);
    TerrainComp* tc = t ? t->getComponent<TerrainComp>() : nullptr;
    if (!tc) {
        elog::warn("terreno: o undo da pincelada perdeu o TIC '%s'",
                   op.name);
        --cursor_;
        return Handle::invalid();
    }
    const Handle h = t->handle;
    if (applyRegion(*tc, "undo", op.x0, op.z0, op.x1, op.z1, op.before)) {
        --cursor_;
        return h;
    }
    --cursor_;
    return Handle::invalid();
}

Handle SculptUndoStack::redo(Scene& scene) {
    if (!canRedo()) {
        return Handle::invalid();
    }
    SculptUndoOp& op = ops_[cursor_];
    Tic* t = resolveTic(scene, op);
    TerrainComp* tc = t ? t->getComponent<TerrainComp>() : nullptr;
    if (!tc) {
        elog::warn("terreno: o redo da pincelada perdeu o TIC '%s'",
                   op.name);
        ++cursor_;
        return Handle::invalid();
    }
    const Handle h = t->handle;
    if (applyRegion(*tc, "redo", op.x0, op.z0, op.x1, op.z1, op.after)) {
        ++cursor_;
        return h;
    }
    ++cursor_;
    return Handle::invalid();
}

// ---- a máquina de estados do gesto --------------------------------------------
u32 sculptFeed(SculptFeed& f, SculptParams& p, TerrainComp& tc,
               const Transform3D& tr, const Tic& tic, const Camera& cam,
               const UiRect& view, const InputState& in,
               SculptUndoStack& undo) {
    (void)tc;   // o stamp toca-a; aqui só a geometria
    f.radiusDirty = false;
    u32 claimed = 0;

    // o press do 1.º dedo (só dentro do rect do viewport)
    if (in.pressed(0)) {
        f32 px = 0.0f, py = 0.0f;
        in.pos(0, px, py);
        if (px >= view.x && px < view.x + view.w && py >= view.y &&
            py < view.y + view.h) {
            Vec3 ro, rd;
            viewportRay(cam, px - view.x, py - view.y, view.w, view.h, ro,
                        rd);
            const SculptHit hit = raycastLocal(tc, tr, ro, rd);
            if (hit.hit) {
                // ARMA: reclama o dedo; o tap continua sendo tap (não pinta
                // sem os kTapPx de arrasto — a seleção por toque vive)
                f.armed = true;
                f.stroking = false;
                f.pinching = false;
                f.startX = px;
                f.startY = py;
                f.curX = px;
                f.curY = py;
                f.haveLast = false;
                f.before = tc.heights;
                for (u32 k = 0; k < TerrainComp::kTexLayers - 1; ++k) {
                    f.beforeW[k] = tc.w[k];   // T3: os pesos idem
                }
                f.hitValid = true;
                f.hitLocal = Vec3{hit.lx, hit.h, hit.lz};
                // o LOCAL → MUNDO do anel (o eco visual)
                f32 clip[4];
                Mat4::transformPoint4(tr.world, f.hitLocal, clip);
                f.hitWorld = Vec3{clip[0] / (clip[3] != 0.0f ? clip[3] : 1.0f),
                                  clip[1] / (clip[3] != 0.0f ? clip[3] : 1.0f),
                                  clip[2] / (clip[3] != 0.0f ? clip[3] : 1.0f)};
            }
        }
    }

    if (!f.armed) {
        return 0;   // não reclamou nada — orbit/pick/tap seguem
    }
    claimed |= 1u;   // o dedo 0 é do terreno (enquanto armado)

    // o 2.º dedo: com pincelada a decorrer = PINCH DO RAIO; sem pincelada
    // = a CÂMARA é dona dos dois (desarma sem custo)
    if (in.pressed(1)) {
        if (f.stroking) {
            f32 x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
            in.pos(0, x0, y0);
            in.pos(1, x1, y1);
            const f32 dx = x1 - x0;
            const f32 dy = y1 - y0;
            f.pinching = true;
            f.pinchBase = std::sqrt(dx * dx + dy * dy);
            f.pinchBaseR = p.radius;
            if (f.pinchBase < 1.0f) {
                f.pinchBase = 1.0f;
            }
        } else {
            f.reset();   // o orbit/pinch de câmara quer os DOIS dedos
            return 0;
        }
    }

    if (f.pinching) {
        claimed |= 2u;   // os dois dedos são do pinch do raio
        f32 x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
        in.pos(0, x0, y0);
        in.pos(1, x1, y1);
        const f32 dx = x1 - x0;
        const f32 dy = y1 - y0;
        const f32 d = std::sqrt(dx * dx + dy * dy);
        if (in.released(1) || !in.down(1)) {
            // o 2.º dedo saiu — a pincelada retoma no próximo move
            f.pinching = false;
        } else if (d > 1.0f) {
            const f32 want = f.pinchBaseR * (d / f.pinchBase);
            if (want != p.radius) {
                p.radius = want;
                p.clampFields();
                f.radiusDirty = true;
            }
        }
        if (f.pinching) {
            return claimed;   // durante o pinch não se pinta
        }
    }

    // o move do dedo 0: o limiar kTapPx separa o tap (seleção) da pincelada
    if (in.down(0)) {
        in.pos(0, f.curX, f.curY);
        const f32 dx = f.curX - f.startX;
        const f32 dy = f.curY - f.startY;
        if (!f.stroking &&
            dx * dx + dy * dy >= scroll::kTapPx * scroll::kTapPx) {
            f.stroking = true;
        }
        // o dedo PARADO não volta a carimbar (só quando ANDOU — previsível);
        // e só carimba DENTRO do rect do viewport (o dedo numa painel é da UI)
        if (f.stroking && f.curX >= view.x && f.curX < view.x + view.w &&
            f.curY >= view.y && f.curY < view.y + view.h &&
            (!f.procValid || f.curX != f.procX || f.curY != f.procY)) {
            // o raio do PIXEL atual (coords locais ao rect)
            Vec3 ro, rd;
            viewportRay(cam, f.curX - view.x, f.curY - view.y, view.w,
                        view.h, ro, rd);
            const SculptHit hit = raycastLocal(tc, tr, ro, rd);
            if (hit.hit) {
                f.hitValid = true;
                f.hitLocal = Vec3{hit.lx, hit.h, hit.lz};
                f32 clip[4];
                Mat4::transformPoint4(tr.world, f.hitLocal, clip);
                f.hitWorld =
                    Vec3{clip[0] / (clip[3] != 0.0f ? clip[3] : 1.0f),
                         clip[1] / (clip[3] != 0.0f ? clip[3] : 1.0f),
                         clip[2] / (clip[3] != 0.0f ? clip[3] : 1.0f)};
                if (!f.haveLast) {
                    // o 1.º carimbo da pincelada: captura a altura alvo do
                    // NIVELAR (a superfície onde o dedo POUSOU)
                    f.flattenH = hit.h;
                    f.haveLast = true;
                    sculptStamp(tc, p, hit.lx, hit.lz, f.flattenH);
                } else {
                    sculptDrag(tc, p, f.lastLx, f.lastLz, hit.lx, hit.lz,
                               f.flattenH);
                }
                f.lastLx = hit.lx;
                f.lastLz = hit.lz;
            }
            // sem acerto no move: a pincelada CONTINUA (o dedo saiu do
            // terreno e voltou) — só não carimba. A posição PROCESSADA
            // marca-se SEMPRE (com ou sem acerto: o dedo ANDOU até aqui)
            f.procX = f.curX;
            f.procY = f.curY;
            f.procValid = true;
        }
    }

    // o release do dedo 0: FIM (com undo se algo mudou) ou CANCELAMENTO (tap)
    if (in.released(0)) {
        if (f.stroking) {
            // o rect tocado: a comparação before × agora das ALTURAS E DOS
            // PESOS (exata — apanha TUDO o que mudou)
            u32 x0 = 0, z0 = 0, x1 = 0, z1 = 0;
            bool any = false;
            const bool wOk =
                f.before.size() == tc.heights.size();
            if (wOk) {
                const u32 W = tc.gridX();
                const u32 H = tc.gridZ();
                for (u32 z = 0; z < H; ++z) {   // TODAS as linhas (o rect é exato)
                    for (u32 x = 0; x < W; ++x) {
                        const size_t i = static_cast<size_t>(z) * W + x;
                        bool ch = f.before[i] != tc.heights[i];
                        for (u32 k = 0; k < TerrainComp::kTexLayers - 1 && !ch;
                             ++k) {
                            ch = f.beforeW[k].size() == tc.heights.size() &&
                                 f.beforeW[k][i] != tc.w[k][i];
                        }
                        if (ch) {
                            if (!any) {
                                x0 = x1 = x;
                                z0 = z1 = z;
                                any = true;
                            } else {
                                if (x < x0) x0 = x;
                                if (x > x1) x1 = x;
                                if (z < z0) z0 = z;
                                if (z > z1) z1 = z;
                            }
                        }
                    }
                }
            }
            if (any) {
                SculptGrid b, a;
                copyRegion(tc, x0, z0, x1, z1, a);   // o DEPOIS da grelha
                // o ANTES da região (das cópias integrais da pincelada)
                const u32 w = x1 - x0 + 1;
                const u32 W = tc.gridX();
                const size_t want = static_cast<size_t>(w) *
                                    static_cast<size_t>(z1 - z0 + 1);
                b.h.assign(want, 0.0f);
                for (u32 k = 0; k < TerrainComp::kTexLayers - 1; ++k) {
                    b.w[k].assign(want, 0.0f);
                }
                for (u32 z = z0; z <= z1; ++z) {
                    for (u32 x = x0; x <= x1; ++x) {
                        const size_t src = static_cast<size_t>(z) * W + x;
                        const size_t dst = static_cast<size_t>(z - z0) * w +
                                           static_cast<size_t>(x - x0);
                        b.h[dst] = f.before[src];
                        for (u32 k = 0; k < TerrainComp::kTexLayers - 1; ++k) {
                            if (f.beforeW[k].size() == f.before.size()) {
                                b.w[k][dst] = f.beforeW[k][src];
                            }
                        }
                    }
                }
                if (!undo.push(tic.handle, tic.name.c_str(), x0, z0, x1, z1,
                               b, a)) {
                    elog::warn("terreno: a pincelada ficou SEM undo "
                               "(orçamento)");
                }
            }
        }
        // o tap puro (sem stroking) NÃO empurra nada — e a seleção por
        // toque segue o seu caminho (nunca reclamámos… excepto: o armed
        // RECLAMOU o slot — o tap no terreno não des-selecciona o terreno:
        // ele já está selecionado; o tap NOUTRO objeto não chega aqui
        // porque o press sem acerto não arma)
        f.reset();
        return 0;
    }
    return claimed;
}

// ---- o anel de retrovisor -------------------------------------------------------
void drawBrushRing(class UiContext& ui, const Mat4& vp, const TerrainComp& tc,
                   const Transform3D& tr, const SculptFeed& f,
                   const SculptParams& p, f32 vw, f32 vh, f32 ox, f32 oy) {
    if (!f.hitValid || p.radius <= 0.0f) {
        return;
    }
    constexpr int kSegs = 28;
    constexpr f32 kRingLift = 0.04f;   // acima da superfície (não z-fighta)
    const f32* col = theme::kTheme.accent;   // o acento da casa (o hover do gizmo)
    f32 prevSx = 0.0f, prevSy = 0.0f;
    bool prevOk = false;
    for (int i = 0; i <= kSegs; ++i) {
        const f32 a =
            static_cast<f32>(i % kSegs) * (6.28318530718f / kSegs);
        const Vec3 local{f.hitLocal.x + std::cos(a) * p.radius,
                         tc.heightAtLocal(f.hitLocal.x + std::cos(a) * p.radius,
                                          f.hitLocal.z + std::sin(a) * p.radius) +
                             kRingLift,
                         f.hitLocal.z + std::sin(a) * p.radius};
        f32 clip[4];
        Mat4::transformPoint4(tr.world, local, clip);
        if (clip[3] <= 1e-5f) {
            prevOk = false;
            continue;
        }
        const Vec3 world{clip[0] / clip[3], clip[1] / clip[3],
                         clip[2] / clip[3]};
        f32 sx = 0.0f, sy = 0.0f;
        if (!gizmo::projectPoint(vp, world, vw, vh, sx, sy, ox, oy)) {
            prevOk = false;
            continue;
        }
        if (prevOk) {
            ui.drawLine(prevSx, prevSy, sx, sy, 2.0f, col);
        }
        prevSx = sx;
        prevSy = sy;
        prevOk = true;
    }
}

} // namespace terrain
} // namespace vv
