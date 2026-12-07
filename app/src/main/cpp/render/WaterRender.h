#pragma once
// render/WaterRender.h — o RENDER DA ÁGUA (1.2.9 · ADR-006 — SIMPLES).
//
// O TIC Água é uma GRELHA horizontal (a «box achatada» da auditoria: a
// pegada do TIC — a translação é o centro, |scale.x/z| as meias-larguras)
// desenhada num ÚNICO draw call GL_TRIANGLES com BLEND (src-alpha) e
// DEPTH TEST ON / DEPTH WRITE OFF (transparente — DENTRO do passe
// existente, na fase de blends, SEM render target extra: a decisão do
// ADR-006 — o RT é do nível REALISTA com custo medido antes).
// CULL OFF: a água vê-se por baixo (o mergulho honesto sem infra nova).
//
// A TESSELAÇÃO adapta-se à meia-largura (8..64 segmentos): a onda de
// λ=kLambda1 precisa de ~λ/2 por segmento — a água pequena fica BARATA
// (a default 4×4 u usa 8×8 = 128 triângulos); a grande satura no teto
// 64×64 (a medir no C33 — o §7 do relatório). O buffer nasce no TETO
// (65×65 vértices + índices) UMA VEZ; o draw só re-escreve quando a
// contagem muda.
//
// As ondas + o Fresnel vivem em render/WaterShader.h (a réplica GLSL
// da FONTE ÚNICA agua::waveHeightAt de components/WaterComp.h — a
// física e o visual NUNCA divergem; o relógio é o da FÍSICA).
//
// GL-free no contrato: o DRAW consome os Params PRONTOS (o plantio da
// onda é da fórmula; os pins aferem no stub — 1 draw, os vértices, o
// blend/depthMask contados).
#include "core/Types.h"
#include "render/DrawStats.h"

namespace vv {

class WaterRender {
public:
    // o teto da tesselação (64 segmentos = 65×65 vértices)
    static constexpr u32 kMaxSegs = 64;

    // os parâmetros de UM frame (o main constrói; o draw só consome)
    struct Params {
        const f32* vp = nullptr;     // mat4 column-major (o VP de sempre)
        f32 origin[3] = {0.0f, 0.0f, 0.0f};   // o centro da superfície (o TIC)
        f32 half[2] = {2.0f, 2.0f};  // as MEIAS-LARGURAS XZ (|scale| do TIC)
        f32 waveHeight = 0.10f;     // do WaterComp
        f32 color[3] = {0.10f, 0.30f, 0.45f};
        f32 alpha = 0.55f;          // a transparência base (fecha por distância)
        f32 windDir[3] = {1.0f, 0.0f, 0.0f};   // o WindTIC ATIVO (ou +x)
        f32 time = 0.0f;            // o RELÓGIO DA FÍSICA (g_physics.windTime)
        f32 eye[3] = {0.0f, 0.0f, 0.0f};       // o olho (o Fresnel lê)
        // o CÉU E O SOL do frame (a MESMA grade do SkyRenderer — o
        // Fresnel de 2 termos lê o que o céu está a pintar)
        f32 horizon[3] = {0.2902f, 0.5647f, 0.8863f};
        f32 zenith[3]  = {0.1176f, 0.2275f, 0.5412f};
        f32 sunCol[3]  = {1.0f, 0.8667f, 0.6667f};
        f32 sunDir[3]  = {0.5571f, 0.7428f, -0.3714f};
    };

    bool init();
    void destroy();

    // desenha a grelha da água (1 draw call GL_TRIANGLES com blend).
    // Devolve as métricas (vértices = índices do draw, 1 draw call).
    DrawStats draw(const Params& p);

    u32 vertexCount() const { return vertexCount_; }   // os índices do último draw
    u32 segmentsOf(f32 halfX) const;   // a tesselação da meia-largura (8..64)

    bool ok() const { return vao_ != 0; }
    // 1.2.14 (Bloco B): a CAUSA da init falhada (nullptr = saudável)
    const char* initError() const { return errBuf_[0] ? errBuf_ : nullptr; }
    // 1.2.26 (Bloco 1): TRUE = o shader COMPLETO falhou e o SIMPLES
    // garantido (cor+alpha, sem Fresnel) está ativo — a Consola foi
    // avisada; a água DESENHA na mesma (nunca o silêncio invisível)
    bool fallbackActive() const { return fallback_; }

private:
    char errBuf_[160] = {0};   // 1.2.14: a causa da init (vazio = saudável)
    bool fallback_ = false;    // 1.2.26: o shader simples no comando
    u32 prog_ = 0;
    u32 vao_ = 0;
    u32 vbo_ = 0;        // os 65×65 vértices da grelha (unitária [-1,1]²)
    u32 ibo_ = 0;        // os índices (até 64×64×6)
    u32 vertexCount_ = 0;   // as métricas do último draw
    u32 segs_ = 0;          // a contagem dos índices EM CASH (re-escrita só na mudança)
    i32 locVP_ = -1;
    i32 locOrigin_ = -1;
    i32 locHalf_ = -1;
    i32 locWindDir_ = -1;
    i32 locTime_ = -1;
    i32 locWave_ = -1;
    i32 locEye_ = -1;
    i32 locWaterCol_ = -1;
    i32 locHorizon_ = -1;
    i32 locZenith_ = -1;
    i32 locSunCol_ = -1;
    i32 locSunDir_ = -1;
    i32 locAlpha_ = -1;
};

} // namespace vv
