#pragma once
// ui2/UILayoutTypes.h — ILLUSION UI 2.0 (FASE 2 — Layout Engine): os tipos.
//
// A FASE 2 assenta SOBRE a FASE 1 (UIDocument/UIComponent/UIHierarchy,
// intocados) e não a modifica: o estado de layout vive numa TABELA LATERAL
// do UILayoutEngine indexada por UID — não é uma segunda árvore (não há
// aqui nenhuma ligação pai/filho, só valores por identidade).
//
// Este cabeçalho define os TIPOS PÚROS do layout:
//  - geometria: Vec2/Size/Rect/Insets (unidades LÓGICAS — 1280×720 de
//    referência, eixos Y para baixo, origem no canto sup. esq. do palco);
//  - âncoras: 9 presets + 4 valores normalizados [0..1] + 4 offsets
//    independentes (em unidades lógicas);
//  - os QUATRO modos de dimensionamento POR EIXO: Fixed/Stretch/Hug/Fill;
//  - limites (min/máx por eixo), rácio de aspecto opcional;
//  - alinhamento dos filhos nos contentores (Column/Row);
//  - a área de ancoragem da RAIZ (referência 1280×720, viewport completo
//    ou área segura).
//
// SANIDADE NUMÉRICA (contrato da FASE 2): nenhuma dimensão negativa; NaN
// e infinitos estranhos são reduzidos de forma DETERMINÍSTICA (0, limites
// ou clamps — ver sane0/clamp01/clamp_extent). Um rácio min>max resolve
// com o MÍNIMO a vencer ( piso seguro), documentado e afervado em teste.
//
// Independência mantida: C++17 standard, zero headers da engine — sem
// OpenGL, sem Android, sem JNI, sem Compose (a regra da FASE 1 segue).
#include <limits>

namespace vv {
namespace ui2 {

/// Disponibilidade ilimitada num eixo (o infinito do measure).
inline constexpr float kInf = std::numeric_limits<float>::infinity();

// ---------------------------------------------------------------------------
// geometria (coordenadas lógicas; Y cresce para baixo)
// ---------------------------------------------------------------------------
struct Vec2 {
    float x = 0.f;
    float y = 0.f;
};

struct Size {
    float w = 0.f;
    float h = 0.f;
};

struct Insets {
    float left   = 0.f;
    float right  = 0.f;
    float top    = 0.f;
    float bottom = 0.f;
};

struct Rect {
    Vec2 pos;
    Size size;

    float left()   const noexcept { return pos.x; }
    float top()    const noexcept { return pos.y; }
    float right()  const noexcept { return pos.x + size.w; }
    float bottom() const noexcept { return pos.y + size.h; }

    /// O rectângulo encolhido pelas margens (padding do contentor).
    Rect inset(const Insets& m) const noexcept {
        Rect r;
        r.pos.x = pos.x + m.left;
        r.pos.y = pos.y + m.top;
        r.size.w  = size.w  - (m.left + m.right);
        r.size.h  = size.h  - (m.top + m.bottom);
        if (r.size.w < 0.f) r.size.w = 0.f;
        if (r.size.h < 0.f) r.size.h = 0.f;
        return r;
    }

    bool contains(const Vec2& p) const noexcept {
        return p.x >= left() && p.x < right() && p.y >= top() && p.y < bottom();
    }
};

// ---------------------------------------------------------------------------
// sanidade numérica determinística (NaN e negativos nunca propagam)
// ---------------------------------------------------------------------------
/// v ≥ 0 ou 0 (NaN → 0, negativo → 0): o piso de toda a dimensão.
inline float sane0(float v) noexcept {
    return (v >= 0.f) ? v : 0.f;   // NaN falha a comparação → 0
}

/// Clampa ao intervalo normalizado [0..1] (NaN → 0, >1 → 1).
inline float clamp01(float v) noexcept {
    if (!(v >= 0.f)) return 0.f;   // negativo ou NaN → 0
    return (v > 1.f) ? 1.f : v;
}

/// Clampa uma extensão a [min,max] com as regras da casa: NaN → 0; min
/// negativo → 0; max NaN/negativo → infinito; CONFLITO min>max ⇒ o MIN
/// VENCE (piso de segurança, determinístico e afervado em teste).
inline float clamp_extent(float v, float lo, float hi) noexcept {
    if (!(v == v)) v = 0.f;                       // NaN → 0
    if (!(lo >= 0.f)) lo = (lo == lo) ? (lo < 0.f ? 0.f : lo) : 0.f;
    if (!(hi == hi) || hi < 0.f) hi = kInf;
    if (lo > hi) return lo;                       // conflito: mínimo vence
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

/// Um valor infinito medido declara-se finito: máximo (ou mínimo, se o
/// máximo também for infinito) — nunca propaga infinito para cima.
inline float tame_inf(float v, float lo, float hi) noexcept {
    if (v == kInf) return (hi < kInf) ? hi : ((lo > 0.f) ? lo : 0.f);
    return v;
}

// ---------------------------------------------------------------------------
// enumerações do layout
// ---------------------------------------------------------------------------
/// Modo de dimensionamento — um POR EIXO (horizontal e vertical são
/// independentes):
///  - Fixed:   dimensão explicita (LayoutStyle::fixed), clampeada aos limites;
///  - Stretch: distância entre as DUAS âncoras do eixo menos os offsets
///              (âncora pontual: os dois offsets estrangulam o ponto);
///  - Hug:     dimensão intrínseca do conteúdo (tamanho intrínseco do
///              componente OU soma dos filhos no contentor);
///  - Fill:    ocupa o espaço disponível do pai (contentor: no eixo de
///              empilhamento distribui o SOBRADO com os outros Fill).
enum class SizeMode : unsigned char {
    Fixed = 0,
    Stretch = 1,
    Hug = 2,
    Fill = 3,
};

/// Os nove presets de âncora (apenas CONFIGURAÇÃO INICIAL de valores —
/// nunca uma limitação: qualquer par de valores normalizados é válido).
enum class AnchorPreset : unsigned char {
    TopLeft = 0,
    TopCenter = 1,
    TopRight = 2,
    MiddleLeft = 3,
    MiddleCenter = 4,
    MiddleRight = 5,
    BottomLeft = 6,
    BottomCenter = 7,
    BottomRight = 8,
    Custom = 9,
};

/// Alinhamento num eixo (para filhos Fixed/Hug dentro de contentores e
/// para o empacotamento do conteúdo quando sobra espaço no eixo principal).
enum class HAlign : unsigned char { Start = 0, Center = 1, End = 2 };
enum class VAlign : unsigned char { Start = 0, Center = 1, End = 2 };

/// Comportamento de contentor do componente (a organização automática).
///  - Column: filhos empilhados VERTICALMENTE (topo → fundo);
///  - Row:    filhos empilhados HORIZONTALMENTE (esquerda → direita).
/// Wrap e Grid ficam FORA da FASE 2 (a ordem manda não os implementar).
enum class ContainerKind : unsigned char {
    None = 0,
    Column = 1,
    Row = 2,
};

/// A área de ancoragem da RAIZ do documento (só a raiz — os restantes
/// componentes ancoram sempre ao rectângulo de conteúdo do pai):
///  - Reference:    o palco de referência 1280×720 (o rectângulo integral
///                  e sempre visível — o padrão conservador);
///  - FullViewport: a área lógica visível INTEIRA (o bleed do Expand);
///  - SafeArea:     a área lógica segura (viewport menos os insets).
enum class AreaRef : unsigned char {
    Reference = 0,
    FullViewport = 1,
    SafeArea = 2,
};

// ---------------------------------------------------------------------------
// âncoras e offsets
// ---------------------------------------------------------------------------
/// Âncoras normalizadas por eixo contra o rectângulo de conteúdo do pai.
/// Uma âncora PONTUAL (min == max no eixo) mantém a posição relativa; duas
/// âncoras DISTINTAS (min < max) permitem esticar o elemento.
struct Anchors {
    float min_x = 0.f;
    float min_y = 0.f;
    float max_x = 1.f;
    float max_y = 1.f;

    bool point_x() const noexcept { return min_x == max_x; }
    bool point_y() const noexcept { return min_y == max_y; }

    /// Os valores estragados (fora de [0..1], NaN) são clampeados — os
    /// presets ficam exactos.
    static Anchors preset(AnchorPreset p) noexcept {
        switch (p) {
            case AnchorPreset::TopLeft:      return {0.f, 0.f, 0.f, 0.f};
            case AnchorPreset::TopCenter:    return {0.5f, 0.f, 0.5f, 0.f};
            case AnchorPreset::TopRight:     return {1.f, 0.f, 1.f, 0.f};
            case AnchorPreset::MiddleLeft:   return {0.f, 0.5f, 0.f, 0.5f};
            case AnchorPreset::MiddleCenter: return {0.5f, 0.5f, 0.5f, 0.5f};
            case AnchorPreset::MiddleRight:  return {1.f, 0.5f, 1.f, 0.5f};
            case AnchorPreset::BottomLeft:   return {0.f, 1.f, 0.f, 1.f};
            case AnchorPreset::BottomCenter: return {0.5f, 1.f, 0.5f, 1.f};
            case AnchorPreset::BottomRight:  return {1.f, 1.f, 1.f, 1.f};
            default: break;   // Custom: os 4 valores do utilizador
        }
        return {0.f, 0.f, 1.f, 1.f};
    }
};

/// Os QUATRO offsets independentes (unidades lógicas, aplicados aos lados
/// ancorados; negativos são legítimos — empurram para fora):
///  - Stretch: left/top empurram a aresta mín; right/bottom recolhem a máx;
///  - Fixed/Hug: left/top posicionam a aresta mín (right/bottom ignorados);
///  - Fill: funcionam como MARGENS (recolhem dos dois lados).
struct Offsets {
    float left   = 0.f;
    float right  = 0.f;
    float top    = 0.f;
    float bottom = 0.f;
};

/// Limites por eixo: 0..infinito por omissão. O mínimo VENCE sobre o
/// máximo em conflito (clamp_extent); os limites vencem sobre o rácio de
/// aspecto (documentado no motor).
struct SizeLimits {
    float min_w = 0.f;
    float min_h = 0.f;
    float max_w = kInf;
    float max_h = kInf;
};

} // namespace ui2
} // namespace vv
