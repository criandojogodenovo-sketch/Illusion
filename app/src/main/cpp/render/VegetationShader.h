#pragma once
// render/VegetationShader.h — a FONTE ÚNICA dos shaders da VEGETAÇÃO
// (1.2.9 · ADR-006 — capim/arbusto/árvore).
//
// O padrão da casa (render/ParticleShader.h): o CPU NÃO simula nada —
// escreve o buffer de PLANTAS (as posições do vegPlant, 1× por frame —
// ≤ 512) e o VS levanta o quad BILBOARD VERTICAL (a raiz fica, o quad
// encara a câmara — «quads virados à câmara» do ADR-006) e dobra o
// TOPO com o CAMPO DE VENTO (a réplica windFieldGL — o MESMO GLSL das
// partículas, a MESMA fórmula do windAt da CPU) escalado pelo PERFIL
// («folha» para capim/arbusto, «árvore» para árvore — a tabela
// kWindProfiles da 1.2.8 decide a AMPLITUDE uSway).
//
// O ABANO (a honesta do ADR-011): NÃO é cada folha — a PLANTA INTEIRA
// dobra (o peso `topness`: 0 na raiz, 1 no topo — o tronco da árvore
// fica, a copa pende; o perfil «árvore» tem swayA menor de birth).
//
// O FS: o desenho PROCEDURAL por tipo (SEM asset, SEM textura — a
// decisão do ADR-006: a vegetação como quads baratos): capim = 3
// lâminas afiadas, arbusto = o blob redondo, árvore = o tronco + a
// copa. O alpha é MASK (discard — depth write ON no passe OPAQUE: a
// vegetação ordena-se como geometria, o caminho barato do GE8320).
//
// A LIÇÃO P0: o FS nasce com `precision highp int;` (o remédio do céu
// — o FS não usa inteiros, mas a defesa fica desde o 1.º dia).
#include "core/Types.h"
#include <cmath>

namespace vv {
namespace veg {

// ---- O VERTEX SHADER — o billboard + o vento (o campo da 1.2.8) --------
// aCorner (loc 0) — o canto do quad [-1,1]²
// aPlant (loc 1, divisor 1) — xyz = a planta no mundo, w = o jitter [0,1)
inline constexpr const char* kVertexSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location=0) in vec2 aCorner;\n"
    "layout(location=1) in vec4 aPlant;\n"
    "uniform mat4 uVP;\n"
    "uniform vec3 uEye;\n"
    "uniform vec2 uSize;\n"        // (largura, altura) do tipo × escala do TIC
    "uniform float uSway;\n"      // a AMPLITUDE do perfil (kWindProfiles)
    "uniform vec3 uWindDir;\n"    // 1.2.8 (ADR-011): O CAMPO — os mesmos
    "uniform float uWindStrength;\n"   // uniforms do VS das partículas
    "uniform vec2 uWindGust;\n"
    "uniform vec2 uWindNoise;\n"
    "uniform float uTime;\n"       // o relógio da FÍSICA (g_physics.windTime)
    "out vec2 vUv;\n"
    "out float vShade;\n"
    // 1.2.8 (ADR-011) — A RÉPLICA do windFieldGL (o MESMO GLSL do VS das
    // partículas em render/ParticleShader.h: o MESMO hash lowbias32, os
    // MESMOS cantos, as MESMAS 2 oitavas — o MESMO campo que a CPU
    // calcula no windAt; copiado AQUI para não tocar no shader das
    // partículas — o pin afere as expressões IGUAIS nas duas casas)
    "float windHashGL(uint x) {\n"
    "    x ^= (x >> 16);\n"
    "    x *= 0x7feb352du;\n"
    "    x ^= (x >> 15);\n"
    "    x *= 0x846ca68bu;\n"
    "    x ^= (x >> 16);\n"
    "    return float(x & 0xffffu) / 65535.0;\n"
    "}\n"
    "float windCornerGL(ivec3 c) {\n"
    "    return windHashGL((uint(c.x) * 374761393u) +\n"
    "                      (uint(c.y) * 668265263u) +\n"
    "                      (uint(c.z) * 1274126177u));\n"
    "}\n"
    "float windNoise1GL(vec3 p) {\n"
    "    vec3 f = floor(p);\n"
    "    vec3 t = p - f;\n"
    "    ivec3 c = ivec3(f);\n"
    "    float c000 = windCornerGL(c);\n"
    "    float c100 = windCornerGL(c + ivec3(1, 0, 0));\n"
    "    float c010 = windCornerGL(c + ivec3(0, 1, 0));\n"
    "    float c110 = windCornerGL(c + ivec3(1, 1, 0));\n"
    "    float c001 = windCornerGL(c + ivec3(0, 0, 1));\n"
    "    float c101 = windCornerGL(c + ivec3(1, 0, 1));\n"
    "    float c011 = windCornerGL(c + ivec3(0, 1, 1));\n"
    "    float c111 = windCornerGL(c + ivec3(1, 1, 1));\n"
    "    float c00 = c000 + (c100 - c000) * t.x;\n"
    "    float c10 = c010 + (c110 - c010) * t.x;\n"
    "    float c01 = c001 + (c101 - c001) * t.x;\n"
    "    float c11 = c011 + (c111 - c011) * t.x;\n"
    "    float c0 = c00 + (c10 - c00) * t.y;\n"
    "    float c1 = c01 + (c11 - c01) * t.y;\n"
    "    return c0 + (c1 - c0) * t.z;\n"
    "}\n"
    "float windNoise2GL(vec3 p) {\n"
    "    return (windNoise1GL(p) +\n"
    "            0.5 * windNoise1GL(p * 2.03 + vec3(19.19, 7.7, 3.1)))\n"
    "           * (1.0 / 1.5);\n"
    "}\n"
    "vec3 windFieldGL(vec3 pos, float t) {\n"
    "    float mag = uWindStrength;\n"
    "    if (uWindGust.x > 0.0) {\n"
    "        float fase = 6.2831853 *\n"
    "                     windCornerGL(ivec3(floor(pos * 0.5)));\n"
    "        mag += uWindGust.x *\n"
    "               (0.5 + 0.5 * sin(6.2831853 * uWindGust.y * t + fase));\n"
    "    }\n"
    "    if (uWindNoise.x > 0.0 && uWindNoise.y > 0.0 &&\n"
    "        uWindStrength > 0.0) {\n"
    "        float drift = t * uWindNoise.y;\n"
    "        vec3 pn = (pos - uWindDir * drift) * (1.0 / uWindNoise.x);\n"
    "        float n = windNoise2GL(pn);\n"
    "        mag += (n - 0.5) * 2.0 * uWindStrength;\n"
    "    }\n"
    "    if (mag < 0.0) {\n"
    "        mag = 0.0;\n"
    "    }\n"
    "    return uWindDir * mag;\n"
    "}\n"
    "void main() {\n"
    "    vec3 root = aPlant.xyz;\n"
    // o BILBOARD VERTICAL: o quad encara a câmara SEM tombar (o up do
    // mundo fixa a raiz — «quads virados à câmara» do ADR-006; o right
    // da câmara sai do cross do up do mundo com o vetor para o olho)
    "    vec3 toEye = uEye - root;\n"
    "    vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), toEye));\n"
    "    float topness = (aCorner.y + 1.0) * 0.5;\n"
    "    vec3 p = root + right * (aCorner.x * uSize.x * 0.5)\n"
    "                 + vec3(0.0, 1.0, 0.0) * (topness * uSize.y);\n"
    // O VENTO: o CAMPO na RAIZ (a leitura estável — o padrão do sway do
    // PhysicsSystem) × a AMPLITUDE do perfil × o PESO da altura (a raiz
    // fica plantada, o topo dobra — a honesta do ADR-011)
    "    vec3 wind = windFieldGL(root, uTime);\n"
    "    p += wind * uSway * topness;\n"
    "    vUv = aCorner * 0.5 + 0.5;\n"
    "    vShade = 0.75 + 0.25 * topness;\n"   // a raiz mais escura (leitura da forma)
    "    gl_Position = uVP * vec4(p, 1.0);\n"
    "}\n";

// ---- O FRAGMENT SHADER — o desenho procedural por tipo (MASK/discard) --
inline constexpr const char* kFragmentSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"   // a LIÇÃO P0 do GE8320
    "in vec2 vUv;\n"
    "in float vShade;\n"
    "uniform vec3 uColor;\n"      // a cor do tipo (vegColor)
    "uniform vec3 uTrunkCol;\n"   // 1.2.9: o tronco da ÁRVORE (só kind 2)
    "uniform int uKind;\n"        // 0=capim, 1=arbusto, 2=árvore
    "out vec4 fragColor;\n"
    "float sstep(float e0, float e1, float x) {\n"
    "    float d = e1 - e0;\n"
    "    float t = d != 0.0 ? (x - e0) / d : 0.0;\n"
    "    t = clamp(t, 0.0, 1.0);\n"
    "    return t * t * (3.0 - 2.0 * t);\n"
    "}\n"
    "void main() {\n"
    "    vec2 uv = vUv;\n"
    "    float a = 0.0;\n"
    "    vec3 col = uColor;\n"
    "    if (uKind == 2) {\n"
    // ÁRVORE: o tronco (a faixa central da METADE de baixo) + a copa
    // (a elipse da METADE de cima — pende mais para o topo)
    "        float trunk = (1.0 - sstep(0.24, 0.30, abs(uv.x - 0.5)))\n"
    "                      * (1.0 - sstep(0.52, 0.56, uv.y));\n"
    "        vec2 c = vec2(0.5, 0.78);\n"
    "        vec2 e = (uv - c) / vec2(0.44, 0.24);\n"
    "        float copa = 1.0 - sstep(0.92, 1.0, length(e));\n"
    "        a = max(trunk, copa);\n"
    "        col = mix(uTrunkCol, uColor, copa);\n"
    "    } else if (uKind == 1) {\n"
    // ARBUSTO: o blob (a elipse cheia — redondo e baixo)
    "        vec2 c = vec2(0.5, 0.42);\n"
    "        vec2 e = (uv - c) / vec2(0.46, 0.40);\n"
    "        a = 1.0 - sstep(0.94, 1.0, length(e));\n"
    "    } else {\n"
    // CAPIM: 3 LÂMINAS — o desenho |sin| afiado (a lâmina estreita com
    // o meio, alarga na base — a leitura da relva)
    "        float cx = uv.x - 0.5;\n"
    "        float l1 = abs(cx) < (0.05 + 0.16 * uv.y) ? 1.0 : 0.0;\n"
    "        float l2 = abs(cx - 0.28 + 0.34 * (1.0 - uv.y))\n"
    "                   < (0.03 + 0.06 * uv.y) ? 1.0 : 0.0;\n"
    "        float l3 = abs(cx + 0.28 - 0.34 * (1.0 - uv.y))\n"
    "                   < (0.03 + 0.06 * uv.y) ? 1.0 : 0.0;\n"
    "        a = max(max(l1, l2), l3);\n"
    "    }\n"
    "    if (a < 0.5) discard;\n"   // MASK: o descarte dura — depth write ON
    "    fragColor = vec4(col * vShade, 1.0);\n"
    "}\n";

// ---- 1.2.26 (Bloco 1): O FALLBACK SIMPLES GARANTIDO ----------------------
// A regra do dono: shader que falha NÃO é vegetação invisível — é o
// quad BILBOARD sólido na cor do tipo (SEM vento, SEM o desenho
// procedural, SEM discard — nada de inteiros, nada de hash): o par mais
// simples que um GLES 3.0 aceita. Aviso na Consola; se até isto falhar,
// o DrawDiag diz o motivo de sempre.
inline constexpr const char* kVertexSimpleSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location=0) in vec2 aCorner;\n"
    "layout(location=1) in vec4 aPlant;\n"
    "uniform mat4 uVP;\n"
    "uniform vec3 uEye;\n"
    "uniform vec2 uSize;\n"
    "void main() {\n"
    "    vec3 root = aPlant.xyz;\n"
    "    vec3 toEye = uEye - root;\n"
    "    vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), toEye));\n"
    "    float topness = (aCorner.y + 1.0) * 0.5;\n"
    "    vec3 p = root + right * (aCorner.x * uSize.x * 0.5)\n"
    "                 + vec3(0.0, 1.0, 0.0) * (topness * uSize.y);\n"
    "    gl_Position = uVP * vec4(p, 1.0);\n"
    "}\n";

inline constexpr const char* kFragmentSimpleSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "uniform vec3 uColor;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    fragColor = vec4(uColor, 1.0);\n"
    "}\n";

} // namespace veg
} // namespace vv
