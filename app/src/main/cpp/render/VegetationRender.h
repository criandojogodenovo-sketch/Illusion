#pragma once
// render/VegetationRender.h — o RENDER DA VEGETAÇÃO (1.2.9 · ADR-006).
//
// O TIC de vegetação é UM draw call instanciado — o MESMO padrão do
// ParticleRenderer (glDrawArraysInstanced de TRIANGLE_STRIP com o
// atributo divisor 1): o CPU escreve o buffer das PLANTAS (o plantio
// PURO do veg::vegPlant — determinístico pela semente, ≤ 512) e o VS
// levanta o quad BILBOARD VERTICAL e dobra o TOPO com o CAMPO DE VENTO
// (a réplica windFieldGL — o perfil «folha»/«árvore» decide a
// amplitude uSway da tabela kWindProfiles).
//
// O alpha é MASK (discard no FS): a vegetação desenha no PASSE OPAQUE
// (depth write ON) — o caminho barato do GE8320, sem ordenação de
// transparência; o desenho é PROCEDURAL por tipo (capim/arbusto/árvore
// — SEM asset novo, a decisão do ADR-006).
//
// GL-free no contrato: o DRAW recebe o span das plantas PRONTAS (o
// plantio é do chamador — o main corre o vegPlant por TIC); os pins
// aferem no stub (1 draw instanciado, os vértices 4×count, o divisor).
#include "core/Types.h"
#include "components/VegetationComp.h"   // veg::VegInstance + os tetos
#include "render/DrawStats.h"

namespace vv {

class VegetationRender {
public:
    // o teto do buffer de plantas (o MESMO do veg::kMaxInstances)
    static constexpr u32 kMaxPlants = veg::kMaxInstances;

    // os parâmetros de UM draw (um TIC)
    struct Params {
        const f32* vp = nullptr;     // mat4 column-major
        f32 eye[3] = {0.0f, 0.0f, 0.0f};
        const veg::VegInstance* plants = nullptr;   // o plantio do TIC
        u32 count = 0;              // ≤ kMaxPlants (o teto por área)
        VegKind kind = VegKind::Capim;
        f32 sizeW = 0.5f;           // a dimensão do tipo × a escala do TIC
        f32 sizeH = 0.35f;
        f32 swayA = 0.16f;         // a amplitude do PERFIL (kWindProfiles)
        // 1.2.8 (ADR-011): O CAMPO — os MESMOS uniforms das partículas
        f32 windDir[3] = {0.0f, 0.0f, 0.0f};
        f32 windStrength = 0.0f;
        f32 windGust[2] = {0.0f, 0.0f};
        f32 windNoise[2] = {0.0f, 0.0f};
        f32 time = 0.0f;            // o relógio da FÍSICA (um vento só)
    };

    bool init();
    void destroy();

    // desenha as plantas do TIC (1 draw instanciado). Devolve as
    // métricas (vertices = 4×count, 1 draw call).
    DrawStats draw(const Params& p);

    u32 vertexCount() const { return vertexCount_; }   // 4×count do último draw
    bool ok() const { return vao_ != 0; }
    // 1.2.14 (Bloco B): a CAUSA da init falhada (nullptr = saudável)
    const char* initError() const { return errBuf_[0] ? errBuf_ : nullptr; }
    // 1.2.26 (Bloco 1): TRUE = o shader COMPLETO falhou e o SIMPLES
    // garantido (o bilboard SÓLIDO na cor do tipo) está ativo
    bool fallbackActive() const { return fallback_; }

private:
    char errBuf_[160] = {0};   // 1.2.14: a causa da init (vazio = saudável)
    bool fallback_ = false;    // 1.2.26: o shader simples no comando
    u32 prog_ = 0;
    u32 vao_ = 0;
    u32 vboCorner_ = 0;    // os 4 cantos do quad (divisor 0)
    u32 vboPlants_ = 0;    // as plantas (divisor 1 — dinâmico por frame)
    u32 vertexCount_ = 0;
    i32 locVP_ = -1;
    i32 locEye_ = -1;
    i32 locSize_ = -1;
    i32 locSway_ = -1;
    i32 locWindDir_ = -1;
    i32 locWindStrength_ = -1;
    i32 locWindGust_ = -1;
    i32 locWindNoise_ = -1;
    i32 locTime_ = -1;
    i32 locColor_ = -1;
    i32 locTrunkCol_ = -1;
    i32 locKind_ = -1;
};

} // namespace vv
