#pragma once
// render/RopeRender.h — o RENDER POR LINHA da corda (1.2.8 · ADR-011).
//
// "render por linha" (o pedido do dono): N−1 segmentos num ÚNICO draw call
// GL_LINES com DEPTH TEST ligado (a corda vive NO MUNDO — é conteúdo de
// jogo, não chrome do editor: os TICs tapam-na como a qualquer corpo).
// O buffer é DINÂMICO (os pontos mudam por tick — o upload é o trabalho
// do CPU: ≤ 48 vértices × 12 B por corda, nada).
//
// A exceção documentada ao GL da casa («nada de GL novo além de linhas»
// — o mesmo documento do Gizmo): linhas são o caminho de sempre para
// debug/conteúdo barato; o shader é mínimo (uVP + cor).
//
// GL-free no contrato: o DRAW recebe os pontos PRONTOS (o verlet é do
// PhysicsSystem); os pins aferem no stub (1 draw call, os vértices
// 2·(N−1), o upload por glBufferSubData).
#include "core/Types.h"
#include "math/Math.h"   // Vec3 (os pontos da corda)
#include "render/DrawStats.h"

namespace vv {

class RopeRender {
public:
    // o teto do buffer dinâmico (o mesmo do RopeComp: 24 elos = 25 pontos
    // = 48 vértices de linha — o static_assert no .cpp casa os dois)
    static constexpr u32 kMaxPts = 25;

    bool init();
    void destroy();

    // vp = projeção×vista (column-major); pts[n] do RopeComp (o 0 é o
    // prego); col[4] RGBA. Devolve as métricas (vertices, 1 draw call).
    DrawStats draw(const f32* vp, const Vec3* pts, u32 n, const f32 col[4]);

    u32 vertexCount() const { return vertexCount_; }   // 2·(n−1) do último draw
    bool ok() const { return vao_ != 0; }
    // 1.2.14 (Bloco B): a CAUSA da init falhada (nullptr = saudável)
    const char* initError() const { return errBuf_[0] ? errBuf_ : nullptr; }

private:
    char errBuf_[160] = {0};   // 1.2.14: a causa da init (vazio = saudável)
    u32 prog_ = 0;
    u32 vao_ = 0;
    u32 vbo_ = 0;          // dinâmico: os pares de pontos por frame
    i32 locVP_ = -1;
    i32 locCol_ = -1;
    u32 vertexCount_ = 0;   // as métricas do último draw
};

} // namespace vv
