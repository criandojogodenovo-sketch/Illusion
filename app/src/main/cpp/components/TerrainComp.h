#pragma once
// components/TerrainComp.h — o TIC DE TERRENO (fase/terreno T1).
//
// O heightmap em CHUNKS da casa: uma grelha GLOBAL de alturas (f32, unidades
// de mundo no Y) partilhada pelos chunks — o vértice da COSTUREIRA entre
// chunks existe UMA vez na grelha (não há cópia por chunk: nunca há costura
// desalinhada por construção). O chunk NÃO é uma estrutura separada: é uma
// JANELA (kQuads×kQuads quads) sobre a grelha — o render gera a malha do
// chunk lendo o rect certo (render/TerrainMesh.h), o dirty é por chunk.
//
// ESCALA (a decisão confirmada pelo dono na Fase 0): chunk de 32×32 quads
// (33×33 vértices) — 1089 vértices/chunk, CABE no índice u16 do Mesh de
// sempre (65535) com folga; 8×8 chunks no teto = 257×257 vértices globais.
//
// COORDENADAS: a patch é CENTRADA no TIC — local X∈[-w/2,+w/2],
// Z∈[-d/2,+d/2] (como o cubo de sempre, não uma patch que foge para +X).
// A grelha global gx∈[0,gridX-1] mapeia lx = -w/2 + gx*step (step =
// chunkWorld/kQuads). O Transform3D do TIC posiciona o mundo inteiro.
//
// LOD (o pedido do dono: «heightmap em chunks com LOD»): POR CHUNK, nos
// ÍNDICES — os vértices ficam todos (33×33), os índices decimam o passo
// (nível 1 = 1/2 dos quads, nível 2 = 1/4). lod1/lod2 são as distâncias
// (unidades de mundo, do olho ao AABB do chunk) onde muda o nível; 0 = OFF
// (sempre nível 0). A troca é barata (re-upload SÓ do EBO — ver
// Mesh::updateIndices) e nunca muda os vértices: a silhueta longe fica
// igual byte a byte ao aproximar (o nível 0 redesenha o detalhe).
//
// PURO / GL-free / Android-free: roda nos testes do CI Linux como o resto
// do core; a matemática da malha vive em render/TerrainMesh.h (também
// GL-free); o espelho GPU vive no main.cpp (Mesh por chunk).
#include "core/Component.h"
#include "core/Types.h"
#include <cmath>
#include <string>
#include <vector>

namespace vv {

class TerrainComp : public Component {
public:
    // ---- as constantes da casa (os pins do test_terrain aferram) ----------
    static constexpr u32 kQuads = 32;               // quads por lado do chunk
    static constexpr u32 kVertsSide = kQuads + 1;   // 33×33 vértices/chunk
    static constexpr u32 kChunksMin = 1;
    static constexpr u32 kChunksMax = 8;   // o orçamento mobile (8×8 chunks)
    static constexpr f32 kChunkWorldDefault = 8.0f;   // unidades por chunk
    static constexpr f32 kChunkWorldMin = 2.0f;
    static constexpr f32 kChunkWorldMax = 64.0f;
    static constexpr f32 kLod1Default = 32.0f;   // nível 1 além desta distância
    static constexpr f32 kLod2Default = 96.0f;   // nível 2 além desta
    static constexpr f32 kLodMax = 1000.0f;
    // o verde-terra de fábrica (um chão que LÊ chão; o tint é editável)
    static constexpr f32 kTintDefault[3] = {0.44f, 0.55f, 0.38f};

    // ---- os campos (o Inspector edita; o serializer grava) ---------------
    u32  chunksX = 2;   // a grelha N×M de chunks
    u32  chunksZ = 2;
    f32  chunkWorld = kChunkWorldDefault;   // lado do chunk (unidades)
    f32  lod1 = kLod1Default;   // 0 = OFF (sempre nível 0)
    f32  lod2 = kLod2Default;   // 0 = OFF (nível 0 e 1 apenas)
    bool active = true;   // o invariante da casa (o TIC ativo manda)
    f32  tint[3] = {kTintDefault[0], kTintDefault[1], kTintDefault[2]};
    std::string texPath;   // "" = o tint só (a T3 traz as camadas de pesos)

    // ---- a grelha de alturas (runtime + persistida quando esculpida) ------
    // (chunksZ*kQuads+1) linhas × (chunksX*kQuads+1) colunas, row-major por
    // [gz*gridX + gx]. Flat de fábrica (tudo 0.0f). A grelha NASCE no membro
    // (2×2 = 65×65 zeros, SUJA) — um TerrainComp solto (testes/inspector) é
    // válido NUNCA: o setHeight não escreve fora por falta de grelha
    // (a lição do pin terrain_grid: o componente vive SEM o factory).
    std::vector<f32> heights =
        std::vector<f32>((2u * kQuads + 1u) * (2u * kQuads + 1u),
                         0.0f);   // 65×65 (os 2×2 chunks de fábrica)
    // dirty POR CHUNK (chunksX*chunksZ bytes; 0 = limpo) — o render limpa ao
    // subir a malha; a escultura (T2) marca. Runtime, NÃO serializado.
    std::vector<u8> dirty = std::vector<u8>(4, 1u);   // 2×2 suja de fábrica

    // ---- a geometria da grelha ---------------------------------------------
    u32 gridX() const { return chunksX * kQuads + 1; }
    u32 gridZ() const { return chunksZ * kQuads + 1; }
    u32 chunkCount() const { return chunksX * chunksZ; }
    // o passo entre vértices (unidades de mundo)
    f32 step() const { return chunkWorld / static_cast<f32>(kQuads); }
    // as dimensões da patch (unidades de mundo)
    void worldSize(f32& w, f32& d) const {
        w = static_cast<f32>(chunksX) * chunkWorld;
        d = static_cast<f32>(chunksZ) * chunkWorld;
    }

    // Redimensiona a grelha (com PRESERVAÇÃO por rect: o que sobrevive nas
    // duas dimensões fica; a área nova nasce flat; a que sai perde-se — o
    // undo da criação guarda o before). Repõe dirty em TODOS os chunks.
    void resize(u32 cx, u32 cz) {
        cx = clampChunks(cx);
        cz = clampChunks(cz);
        if (cx == chunksX && cz == chunksZ) {
            return;   // nada muda — os dados e o dirty ficam
        }
        const u32 ogx = gridX(), ogz = gridZ();
        std::vector<f32> old = std::move(heights);
        chunksX = cx;
        chunksZ = cz;
        heights.assign(static_cast<size_t>(gridX()) * gridZ(), 0.0f);
        // a defesa da casa: só copia o rect comum quando a grelha VELHA é
        // coerente com os campos velhos (uma escrita direta fora do resize
        // deixa grelha estranha — o clampFields/resize repõe, nunca lê fora)
        const bool oldOk =
            old.size() == static_cast<size_t>(ogx) * static_cast<size_t>(ogz);
        if (!old.empty() && oldOk) {
            const u32 ngx = gridX(), ngz = gridZ();
            const u32 mx = ogx < ngx ? ogx : ngx;   // o rect comum
            const u32 mz = ogz < ngz ? ogz : ngz;
            for (u32 z = 0; z < mz; ++z) {
                for (u32 x = 0; x < mx; ++x) {
                    heights[static_cast<size_t>(z) * ngx + x] =
                        old[static_cast<size_t>(z) * ogx + x];
                }
            }
        }
        markAllDirty();
    }

    // acesso cru (a escultura/inspector usam; clampa a GRELHA INTEIRA —
    // índices fora nunca crasham, apanham a borda). Uma grelha INCONSISTENTE
    // (tamanho != gridX×gridZ) lê 0 e escreve NADA (o clampFields/resize repõe)
    bool gridOk() const {
        return heights.size() == static_cast<size_t>(gridX()) * gridZ();
    }
    f32 heightAt(u32 gx, u32 gz) const {
        if (gx >= gridX()) { gx = gridX() - 1; }
        if (gz >= gridZ()) { gz = gridZ() - 1; }
        if (!gridOk()) {
            return 0.0f;
        }
        return heights[static_cast<size_t>(gz) * gridX() + gx];
    }

    // a altura em COORDS LOCAIS CONTÍNUAS (bilinear na grelha; clamp fora da
    // patch — a física (T4) e o pick da escultura (T2) perguntam assim).
    // lx/lz em unidades de mundo locais (a patch centrada na origem).
    f32 heightAtLocal(f32 lx, f32 lz) const {
        f32 w = 0.0f, d = 0.0f;
        worldSize(w, d);
        const f32 u = (lx + w * 0.5f) / step();
        const f32 v = (lz + d * 0.5f) / step();
        if (!std::isfinite(u) || !std::isfinite(v)) {
            return 0.0f;
        }
        f32 fu = u, fv = v;
        const f32 maxU = static_cast<f32>(gridX() - 1);
        const f32 maxV = static_cast<f32>(gridZ() - 1);
        if (fu < 0.0f) fu = 0.0f;
        if (fv < 0.0f) fv = 0.0f;
        if (fu > maxU) fu = maxU;
        if (fv > maxV) fv = maxV;
        const u32 x0 = static_cast<u32>(fu);
        const u32 z0 = static_cast<u32>(fv);
        const u32 x1 = x0 + 1 < gridX() ? x0 + 1 : x0;
        const u32 z1 = z0 + 1 < gridZ() ? z0 + 1 : z0;
        const f32 tx = fu - static_cast<f32>(x0);
        const f32 tz = fv - static_cast<f32>(z0);
        const f32 h00 = heightAt(x0, z0), h10 = heightAt(x1, z0);
        const f32 h01 = heightAt(x0, z1), h11 = heightAt(x1, z1);
        return (h00 * (1.0f - tx) + h10 * tx) * (1.0f - tz) +
               (h01 * (1.0f - tx) + h11 * tx) * tz;
    }

    // escreve a altura de UM vértice da grelha e marca os chunks vizinhos
    // (o vértice da costura pertence aos DOIS chunks; as normais dos
    // vizinhos mudam — a marca 3×3 de chunks é a defesa barata e honesta)
    void setHeight(u32 gx, u32 gz, f32 h) {
        if (gx >= gridX() || gz >= gridZ() || !gridOk()) {
            return;   // grelha estranha — o clampFields/resize repõe
        }
        heights[static_cast<size_t>(gz) * gridX() + gx] = h;
        // o vértice e os vizinhos cardinais (as NORMAIS dos vizinhos mudam
        // com a altura dele) marcam os chunks que os desenham
        markVertexChunksDirty(gx, gz);
        markVertexChunksDirty(gx, gz + 1);
        markVertexChunksDirty(gx, gz - 1);
        markVertexChunksDirty(gx + 1, gz);
        markVertexChunksDirty(gx - 1, gz);
    }

    void markAllDirty() {
        dirty.assign(static_cast<size_t>(chunkCount()), 1u);
    }
    void clearDirty() {
        std::fill(dirty.begin(), dirty.end(), 0u);
    }
    bool chunkDirty(u32 c) const {
        return c < dirty.size() ? dirty[c] != 0 : false;
    }
    void markChunkDirty(u32 c) {
        if (c < dirty.size()) {
            dirty[c] = 1;
        }
    }
    void clearChunkDirty(u32 c) {
        if (c < dirty.size()) {
            dirty[c] = 0;
        }
    }

    // algum vértice esculpido? (o serializer escreve a grelha SÓ quando
    // sim — os .goni de sempre ficam byte a byte)
    bool anyHeightNonZero() const {
        for (const f32 h : heights) {
            if (h != 0.0f) {
                return true;
            }
        }
        return false;
    }

    // o AABB LOCAL da patch (a gizmo/pick e o cull usam; centrado no TIC)
    void localAABB(f32 mn[3], f32 mx[3]) const {
        f32 w = 0.0f, d = 0.0f;
        worldSize(w, d);
        f32 hmin = 0.0f, hmax = 0.0f;
        bool first = true;
        for (const f32 h : heights) {
            if (first) {
                hmin = h;
                hmax = h;
                first = false;
            } else {
                if (h < hmin) hmin = h;
                if (h > hmax) hmax = h;
            }
        }
        if (first) {   // grelha vazia (não devia) — flat
            hmin = 0.0f;
            hmax = 0.0f;
        }
        mn[0] = -w * 0.5f; mx[0] = w * 0.5f;
        mn[1] = hmin;      mx[1] = hmax;
        mn[2] = -d * 0.5f; mx[2] = d * 0.5f;
    }

    // clamps de defesa (o padrão ParticleComp/AudioPlayer — a defesa vive
    // nos DOIS lados: aqui e no setComponentPropValue da bridge)
    void clampFields() {
        chunksX = clampChunks(chunksX);
        chunksZ = clampChunks(chunksZ);
        if (chunkWorld < kChunkWorldMin) chunkWorld = kChunkWorldMin;
        if (chunkWorld > kChunkWorldMax) chunkWorld = kChunkWorldMax;
        if (lod1 < 0.0f) lod1 = 0.0f;
        if (lod1 > kLodMax) lod1 = kLodMax;
        if (lod2 < 0.0f) lod2 = 0.0f;
        if (lod2 > kLodMax) lod2 = kLodMax;
        if (lod2 < lod1) lod2 = lod1;   // a escada é monótona
        for (int i = 0; i < 3; ++i) {
            if (tint[i] < 0.0f) tint[i] = 0.0f;
            if (tint[i] > 1.0f) tint[i] = 1.0f;
        }
        const size_t want = static_cast<size_t>(gridX()) * gridZ();
        if (heights.size() != want) {
            heights.assign(want, 0.0f);   // defesa de load estranho
        }
        if (dirty.size() != static_cast<size_t>(chunkCount())) {
            markAllDirty();
        }
    }

private:
    static u32 clampChunks(u32 c) {
        if (c < kChunksMin) return kChunksMin;
        if (c > kChunksMax) return kChunksMax;
        return c;
    }
    // os chunks que DESENHAM o vértice (gx,gz): floor((gx-1)/k) .. floor(gx/k)
    void markVertexChunksDirty(u32 gx, u32 gz) {
        if (gx >= gridX() || gz >= gridZ()) {
            return;
        }
        const u32 cxA = gx / kQuads;
        const u32 czA = gz / kQuads;
        const u32 cxB = gx > 0 ? (gx - 1) / kQuads : cxA;
        const u32 czB = gz > 0 ? (gz - 1) / kQuads : czA;
        markChunkDirty(czA * chunksX + cxA);
        markChunkDirty(czA * chunksX + cxB);
        markChunkDirty(czB * chunksX + cxA);
        markChunkDirty(czB * chunksX + cxB);
    }
};

} // namespace vv
