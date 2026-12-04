#pragma once
// components/VegetationComp.h — A VEGETAÇÃO (1.2.9 · ADR-006).
//
// O pedido do dono (FASE 2 · ADR-006): capim, arbusto e árvore como TIC
// de vegetação — plantação por INSPECTOR (raio, densidade, semente), o
// CAMPO de vento a mexê-la (os perfis «folha»/«árvore» da tabela
// kWindProfiles da 1.2.8 — o capim/arbusto abana como folha, a árvore
// balança como árvore), INSTANCING (um draw instanciado por TIC — o
// MESMO padrão glDrawArraysInstanced das partículas) e TETO de
// contagem por área (kMaxInstances por TIC).
//
// A PLANTAÇÃO é PURA e DETERMINÍSTICA (a semente manda — o MESMO padrão
// do seedFor das partículas): o disco de raio `radius` centrado na
// origem XZ do TIC recebe `densidade × π·r²` plantas (o teto corta) em
// posições hash-determinísticas com distribuição UNIFORME no disco (o
// sqrt(u) da estatística — sem agregar no centro). O plantio corre POR
// FRAME no draw (barato: ≤ 512 hashes — a escultura do terreno
// acompanha SEM estado pendurado; a altura vem do heightfield ATIVO ou
// do y da origem).
//
// O PINCEL no terreno ficou ADIADO (registo no ADR-006/BACKLOG): a
// máquina do TerrainSculpt (ferramenta + undo próprio + toolbar) é uma
// campanha própria — a plantação por Inspector entrega o ciclo.
//
// Campos (o Inspector edita; o serializer grava SÓ não-defaults):
//   kind    — capim / arbusto / arvore (o tipo define o desenho e o
//             perfil de vento; default capim)
//   radius  — o raio de plantação em u (0.5..20)
//   density — plantas por u² (0.1..20; a contagem = density×π·r²)
//   seed    — a semente do plantio (1..9999; determinístico)
//   active  — a chave do draw
//
// RUNTIME (as posições plantadas) NÃO serializa — o plantio é PURO e
// re-nasce por frame (nada de estado pendurado no .goni).
#include "core/Component.h"
#include "core/Types.h"
#include "components/BodyComp.h"   // 1.2.8: os perfis de vento (a tabela)
#include <cmath>
#include <cstring>

namespace vv {

// o TIPO de vegetação (o vocabulário serializado é SEM acento — o
// identificador do .goni; o RÓTULO do Inspector tem o acento: «Árvore»)
enum class VegKind : u8 {
    Capim   = 0,
    Arbusto = 1,
    Arvore  = 2,
};

inline const char* vegKindName(VegKind k) {
    switch (k) {
        case VegKind::Arbusto: return "arbusto";
        case VegKind::Arvore:  return "arvore";
        default:               return "capim";
    }
}
inline VegKind vegKindFromName(const char* n) {
    if (n && std::strcmp(n, "arbusto") == 0) return VegKind::Arbusto;
    if (n && std::strcmp(n, "arvore") == 0) return VegKind::Arvore;
    return VegKind::Capim;
}

class VegetationComp : public Component {
public:
    // os tetos/defaults da casa (documentados; o clampFields afere)
    static constexpr f32 kRadiusDefault = 3.0f;    // u — o disco de plantação
    static constexpr f32 kRadiusMin = 0.5f;
    static constexpr f32 kRadiusMax = 20.0f;
    static constexpr f32 kDensityDefault = 2.0f;  // plantas/u²
    static constexpr f32 kDensityMin = 0.1f;
    static constexpr f32 kDensityMax = 20.0f;
    static constexpr i32 kSeedDefault = 1;
    static constexpr i32 kSeedMin = 1;
    static constexpr i32 kSeedMax = 9999;

    VegKind kind = VegKind::Capim;
    f32 radius = kRadiusDefault;     // serializado "raio" só se != default
    f32 density = kDensityDefault;   // serializado "dens"
    i32 seed = kSeedDefault;          // serializado "seed"
    bool active = true;               // serializado "active"

    void clampFields() {
        if (std::isnan(radius)) radius = kRadiusDefault;   // NaN → default
        if (radius < kRadiusMin) radius = kRadiusMin;
        if (radius > kRadiusMax) radius = kRadiusMax;
        if (std::isnan(density)) density = kDensityDefault;
        if (density < kDensityMin) density = kDensityMin;
        if (density > kDensityMax) density = kDensityMax;
        if (seed < kSeedMin) seed = kSeedMin;
        if (seed > kSeedMax) seed = kSeedMax;
        if (kind != VegKind::Arbusto && kind != VegKind::Arvore) {
            kind = VegKind::Capim;   // corrupção cai no default (a defesa)
        }
    }

    // o nome canónico do componente (o serializer/Inspector)
    static const char* compName() { return "VegetationComp"; }
};

// ---------------------------------------------------------------------------
// AS PURAS DA VEGETAÇÃO (o plantio + os contratos — host-testáveis)
// ---------------------------------------------------------------------------
namespace veg {

// O TETO DE CONTAGEM POR ÁREA (a spec do dono: «teto de contagem por
// área»): o máximo de plantas POR TIC — o orçamento declarado do
// GE8320 (512 quads instanciados num draw = 2048 vértices, o MESMO
// tamanho do buffer de seeds das partículas)
static constexpr u32 kMaxInstances = 512;

// a contagem do plantio: density × π·r² CLAMPADO ao teto (o corte é
// honesto — o Inspector mostra o raio/densidade; o draw planta o teto)
inline u32 vegCount(f32 density, f32 radius) {
    if (density <= 0.0f || radius <= 0.0f) {
        return 0;
    }
    const f32 area = 3.1415927f * radius * radius;
    const f32 n = density * area;
    if (n >= static_cast<f32>(kMaxInstances)) {
        return kMaxInstances;
    }
    if (n < 1.0f) {
        return 0;
    }
    return static_cast<u32>(n + 0.5f);
}

// O PERFIL DE VENTO POR TIPO (o ADR-006 manda usar os perfis da 1.2.8):
// o capim e o arbusto abanam como FOLHA (tudo exposto — ζ=0.5); a
// árvore balança como ÁRVORE (a copa, suave — o tronco fica)
inline WindProfile vegWindProfile(VegKind k) {
    return k == VegKind::Arvore ? WindProfile::Arvore : WindProfile::Folha;
}

// a DIMENSÃO por tipo (largura × altura em u — a ESCALA do TIC
// multiplica ambas): capim baixo e fino, arbusto redondo, árvore alta
inline void vegSize(VegKind k, f32& w, f32& h) {
    switch (k) {
        case VegKind::Arbusto: w = 0.9f;  h = 0.7f;  break;
        case VegKind::Arvore:  w = 1.8f;  h = 2.6f;  break;
        default:               w = 0.5f;  h = 0.35f; break;   // capim
    }
}

// AS CORES por tipo (RGB 0..1 — as da casa, declaradas AQUI; a água tem
// as suas em WaterComp; o céu as dele em Environment — o componente é
// o dono dos seus defaults de cena)
inline void vegColor(VegKind k, f32 out[3]) {
    switch (k) {
        case VegKind::Arbusto:
            out[0] = 0.16f; out[1] = 0.42f; out[2] = 0.14f; break;
        case VegKind::Arvore:
            out[0] = 0.20f; out[1] = 0.40f; out[2] = 0.16f; break;
        default:            // capim — o verde claro da relva
            out[0] = 0.34f; out[1] = 0.58f; out[2] = 0.20f; break;
    }
}
// o TRONCO da árvore (a parte de baixo do quad — o castanho da casa)
inline void vegTrunkColor(f32 out[3]) {
    out[0] = 0.35f;
    out[1] = 0.24f;
    out[2] = 0.14f;
}

// UMA PLANTA (runtime — o plantio por frame gera; NÃO serializa)
struct VegInstance {
    f32 x;
    f32 z;
    f32 y;      // a altura no mundo (terreno ou a origem do TIC)
    f32 phase;  // o jitter [0,1) da planta (o hash — determinístico)
};

// o hash do plantio (a família lowbias32 da casa — o MESMO do windCorner;
// uma fonte de aleatório inteiro só, determinística em CPU)
inline u32 vegHash(u32 x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// A FONTE ÚNICA DO PLANTIO (pura, determinística pela semente): `count`
// plantas no disco de raio `radius` centrado em (ox, oz) — a posição é
// UNIFORME no disco (r = sqrt(u)·radius — o ponto da estatística, sem
// empilhar no centro), a altura vem de heightAt (o callback do chamador:
// o terreno ATIVO ou a origem Y fixa) e o phase é o hash [0,1).
//
// GL-free: o pin afere o determinismo (a MESMA semente → o MESMO
// plantio; sementes diferentes → plantas diferentes)
inline void vegPlant(const VegetationComp& v, f32 ox, f32 oz, f32 oy,
                      f32 (*heightAt)(f32 x, f32 z, void* ctx), void* ctx,
                      VegInstance* out, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        const u32 h0 = vegHash(static_cast<u32>(v.seed) * 2027u + i * 3u + 1u);
        const u32 h1 = vegHash(static_cast<u32>(v.seed) * 8087u + i * 3u + 2u);
        const u32 h2 = vegHash(static_cast<u32>(v.seed) * 4441u + i * 3u + 3u);
        const f32 u = static_cast<f32>(h0 & 0xffffu) * (1.0f / 65535.0f);
        const f32 ang = static_cast<f32>(h1 & 0xffffu) * (1.0f / 65535.0f) *
                         6.2831853f;
        const f32 r = std::sqrt(u) * v.radius;   // UNIFORME no disco
        const f32 px = ox + std::cos(ang) * r;
        const f32 pz = oz + std::sin(ang) * r;
        out[i].x = px;
        out[i].z = pz;
        out[i].y = heightAt ? heightAt(px, pz, ctx) : oy;
        out[i].phase = static_cast<f32>(h2 & 0xffffu) * (1.0f / 65535.0f);
    }
}

} // namespace veg
} // namespace vv
