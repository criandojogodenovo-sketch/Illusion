#pragma once
// ui2/UITransformTypes.h — ILLUSION UI 2.0 (FASE 3 — Transform System): os tipos.
//
// A FASE 3 assenta SOBRE as FASES 1 e 2 (UIDocument/UIComponent/UIHierarchy/
// UILayoutTypes/UIViewport/UILayoutEngine, todos INTOCADOS) e não as modifica:
// o estado de transformação vive numa TABELA LATERAL do UITransformEngine
// indexada por UID — o MESMO padrão estrutural da FASE 2 (não é uma segunda
// árvore: aqui não há nenhuma ligação pai/filho, só valores por identidade).
//
// Este cabeçalho define os TIPOS PÚROS da transformação:
//  - Mat2D: a matriz AFIM 2D (2×2 linear + translação — 6 floats), com as
//    operações da matemática COMPLETA: composição, aplicação a pontos,
//    determinante, INVERSA (com protecção de singularidade);
//  - TransformStyle: a transformação VISUAL de um componente — posição
//    adicional X/Y, pivô X/Y normalizado, rotação em graus, escala X/Y
//    (identidade por defeito: tudo a zero/um);
//  - Quad: o rectângulo TRANSFORMADO através dos quatro cantos (um rect
//    rodado já não é axis-aligned — o quad é a resposta honesta).
//
// O CONTRATO com o layout (a ordem da FASE 3): o rectângulo calculado pelo
// UILayoutEngine é a GEOMETRIA-BASE; as transformações visuais NUNCA alteram
// os resultados de Measure/Arrange (o motor de transform só LÊ find_rect).
//
// SANIDADE NUMÉRICA (o contrato determinístico da FASE 3): a composição
// local saneia CADA valor na entrada — posição/rotação NaN ou ±infinito → 0
// (finito()); pivô → clamp01 (NaN→0, fora de [0..1]→1); escala NaN/±inf → 0
// (a escala NEGATIVA é legítima — espelho; a escala ZERO é legítima — colapse
// determinístico, a matriz fica não invertível e a inversa recusa). A rotação
// é normalizada por fmod contra 360 (fmod de finito é exacto — ângulos que
// crescem com animações acumuladas não perdem precisão).
//
// Independência mantida: C++17 standard, zero headers da engine — sem
// OpenGL, sem Android, sem JNI, sem Compose (a regra das FASES 1 e 2 segue).
#include <cmath>

#include "ui2/UILayoutTypes.h"

namespace vv {
namespace ui2 {

// ---------------------------------------------------------------------------
// sanidade própria da FASE 3 (a UILayoutTypes.h da FASE 2 já traz sane0 e
// clamp01 — estas são as duas peças que o transform precisa a mais)
// ---------------------------------------------------------------------------
/// Um valor finito ou 0 (NaN e ±infinito → 0): o piso de toda a translação,
/// rotação e escala — a matriz composta é SEMPRE finita, custe o que custar.
inline float finito(float v) noexcept {
    return (v == v && v < kInf && v > -kInf) ? v : 0.f;
}

/// O limiar de singularidade do determinante: |det| ≤ isto ⇒ a matriz é
/// declarada NÃO invertível (o inverso de um quase-zero é uma bomba
/// numérica de 1e12 — melhor recusar do que mentir precisão).
inline constexpr float kDetEpsilon = 1e-12f;

// ---------------------------------------------------------------------------
// Mat2D — a matriz afim 2D (a matemática TODA visível e afervável)
// ---------------------------------------------------------------------------
/// Convenção de armazenamento (VECTOR-COLUNA, o padrão da casa no Mat4):
///
///     | a  b  tx |          p' = M · p = (a·x + b·y + tx,
///     | c  d  ty |                            c·x + d·y + ty)
///     | 0  0  1  |
///
/// A COMPOSIÇÃO «A * B» aplica B PRIMEIRO e A depois (A·B·p na álgebra de
/// vector-coluna) — a ordem é a da fórmula do motor:
///     M_local = T(posição+origin+pivô) * R * S * T(−pivô)
///
/// EIXOS: o espaço lógico da FASE 2 (Y cresce para BAIXO) — a rotação em
/// graus POSITIVOS é HORÁRIA no ecrã (o sentido natural com Y para baixo).
class Mat2D {
public:
    float a = 1.f, b = 0.f;   // 1.ª linha da parte linear
    float c = 0.f, d = 1.f;   // 2.ª linha da parte linear
    float tx = 0.f, ty = 0.f; // a coluna da translação

    // ---- primitivos ------------------------------------------------------
    static constexpr Mat2D identity() noexcept { return Mat2D{}; }

    static constexpr Mat2D translation(float x, float y) noexcept {
        Mat2D m;
        m.tx = x;
        m.ty = y;
        return m;
    }

    static constexpr Mat2D translation(Vec2 v) noexcept {
        return translation(v.x, v.y);
    }

    /// A escala por eixo (negativa = espelho legítimo; zero = colapso).
    static constexpr Mat2D scaling(float sx, float sy) noexcept {
        Mat2D m;
        m.a = sx;
        m.d = sy;
        return m;
    }

    static constexpr Mat2D scaling(Vec2 s) noexcept {
        return scaling(s.x, s.y);
    }

    /// Rotação em GRAUS (positiva = horária no ecrã com Y para baixo).
    /// O ângulo é usado tal-e-qual (a normalização por fmod acontece na
    /// composição do motor; o primitivo é trigonometria pura).
    static Mat2D rotation_deg(float graus) noexcept {
        const float rad = graus * 0.017453292519943295769f;   // π/180
        const float cs = std::cos(rad);
        const float sn = std::sin(rad);
        Mat2D m;
        m.a = cs;
        m.b = -sn;
        m.c = sn;
        m.d = cs;
        return m;
    }

    // ---- operações ---------------------------------------------------------
    /// A composição (aplicar «o» PRIMEIRO, «this» depois).
    constexpr Mat2D operator*(const Mat2D& o) const noexcept {
        Mat2D r;
        r.a  = a * o.a + b * o.c;
        r.b  = a * o.b + b * o.d;
        r.c  = c * o.a + d * o.c;
        r.d  = c * o.b + d * o.d;
        r.tx = a * o.tx + b * o.ty + tx;
        r.ty = c * o.tx + d * o.ty + ty;
        return r;
    }

    /// A transformação de um PONTO (a aplicação da matriz).
    constexpr Vec2 transform_point(Vec2 p) const noexcept {
        return Vec2{a * p.x + b * p.y + tx, c * p.x + d * p.y + ty};
    }

    // ---- estado ------------------------------------------------------------
    constexpr bool is_identity() const noexcept {
        return a == 1.f && b == 0.f && c == 0.f && d == 1.f &&
               tx == 0.f && ty == 0.f;
    }

    /// Todos os seis coeficientes são finitos (a sanidade de composição
    /// GARANTE isto — um false aqui é bug, não input do utilizador).
    bool is_finite() const noexcept {
        const float vals[6] = {a, b, c, d, tx, ty};
        for (float v : vals) {
            if (!(v == v && v < kInf && v > -kInf)) {
                return false;
            }
        }
        return true;
    }

    /// O determinante da parte linear (a «área com sinal» da transformação).
    constexpr float det() const noexcept { return a * d - b * c; }

    /// true sse a matriz é invertível com segurança numérica.
    bool invertible() const noexcept {
        const float dd = det();
        return (dd == dd) && (dd > kDetEpsilon || dd < -kDetEpsilon);
    }

    /// A INVERSA (afim): A⁻¹ = 1/det·[d −b; −c a], t' = −A⁻¹·t.
    /// FALSE sse não invertível (det ≈ 0) — o parâmetro de saída fica
    /// INTOCADO (o chamador decide o defeito; a inversa NUNCA mente).
    bool invert(Mat2D* out) const noexcept {
        if (out == nullptr) {
            return false;
        }
        const float dd = det();
        if (!(dd == dd) || (dd <= kDetEpsilon && dd >= -kDetEpsilon)) {
            return false;
        }
        const float inv = 1.f / dd;
        Mat2D r;
        r.a  = d * inv;
        r.b  = -b * inv;
        r.c  = -c * inv;
        r.d  = a * inv;
        r.tx = (b * ty - d * tx) * inv;
        r.ty = (c * tx - a * ty) * inv;
        *out = r;
        return true;
    }
};

// ---------------------------------------------------------------------------
// TransformStyle — a transformação VISUAL de um componente (a tabela lateral
// do UITransformEngine; o paralelo directo do LayoutStyle da FASE 2)
// ---------------------------------------------------------------------------
/// A transformação declarada por componente — INDEPENDENTE do layout:
///  - position:  o deslocamento visual ADICIONAL X/Y (em unidades lógicas,
///               somado à posição do layout; zero = nenhum);
///  - pivot:     o ponto fixo da rotação/escala, NORMALIZADO contra o
///               rectângulo-base (0,0 = canto sup. esq., 1,1 = inf. dir.;
///               0.5,0.5 = o centro — o defeito da casa);
///  - rotation:  graus, positivos = horários (Y para baixo);
///  - scale:     por eixo; negativa = espelho, zero = colapso (a matriz
///               fica singular e a inversa recusa — determinístico).
///
/// A FORMA IDENTIDADE por defeito: position (0,0), pivot (0.5,0.5),
/// rotação 0, escala (1,1) — a matriz composta é a IDENTIDADE e o quad
/// transformado COINCIDE com a geometria-base do layout (afervado).
struct TransformStyle {
    Vec2 position {0.f, 0.f};
    Vec2 pivot    {0.5f, 0.5f};
    float rotation_deg = 0.f;
    Vec2 scale    {1.f, 1.f};
};

// ---------------------------------------------------------------------------
// Quad — o rectângulo transformado através dos quatro cantos
// ---------------------------------------------------------------------------
/// Os quatro cantos do rectângulo-base após a transformação GLOBAL, na
/// ordem do contorno: sup-esq., sup-dir., inf-dir., inf-esq. (um rect
/// rodado deixa de ser axis-aligned — o quad é a figura honesta).
struct Quad {
    Vec2 p[4];
};

/// A caixa AXIS-ALIGNED que envolve o quad (o AABB para culling/hit-test
/// grosseiro das fases futuras — barato: 8 comparações).
inline Rect quad_bounds(const Quad& q) noexcept {
    Rect r;
    r.pos.x = q.p[0].x;
    r.pos.y = q.p[0].y;
    r.size.w = q.p[0].x;
    r.size.h = q.p[0].y;
    for (int i = 1; i < 4; ++i) {
        if (q.p[i].x < r.pos.x) r.pos.x = q.p[i].x;
        if (q.p[i].y < r.pos.y) r.pos.y = q.p[i].y;
        if (q.p[i].x > r.size.w) r.size.w = q.p[i].x;
        if (q.p[i].y > r.size.h) r.size.h = q.p[i].y;
    }
    r.size.w -= r.pos.x;
    r.size.h -= r.pos.y;
    return r;
}

} // namespace ui2
} // namespace vv
