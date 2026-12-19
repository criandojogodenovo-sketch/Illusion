#pragma once
// ui2/UIViewport.h — ILLUSION UI 2.0 (FASE 2 — Layout Engine): o resolvedor
// de coordenadas (viewport físico ⇄ palco lógico).
//
// O CONTRATO da FASE 2:
//  - resolução lógica de referência 1280×720 (16:9) — INDEPENDENTE da
//    resolução física do dispositivo;
//  - escala UNIFORME: scale = min(viewportW / 1280, viewportH / 720);
//  - modo Expand: o palco 1280×720 permanece INTEGRALMENTE visível e a
//    área lógica visível CRESCE no eixo necessário (nada se deforma, nada
//    se corta para «encher» o ecrã);
//  - a área lógica visível = dimensões físicas ÷ escala;
//  - origem/deslocamento do palco no viewport (o palco fica CENTRADO);
//  - conversões físicas⇄lógicas nos dois sentidos;
//  - área segura CONFIGURÁVEL (insets físicos top/right/bottom/left) — os
//    valores REAIS chegam na integração Android de uma fase posterior;
//    NENHUM valor fixo de notch ou barra é assumido aqui.
//
// A REVISÃO: cada mutação do resolvedor (viewport/área segura/referência)
// incrementa o contador de revisão — o UILayoutEngine consulta-o para
// invalidar o layout sozinho quando o mundo muda (nada de regeneração
// manual esquecida). C++17 standard, zero dependências da engine.
#include <cstdint>

#include "ui2/UILayoutTypes.h"

namespace vv {
namespace ui2 {

/// A resolução lógica de referência (1280×720 por omissão da casa).
struct LogicalResolution {
    float width  = 1280.f;
    float height = 720.f;
};

/// Insets da área segura, em PIXÉIS FÍSICOS (as bordas do dispositivo).
struct SafeAreaInsets {
    float top    = 0.f;
    float right  = 0.f;
    float bottom = 0.f;
    float left   = 0.f;
};

/// Modo de escala. A FASE 2 implementa Expand (o modo da casa); o enum
/// existe porque o resolvedor o valida — sem estados fantasmas.
enum class ScaleMode : unsigned char { Expand = 0 };

/// Resolve o viewport físico contra o palco lógico de referência.
///
/// FRAME LÓGICO: (0,0) é o canto superior esquerdo do PALCO 1280×720; X
/// cresce para a direita, Y para baixo. Fora do palco as coordenadas são
/// NEGATIVAS (esquerda/acima) ou maiores que a referência (direita/abaixo)
/// — é a área extra que o Expand revela.
class ViewportResolver {
public:
    explicit ViewportResolver(LogicalResolution ref = LogicalResolution{}) noexcept;

    // ---- configuração (cada chamada sobe a revisão) -----------------------
    /// A resolução lógica de referência (valores <=0/NaN recusam: ficam os
    /// anteriores — o contrato 1280×720 não se corrompe).
    void set_reference(LogicalResolution ref) noexcept;
    /// As dimensões FÍSICAS do viewport em pixéis (<=0/NaN recusam).
    void set_viewport(float largura_fisica, float altura_fisica) noexcept;
    /// Os insets físicos da área segura (negativos/NaN → 0; os pares
    /// que se cruzam são recolhidos para caber no viewport).
    void set_safe_area(const SafeAreaInsets& insets) noexcept;

    // ---- resultados --------------------------------------------------------
    /// A escala UNIFORME física←lógica (Expand: o mínimo dos dois eixos).
    float scale() const noexcept { return scale_; }
    /// O modo em vigor (Expand — a casa da FASE 2).
    ScaleMode scale_mode() const noexcept { return ScaleMode::Expand; }
    /// O rectângulo do PALCO em coordenadas lógicas: {(0,0), 1280×720}.
    Rect reference() const noexcept;
    /// A área LÓGICA visível (≥ palco — o Expand nunca corta a referência).
    Rect logical_visible() const noexcept;
    /// A área lógica SEGURA (a visível menos os insets, em lógico).
    Rect safe_area_logical() const noexcept;
    /// A origem FÍSICA do palco (o deslocamento do canto (0,0) lógico).
    Vec2 physical_origin() const noexcept { return origin_; }
    /// true sse o palco de referência está inteiro dentro do visível.
    bool reference_visible() const noexcept;
    /// O contador de revisão (sobe a CADA mutação — o motor vigia-o).
    std::uint64_t revision() const noexcept { return revision_; }

    // ---- conversões --------------------------------------------------------
    /// Físico → lógico.
    Vec2 to_logical(float px, float py) const noexcept;
    /// Lógico → físico.
    Vec2 to_physical(float lx, float ly) const noexcept;

private:
    void bump() noexcept { ++revision_; }
    void recompute() noexcept;

    LogicalResolution ref_;
    float viewport_w_ = 0.f;
    float viewport_h_ = 0.f;
    SafeAreaInsets safe_;
    float scale_  = 1.f;
    Vec2  origin_ {0.f, 0.f};   // físico do canto lógico (0,0)
    float visible_w_ = 0.f;
    float visible_h_ = 0.f;
    std::uint64_t revision_ = 1;
};

} // namespace ui2
} // namespace vv
