#pragma once
// components/WindTIC.h — o TIC DE VENTO GLOBAL (0.12-Y-F2) → O CAMPO (1.2.8 ·
// ADR-011: «o vento como campo consultável»).
//
// A arquitetura do dono (a DECISÃO OBRIGATÓRIA da F2): o vento é UM
// componente de DADOS que o ParticleRenderer consome — ele NÃO renderiza
// nada. Antes do draw call das partículas, o main procura o 1.º WindTIC
// ATIVO da cena e passa `wind = windDirection * windStrength` como o
// uniform uWind ao particle shader (o desvio acumulado uWind·t no VS).
// SEM WindTIC na cena: uWind = (0,0,0) — as partículas de sempre byte a
// byte (a F1 intacta).
//
// 1.2.8 (ADR-011 — o pedido do dono: «avaliável por windAt(pos, t) em CPU
// e a mesma fórmula no shader»): o WindTIC vira CAMPO ESPACIAL — rajada +
// ruído variam com o lugar e o tempo; a FONTE ÚNICA é windAt() AQUI (pura,
// GL-free, host-testável) e o VS das partículas copia a MESMA fórmula
// (o hash e a ordem das contas são IDÊNTICOS por construção — a paridade
// exata CPU/GPU é do raster/C33, declarada no RELATORIO-1.2.8.md). Com
// rajada e ruído a ZERO: windAt == dir×strength EXATO — o vento global de
// sempre (byte a byte, o pin afere a igualdade).
//
// Campos (o Inspector edita; o serializer grava):
//   windDirection — a direção do vento (NORMALIZADA no clampFields —
//                   o FS/puras só consomem direção; o zero cai no default)
//   windStrength  — a magnitude em unidades/s (0..10; 1.0 = a brisa da
//                   fábrica)
//   gustStrength  — a rajada MÁXIMA em u/s (0 = sem rajada — o default)
//   gustFreq      — a frequência da rajada em Hz (0..5; 0 com rajada = o
//                   gume FIXO — a envolvente continua strength..+gust)
//   noiseScale    — a escala ESPACIAL do ruído em u (0 = sem ruído — o
//                   default; o domínio amostra em pos/noiseScale)
//   noiseSpeed    — a velocidade temporal do ruído em u/s (0 = sem ruído;
//                   o DOMÍNIO viaja com o vento — os rajudos atravessam
//                   a cena na direção do vento)
//
// GL-free: puras testáveis no CI (windVector + windAt + os pins da 1.2.8).
#include "core/Component.h"
#include "core/Types.h"
#include <cmath>

namespace vv {

class WindTIC : public Component {
public:
    static constexpr f32 kStrengthDefault = 1.0f;
    static constexpr f32 kStrengthMax     = 10.0f;
    static constexpr f32 kDirDefault[3]   = {1.0f, 0.0f, 0.0f};
    // 1.2.8 (ADR-011) — os tetos das rajadas/ruído (o clampFields afere):
    // a rajada mora em [0, kStrengthMax] (uma rajada acima da força máxima
    // é uma tempestade que a casa não desenhou); a frequência em [0, 5] Hz
    // (acima disso é vibração, não vento — e o passo fixo de 1/60 amostra
    // mal acima de 2,5 Hz); a escala do ruído em [0, 50] u (o teto; o piso
    // é o 0 = desligado — o clampFields não sobe um 0, o ruído LIGA-se com
    // um valor consciente); a velocidade temporal em [0, 10] u/s (o vento
    // não muda mais depressa do que viaja).
    static constexpr f32 kGustMax       = 10.0f;
    static constexpr f32 kGustFreqMax  = 5.0f;
    static constexpr f32 kNoiseScaleMax = 50.0f;
    static constexpr f32 kNoiseSpeedMax = 10.0f;

    f32 windDirection[3] = {kDirDefault[0], kDirDefault[1], kDirDefault[2]};
    f32 windStrength = kStrengthDefault;

    // 1.2.8 (ADR-011) — os defaults ZEROS = o vento global de sempre:
    // NADA disto grava no .goni (só não-defaults, a regra da casa) e o
    // comportamento de um projeto antigo fica byte a byte.
    f32 gustStrength = 0.0f;   // u/s — 0 = SEM rajada
    f32 gustFreq     = 0.0f;   // Hz — 0 com rajada = o gume fixo
    f32 noiseScale   = 0.0f;   // u — 0 = SEM ruído
    f32 noiseSpeed   = 0.0f;   // u/s — 0 = SEM ruído

    bool active = true;   // o 1.º ATIVO da cena manda (o padrão Environment)

    // a clamp de defesa (o padrão Environment::clampFields): a direção
    // NORMALIZA (o zero cai no default +x), a força vive em [0, kStrengthMax]
    // — 1.2.8: as rajadas/ruído têm os SEUS tetos (documentados nas
    // constantes acima; o pin do clamp afere cada um)
    void clampFields() {
        if (windStrength < 0.0f) windStrength = 0.0f;
        if (windStrength > kStrengthMax) windStrength = kStrengthMax;
        if (gustStrength < 0.0f) gustStrength = 0.0f;
        if (gustStrength > kGustMax) gustStrength = kGustMax;
        if (gustFreq < 0.0f) gustFreq = 0.0f;
        if (gustFreq > kGustFreqMax) gustFreq = kGustFreqMax;
        if (noiseScale < 0.0f) noiseScale = 0.0f;
        if (noiseScale > kNoiseScaleMax) noiseScale = kNoiseScaleMax;
        if (noiseSpeed < 0.0f) noiseSpeed = 0.0f;
        if (noiseSpeed > kNoiseSpeedMax) noiseSpeed = kNoiseSpeedMax;
        const f32 len = std::sqrt(windDirection[0] * windDirection[0] +
                                  windDirection[1] * windDirection[1] +
                                  windDirection[2] * windDirection[2]);
        if (len > 1e-6f) {
            windDirection[0] /= len;
            windDirection[1] /= len;
            windDirection[2] /= len;
        } else {
            windDirection[0] = kDirDefault[0];
            windDirection[1] = kDirDefault[1];
            windDirection[2] = kDirDefault[2];
        }
    }
};

// a FONTE PURA do vetor de vento (o draw e os pins usam a MESMA conta —
// o padrão Environment::ambientFromAvg): wind = dir * strength, com a
// direção JÁ normalizada pelo clampFields do componente
inline void windVector(const WindTIC& w, f32 out[3]) {
    out[0] = w.windDirection[0] * w.windStrength;
    out[1] = w.windDirection[1] * w.windStrength;
    out[2] = w.windDirection[2] * w.windStrength;
}

// ---------------------------------------------------------------------------
// 1.2.8 (ADR-011) — O CAMPO: windAt(pos, t). Tudo o que segue é PURO e
// determinístico (mesma entrada → mesma saída, sem estado, sem GL) — o VS
// das partículas copia a MESMA fórmula (o hash e a ordem das contas são
// idênticos; a paridade exata CPU/GPU é do raster/C33, declarada no
// relatório). O MÓDULO nunca é negativo (o ruído forte pode MATAR a brisa
// num ponto; nunca a inverte).
// ---------------------------------------------------------------------------

// o hash de u32 da casa (lowbias32 — o MESMO no GLSL com uint em highp;
// uma fonte SÓ: windCorner consome-o, o GLSL copia-o)
inline u32 windHash(u32 x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// o valor [0,1] do canto inteiro (ix,iy,iz) da grelha de ruído: um hash do
// canto — o MESMO valor no GLSL (o & 0xffff e a multiplicação por
// 1/65535 dão a MESMA mantissa em fp32)
inline f32 windCorner(i32 ix, i32 iy, i32 iz) {
    const u32 h = windHash(static_cast<u32>(ix) * 374761393u +
                           static_cast<u32>(iy) * 668265263u +
                           static_cast<u32>(iz) * 1274126177u);
    return static_cast<f32>(h & 0xffffu) * (1.0f / 65535.0f);
}

// value-noise 3D (1 oitava): a interpolação TRILINEAR dos 8 cantos (a
// casa de sempre — sem smoothstep: o custo é o mínimo e a continuidade
// C0 nas fronteiras já evita o salto por célula)
inline f32 windNoise1(f32 x, f32 y, f32 z) {
    const f32 fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const f32 tx = x - fx, ty = y - fy, tz = z - fz;
    const i32 ix = static_cast<i32>(fx);
    const i32 iy = static_cast<i32>(fy);
    const i32 iz = static_cast<i32>(fz);
    const f32 c000 = windCorner(ix, iy, iz);
    const f32 c100 = windCorner(ix + 1, iy, iz);
    const f32 c010 = windCorner(ix, iy + 1, iz);
    const f32 c110 = windCorner(ix + 1, iy + 1, iz);
    const f32 c001 = windCorner(ix, iy, iz + 1);
    const f32 c101 = windCorner(ix + 1, iy, iz + 1);
    const f32 c011 = windCorner(ix, iy + 1, iz + 1);
    const f32 c111 = windCorner(ix + 1, iy + 1, iz + 1);
    const f32 c00 = c000 + (c100 - c000) * tx;
    const f32 c10 = c010 + (c110 - c010) * tx;
    const f32 c01 = c001 + (c101 - c001) * tx;
    const f32 c11 = c011 + (c111 - c011) * tx;
    const f32 c0 = c00 + (c10 - c00) * ty;
    const f32 c1 = c01 + (c11 - c01) * ty;
    return c0 + (c1 - c0) * tz;
}

// 2 oitavas (ADR-011: «value-noise 3D barato, 2 oitavas»): a 2.ª oitava
// amostra o dobro da frequência com AMPLITUDE METADE (o offset 19.19/7.7/
// 3.1 descorrelaciona as grelhas — sem ele a 2.ª oitava seria a 1.ª
// esticada) e a normalização /1.5 devolve o campo a [0,1]
inline f32 windNoise2(f32 x, f32 y, f32 z) {
    return (windNoise1(x, y, z) +
            0.5f * windNoise1(x * 2.03f + 19.19f, y * 2.03f + 7.7f,
                              z * 2.03f + 3.1f)) *
           (1.0f / 1.5f);
}

// a FASE da rajada por lugar (ADR-011: «a fase por lugar evita a rajada
// sincronizada de toda a cena»): uma grelha de 2 u — cada zona da cena
// oscila com um desfasamento próprio; o valor é o MESMO windCorner (uma
// fonte de hash só)
inline f32 windGustPhase(const Vec3& pos) {
    return 6.2831853f *
           windCorner(static_cast<i32>(std::floor(pos.x * 0.5f)),
                      static_cast<i32>(std::floor(pos.y * 0.5f)),
                      static_cast<i32>(std::floor(pos.z * 0.5f)));
}

// O CAMPO (a pergunta do dono: «qual é o vento em (x, y, z, t)?»):
//   windAt = dir × (strength + rajada + ruído)
//     rajada = gustStrength × (0.5 + 0.5·sin(2π·gustFreq·t + fase(pos)))
//     ruído  = (noise2(p) − 0.5)·2·strength — perturba ±strength (a brisa
//              fraca tem ruído fraco, a tempestade forte) e o domínio
//              p = (pos − dir·t·noiseSpeed)/noiseScale VIAJA com o vento
//              (os rajudos atravessam a cena na direção dele — a leitura
//              física do ADR: «amostrado em pos·(1/noiseScale) com
//              t·noiseSpeed»)
// Sem rajada e sem ruído (os defaults): dir×strength EXATO — o vento
// global de sempre, a igualdade byte a byte por construção.
inline Vec3 windAt(const WindTIC& w, const Vec3& pos, f32 t) {
    const Vec3 dir{w.windDirection[0], w.windDirection[1], w.windDirection[2]};
    f32 mag = w.windStrength;
    if (w.gustStrength > 0.0f) {
        mag += w.gustStrength *
               (0.5f + 0.5f * std::sin(6.2831853f * w.gustFreq * t +
                                       windGustPhase(pos)));
    }
    if (w.noiseScale > 0.0f && w.noiseSpeed > 0.0f && w.windStrength > 0.0f) {
        // o agrupamento é o do GLSL (dir·(t·speed) e ·(1/scale)) — a
        // paridade linha a linha exige a MESMA ordem das multiplicações
        const f32 drift = t * w.noiseSpeed;
        const f32 inv = 1.0f / w.noiseScale;
        const f32 px = pos.x - dir.x * drift;
        const f32 py = pos.y - dir.y * drift;
        const f32 pz = pos.z - dir.z * drift;
        const f32 n = windNoise2(px * inv, py * inv, pz * inv);
        mag += (n - 0.5f) * 2.0f * w.windStrength;
    }
    if (mag < 0.0f) {
        mag = 0.0f;   // o ruído MATA a brisa; NUNCA a inverte
    }
    return dir * mag;
}

} // namespace vv
