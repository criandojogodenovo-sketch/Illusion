#pragma once
// components/WaterComp.h — A ÁGUA (1.2.9 · ADR-006: o nível SIMPLES).
//
// O pedido do dono (FASE 2 · ADR-006 · docs/AGUA-AUDITORIA.md §2): a
// água no nível SIMPLES — box achatado (a PEGADA do TIC: a translação
// é o CENTRO da superfície; |scale.x|/|scale.z| são as MEIAS-LARGURAS)
// com material BLEND, DENTRO do passe existente (sem render target
// extra — a decisão do ADR: o RT é do nível REALISTA, com custo MEDIDO
// no C33 antes de aceitar).
//
// AS ONDAS (a lição da auditoria §4): A FÓRMULA vive AQUI (uma casa só,
// pura, GL-free, host-testável) e o VS da água copia-a LINHA A LINHA
// (render/WaterShader.h — a réplica águaWaveGL) — a física e o visual
// NUNCA divergem (o mesmo acontece com o windAt da 1.2.8). As 2 ondas
// seno seguem o PADRÃO uWind×t (clima 0.12-Y-F2): a fase VIAJA na
// direção do vento (o WindTIC ativo dá a direção; sem vento: +x).
//
// O RELÓGIO é o da FÍSICA (g_physics.windTime — o MESMO do windForce e
// do arrasto dos corpos): um vento só, uma água só. Fora do Play o
// relógio está congelado — a água fica estática no editor (o MESMO
// contrato declarado do windForce na 1.2.8; honesto, não escondido).
//
// A FLUTUAÇÃO (auditoria §4): o PhysicsSystem lê a MESMA waveHeightAt
// no tick do Rigid (o empuxo proporcional à submersão + damping
// vertical + arrasto horizontal — as constantes são ESTIMATIVAS a
// calibrar no C33 com o bench, como manda a auditoria).
//
// A ÁGUA É SEMPRE HORIZONTAL (o nível SIMPLES): o render lê a
// TRANSLAÇÃO + a ESCALA XZ do TIC; a rotação é IGNORADA (um plano de
// água inclinado fica para o nível NORMAL/REALISTA — declarado, não
// escondido). A física lê a MESMA pegada: física e visual idênticas.
//
// Campos (o Inspector edita; o serializer grava SÓ não-defaults):
//   waveHeight — a altura de onda em u (0 = o espelho morto)
//   alpha      — a transparência da base (0.05..1)
//   color[3]   — a cor da água (0..1)
//   active     — o 1.º ATIVO da cena flutua os corpos (o padrão Wind)
//
// GL-free: as puras em baixo correm no CI (o pin afere a fórmula).
#include "core/Component.h"
#include "core/Types.h"
#include <cmath>

namespace vv {

class WaterComp : public Component {
public:
    // os tetos/defaults da casa (o clampFields afere; documentados)
    static constexpr f32 kWaveDefault = 0.10f;   // u — a onda de fábrica
    static constexpr f32 kWaveMax     = 1.0f;    // u — acima disto é mar
    static constexpr f32 kAlphaDefault = 0.55f;  // a transparência base
    static constexpr f32 kColorDefault[3] = {0.10f, 0.30f, 0.45f};

    f32 waveHeight = kWaveDefault;   // serializado "wave" só se != default
    f32 alpha = kAlphaDefault;       // serializado "alpha"
    f32 color[3] = {kColorDefault[0], kColorDefault[1], kColorDefault[2]};
                                     // serializado "cor" (RGB 0..1)
    bool active = true;              // o 1.º ATIVO manda (o padrão Wind)

    // a clamp de defesa (o padrão WindTIC/Environment: o NaN/inf volta
    // ao DEFAULT — a leitura honesta da Z2-F2 — e o intervalo corta
    // depois; nada de comportamento novo por corrupção)
    void clampFields() {
        if (!std::isfinite(waveHeight)) waveHeight = kWaveDefault;
        if (waveHeight < 0.0f) waveHeight = 0.0f;
        if (waveHeight > kWaveMax) waveHeight = kWaveMax;
        if (!std::isfinite(alpha)) alpha = kAlphaDefault;
        if (alpha < 0.05f) alpha = 0.05f;
        if (alpha > 1.0f) alpha = 1.0f;
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(color[i])) color[i] = kColorDefault[i];
            if (color[i] < 0.0f) color[i] = 0.0f;
            if (color[i] > 1.0f) color[i] = 1.0f;
        }
    }

    // o nome canónico do componente (o serializer/Inspector)
    static const char* compName() { return "AguaComp"; }
};

// ---------------------------------------------------------------------------
// 1.2.9 (ADR-006) — AS PURAS DA ÁGUA (a FONTE ÚNICA da onda). O VS de
// render/WaterShader.h replica LINHA A LINHA (o padrão windAt/GLSL da
// 1.2.8 — o pin afere as expressões SEM comentários em ambas as pontas;
// a paridade exata do sin é do driver, a fórmula é a mesma).
// ---------------------------------------------------------------------------
namespace agua {

// as constantes da casa (AS MESMAS no GLSL — uma fonte; documentadas):
// os COMPRIMENTOS de onda (u) e as velocidades de fase (rad/s) das 2
// ondas; a 2.ª corre PERPENDICULAR à 1.ª (sem interferência de pé)
constexpr f32 kLambda1 = 3.0f;    // u — a onda principal (na direção do vento)
constexpr f32 kLambda2 = 1.7f;    // u — a ondulação perpendicular
constexpr f32 kOmega1  = 1.6f;    // rad/s — a fase da onda 1
constexpr f32 kOmega2  = 2.7f;    // rad/s — a fase da onda 2
// o FECHO do alpha por distância (u): a água LONGE fecha para opaco (o
// horizonte da água distante engana o depth real — a "profundidade
// falsa" honesta da auditoria §2)
constexpr f32 kAlphaFar = 20.0f;

// o k de cada onda (2π/λ — o número de onda)
inline f32 waveK1() { return 6.2831853f / kLambda1; }
inline f32 waveK2() { return 6.2831853f / kLambda2; }

// as DIREÇÕES das 2 ondas pela direção do vento: d1 = o vento projetado
// no plano XZ (normalizado; sem vento/vertical: +x), d2 = a perpendicular
// (a onda 2 viaja de lado — o padrão do mar)
inline void waveDirs(const f32 windDir[3], f32 d1[2], f32 d2[2]) {
    f32 x = windDir[0];
    f32 z = windDir[2];
    const f32 len = std::sqrt(x * x + z * z);
    if (len > 1e-6f) {
        x /= len;
        z /= len;
    } else {
        x = 1.0f;
        z = 0.0f;
    }
    d1[0] = x;
    d1[1] = z;
    d2[0] = -z;
    d2[1] = x;
}

// A FONTE ÚNICA DA ALTURA (a física E o VS leem A MESMA fórmula — nunca
// divergem): 2 ondas seno cuja fase VIAJA na direção de cada onda
// (padrão uWind×t: fase = k·(d·p) − ω·t — a crista anda AO LONGO de d):
//   h(x, z, t) = waveHeight · 0.5 · ( sin(k1·(d1·p) − ω1·t)
//                                   + sin(k2·(d2·p) − ω2·t) )
// waveHeight 0 devolve EXATAMENTE 0 (o espelho morto — o plano de água
// parado do .goni sem "wave")
inline f32 waveHeightAt(const WaterComp& w, f32 x, f32 z, f32 t,
                        const f32 windDir[3]) {
    f32 d1[2];
    f32 d2[2];
    waveDirs(windDir, d1, d2);
    const f32 ph1 = (d1[0] * x + d1[1] * z) * waveK1() - t * kOmega1;
    const f32 ph2 = (d2[0] * x + d2[1] * z) * waveK2() - t * kOmega2;
    return w.waveHeight * 0.5f * (std::sin(ph1) + std::sin(ph2));
}

// a altura da SUPERFÍCIE no mundo (a origem Y do TIC + a onda): o que a
// flutuação lê no tick e o aguaAltura() da V.ONI devolve ao script
inline f32 surfaceAt(const WaterComp& w, f32 originY, f32 x, f32 z, f32 t,
                     const f32 windDir[3]) {
    return originY + waveHeightAt(w, x, z, t, windDir);
}

// o TETO da fórmula (o pin afere): a onda vive em [−waveHeight, +waveHeight]
// (a soma das 2 senos ×0.5 nunca passa da amplitude declarada)
inline f32 waveMax(const WaterComp& w) { return w.waveHeight; }

} // namespace agua
} // namespace vv
