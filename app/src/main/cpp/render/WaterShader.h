#pragma once
// render/WaterShader.h — a FONTE ÚNICA dos shaders da ÁGUA (1.2.9 ·
// ADR-006 — o nível SIMPLES).
//
// O padrão da casa (render/ParticleShader.h / SkyRenderer.h): as puras
// C++ são o contrato (components/WaterComp.h — a FONTE ÚNICA da onda é
// a agua::waveHeightAt LÁ), o GLSL abaixo replica a fórmula LINHA A
// LINHA e os pins aferem as MESMAS expressões SEM comentários (o
// padrão R-062; a paridade exata do sin é do driver — a fórmula, as
// constantes e a ORDEM das contas são idênticas por construção).
//
// O VS: a grelha unitária [-1,1]² (aOrigin) desloca para o mundo pela
// ORIGEM + a MEIA-LARGURA do TIC (a água é SEMPRE horizontal — o nível
// SIMPLES; a rotação do TIC é ignorada, documentado no WaterComp) e o
// Y ganha a ONDA (a réplica águaWaveGL); a NORMAL sai da DERIVADA
// analítica das 2 senos (a auditoria §2: «normais por derivada»).
//
// O FS: o FRESNEL DE 2 TERMOS com o céu e o sol do SkyRenderer (a
// decisão do ADR: ZERO render targets — o reflexo BARATO lê a cor do
// céu+sol na fórmula): (1) o TERMO DO CÉU — o gradiente
// horizonte/zénite do RAIO refletido (a MESMA leitura do skyGradient);
// (2) o TERMO DO SOL — o especular na direção do sol. O peso é o
// Schlick (F0 = 0.02 — a água real). O ALPHA fecha por DISTÂNCIA (a
// «profundidade falsa» honesta da auditoria — o depth real não existe
// na infra de hoje).
//
// A LIÇÃO P0 (AGUA-AUDITORIA §1 · 0.12-W-1): int/uint em MEDIUMP no FS
// NUNCA desenharam no GPU real — o FS nasce com `precision highp int;`
// (o MESMO remédio do céu; o FS da água nem USA inteiros, mas a
// defesa fica desde o 1.º dia, como manda o ADR-006).
#include "core/Types.h"
#include "components/WaterComp.h"   // 1.2.9: a FONTE ÚNICA da onda (as puras)
#include <cmath>

namespace vv {
namespace agua {

// o Schlick do Fresnel (puro — o pin afere; F0 = 0.02 da água):
// F(θ) = F0 + (1−F0)·(1−cos θ)^5
inline constexpr f32 kFresnelF0 = 0.02f;
inline f32 fresnel(f32 cosTheta) {
    const f32 c = cosTheta > 0.0f ? cosTheta : 0.0f;
    return kFresnelF0 + (1.0f - kFresnelF0) * (1.0f - c) * (1.0f - c) *
                             (1.0f - c) * (1.0f - c) * (1.0f - c);
}

// o TERMO DO CÉU (puro — o espelho do skyGradient para o raio
// REFLETIDO): o gradiente horizonte→zénite pelo R.y do raio refletido
inline void skyReflected(f32 rY, const f32 hor[3], const f32 zen[3],
                        f32 out[3]) {
    f32 t = rY;
    if (t < 0.0f) t = 0.0f;   // abaixo do horizonte: a cor do horizonte
    if (t > 1.0f) t = 1.0f;
    out[0] = hor[0] + (zen[0] - hor[0]) * t;
    out[1] = hor[1] + (zen[1] - hor[1]) * t;
    out[2] = hor[2] + (zen[2] - hor[2]) * t;
}

// o ALPHA por distância (puro — o pin afere): mistura a transparência
// base até OPACO ao longo de kAlphaFar (a água longe fecha — o depth
// real não existe; a distância é a «profundidade falsa» honesta)
inline f32 alphaByDistance(f32 base, f32 dist) {
    f32 t = dist / kAlphaFar;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return base + (1.0f - base) * t;
}

// ---- O VERTEX SHADER (a réplica linha a linha do agua::waveHeightAt e
// da DERIVADA analítica — as MESMAS constantes kLambda/kOmega) --------
// aPos (loc 0) — o canto da grelha unitária [-1,1]²
inline constexpr const char* kVertexSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location=0) in vec2 aPos;\n"
    "uniform mat4 uVP;\n"
    "uniform vec3 uOrigin;\n"     // a translação do TIC (o centro da água)
    "uniform vec2 uHalf;\n"        // |scale.x|, |scale.z| — a meia-largura
    "uniform vec3 uWindDir;\n"     // a direção do vento (o WindTIC ativo)
    "uniform float uTime;\n"       // o relógio da FÍSICA (g_physics.windTime)
    "uniform float uWave;\n"       // a altura de onda do componente
    "out vec3 vWorld;\n"
    "out vec3 vNormal;\n"
    // 1.2.9 (ADR-006) — A RÉPLICA da água::waveHeightAt
    // (components/WaterComp.h): as MESMAS direções (d1 = o vento no
    // plano XZ; d2 = a perpendicular), os MESMOS k (2π/λ) e ω, a MESMA
    // ordem das contas (fase = k·(d·p) − ω·t — a crista VIAJA na
    // direção da onda, o padrão uWind×t)
    "vec2 waterDir1GL() {\n"
    "    vec2 d = normalize(uWindDir.xz);\n"
    "    return d;\n"
    "}\n"
    "float waveHeightGL(vec2 xz) {\n"
    "    vec2 d1 = waterDir1GL();\n"
    "    vec2 d2 = vec2(-d1.y, d1.x);\n"
    "    float ph1 = (d1.x * xz.x + d1.y * xz.y) * (6.2831853 / 3.0)\n"
    "                 - uTime * 1.6;\n"
    "    float ph2 = (d2.x * xz.x + d2.y * xz.y) * (6.2831853 / 1.7)\n"
    "                 - uTime * 2.7;\n"
    "    return uWave * 0.5 * (sin(ph1) + sin(ph2));\n"
    "}\n"
    "void main() {\n"
    "    vec3 p = vec3(uOrigin.x + aPos.x * uHalf.x,\n"
    "                  uOrigin.y,\n"
    "                  uOrigin.z + aPos.y * uHalf.y);\n"
    "    p.y += waveHeightGL(p.xz);\n"
    // a NORMAL pela DERIVADA analítica (h = A·0.5·(sin₁ + sin₂) →
    // ∂h/∂x e ∂h/∂z com os cos das MESMAS fases; n = normalize(−∂x, 1, −∂z))
    "    vec2 d1 = waterDir1GL();\n"
    "    vec2 d2 = vec2(-d1.y, d1.x);\n"
    "    float ph1 = (d1.x * p.x + d1.y * p.z) * (6.2831853 / 3.0)\n"
    "                 - uTime * 1.6;\n"
    "    float ph2 = (d2.x * p.x + d2.y * p.z) * (6.2831853 / 1.7)\n"
    "                 - uTime * 2.7;\n"
    "    float k1 = 6.2831853 / 3.0;\n"
    "    float k2 = 6.2831853 / 1.7;\n"
    "    float dhdx = uWave * 0.5 * (k1 * d1.x * cos(ph1)\n"
    "                              + k2 * d2.x * cos(ph2));\n"
    "    float dhdz = uWave * 0.5 * (k1 * d1.y * cos(ph1)\n"
    "                              + k2 * d2.y * cos(ph2));\n"
    "    vNormal = normalize(vec3(-dhdx, 1.0, -dhdz));\n"
    "    vWorld = p;\n"
    "    gl_Position = uVP * vec4(p, 1.0);\n"
    "}\n";

// ---- O FRAGMENT SHADER — o Fresnel de 2 TERMOS (céu + sol) --------------
inline constexpr const char* kFragmentSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"   // a LIÇÃO P0 do GE8320 (o remédio do céu)
    "in vec3 vWorld;\n"
    "in vec3 vNormal;\n"
    "uniform vec3 uEye;\n"
    "uniform vec3 uWaterCol;\n"
    "uniform vec3 uHorizon;\n"
    "uniform vec3 uZenith;\n"
    "uniform vec3 uSunCol;\n"
    "uniform vec3 uSunDir;\n"
    "uniform float uAlpha;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    vec3 n = normalize(vNormal);\n"
    "    vec3 v = normalize(uEye - vWorld);\n"
    "    float ndv = max(dot(n, v), 0.0);\n"
    // o SCHLICK (F0 = 0.02 — a água real): o peso do reflexo
    "    float fres = 0.02 + 0.98 * pow(1.0 - ndv, 5.0);\n"
    "    vec3 r = reflect(-v, n);\n"
    // TERMO 1 — O CÉU: o gradiente do raio refletido (a MESMA leitura
    // do skyGradient do SkyRenderer — horizonte→zénite pelo r.y)
    "    vec3 skyCol = mix(uHorizon, uZenith, clamp(r.y, 0.0, 1.0));\n"
    // TERMO 2 — O SOL: o especular na direção dele (o brilho da tarde)
    "    float sunSpec = pow(max(dot(r, uSunDir), 0.0), 96.0);\n"
    "    vec3 col = mix(uWaterCol, skyCol, fres) + uSunCol * sunSpec * 0.6;\n"
    // o ALPHA por DISTÂNCIA (a «profundidade falsa» honesta: fecha a
    // opaco ao longo de 20 u — o MESMO kAlphaFar do CPU)
    "    float dist = length(uEye - vWorld);\n"
    "    float a = mix(uAlpha, 1.0, clamp(dist / 20.0, 0.0, 1.0));\n"
    "    fragColor = vec4(col, a);\n"
    "}\n";

// ---- 1.2.26 (Bloco 1): O FALLBACK SIMPLES GARANTIDO ----------------------
// A regra do dono: «se um shader falhar, usa uma versão simples garantida
// (cor + alpha, sem Fresnel) em vez de não desenhar, e avisa na Consola».
// O VS posiciona a grelha (a MESMA unidade [-1,1]² × uOrigin/uHalf) SEM
// onda e SEM normal; o FS é a cor + alpha CONSTANTES — o par mais
// simples que um GLES 3.0 aceita. Se até ISTO falhar, o renderer REPORTA
// o erro de sempre (o DrawDiag diz o motivo — nunca o silêncio).
inline constexpr const char* kVertexSimpleSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location=0) in vec2 aPos;\n"
    "uniform mat4 uVP;\n"
    "uniform vec3 uOrigin;\n"
    "uniform vec2 uHalf;\n"
    "void main() {\n"
    "    vec3 p = vec3(uOrigin.x + aPos.x * uHalf.x,\n"
    "                  uOrigin.y,\n"
    "                  uOrigin.z + aPos.y * uHalf.y);\n"
    "    gl_Position = uVP * vec4(p, 1.0);\n"
    "}\n";

inline constexpr const char* kFragmentSimpleSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "uniform vec3 uWaterCol;\n"
    "uniform float uAlpha;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    fragColor = vec4(uWaterCol, uAlpha);\n"
    "}\n";

} // namespace agua
} // namespace vv
