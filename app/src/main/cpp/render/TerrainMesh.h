#pragma once
// render/TerrainMesh.h — a MATEMÁTICA PURA da malha do chunk de terreno
// (fase/terreno T1).
//
// GL-free / host-testável (o padrão Grid.h): TODA a geração de geometria do
// chunk vive AQUI em funções puras — o main.cpp só faz o upload (Mesh por
// chunk) e os pins do test_terrain aferram a matemática sem GL:
//
//   chunkVertices(t,cx,cz,out) — os kVertsSide² vértices do chunk:
//     · pos LOCAL (a patch centrada no TIC; o model matrix posiciona);
//     · normal por DIFERENÇAS CENTRAIS na grelha GLOBAL (o vizinho do outro
//       lado da costura é o MESMO vértice da grelha — as normais CASAM por
//       construção, sem costura visível entre chunks);
//     · uv GLOBAL (lx/4, lz/4) — a textura repete a cada 4 unidades de mundo
//       e é CONTÍNUA entre chunks (o padrão das texturas tileáveis).
//
//   chunkIndices(level,out) — o padrão de índices do nível de LOD:
//     · nível 0: 32×32 quads  = 2048 triângulos (6144 índices)
//     · nível 1: 16×16 quads  =  512 triângulos (1536 índices, passo 2)
//     · nível 2:  8×8  quads  =  128 triângulos ( 384 índices, passo 4)
//     Os VÉRTICES nunca mudam (33×33 de sempre) — só os índices decimam: a
//     troca de LOD é um re-upload barato do EBO (Mesh::updateIndices).
//
//   lodLevelFor(dist,lod1,lod2) — o nível pelo qual o chunk desenha à
//     distância dist (do olho ao ponto MAIS PRÓXIMO do AABB do chunk);
//     0 = OFF nos thresholds (sempre nível 0).
//
//   chunkAabb(t,cx,cz,mn,mx) — o AABB LOCAL do chunk (o cull por frustum e
//     o pick projetam por aí).
#include "components/TerrainComp.h"
#include "core/Types.h"
#include "render/Vertex.h"
#include <cmath>
#include <vector>

namespace vv {
namespace terrain {

// os níveis de LOD da casa (nível 2 = ¼ dos quads)
inline constexpr u32 kLodLevels = 3;

// a escala do UV (uma repetição da textura a cada 4 unidades de mundo)
inline constexpr f32 kUvScale = 1.0f / 4.0f;

// os vértices do chunk (cx,cz) — out.size() == kVertsSide*kVertsSide.
// RECUSA (out vazio, false) a grelha inválida (a defesa de sempre).
inline bool chunkVertices(const TerrainComp& t, u32 cx, u32 cz,
                          std::vector<Vertex>& out) {
    out.clear();
    if (cx >= t.chunksX || cz >= t.chunksZ || t.heights.empty()) {
        return false;
    }
    f32 w = 0.0f, d = 0.0f;
    t.worldSize(w, d);
    const f32 step = t.step();
    const f32 x0 = -w * 0.5f + static_cast<f32>(cx) * t.chunkWorld;
    const f32 z0 = -d * 0.5f + static_cast<f32>(cz) * t.chunkWorld;
    const u32 gx0 = cx * TerrainComp::kQuads;
    const u32 gz0 = cz * TerrainComp::kQuads;
    out.resize(static_cast<size_t>(TerrainComp::kVertsSide) *
               TerrainComp::kVertsSide);
    for (u32 lz = 0; lz < TerrainComp::kVertsSide; ++lz) {
        for (u32 lx = 0; lx < TerrainComp::kVertsSide; ++lx) {
            const u32 gx = gx0 + lx;
            const u32 gz = gz0 + lz;
            Vertex& v =
                out[static_cast<size_t>(lz) * TerrainComp::kVertsSide + lx];
            const f32 h = t.heightAt(gx, gz);
            v.pos = Vec3{x0 + static_cast<f32>(lx) * step, h,
                         z0 + static_cast<f32>(lz) * step};
            // a normal por diferenças centrais na GRELHA GLOBAL (nas bordas
            // globais cai para one-sided — nunca lê fora)
            const u32 gxm = gx > 0 ? gx - 1 : gx;
            const u32 gxp = gx + 1 < t.gridX() ? gx + 1 : gx;
            const u32 gzm = gz > 0 ? gz - 1 : gz;
            const u32 gzp = gz + 1 < t.gridZ() ? gz + 1 : gz;
            const f32 dhdxE = t.heightAt(gxp, gz) - t.heightAt(gxm, gz);
            const f32 dxw = static_cast<f32>(gxp - gxm) * step;
            const f32 dhdzE = t.heightAt(gx, gzp) - t.heightAt(gx, gzm);
            const f32 dzw = static_cast<f32>(gzp - gzm) * step;
            f32 nx = 0.0f, ny = 1.0f, nz = 0.0f;
            if (dxw > 1e-6f && dzw > 1e-6f) {
                nx = -dhdxE / dxw;
                nz = -dhdzE / dzw;
                const f32 len = std::sqrt(nx * nx + ny * ny + nz * nz);
                if (len > 1e-6f) {
                    nx /= len;
                    ny /= len;
                    nz /= len;
                } else {
                    nx = 0.0f; ny = 1.0f; nz = 0.0f;
                }
            }
            v.normal = Vec3{nx, ny, nz};
            v.uv = Vec2{v.pos.x * kUvScale, v.pos.z * kUvScale};
        }
    }
    return true;
}

// o padrão de índices do nível de LOD (0=1/1, 1=1/2, 2=1/4 dos quads).
// Os índices referem-se à grelha LOCAL do chunk (0..1088) — o mesmo layout
// do chunkVertices. Nível >2 clamp ao teto da casa.
inline void chunkIndices(u32 level, std::vector<u16>& out) {
    if (level >= kLodLevels) {
        level = kLodLevels - 1;
    }
    const u32 skip = 1u << level;   // 1, 2, 4
    const u32 quads = TerrainComp::kQuads / skip;
    out.clear();
    out.reserve(static_cast<size_t>(quads) * quads * 6);
    for (u32 qz = 0; qz < quads; ++qz) {
        for (u32 qx = 0; qx < quads; ++qx) {
            const u32 x0 = qx * skip;
            const u32 z0 = qz * skip;
            const u32 x1 = x0 + skip;
            const u32 z1 = z0 + skip;
            const u16 a = static_cast<u16>(z0 * TerrainComp::kVertsSide + x0);
            const u16 b = static_cast<u16>(z0 * TerrainComp::kVertsSide + x1);
            const u16 c = static_cast<u16>(z1 * TerrainComp::kVertsSide + x1);
            const u16 e = static_cast<u16>(z1 * TerrainComp::kVertsSide + x0);
            out.push_back(a);
            out.push_back(e);
            out.push_back(b);
            out.push_back(b);
            out.push_back(e);
            out.push_back(c);
        }
    }
}

// o NÚMERO de índices do nível (sem construir — o orçamento do draw)
inline u32 indexCountFor(u32 level) {
    if (level >= kLodLevels) {
        level = kLodLevels - 1;
    }
    const u32 quads = TerrainComp::kQuads / (1u << level);
    return quads * quads * 6;
}

// o nível de LOD pela distância (unidades de mundo) — os thresholds são os
// campos lod1/lod2 do componente (0 = OFF: sempre nível 0)
inline u32 lodLevelFor(f32 dist, f32 lod1, f32 lod2) {
    if (!(dist > 0.0f)) {
        dist = 0.0f;   // NaN/negativo — perto, nível 0
    }
    if (lod2 > 0.0f && dist >= lod2) {
        return 2;
    }
    if (lod1 > 0.0f && dist >= lod1) {
        return 1;
    }
    return 0;
}

// o AABB LOCAL do chunk (o rect de quads dele na grelha + as alturas)
inline void chunkAabb(const TerrainComp& t, u32 cx, u32 cz, f32 mn[3],
                      f32 mx[3]) {
    f32 w = 0.0f, d = 0.0f;
    t.worldSize(w, d);
    const f32 x0 = -w * 0.5f + static_cast<f32>(cx) * t.chunkWorld;
    const f32 z0 = -d * 0.5f + static_cast<f32>(cz) * t.chunkWorld;
    const u32 gx0 = cx * TerrainComp::kQuads;
    const u32 gz0 = cz * TerrainComp::kQuads;
    f32 hmin = 0.0f, hmax = 0.0f;
    bool first = true;
    for (u32 lz = 0; lz < TerrainComp::kVertsSide; ++lz) {
        for (u32 lx = 0; lx < TerrainComp::kVertsSide; ++lx) {
            const f32 h = t.heightAt(gx0 + lx, gz0 + lz);
            if (first) {
                hmin = h;
                hmax = h;
                first = false;
            } else {
                if (h < hmin) hmin = h;
                if (h > hmax) hmax = h;
            }
        }
    }
    mn[0] = x0;                  mx[0] = x0 + t.chunkWorld;
    mn[1] = hmin;                mx[1] = hmax;
    mn[2] = z0;                  mx[2] = z0 + t.chunkWorld;
}

// fase/terreno T4 — a altura do terreno em COORDS DE MUNDO (a física e o
// repouso dos corpos perguntam por AQUI: mundo→local pelo conjugado da
// rotação + escala, bilinear na grelha, o Y de volta ao mundo). Sem
// terreno/transform válido devolve −1e30 (o chamador ignora).
inline f32 terrainWorldHeight(const TerrainComp& tc, const Transform3D& tr,
                              f32 wx, f32 wz) {
    if (!tc.gridOk() || tr.scale.x == 0.0f || tr.scale.z == 0.0f) {
        return -1e30f;
    }
    const Quat conj{-tr.rot.x, -tr.rot.y, -tr.rot.z, tr.rot.w};
    const Vec3 d = conj.rotate(Vec3{wx - tr.pos.x, 0.0f, wz - tr.pos.z});
    const f32 lx = d.x / tr.scale.x;
    const f32 lz = d.z / tr.scale.z;
    const f32 lh = tc.heightAtLocal(lx, lz);
    return tr.pos.y + lh * tr.scale.y;
}

} // namespace terrain
} // namespace vv
