#pragma once
// ui/TerrainSculpt.h — A ESCULTURA DO TERRENO (fase/terreno T2).
//
// O molde da casa é o ui/CamGizmo: o ficheiro que ALOJA a matemática de
// input+desenho de uma ferramenta do viewport. TUDO aqui é GL-free e
// host-aferrável (os pins do test_terrain chamam AS MESMAS funções que o
// main chama por frame):
//
//   SculptParams     — a ferramenta + raio/intensidade/queda (com clamps);
//                      O MODO VIVE NA ENGINE (o padrão gizmoMode: a UI
//                      Compose fala SÓ pela bridge — comando sculptSet +
//                      o objeto "sculpt" no snapshot)
//   brushWeight      — a queda do pincel pela distância ao centro
//                      (falloff 0 = cilindro duro; 1 = suave cos² até à borda)
//   noiseAt          — o ruído DETERMINÍSTICO por vértice (o mesmo ponto =
//                      o mesmo valor — os pins aferram)
//   sculptStamp/     — o carimbo numa posição LOCAL; o drag interpola
//   sculptDrag          (o arrasto rápido NÃO deixa buracos: carimbos a
//                      cada radius/2 ao longo do segmento)
//   viewportRay/     — o raio do pixel do viewport (pela base da câmara —
//   raycastLocal        o unproject que não existia) + a marcha/bisseção
//                      contra o heightfield (slab do AABB local primeiro)
//   SculptFeed       — a máquina de estados do gesto: press com ACERTO
//                      arma (reclama o dedo), 12px de arrasto pinta (o
//                      MESMO kTapPx da casa: tap continua a SELECIONAR),
//                      2.º dedo DURANTE a pincelada = PINCH DO RAIO (a
//                      pincelada pausa e o anel cresce/encolhe), 2.º dedo
//                      SEM pincelada = a câmara é dona dos dois (desarma)
//   SculptUndoStack  — o undo POR RECT da pincelada (só a região tocada
//                      viaja, nunca a grelha inteira; orçamento em BYTES
//                      com expulsão dos mais velhos; o seq partilhado com
//                      o UndoStack dos TICs dá o interleaving honesto)
//   drawBrushRing    — o anel de retrovisor (projeta a circunferência na
//                      SUPERFÍCIE do terreno — segue as alturas)
//
// AS FERRAMENTAS (o pedido do dono: elevar/baixar/suavizar/nivelar/ruído):
//   Elevar/Baixar — h ± strength·peso·kStampGain (uma passagem pela
//                   largura do pincel eleva ≈ strength)
//   Suavizar      — h → média 3×3 da Vizinhança (lida de CÓPIA — sem
//                   viés direcional), mistura kMix = clamp(strength·0.3)
//   Nivelar       — h → flattenH (capturada no 1.º carimbo da pincelada),
//                   mistura kMix idem
//   Ruído         — h += strength·peso·noiseAt (bilinear em lattice de 8)
//
// PURO/Android-free: roda na suíte do CI Linux (o main só cola: feed +
// anel + os botões da toolbar).
#include "components/TerrainComp.h"
#include "components/Transform3D.h"
#include "core/Handle.h"
#include "core/Tic.h"
#include "core/Types.h"
#include "math/Math.h"
#include "platform/InputState.h"
#include "render/Camera.h"
#include "ui/ScrollMath.h"   // UiRect + kTapPx (o limiar da casa)

#include <cmath>
#include <cstring>
#include <vector>

namespace vv {

class Scene;
class UiContext;

namespace terrain {

// ---- as ferramentas (a ordem é o contrato do índice da bridge) ----------------
enum class SculptTool : u8 {
    Off      = 0,
    Raise    = 1,   // elevar
    Lower    = 2,   // baixar
    Smooth   = 3,   // suavizar
    Flatten  = 4,   // nivelar
    Noise    = 5,   // ruído
    Paint    = 6,   // fase/terreno T3: pintar a camada de textura ativa
};
inline constexpr u32 kSculptToolCount = 7;   // Off incluído

inline const char* sculptToolName(SculptTool t) {
    switch (t) {
        case SculptTool::Raise:   return "elevar";
        case SculptTool::Lower:   return "baixar";
        case SculptTool::Smooth:  return "suavizar";
        case SculptTool::Flatten: return "nivelar";
        case SculptTool::Noise:   return "ruído";
        case SculptTool::Paint:   return "pintar";   // fase/terreno T3
        default:                  return "off";
    }
}

// ---- os parâmetros (o Inspector/toolbar editam; a bridge manda) ---------------
struct SculptParams {
    static constexpr f32 kRadiusMin   = 0.25f;    // ≤ 1 vértice do default
    static constexpr f32 kRadiusMax   = 32.0f;    // 4 chunks de 8
    static constexpr f32 kRadiusDefault = 2.0f;
    static constexpr f32 kStrengthMax = 4.0f;
    static constexpr f32 kStrengthDefault = 1.0f;
    static constexpr f32 kFalloffDefault = 0.5f;

    SculptTool tool = SculptTool::Off;
    f32 radius   = kRadiusDefault;    // unidades de mundo
    f32 strength = kStrengthDefault;  // unidades de altura por passagem
    f32 falloff  = kFalloffDefault;   // 0 = duro … 1 = suave
    // fase/terreno T3 — a camada que o PINTEL PINTA (0 = a BASE: apaga os
    // pesos; 1..3 = as camadas pintáveis). Só lê o pincel de PINTAR.
    u32 paintLayer = 1;

    void clampFields() {
        if (radius < kRadiusMin) radius = kRadiusMin;
        if (radius > kRadiusMax) radius = kRadiusMax;
        if (strength < 0.0f) strength = 0.0f;
        if (strength > kStrengthMax) strength = kStrengthMax;
        if (falloff < 0.0f) falloff = 0.0f;
        if (falloff > 1.0f) falloff = 1.0f;
        if (paintLayer >= TerrainComp::kTexLayers) paintLayer = 1;
        if (static_cast<u8>(tool) >= kSculptToolCount) {
            tool = SculptTool::Off;
        }
    }
};

// o ganho por carimbo (uma passagem pela largura ≈ strength; o pin aferra)
inline constexpr f32 kStampGain = 0.3f;
// a mistura por carimbo das ferramentas de MÉDIA (suavizar/nivelar)
inline constexpr f32 kMixGain = 0.3f;

// a queda do pincel: o peso do vértice pela distância ao CENTRO.
//   falloff 0 → cilindro DUR O (1 dentro, 0 na borda — degrau)
//   falloff 1 → cúpula SUAVE ((1−u²)^4: 1 no centro, 0.32 a meio raio,
//               0 na borda — decai GRADUALMENTE)
// o meio interpola o EXPOENTE (1+3·falloff) — nunca negativo, 0 na borda,
// DECRESCENTE na distância E no falloff. O MESMO peso para TODAS as
// ferramentas (uma só lei de queda).
inline f32 brushWeight(f32 dist, f32 radius, f32 falloff) {
    if (!(radius > 0.0f) || dist < 0.0f) {
        return 0.0f;
    }
    if (dist >= radius) {
        return 0.0f;
    }
    if (falloff <= 0.0f) {
        return 1.0f;   // o cilindro duro
    }
    const f32 u = dist / radius;   // [0,1)
    const f32 m = 1.0f + 3.0f * falloff;   // (0,4]
    const f32 w = std::pow(1.0f - u * u, m);
    return w > 0.0f ? w : 0.0f;
}

// o ruído DETERMINÍSTICO por vértice: o hash do lattice de 8 + bilinear
// com smoothstep (o MESMO (gx,gz) = o MESMO valor — os pins aferram).
// Devolve [−1, 1].
inline f32 hashLattice(u32 x, u32 z) {
    u32 h = x * 374761393u + z * 668265263u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h = h ^ (h >> 16u);
    return static_cast<f32>(h & 0xFFFFFFu) / 8388608.0f - 1.0f;   // [−1,1)
}
inline f32 noiseAt(u32 gx, u32 gz) {
    constexpr u32 L = 8;   // o período do lattice (em vértices)
    const u32 ix = gx / L, iz = gz / L;
    const f32 fx = static_cast<f32>(gx % L) / static_cast<f32>(L);
    const f32 fz = static_cast<f32>(gz % L) / static_cast<f32>(L);
    const f32 sx = fx * fx * (3.0f - 2.0f * fx);   // smoothstep
    const f32 sz = fz * fz * (3.0f - 2.0f * fz);
    const f32 a = hashLattice(ix, iz);
    const f32 b = hashLattice(ix + 1, iz);
    const f32 c = hashLattice(ix, iz + 1);
    const f32 d = hashLattice(ix + 1, iz + 1);
    return (a * (1.0f - sx) + b * sx) * (1.0f - sz) +
           (c * (1.0f - sx) + d * sx) * sz;
}

// ---- o carimbo -------------------------------------------------------------
// aplica UMA passada da ferramenta em (lx,lz) LOCAIS do terreno. flattenH é
// a altura alvo do NIVELAR (capturada no 1.º carimbo da pincelada). Não
// carimba com a ferramenta Off. Devolve o n.º de vértices tocados.
inline u32 sculptStamp(TerrainComp& tc, const SculptParams& p, f32 lx,
                       f32 lz, f32 flattenH) {
    if (p.tool == SculptTool::Off || !tc.gridOk()) {
        return 0;
    }
    f32 w = 0.0f, d = 0.0f;
    tc.worldSize(w, d);
    const f32 step = tc.step();
    if (!(step > 0.0f)) {
        return 0;
    }
    // o rect de vértices ao alcance do raio (com 1 vértice de margem p/
    // as NORMAIS dos vizinhos — o setHeight já marca os chunks vizinhos)
    const f32 rgx0 = (lx - p.radius + w * 0.5f) / step;
    const f32 rgx1 = (lx + p.radius + w * 0.5f) / step;
    const f32 rgz0 = (lz - p.radius + d * 0.5f) / step;
    const f32 rgz1 = (lz + p.radius + d * 0.5f) / step;
    const u32 gx0 = rgx0 > 0.0f ? static_cast<u32>(rgx0) : 0u;
    const u32 gz0 = rgz0 > 0.0f ? static_cast<u32>(rgz0) : 0u;
    u32 gx1 = rgx1 > 0.0f ? static_cast<u32>(rgx1 + 1.0f) : 0u;
    u32 gz1 = rgz1 > 0.0f ? static_cast<u32>(rgz1 + 1.0f) : 0u;
    if (gx1 >= tc.gridX()) gx1 = tc.gridX() - 1;
    if (gz1 >= tc.gridZ()) gz1 = tc.gridZ() - 1;
    if (gx0 > gx1 || gz0 > gz1) {
        return 0;
    }
    const bool isSmooth = p.tool == SculptTool::Smooth;
    // o SUAVIZAR lê de CÓPIA (a média 3×3 sem viés direcional)
    std::vector<f32> snap;
    if (isSmooth) {
        snap = tc.heights;   // a grelha é pequena (≤ 66k) e a passada é rara
    }
    u32 touched = 0;
    for (u32 gz = gz0; gz <= gz1; ++gz) {
        for (u32 gx = gx0; gx <= gx1; ++gx) {
            const f32 vx = -w * 0.5f + static_cast<f32>(gx) * step;
            const f32 vz = -d * 0.5f + static_cast<f32>(gz) * step;
            const f32 dx = vx - lx;
            const f32 dz = vz - lz;
            const f32 dist = std::sqrt(dx * dx + dz * dz);
            const f32 wt = brushWeight(dist, p.radius, p.falloff);
            if (wt <= 0.0f) {
                continue;
            }
            const f32 h = tc.heightAt(gx, gz);
            f32 nh = h;
            switch (p.tool) {
                case SculptTool::Raise:
                    nh = h + p.strength * wt * kStampGain;
                    break;
                case SculptTool::Lower:
                    nh = h - p.strength * wt * kStampGain;
                    break;
                case SculptTool::Smooth: {
                    // média 3×3 da cópia (as bordas clampam — o padrão da grelha)
                    const i32 sx = static_cast<i32>(gx) - 1;
                    const i32 ex = static_cast<i32>(gx) + 1;
                    const i32 sz = static_cast<i32>(gz) - 1;
                    const i32 ez = static_cast<i32>(gz) + 1;
                    f32 sum = 0.0f;
                    u32 n = 0;
                    for (i32 oz = sz; oz <= ez; ++oz) {
                        for (i32 ox = sx; ox <= ex; ++ox) {
                            const i32 cx = ox < 0 ? 0
                                          : ox >= static_cast<i32>(tc.gridX())
                                              ? static_cast<i32>(tc.gridX()) - 1
                                              : ox;
                            const i32 cz = oz < 0 ? 0
                                          : oz >= static_cast<i32>(tc.gridZ())
                                              ? static_cast<i32>(tc.gridZ()) - 1
                                              : oz;
                            sum += snap[static_cast<size_t>(cz) *
                                            tc.gridX() +
                                        static_cast<size_t>(cx)];
                            ++n;
                        }
                    }
                    const f32 avg = sum / static_cast<f32>(n);
                    const f32 mix = p.strength * kMixGain * wt;
                    nh = h + (avg - h) * (mix > 1.0f ? 1.0f : mix);
                    break;
                }
                case SculptTool::Flatten: {
                    const f32 mix = p.strength * kMixGain * wt;
                    nh = h + (flattenH - h) * (mix > 1.0f ? 1.0f : mix);
                    break;
                }
                case SculptTool::Noise:
                    nh = h + p.strength * wt * kStampGain *
                                 noiseAt(gx, gz);
                    break;
                case SculptTool::Paint: {
                    // fase/terreno T3 — o PINCEL DE PINTURA: a camada ATIVA
                    // vai ao ALVO (1; a BASE desce TODAS para 0) e as OUTRAS
                    // descem PROPORCIONALMENTE — o SOMATÓRIO nunca passa 1
                    // (o clássico splat; o pin aferra a soma ≤ 1)
                    const f32 mix = p.strength * kMixGain * wt;
                    const u32 L = p.paintLayer;
                    if (L == 0) {
                        // a BASE «apaga»: TODAS as camadas descem para 0
                        for (u32 k = 1; k < TerrainComp::kTexLayers; ++k) {
                            const f32 wk = tc.weightAt(k, gx, gz);
                            tc.setWeight(k, gx, gz,
                                         wk * (1.0f -
                                               (mix > 1.0f ? 1.0f : mix)));
                        }
                    } else {
                        const f32 wl = tc.weightAt(L, gx, gz);
                        const f32 nl =
                            wl + (1.0f - wl) * (mix > 1.0f ? 1.0f : mix);
                        tc.setWeight(L, gx, gz, nl);
                        // as OUTRAS descem proporcionalmente ao espaço que
                        // sobra (o somatório ≤ 1 SEMPRE)
                        f32 others = 0.0f;
                        for (u32 k = 1; k < TerrainComp::kTexLayers; ++k) {
                            if (k != L) others += tc.weightAt(k, gx, gz);
                        }
                        const f32 room = 1.0f - nl;
                        if (others > room && others > 1e-6f) {
                            const f32 s = room / others;
                            for (u32 k = 1; k < TerrainComp::kTexLayers; ++k) {
                                if (k != L) {
                                    tc.setWeight(k, gx, gz,
                                                 tc.weightAt(k, gx, gz) * s);
                                }
                            }
                        }
                    }
                    // a PINTURA não mexe nas ALTURAS: o setHeight fica fora
                    continue;
                }
                default:
                    break;
            }
            if (nh != h) {
                tc.setHeight(gx, gz, nh);   // marca os chunks vizinhos
                ++touched;
            }
        }
    }
    return touched;
}

// o drag: carimbos INTERPOLADOS ao longo do segmento (a cada radius/2 —
// o arrasto rápido NÃO deixa buracos). Segmento «teleporte» (> 4×radius)
// carimba SÓ no destino (o dedo saltou fora do terreno e voltou).
// Devolve o total de vértices tocados.
inline u32 sculptDrag(TerrainComp& tc, const SculptParams& p, f32 lx0,
                      f32 lz0, f32 lx1, f32 lz1, f32 flattenH) {
    if (p.tool == SculptTool::Off) {
        return 0;
    }
    const f32 dx = lx1 - lx0;
    const f32 dz = lz1 - lz0;
    const f32 len = std::sqrt(dx * dx + dz * dz);
    if (len > p.radius * 4.0f) {
        return sculptStamp(tc, p, lx1, lz1, flattenH);   // o teleporte
    }
    const f32 spacing = p.radius * 0.5f;
    const u32 steps = len > spacing
                          ? static_cast<u32>(len / spacing) + 1u
                          : 1u;
    u32 touched = 0;
    for (u32 i = 1; i <= steps; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(steps);
        touched += sculptStamp(tc, p, lx0 + dx * t, lz0 + dz * t, flattenH);
    }
    return touched;
}

// ---- o raio do pixel + o raycast contra o heightfield ------------------------
// o raio do pixel (px,py) do VIEWPORT (coords LOCAIS ao rect): origem no
// olho, direção pela BASE da câmara (forward/right/up + fov + aspect do
// rect — o MESMO aspecto do render; o unproject que não existia).
void viewportRay(const Camera& cam, f32 px, f32 py, f32 vw, f32 vh,
                 Vec3& outO, Vec3& outD);

// o resultado do raycast (coords LOCAIS do terreno)
struct SculptHit {
    bool hit = false;
    f32  lx = 0.0f, lz = 0.0f, h = 0.0f;
};

// o raycast do raio em MUNDO contra o heightfield do terreno (a transform
// é a do TIC: mundo→local pelo conjugado da rotação e a escala). Slab do
// AABB local primeiro (fora = MISS barato); depois marcha com passo
// step()/2 e BISSEÇÃO de 8 ao cruzar a superfície. Olho já POR BAIXO da
// superfície = acerto imediato em t=0.
SculptHit raycastLocal(const TerrainComp& tc, const Transform3D& tr,
                       const Vec3& rayO, const Vec3& rayD);

// ---- o undo POR RECT da pincelada -------------------------------------------
// Só a REGIÃO tocada viaja (nunca a grelha inteira — o orçamento é em
// BYTES com expulsão dos mais velhos). O seq é o RELÓGIO PARTILHADO com
// o UndoStack dos TICs (core/UndoStack.h — nextUndoSeq): o dispatcher do
// main desfecha o MAIS RECENTE dos dois topos (o interleaving honesto).
// fase/terreno T3: a região leva ALTURAS e PESOS (o pincel de pintura não
// mexe nas alturas — o vetor vazio = intocado, o undo salta-o).
struct SculptGrid {
    std::vector<f32> h;   // as alturas do rect (vazio = intocado)
    std::vector<f32> w[TerrainComp::kTexLayers - 1];   // os pesos idem
    bool empty() const {
        if (!h.empty()) return false;
        for (u32 k = 0; k < TerrainComp::kTexLayers - 1; ++k) {
            if (!w[k].empty()) return false;
        }
        return true;
    }
    size_t floats() const {
        size_t n = h.size();
        for (u32 k = 0; k < TerrainComp::kTexLayers - 1; ++k) {
            n += w[k].size();
        }
        return n;
    }
};

struct SculptUndoOp {
    Handle handle{};       // o handle CORRENTE no push (invalid = só nome)
    char   name[40] = "";   // o nome do TIC (o resolve pós-morte)
    u32    x0 = 0, z0 = 0, x1 = 0, z1 = 0;   // o rect [x0..x1]×[z0..z1]
    SculptGrid before;
    SculptGrid after;
    u64    seq = 0;         // o relógio partilhado (o dispatcher lê)
    bool   valid = false;
};

class SculptUndoStack {
public:
    // o orçamento da casa: ~6 MB de regiões no total; a op que NÃO cabe
    // nem sozinha é RECUSADA (a pincelada fica sem undo — o LOG conta)
    static constexpr size_t kMaxBytes = 6u * 1024u * 1024u;

    bool canUndo() const { return cursor_ > 0; }
    bool canRedo() const { return cursor_ < count_; }
    void clear() { count_ = 0; cursor_ = 0; bytes_ = 0; }

    // empurra a pincelada (o rect + antes/depois). come a cauda do redo;
    // expulsa os mais velhos até caber; devolve false se NÃO coube.
    bool push(Handle tic, const char* ticName, u32 x0, u32 z0, u32 x1,
              u32 z1, const SculptGrid& before, const SculptGrid& after);

    // aplica/repõe na cena (resolve o TIC pelo handle VIVO ou pelo NOME —
    // o padrão restoreTic). Devolve o handle tocado (invalid = nada feito
    // — o TIC morreu e o nome não resolve, ou o rect não bate).
    Handle undo(Scene& scene);
    Handle redo(Scene& scene);

    // o seq do topo/redo (o dispatcher do main compara com o UndoStack)
    u64 topUndoSeq() const { return canUndo() ? ops_[cursor_ - 1].seq : 0; }
    u64 topRedoSeq() const { return canRedo() ? ops_[cursor_].seq : 0; }
    u32  count() const { return count_; }
    size_t bytes() const { return bytes_; }

private:
    static constexpr u32 kCap = 48;
    SculptUndoOp ops_[kCap];
    u32    count_ = 0;
    u32    cursor_ = 0;
    size_t bytes_ = 0;
};

// ---- a máquina de estados do gesto -------------------------------------------
struct SculptFeed {
    bool armed = false;        // press com ACERTO no terreno (reclama o dedo)
    bool stroking = false;     // passou os kTapPx — está a pintar
    bool pinching = false;     // 2.º dedo caiu DURANTE a pincelada (o raio)
    f32  startX = 0.0f, startY = 0.0f;   // o press (px do viewport)
    f32  curX = 0.0f, curY = 0.0f;       // o dedo atual
    f32  lastLx = 0.0f, lastLz = 0.0f;   // o último carimbo (LOCAL)
    f32  procX = 0.0f, procY = 0.0f;   // a posição do ÚLTIMO carimbo (px) —
    bool procValid = false;             // o dedo PARADO não volta a carimbar
    bool haveLast = false;
    f32  flattenH = 0.0f;      // capturada no 1.º carimbo da pincelada
    std::vector<f32> before;  // a grelha INTEIRA antes da pincelada (a cópia
                              // barata uma-por-pincelada; só o RECT viaja no push)
    std::vector<f32> beforeW[TerrainComp::kTexLayers - 1];   // T3: os pesos idem
    // o eco visual (o anel desenha AQUI — sobrevive à pincelada)
    bool  hitValid = false;
    Vec3  hitLocal{};    // o último acerto (LOCAL — o anel e o stamp usam)
    Vec3  hitWorld{};    // idem em MUNDO (o anel projeta por aqui)
    // o pinch do raio
    f32  pinchBase = 0.0f;     // a distância inter-dedos no início do pinch
    f32  pinchBaseR = 0.0f;    // o raio no início do pinch
    bool radiusDirty = false; // o raio mudou neste frame (eco/toast)

    void reset() {
        armed = false;
        stroking = false;
        pinching = false;
        haveLast = false;
        procValid = false;
        hitValid = false;
        radiusDirty = false;
        before.clear();
        before.shrink_to_fit();
    }
};

// alimenta a máquina por frame. Pré-condições do CHAMADOR (o main garante):
// ferramenta != Off, editor 3D, sem overlays, sem Play, e o TIC selecionado
// com TerrainComp ATIVO + visível + Transform3D. Devolve a MÁSCARA de slots
// reclamados (bit s = slot s) — o orbit/pick/tap respeitam-na como o
// gizmoClaimed. O raio do PINCH escreve DIRETO nos params (a toolbar lê).
u32 sculptFeed(SculptFeed& f, SculptParams& p, TerrainComp& tc,
               const Transform3D& tr, const Tic& tic, const Camera& cam,
               const UiRect& view, const InputState& in,
               SculptUndoStack& undo);

// ---- o anel de retrovisor -----------------------------------------------------
// a circunferência do raio PROJETADA NA SUPERFÍCIE (cada ponto segue a
// altura do terreno + kRingLift). Desenha-se com o MESMO projectPoint do
// gizmo (rect-local: vw/vh/ox/oy). Só com f.hitValid.
void drawBrushRing(class UiContext& ui, const Mat4& vp,
                   const TerrainComp& tc, const Transform3D& tr,
                   const SculptFeed& f, const SculptParams& p, f32 vw,
                   f32 vh, f32 ox, f32 oy);

} // namespace terrain
} // namespace vv
