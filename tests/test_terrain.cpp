// tests/test_terrain.cpp — fase/terreno T1: O TIC DE TERRENO.
//
// Os pins da fase (a escala confirmada pelo dono na Fase 0: chunk de
// 32×32 quads, 33×33 vértices — CABE no índice u16 com folga):
//   terrain_grid        — as constantes da casa + o resize com
//                        PRESERVAÇÃO por rect (o que sobrevive fica; a
//                        área nova nasce flat) + a defesa do clampFields
//   terrain_height      — heightAtLocal bilinear (o centro da célula é a
//                        média dos 4; o clamp fora da patch é a borda) +
//                        o setHeight marca os chunks vizinhos (a costura)
//   terrain_mesh_gen    — os 1089 vértices do chunk nas POSIÇÕES certas
//                        (a patch CENTRADA), as NORMAIS planas (0,1,0) no
//                        flat, a normal inclinada numa encosta, e as
//                        normais da COSTURA IGUAIS nos DOIS chunks (a
//                        grelha é global — nunca há costura visível) +
//                        os UVs globais (a textura é contínua entre chunks)
//   terrain_lod         — os índices dos 3 níveis (6144/1536/384 — o
//                        passo 1/2/4) + lodLevelFor (os thresholds; 0=OFF)
//   terrain_aabb        — o AABB da patch centrada + as alturas do chunk
//   terrain_preset      — o preset Terreno cria o TIC com Transform3D +
//                        TerrenoComp (a grelha de fábrica 2×2; SEM mesh,
//                        SEM física — a colisão vem na T4)
//   terrain_serialize   — o .goni: FLAT não tem "h" (os ficheiros de
//                        sempre ficam byte a byte); esculpido faz o
//                        round-trip quantizado (|h-h'| <= 5e-4); um "h"
//                        com comprimento errado é IGNORADO (nunca lê fora)
//   terrain_undo        — o snapTic leva a grelha esculpida; o undo do
//                        delete RE-CRIA o terreno com as alturas INTACTAS
//                        (o snapshot tem tudo; o snapEq conta a grelha)
#include "TestFramework.h"
#include "components/TerrainComp.h"
#include "components/Transform3D.h"
#include "core/Presets.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "core/UndoStack.h"
#include "render/TerrainMesh.h"
#include "physics/PhysicsSystem.h"   // fase/terreno T4

#include <cmath>
#include <cstdio>
#include <string>

using namespace vv;

namespace {

bool nearEq(f32 a, f32 b, f32 eps = 1e-5f) {
    return std::fabs(a - b) <= eps;
}

int countSub(const std::string& s, const char* sub) {
    int n = 0;
    for (size_t p = s.find(sub); p != std::string::npos;
         p = s.find(sub, p + 1)) {
        ++n;
    }
    return n;
}

} // namespace

// ---- PIN terrain_grid (a escala da casa + o resize honesto) ------------------
TEST(terrain_grid) {
    EXPECT_MSG(TerrainComp::kQuads == 32,
               "terrain_grid: o chunk da casa são 32 quads (a escala "
               "confirmada pelo dono)");
    EXPECT_MSG(TerrainComp::kVertsSide == 33,
               "terrain_grid: 33 vértices por lado (1089/chunk — cabe no "
               "u16)");
    TerrainComp tc;
    EXPECT_MSG(tc.chunksX == 2 && tc.chunksZ == 2,
               "terrain_grid: a fábrica é 2×2 chunks");
    EXPECT_MSG(tc.gridX() == 65 && tc.gridZ() == 65,
               "terrain_grid: a grelha global conta a costura UMA vez "
               "(65×65 no 2×2 — nunca 4×33)");
    EXPECT_MSG(tc.heights.size() == 65u * 65u,
               "terrain_grid: a grelha nasce do tamanho certo");
    EXPECT_MSG(!tc.anyHeightNonZero(),
               "terrain_grid: a fábrica é FLAT (tudo 0)");
    EXPECT_MSG(tc.dirty.size() == 4 && tc.chunkDirty(0),
               "terrain_grid: a fábrica nasce SUJA (o draw sobe tudo)");

    // o GROW preserva o rect comum (a área nova nasce flat)
    tc.setHeight(3, 3, 1.5f);
    tc.resize(3, 2);   // +1 chunk em X
    EXPECT_MSG(tc.chunksX == 3 && tc.gridX() == 97,
               "terrain_grid: o grow conta a grelha nova");
    EXPECT_MSG(nearEq(tc.heightAt(3, 3), 1.5f),
               "terrain_grid: o rect comum SOBREVIVE ao grow");
    // o SHRINK corta (+X sai) — o que fica dentro fica
    tc.resize(2, 2);
    EXPECT_MSG(tc.chunksX == 2 && tc.gridX() == 65,
               "terrain_grid: o shrink volta ao tamanho");
    EXPECT_MSG(nearEq(tc.heightAt(3, 3), 1.5f),
               "terrain_grid: o rect comum sobrevive ao shrink (3,3 segue "
               "dentro dos 65)");

    // a defesa: grelha corrompida renasce flat + suja
    tc.heights.clear();
    tc.clampFields();
    EXPECT_MSG(tc.heights.size() == 65u * 65u && !tc.anyHeightNonZero(),
               "terrain_grid: o clampFields repõe a grelha corrompida");
    EXPECT_MSG(tc.chunkDirty(0), "terrain_grid: a reposição suja os chunks");
}

// ---- PIN terrain_height (a bilinear + a marca da costura) ---------------------
TEST(terrain_height) {
    TerrainComp tc;
    // uma pirâmide suave no centro da célula (0,0)-(1,1): os 4 cantos
    tc.setHeight(0, 0, 1.0f);
    tc.setHeight(1, 0, 0.0f);
    tc.setHeight(0, 1, 0.0f);
    tc.setHeight(1, 1, 0.0f);
    // passo = 8/32 = 0.25: o 1/4 da CÉLULA é u=v=0.25 (lx=-8+0.0625),
    // o CENTRO é u=v=0.5 (lx=-8+0.125) — a média ponderada dos 4 cantos
    EXPECT_MSG(nearEq(tc.heightAtLocal(-8.0f + 0.0625f, -8.0f + 0.0625f),
                      0.5625f, 1e-4f),
               "terrain_height: o 1/4 da célula é a média ponderada "
               "(bilinear — 1·0.75·0.75)");
    EXPECT_MSG(nearEq(tc.heightAtLocal(-8.0f + 0.125f, -8.0f + 0.125f),
                      0.25f, 1e-4f),
               "terrain_height: o centro da célula é a média dos 4");
    // fora da patch: o CLAMP à borda (nunca NaN, nunca lê fora) —
    // lx=-100 clampa a u=0; lz=0 é o v=32 (a linha do centro da patch)
    EXPECT_MSG(nearEq(tc.heightAtLocal(-100.0f, 0.0f), tc.heightAt(0, 32)),
               "terrain_height: fora da patch a altura é a da BORDA");
    // o setHeight marca os chunks que desenham o vértice + os vizinhos
    tc.markAllDirty();
    tc.clearDirty();
    tc.setHeight(32, 32, 2.0f);   // a COSTURA do 2×2: o 4 cantos se tocam
    EXPECT_MSG(tc.chunkDirty(0) && tc.chunkDirty(1) && tc.chunkDirty(2) &&
                   tc.chunkDirty(3),
               "terrain_height: o vértice da costura suja os 4 chunks "
               "que o desenham");
}

// ---- PIN terrain_mesh_gen (posições, normais, costura, UVs) -------------------
TEST(terrain_mesh_gen) {
    TerrainComp tc;
    std::vector<Vertex> v;
    if (!terrain::chunkVertices(tc, 0, 0, v)) {
        EXPECT_MSG(false, "terrain_mesh_gen: o chunk 0 gera");
        return;
    }
    EXPECT_MSG(v.size() == 1089,
               "terrain_mesh_gen: 33×33 = 1089 vértices por chunk");
    // a patch 2×2 de 8 = 16×16 CENTRADA: o chunk (0,0) nasce em
    // x∈[-8,0], z∈[-8,0]
    const Vertex& first = v[0];
    EXPECT_MSG(nearEq(first.pos.x, -8.0f) && nearEq(first.pos.z, -8.0f) &&
                   nearEq(first.pos.y, 0.0f),
               "terrain_mesh_gen: a patch é CENTRADA (o canto nasce em "
               "-8,-8 — nunca em 0,0)");
    const Vertex& last = v[1088];
    EXPECT_MSG(nearEq(last.pos.x, 0.0f) && nearEq(last.pos.z, 0.0f),
               "terrain_mesh_gen: o canto oposto do chunk (0,0) fecha na "
               "origem");
    // FLAT: a normal é para cima
    EXPECT_MSG(nearEq(first.normal.x, 0.0f) && nearEq(first.normal.y, 1.0f) &&
                   nearEq(first.normal.z, 0.0f),
               "terrain_mesh_gen: o flat tem a normal (0,1,0)");
    // os UVs globais (contínuos entre chunks — a textura tileia)
    EXPECT_MSG(nearEq(first.uv.x, -8.0f * terrain::kUvScale) &&
                   nearEq(first.uv.y, -8.0f * terrain::kUvScale),
               "terrain_mesh_gen: o UV nasce do MUNDO (uma repetição a "
               "cada 4 unidades)");
    // uma encosta SUAVE: o vizinho +X a +0.2 inclina a normal para -X
    // (dh/dx = 0.2/0.5 = 0.4 → n ≈ (-0.37, 0.93, 0) — a derivada central)
    tc.setHeight(2, 16, 0.2f);   // gx=2, gz=16 (dentro do chunk 0)
    std::vector<Vertex> v2;
    if (!terrain::chunkVertices(tc, 0, 0, v2)) {
        EXPECT_MSG(false, "terrain_mesh_gen: o re-gen com monte falhou");
        return;
    }
    const Vertex& mid = v2[16 * 33 + 1];   // gx=1, gz=16
    EXPECT_MSG(mid.normal.x < -0.1f && mid.normal.y > 0.5f,
               "terrain_mesh_gen: a encosta inclina a normal para -X "
               "(a derivada central)");
    // a COSTURA: o vértice (1,16) do chunk 0 e o vértice (0,16) do
    // chunk 1 são o MESMO ponto do mundo — as normais CASAM byte a byte
    std::vector<Vertex> v3;
    if (!terrain::chunkVertices(tc, 1, 0, v3)) {
        EXPECT_MSG(false, "terrain_mesh_gen: o chunk 1 gera");
        return;
    }
    const Vertex& seam0 = v2[16 * 33 + 32];   // gx=32 (costura), gz=16
    const Vertex& seam1 = v3[16 * 33 + 0];    // gx=32 (o outro lado), gz=16
    EXPECT_MSG(nearEq(seam0.pos.x, seam1.pos.x) &&
                   nearEq(seam0.pos.y, seam1.pos.y) &&
                   nearEq(seam0.pos.z, seam1.pos.z),
               "terrain_mesh_gen: a costura é o MESMO ponto (a grelha "
               "é global)");
    EXPECT_MSG(nearEq(seam0.normal.x, seam1.normal.x, 1e-6f) &&
                   nearEq(seam0.normal.y, seam1.normal.y, 1e-6f) &&
                   nearEq(seam0.normal.z, seam1.normal.z, 1e-6f),
               "terrain_mesh_gen: as NORMAIS casam na costura (nunca há "
               "sombra visível entre chunks)");
    // grelha vazia recusa (defesa)
    TerrainComp empty;
    empty.heights.clear();
    std::vector<Vertex> vE;
    EXPECT_MSG(!terrain::chunkVertices(empty, 0, 0, vE),
               "terrain_mesh_gen: a grelha inválida RECUSA (nunca gera "
               "lixo)");
}

// ---- PIN terrain_lod (os índices por nível + os thresholds) -------------------
TEST(terrain_lod) {
    std::vector<u16> idx;
    terrain::chunkIndices(0, idx);
    EXPECT_MSG(idx.size() == 6144,
               "terrain_lod: o nível 0 são 2048 triângulos (6144 índices)");
    terrain::chunkIndices(1, idx);
    EXPECT_MSG(idx.size() == 1536,
               "terrain_lod: o nível 1 é 1/4 dos triângulos (16×16 quads)");
    terrain::chunkIndices(2, idx);
    EXPECT_MSG(idx.size() == 384,
               "terrain_lod: o nível 2 é 1/16 (8×8 quads)");
    EXPECT_MSG(terrain::indexCountFor(0) == 6144 &&
                   terrain::indexCountFor(1) == 1536 &&
                   terrain::indexCountFor(2) == 384,
               "terrain_lod: o orçamento sem construir bate com o construído");
    EXPECT_MSG(terrain::indexCountFor(7) == 384,
               "terrain_lod: o nível >2 clampa ao teto da casa");
    // os índices ficam DENTRO do u16 do chunk (33×33 = 1089 vértices)
    u16 maxI = 0;
    for (u16 i : idx) {
        if (i > maxI) maxI = i;
    }
    EXPECT_MSG(maxI < 1089, "terrain_lod: os índices referem a grelha LOCAL "
                            "do chunk (nunca fora do u16)");
    // os thresholds: lod1/lod2 em unidades de mundo; 0 = OFF
    EXPECT_MSG(terrain::lodLevelFor(0.0f, 32.0f, 96.0f) == 0 &&
                   terrain::lodLevelFor(31.9f, 32.0f, 96.0f) == 0 &&
                   terrain::lodLevelFor(32.0f, 32.0f, 96.0f) == 1 &&
                   terrain::lodLevelFor(95.9f, 32.0f, 96.0f) == 1 &&
                   terrain::lodLevelFor(96.0f, 32.0f, 96.0f) == 2,
               "terrain_lod: os degraus da escada");
    EXPECT_MSG(terrain::lodLevelFor(500.0f, 0.0f, 0.0f) == 0,
               "terrain_lod: 0 = OFF (sempre o nível 0)");
}

// ---- PIN terrain_aabb (a patch centrada + as alturas por chunk) --------------
TEST(terrain_aabb) {
    TerrainComp tc;
    f32 mn[3], mx[3];
    tc.localAABB(mn, mx);
    EXPECT_MSG(nearEq(mn[0], -8.0f) && nearEq(mx[0], 8.0f) &&
                   nearEq(mn[2], -8.0f) && nearEq(mx[2], 8.0f),
               "terrain_aabb: a patch 2×2 de 8 é 16×16 CENTRADA");
    EXPECT_MSG(nearEq(mn[1], 0.0f) && nearEq(mx[1], 0.0f),
               "terrain_aabb: o flat tem a altura 0 nos DOIS extremos");
    tc.setHeight(40, 40, 3.25f);   // dentro do chunk (1,1)
    terrain::chunkAabb(tc, 0, 0, mn, mx);
    EXPECT_MSG(nearEq(mn[1], 0.0f) && nearEq(mx[1], 0.0f),
               "terrain_aabb: o chunk (0,0) está FLAT (o monte é do outro)");
    terrain::chunkAabb(tc, 1, 1, mn, mx);
    EXPECT_MSG(nearEq(mn[1], 0.0f) && nearEq(mx[1], 3.25f),
               "terrain_aabb: o chunk do monte carrega as alturas dele");
}

// ---- PIN terrain_preset (o preset cria o chão) --------------------------------
TEST(terrain_preset) {
    Scene scene;
    const Handle h = createTicFromPreset(scene, PresetKind::Terreno,
                                          nullptr, nullptr);
    ASSERT(h.valid());
    Tic* t = scene.get(h);
    ASSERT(t != nullptr);
    EXPECT_MSG(std::string(t->name) == "Terrain",
               "terrain_preset: o nome do TIC é «Terrain» (1.2.24: era «Terreno»)");
    EXPECT_MSG(t->getComponent<Transform3D>() != nullptr,
               "terrain_preset: traz o Transform");
    const TerrainComp* tc = t->getComponent<TerrainComp>();
    ASSERT(tc != nullptr);
    EXPECT_MSG(tc->gridX() == 65 && tc->gridZ() == 65,
               "terrain_preset: a grelha de fábrica é 2×2 chunks");
    EXPECT_MSG(t->getComponent<MeshRenderer>() == nullptr,
               "terrain_preset: SEM mesh (o render gera a malha por chunk)");
    EXPECT_MSG(nearEq(t->getComponent<Transform3D>()->pos.x, 0.0f) &&
                   nearEq(t->getComponent<Transform3D>()->pos.z, 0.0f),
               "terrain_preset: fica na ORIGEM (a patch é centrada)");
    EXPECT_MSG(std::string(presetName(PresetKind::Terreno)) == "Terrain",
               "terrain_preset: o nome canónico do preset");
}

// ---- PIN terrain_serialize (o .goni honesto) ----------------------------------
TEST(terrain_serialize) {
    // (1) FLAT: a grelha NÃO sai (os .goni de sempre ficam byte a byte)
    {
        Scene a;
        const Handle h = a.create("Chao");
        a.get(h)->addComponent<Transform3D>();
        a.get(h)->addComponent<TerrainComp>();
        const std::string dump = SceneSerializer::dump(a);
        EXPECT_MSG(countSub(dump, "\"TerrenoComp\"") == 1,
                   "terrain_serialize: o tipo viaja");
        EXPECT_MSG(countSub(dump, "\"h\"") == 0,
                   "terrain_serialize: o FLAT não leva grelha (o default é "
                   "silêncio)");
        EXPECT_MSG(countSub(dump, "\"cx\"") == 0 &&
                       countSub(dump, "\"cw\"") == 0,
                   "terrain_serialize: os defaults ficam FORA");
    }
    // (2) ESCULPIDO: o round-trip quantizado a 3 decimais
    {
        Scene a;
        const Handle h = a.create("Chao");
        a.get(h)->addComponent<Transform3D>();
        TerrainComp* tc = a.get(h)->addComponent<TerrainComp>();
        tc->setHeight(10, 12, 1.23456f);
        tc->setHeight(64, 64, -0.5f);
        const std::string dump = SceneSerializer::dump(a);
        EXPECT_MSG(countSub(dump, "\"h\"") == 1,
                   "terrain_serialize: a grelha esculpida VIAJA");
        Scene b;
        SceneSerializer::LoadCtx ctx;
        ASSERT(SceneSerializer::loadText(b, dump, ctx));
        const Handle hf = b.find("Chao");
        ASSERT(hf.valid());
        const TerrainComp* tc2 = b.get(hf)->getComponent<TerrainComp>();
        ASSERT(tc2 != nullptr);
        EXPECT_MSG(std::fabs(tc2->heightAt(10, 12) - 1.23456f) <= 5e-4f,
                   "terrain_serialize: a altura volta quantizada a 3 "
                   "decimais (|h-h'| <= 5e-4)");
        EXPECT_MSG(nearEq(tc2->heightAt(64, 64), -0.5f, 5e-4f),
                   "terrain_serialize: o negativo também volta");
        EXPECT_MSG(nearEq(tc2->heightAt(5, 5), 0.0f),
                   "terrain_serialize: o que nunca foi tocado fica flat");
    }
    // (3) os parâmetros viajam quando != default
    {
        Scene a;
        const Handle h = a.create("Chao");
        a.get(h)->addComponent<Transform3D>();
        TerrainComp* tc = a.get(h)->addComponent<TerrainComp>();
        tc->resize(3, 4);   // o ÚNICO caminho (o Inspector/bridge usam resize)
        tc->chunkWorld = 16.0f;
        tc->lod1 = 50.0f;
        const std::string dump = SceneSerializer::dump(a);
        EXPECT_MSG(countSub(dump, "\"cx\"") == 1 &&
                       countSub(dump, "\"cz\"") == 1 &&
                       countSub(dump, "\"cw\"") == 1 &&
                       countSub(dump, "\"lod1\"") == 1,
                   "terrain_serialize: os parâmetros não-default viajam");
        Scene b;
        SceneSerializer::LoadCtx ctx;
        ASSERT(SceneSerializer::loadText(b, dump, ctx));
        const TerrainComp* tc2 =
            b.get(b.find("Chao"))->getComponent<TerrainComp>();
        ASSERT(tc2 != nullptr);
        EXPECT_MSG(tc2->chunksX == 3 && tc2->chunksZ == 4 &&
                       nearEq(tc2->chunkWorld, 16.0f) &&
                       nearEq(tc2->lod1, 50.0f),
                   "terrain_serialize: os parâmetros voltam do .goni");
        EXPECT_MSG(tc2->gridX() == 3 * 32 + 1,
                   "terrain_serialize: a grelha volta do tamanho certo");
    }
    // (4) DEFESA: um "h" com comprimento errado é IGNORADO (nunca lê fora)
    {
        Scene b;
        SceneSerializer::LoadCtx ctx;
        const std::string evil =
            "{\"tics\":[{\"id\":0,\"name\":\"Chao\",\"active\":true,"
            "\"parent\":-1,\"components\":[{\"type\":\"TerrenoComp\","
            "\"h\":[1.0,2.0,3.0]}]}]}";
        ASSERT(SceneSerializer::loadText(b, evil, ctx));
        const TerrainComp* tc2 =
            b.get(b.find("Chao"))->getComponent<TerrainComp>();
        ASSERT(tc2 != nullptr);
        EXPECT_MSG(!tc2->anyHeightNonZero() &&
                       tc2->heights.size() == 65u * 65u,
                   "terrain_serialize: o \"h\" estranho é ignorado — a "
                   "grelha fica flat e ÍNTEGRA");
    }
}

// ---- PIN terrain_undo (o delete é undoável COM as alturas) --------------------
TEST(terrain_undo) {
    Scene scene;
    const Handle h = scene.create("Chao");
    scene.get(h)->addComponent<Transform3D>();
    TerrainComp* tc = scene.get(h)->addComponent<TerrainComp>();
    tc->setHeight(20, 20, 7.5f);
    // o snapshot CAPTURA a grelha esculpida
    editor::TicSnap snap = editor::snapTic(scene, h);
    EXPECT_MSG(snap.hasTer && snap.terH.size() == 65u * 65u,
               "terrain_undo: o snap leva o terreno");
    // o delete: before = o snapshot com o monte; after = vazio
    editor::TicSnap empty;
    editor::UndoStack undo;
    EXPECT_MSG(undo.push(snap, empty, h),
               "terrain_undo: o delete empurra (a grelha conta no snapEq)");
    scene.destroy(h);
    EXPECT_MSG(scene.get(h) == nullptr, "terrain_undo: o TIC morreu");
    const Handle back = undo.undo(scene);
    ASSERT(back.valid());
    const TerrainComp* tc2 = scene.get(back)->getComponent<TerrainComp>();
    ASSERT(tc2 != nullptr);
    EXPECT_MSG(nearEq(tc2->heightAt(20, 20), 7.5f),
               "terrain_undo: o monte VOLTOU (o delete é undoável com as "
               "alturas intactas)");
    EXPECT_MSG(tc2->chunkDirty(0), "terrain_undo: o restore suja os chunks "
                                   "(o espelho GPU sobe fresco)");
    // o snapEq: a grelha conta (uma alteração de altura NÃO é no-op)
    editor::TicSnap a = editor::snapTic(scene, back);
    editor::TicSnap b = a;
    EXPECT_MSG(editor::snapEq(a, b), "terrain_undo: o igual é igual");
    const_cast<TerrainComp*>(tc2)->setHeight(21, 21, 0.25f);
    editor::TicSnap c = editor::snapTic(scene, back);
    EXPECT_MSG(!editor::snapEq(a, c),
               "terrain_undo: uma altura diferente NÃO é no-op");
}

// ===========================================================================
// fase/terreno T2 — A ESCULTURA (os pins da ferramenta)
// ===========================================================================
#include "ui/TerrainSculpt.h"

using namespace vv::terrain;

// ---- PIN sculpt_weight (a QUEDA do pincel — uma só lei para todas) ----------
TEST(sculpt_weight) {
    // falloff 0 = o cilindro DUR O: 1 dentro, 0 FORA (degrau)
    EXPECT_MSG(nearEq(brushWeight(0.0f, 2.0f, 0.0f), 1.0f) &&
                   nearEq(brushWeight(1.9f, 2.0f, 0.0f), 1.0f) &&
                   brushWeight(2.0f, 2.0f, 0.0f) == 0.0f &&
                   brushWeight(2.1f, 2.0f, 0.0f) == 0.0f,
               "sculpt_weight: falloff 0 é o cilindro duro");
    // falloff 1 = o suave: 1 no centro, 0 na borda, DECRESCENTE no meio
    EXPECT_MSG(nearEq(brushWeight(0.0f, 2.0f, 1.0f), 1.0f) &&
                   brushWeight(2.0f, 2.0f, 1.0f) == 0.0f,
               "sculpt_weight: falloff 1 é 1 no centro e 0 na borda");
    EXPECT_MSG(brushWeight(0.5f, 2.0f, 1.0f) > brushWeight(1.0f, 2.0f, 1.0f) &&
                   brushWeight(1.0f, 2.0f, 1.0f) >
                       brushWeight(1.5f, 2.0f, 1.0f),
               "sculpt_weight: o peso DECRECE com a distância (suave)");
    // a monotonia do falloff: mais falloff = menos peso no meio do raio
    EXPECT_MSG(brushWeight(1.0f, 2.0f, 0.0f) > brushWeight(1.0f, 2.0f, 0.5f) &&
                   brushWeight(1.0f, 2.0f, 0.5f) >
                       brushWeight(1.0f, 2.0f, 1.0f),
               "sculpt_weight: mais falloff = mais suave no miolo");
    // a defesa: raio 0/negativo e distância negativa = 0 (nunca NaN)
    EXPECT_MSG(brushWeight(0.0f, 0.0f, 0.5f) == 0.0f &&
                   brushWeight(-1.0f, 2.0f, 0.5f) == 0.0f,
               "sculpt_weight: a defesa nunca divide por zero");
}

// ---- PIN sculpt_noise (o ruído DETERMINÍSTICO por vértice) ------------------
TEST(sculpt_noise) {
    EXPECT_MSG(noiseAt(10, 20) == noiseAt(10, 20) &&
                   noiseAt(0, 0) == noiseAt(0, 0),
               "sculpt_noise: o MESMO ponto = o MESMO valor (determinístico)");
    bool bounded = true;
    for (u32 z = 0; z < 64; ++z) {
        for (u32 x = 0; x < 64; ++x) {
            const f32 n = noiseAt(x, z);
            if (n < -1.0f || n > 1.0f) bounded = false;
        }
    }
    EXPECT_MSG(bounded, "sculpt_noise: |ruído| ≤ 1 em 64×64 amostras");
    bool smooth = true;
    for (u32 z = 0; z < 63; ++z) {
        for (u32 x = 0; x < 63; ++x) {
            const f32 d = noiseAt(x + 1, z) - noiseAt(x, z);
            if (std::fabs(d) > 0.5f) smooth = false;
        }
    }
    EXPECT_MSG(smooth, "sculpt_noise: vizinhos são PRÓXIMOS (o lattice "
                       "bilinear — nunca ruído branco por vértice)");
    // a média de uma amostra grande é ~0 (o realce não sobe o terreno todo)
    f32 sum = 0.0f;
    for (u32 z = 0; z < 64; ++z) {
        for (u32 x = 0; x < 64; ++x) {
            sum += noiseAt(x, z);
        }
    }
    const f32 avg = sum / (64.0f * 64.0f);
    EXPECT_MSG(avg > -0.25f && avg < 0.25f,
               "sculpt_noise: a média da amostra é ~0 (centrada)");
}

// ---- PIN sculpt_stamp_ops (as 5 ferramentas + o Off) ------------------------
TEST(sculpt_stamp_ops) {
    // ELEVAR: o centro sobe strength·gain·peso(centro)=strength·gain
    {
        TerrainComp tc;
        SculptParams p;
        p.tool = SculptTool::Raise;
        p.radius = 2.0f;
        p.strength = 1.0f;
        p.falloff = 0.0f;   // duro: peso 1 dentro do raio
        const u32 n = sculptStamp(tc, p, 0.0f, 0.0f, 0.0f);
        EXPECT_MSG(n > 0, "sculpt_stamp_ops: o elevar toca vértices");
        EXPECT_MSG(nearEq(tc.heightAt(32, 32), kStampGain, 1e-4f),
                   "sculpt_stamp_ops: elevar no centro = strength·kStampGain "
                   "(peso 1 do cilindro duro)");
        // fora do raio: INTACTO — local (0,−3) = 3 unidades = gz 32−12
        EXPECT_MSG(nearEq(tc.heightAt(32, 20), 0.0f),
                   "sculpt_stamp_ops: fora do raio NÃO é tocado");
    }
    // BAIXAR: idem negativo
    {
        TerrainComp tc;
        SculptParams p;
        p.tool = SculptTool::Lower;
        p.radius = 2.0f;
        p.strength = 1.0f;
        p.falloff = 0.0f;
        sculptStamp(tc, p, 0.0f, 0.0f, 0.0f);
        EXPECT_MSG(nearEq(tc.heightAt(32, 32), -kStampGain, 1e-4f),
                   "sculpt_stamp_ops: baixar é o elevar com sinal trocado");
    }
    // NIVELAR: sobe em direção à altura ALVO (flattenH), mistura kMix
    {
        TerrainComp tc;
        tc.setHeight(32, 32, 3.0f);   // um monte
        SculptParams p;
        p.tool = SculptTool::Flatten;
        p.radius = 0.5f;             // SÓ o monte (1 vértice e os vizinhas)
        p.strength = 1.0f;
        p.falloff = 0.0f;
        sculptStamp(tc, p, 0.0f, 0.0f, 0.0f);   // alvo = 0 (flat)
        EXPECT_MSG(tc.heightAt(32, 32) < 3.0f &&
                       tc.heightAt(32, 32) > 1.5f,
                   "sculpt_stamp_ops: nivelar aproxima do alvo sem saltar "
                   "(mistura strength·kMixGain)");
    }
    // SUAVIZAR: um pico isolado desce em direção à média 3×3
    {
        TerrainComp tc;
        tc.setHeight(32, 32, 4.0f);   // o pico (vizinhos todos 0)
        SculptParams p;
        p.tool = SculptTool::Smooth;
        p.radius = 0.26f;   // só o centro e os vizinhos imediatos
        p.strength = 1.0f;
        p.falloff = 0.0f;
        sculptStamp(tc, p, 0.0f, 0.0f, 0.0f);
        // a média 3×3 do pico é 4/9 ≈ 0.444; mistura 0.3 → 4 − (4−0.444)·0.3
        EXPECT_MSG(tc.heightAt(32, 32) < 4.0f &&
                      tc.heightAt(32, 32) > 2.8f,
                   "sculpt_stamp_ops: suavizar desce o pico em direção à "
                   "média (a mistura de kMixGain)");
    }
    // RUÍDO: determinístico e tocado só dentro do raio
    {
        TerrainComp tc;
        SculptParams p;
        p.tool = SculptTool::Noise;
        p.radius = 2.0f;
        p.strength = 1.0f;
        p.falloff = 0.0f;
        sculptStamp(tc, p, 0.0f, 0.0f, 0.0f);
        EXPECT_MSG(nearEq(tc.heightAt(32, 32),
                          kStampGain * noiseAt(32, 32), 1e-4f),
                   "sculpt_stamp_ops: o ruído no centro é strength·gain·"
                   "noiseAt (o MESMO valor dos pins do ruído)");
    }
    // OFF: não toca NADA
    {
        TerrainComp tc;
        SculptParams p;
        p.tool = SculptTool::Off;
        EXPECT_MSG(sculptStamp(tc, p, 0.0f, 0.0f, 0.0f) == 0 &&
                       !tc.anyHeightNonZero(),
                   "sculpt_stamp_ops: a ferramenta Off não toca nada");
    }
    // os CLAMPS dos params (a defesa da casa em DOIS lados — aqui e na bridge)
    {
        SculptParams p;
        p.radius = 999.0f;
        p.strength = -5.0f;
        p.falloff = 2.0f;
        p.tool = static_cast<SculptTool>(99);
        p.clampFields();
        EXPECT_MSG(p.radius == SculptParams::kRadiusMax &&
                       p.strength == 0.0f && p.falloff == 1.0f &&
                       p.tool == SculptTool::Off,
                   "sculpt_stamp_ops: o clampFields contém tudo");
    }
}

// ---- PIN sculpt_drag_interpolation (o arrasto não deixa buracos) -------------
TEST(sculpt_drag_interpolation) {
    SculptParams p;
    p.tool = SculptTool::Raise;
    p.radius = 2.0f;   // o teleporte é >4×raio: 8 = 4×2 → INTERPOLA
    p.strength = 1.0f;
    p.falloff = 0.0f;
    // de (−4,0) a (+4,0): 8 unidades = 4 larguras do pincel → carimbos
    // a cada 1 (radius/2) ao longo do segmento
    TerrainComp tc;
    const u32 n = sculptDrag(tc, p, -4.0f, 0.0f, 4.0f, 0.0f, 0.0f);
    EXPECT_MSG(n > 0, "sculpt_drag_interpolation: o drag carimba");
    // o MEIO do caminho (gx=32, o centro) FOI tocado (sem buracos)
    EXPECT_MSG(tc.heightAt(32, 32) > 0.0f,
               "sculpt_drag_interpolation: o meio do segmento é tocado (os "
               "carimbos interpolam — um arrasto rápido não deixa buracos)");
    // TELEPORTE (segmento > 4×radius): só o DESTINO é tocado
    TerrainComp tc2;
    SculptParams p2;
    p2.tool = SculptTool::Raise;
    p2.radius = 0.5f;   // 8 > 4×0.5 = 2 → TELEPORTE
    p2.strength = 1.0f;
    p2.falloff = 0.0f;
    sculptDrag(tc2, p2, -8.0f, 0.0f, 8.0f, 0.0f, 0.0f);
    // o destino (8,0) é o VÉRTICE de borda (gx=64): tocado
    EXPECT_MSG(tc2.heightAt(64, 32) > 0.0f,
               "sculpt_drag_interpolation: o destino do teleporte é tocado");
    EXPECT_MSG(nearEq(tc2.heightAt(32, 32), 0.0f),
               "sculpt_drag_interpolation: o teleporte carimba SÓ no destino "
               "(o centro NÃO é tocado)");
}

// ---- PIN sculpt_raycast (o ecrã→terreno que não existia) --------------------
TEST(sculpt_raycast) {
    TerrainComp tc;
    Transform3D tr;   // identidade (world default = identidade)
    // (1) FLAT: o raio vertical acerta a origem
    {
        const SculptHit h = raycastLocal(tc, tr, Vec3{0.0f, 10.0f, 0.0f},
                                         Vec3{0.0f, -1.0f, 0.0f});
        EXPECT_MSG(h.hit && nearEq(h.lx, 0.0f, 1e-3f) &&
                       nearEq(h.lz, 0.0f, 1e-3f) && nearEq(h.h, 0.0f, 1e-3f),
                   "sculpt_raycast: o raio vertical acerta (0,0) no flat");
    }
    // (2) inclinado: acerta onde cruza y=0
    {
        const f32 s = 1.0f / std::sqrt(1.25f);
        const SculptHit h = raycastLocal(tc, tr, Vec3{0.0f, 10.0f, 0.0f},
                                         Vec3{0.5f * s, -1.0f * s, 0.0f});
        EXPECT_MSG(h.hit && nearEq(h.lx, 5.0f, 2e-2f) &&
                       nearEq(h.h, 0.0f, 1e-3f),
                   "sculpt_raycast: o raio inclinado acerta onde cruza a "
                   "superfície");
    }
    // (3) o MONTE: acerta o TOPO dele
    {
        tc.setHeight(32, 32, 2.0f);   // local (0,0) — o centro
        const SculptHit h = raycastLocal(tc, tr, Vec3{0.0f, 10.0f, 0.0f},
                                         Vec3{0.0f, -1.0f, 0.0f});
        EXPECT_MSG(h.hit && nearEq(h.h, 2.0f, 1e-2f),
                   "sculpt_raycast: acerta o TOPO do monte (a bisseção "
                   "segue a superfície)");
    }
    // (4) fora da patch: MISS (o slab barato)
    {
        const SculptHit h = raycastLocal(tc, tr, Vec3{100.0f, 10.0f, 0.0f},
                                         Vec3{0.0f, -1.0f, 0.0f});
        EXPECT_MSG(!h.hit, "sculpt_raycast: fora da patch é MISS");
    }
    // (5) de BAIXO para cima: acerta a superfície por cima
    {
        const SculptHit h = raycastLocal(tc, tr, Vec3{0.0f, -10.0f, 0.0f},
                                         Vec3{0.0f, 1.0f, 0.0f});
        EXPECT_MSG(h.hit && nearEq(h.h, 2.0f, 1e-2f),
                   "sculpt_raycast: o raio de baixo acerta por baixo");
    }
    // (6) a TRANSFORM: pos + scale deslocam o mundo→local
    {
        Transform3D tr2;
        tr2.pos = Vec3{5.0f, 0.0f, 0.0f};
        tr2.scale = Vec3{2.0f, 1.0f, 2.0f};
        tr2.updateWorld();
        TerrainComp tc2;
        const SculptHit h = raycastLocal(tc2, tr2, Vec3{10.0f, 12.0f, 0.0f},
                                         Vec3{0.0f, -1.0f, 0.0f});
        EXPECT_MSG(h.hit && nearEq(h.lx, 2.5f, 1e-2f) &&
                       nearEq(h.lz, 0.0f, 1e-2f),
                   "sculpt_raycast: o mundo→local do transform (pos+scale) "
                   "acerta o local previsto ((10−5)/2 = 2.5)");
    }
}

// ---- PIN sculpt_undo_rect (o undo POR REGIÃO com resolve por nome) -----------
TEST(sculpt_undo_rect) {
    Scene s;
    const Handle h = s.create("Chao");
    Tic* t = s.get(h);
    Transform3D* tr = t->addComponent<Transform3D>();
    (void)tr;
    TerrainComp* tc = t->addComponent<TerrainComp>();
    SculptUndoStack undo;
    SculptParams p;
    p.tool = SculptTool::Raise;
    p.radius = 1.0f;
    p.strength = 1.0f;
    p.falloff = 0.0f;
    // uma pincelada: guarda o before integral, carimba, push com o rect
    std::vector<f32> before = tc->heights;
    sculptStamp(*tc, p, 0.0f, 0.0f, 0.0f);
    // o rect tocado (cópia manual à moda do feed — aqui o pin só precisa do
    // before/after de um rect pequeno: o centro 3×3)
    const u32 x0 = 31, z0 = 31, x1 = 33, z1 = 33;
    terrain::SculptGrid b, a;
    const u32 W = tc->gridX();
    b.h.clear();
    a.h.clear();
    for (u32 z = z0; z <= z1; ++z) {
        for (u32 x = x0; x <= x1; ++x) {
            b.h.push_back(before[static_cast<size_t>(z) * W + x]);
            a.h.push_back(tc->heights[static_cast<size_t>(z) * W + x]);
        }
    }
    EXPECT_MSG(undo.push(h, t->name.c_str(), x0, z0, x1, z1, b, a),
               "sculpt_undo_rect: o push entra");
    EXPECT_MSG(undo.canUndo() && !undo.canRedo(),
               "sculpt_undo_rect: há undo, não há redo");
    // o UNDO repõe os vértices do rect (as bordas de fora nunca mudaram)
    const Handle uh = undo.undo(s);
    EXPECT_MSG(uh == h, "sculpt_undo_rect: o undo devolve o TIC tocado");
    EXPECT_MSG(nearEq(tc->heightAt(32, 32), 0.0f, 1e-6f),
               "sculpt_undo_rect: o centro VOLTA a flat");
    EXPECT_MSG(undo.canRedo(), "sculpt_undo_rect: o redo acorda");
    // o REDO volta a esculpido
    const Handle rh = undo.redo(s);
    EXPECT_MSG(rh == h && tc->heightAt(32, 32) > 0.0f,
               "sculpt_undo_rect: o redo devolve a pincelada");
    // o RESOLVE por NOME: mata o TIC, recria com o MESMO nome (handle novo)
    s.destroy(h);
    const Handle h2 = s.create("Chao");
    Tic* t2 = s.get(h2);
    t2->addComponent<Transform3D>();
    TerrainComp* tc2 = t2->addComponent<TerrainComp>();
    const Handle uh2 = undo.undo(s);
    EXPECT_MSG(uh2 == h2 && nearEq(tc2->heightAt(32, 32), 0.0f, 1e-6f),
               "sculpt_undo_rect: o resolve por NOME acha o TIC recriado");
    // o ORÇAMENTO: uma op que NÃO cabe nem sozinha é RECUSADA
    SculptUndoStack tiny;
    terrain::SculptGrid big;
    big.h.assign(SculptUndoStack::kMaxBytes / sizeof(f32) + 16, 1.0f);
    terrain::SculptGrid bigToo;
    bigToo.h = big.h;
    EXPECT_MSG(!tiny.push(h2, "Chao", 0, 0, 1, 1, big, bigToo),
               "sculpt_undo_rect: a op maior que o orçamento é RECUSADA");
}

// ---- PIN sculpt_undo_interleave (o seq partilhado dos DOIS stacks) -----------
TEST(sculpt_undo_interleave) {
    // o RELÓGIO: cada push (TIC OU pincelada) recebe um seq MONOTÓNICO
    editor::UndoStack tic;
    terrain::SculptUndoStack sc;
    Scene s;
    const Handle h = s.create("A");
    s.get(h)->addComponent<Transform3D>();
    editor::TicSnap snapA = editor::snapTic(s, h);
    snapA.pos = Vec3{1.0f, 0.0f, 0.0f};
    editor::TicSnap snapB = snapA;
    snapB.pos = Vec3{2.0f, 0.0f, 0.0f};
    EXPECT_MSG(tic.push(snapA, snapB, h), "sculpt_undo_interleave: tic push");
    const u64 ticSeq = tic.ops[tic.count - 1].seq;
    terrain::SculptGrid r, r2;
    r.h.assign(1, 0.0f);
    r2.h.assign(1, 1.0f);
    EXPECT_MSG(sc.push(h, "A", 0, 0, 0, 0, r, r2),
               "sculpt_undo_interleave: sculpt push");
    const u64 scSeq = sc.topUndoSeq();
    EXPECT_MSG(scSeq > ticSeq,
               "sculpt_undo_interleave: a pincelada mais recente tem o seq "
               "MAIOR — o dispatcher desfaz ELA primeiro (a MESMA regra do "
               "editorUndoAny do main)");
    // e a regra simétrica: um TIC push DEPOIS recupera a primazia
    editor::TicSnap snapC = snapB;
    snapC.pos = Vec3{3.0f, 0.0f, 0.0f};
    tic.push(snapB, snapC, h);
    EXPECT_MSG(tic.ops[tic.count - 1].seq > sc.topUndoSeq(),
               "sculpt_undo_interleave: o TIC mais recente recupera a "
               "primazia (o relógio é UMA fonte para os dois)");
}

// ---- PIN sculpt_feed (a máquina de estados do gesto inteiro) -----------------
TEST(sculpt_feed) {
    Scene s;
    const Handle h = s.create("Chao");
    Tic* t = s.get(h);
    Transform3D* tr = t->addComponent<Transform3D>();
    tr->updateWorld();
    TerrainComp* tc = t->addComponent<TerrainComp>();
    SculptParams p;
    p.tool = SculptTool::Raise;
    p.radius = 2.0f;
    p.strength = 1.0f;
    p.falloff = 0.0f;
    // a câmara de TOPO: yaw 0, pitch ~89° — o centro do viewport acerta
    // o CENTRO do terreno (local (0,0))
    Camera cam;
    cam.target = Vec3{0.0f, 0.0f, 0.0f};
    cam.yaw = 0.0f;
    cam.pitch = 1.5533f;
    cam.dist = 20.0f;
    cam.fovY = 1.0472f;
    const UiRect view{0.0f, 0.0f, 800.0f, 600.0f};
    SculptFeed f;
    SculptUndoStack undo;
    InputState in;

    // (1) o TAP: press + 5px + release — SEM pincelada, SEM undo, SEM claim
    in.injectDown(0, 400.0f, 300.0f);
    u32 m = sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(m == 1u && f.armed && !f.stroking,
               "sculpt_feed: o press com ACERTO arma e reclama o dedo");
    in.clearEdges();
    in.injectMove(0, 405.0f, 300.0f);   // 5px < kTapPx(12)
    m = sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(m == 1u && !f.stroking && !tc->anyHeightNonZero(),
               "sculpt_feed: o arrasto ABAIXO do kTapPx não pinta (o tap "
               "continua a SER tap — a seleção vive)");
    in.clearEdges();
    in.injectUp(0);
    m = sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(m == 0u && !f.armed && !undo.canUndo() &&
                   !tc->anyHeightNonZero(),
               "sculpt_feed: o tap puro NÃO empurra undo nem pinta");
    in.clearEdges();

    // (2) a PINCELADA: press + 40px de arrasto → pinta + undo no release
    in.injectDown(0, 400.0f, 300.0f);
    sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    in.clearEdges();
    in.injectMove(0, 440.0f, 300.0f);
    m = sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(f.stroking && tc->anyHeightNonZero(),
               "sculpt_feed: o arrasto além do kTapPx PINTA");
    // o dedo PARADO não volta a carimbar (o procX/procY)
    const f32 frozen = tc->heightAt(32, 32);
    in.clearEdges();
    in.injectMove(0, 440.0f, 300.0f);   // a MESMA posição
    sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(nearEq(tc->heightAt(32, 32), frozen, 1e-6f),
               "sculpt_feed: o dedo PARADO não acumula (só carimba ao ANDAR)");
    // (3) o PINCH do raio: 2.º dedo DURANTE a pincelada
    // (o 1.º dedo está em (440,300): os 40px de distância contam DELE)
    in.clearEdges();
    in.injectDown(1, 440.0f, 340.0f);   // 40px do 1.º dedo
    m = sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(f.pinching && (m & 3u) == 3u,
               "sculpt_feed: o 2.º dedo durante a pincelada reclama OS DOIS "
               "(o pinch do raio)");
    in.clearEdges();
    in.injectMove(1, 440.0f, 380.0f);   // distância dobra: 40 → 80
    sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(nearEq(p.radius, 4.0f, 1e-3f),
               "sculpt_feed: o pinch que dobra a distância dobra o RAIO");
    in.clearEdges();
    in.injectUp(1);
    sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(!f.pinching && f.stroking,
               "sculpt_feed: o 2.º dedo sai e a pincelada RETOMA");
    in.clearEdges();
    in.injectUp(0);
    m = sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(m == 0u && undo.canUndo(),
               "sculpt_feed: o fim da pincelada EMPURRA o undo");
    // o UNDO da pincelada repõe TUDO (a grelha estava flat antes dela)
    const Handle uh = undo.undo(s);
    EXPECT_MSG(uh == h && !tc->anyHeightNonZero(),
               "sculpt_feed: o undo da pincelada repõe o flat");
    EXPECT_MSG(undo.canRedo(), "sculpt_feed: o redo da pincelada acorda");
    const Handle rh = undo.redo(s);
    EXPECT_MSG(rh == h && tc->anyHeightNonZero(),
               "sculpt_feed: o redo devolve a pincelada");
    in.clearEdges();

    // (4) o press FORA do viewport: não arma (não rouba o dedo da câmara)
    in.injectDown(0, 900.0f, 300.0f);
    m = sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(m == 0u && !f.armed,
               "sculpt_feed: o press fora do rect do viewport NÃO arma");
    in.clearEdges();

    // (5) o 2.º dedo SEM pincelada: DESARMA (a câmara é dona dos dois)
    in.injectDown(0, 400.0f, 300.0f);
    sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(f.armed, "sculpt_feed: (o armado para o caso 5)");
    in.clearEdges();
    in.injectDown(1, 400.0f, 320.0f);
    m = sculptFeed(f, p, *tc, *tr, *t, cam, view, in, undo);
    EXPECT_MSG(m == 0u && !f.armed,
               "sculpt_feed: o 2.º dedo sem pincelada DESARMA — o "
               "orbit/zoom de câmara quer os DOIS dedos");
    in.clearEdges();
    in.injectUp(0);
    in.injectUp(1);
    in.clearEdges();
}

// ---- PIN sculpt_paint_layers (fase/terreno T3: as camadas pintáveis) --------
TEST(sculpt_paint_layers) {
    TerrainComp tc;
    SculptParams p;
    p.tool = SculptTool::Paint;
    p.paintLayer = 1;
    p.radius = 2.0f;
    p.strength = 4.0f;   // mix = 4·0.3 = 1.2 → clamp 1 (satura em UMA passada)
    p.falloff = 0.0f;
    // (1) pintar a camada 1 no centro: o peso sobe para ~1
    sculptStamp(tc, p, 0.0f, 0.0f, 0.0f);
    EXPECT_MSG(nearEq(tc.weightAt(1, 32, 32), 1.0f, 1e-4f),
               "sculpt_paint_layers: a camada pintada satura em ~1");
    // o SOMATÓRIO nunca passa 1 (o clássico splat)
    EXPECT_MSG(tc.weightSum(32, 32) <= 1.0f + 1e-4f,
               "sculpt_paint_layers: o somatório dos pesos NUNCA passa 1");
    // fora do raio: sem peso
    EXPECT_MSG(nearEq(tc.weightAt(1, 32, 20), 0.0f),
               "sculpt_paint_layers: fora do raio não pinta");
    // (2) pintar a camada 2 por CIMA: a 1 DESCE proporcionalmente
    p.paintLayer = 2;
    sculptStamp(tc, p, 0.0f, 0.0f, 0.0f);
    EXPECT_MSG(nearEq(tc.weightAt(2, 32, 32), 1.0f, 1e-4f) &&
                   nearEq(tc.weightAt(1, 32, 32), 0.0f, 1e-4f),
               "sculpt_paint_layers: a camada nova TOMA o lugar (a antiga "
               "desce proporcionalmente)");
    EXPECT_MSG(tc.weightSum(32, 32) <= 1.0f + 1e-4f,
               "sculpt_paint_layers: a troca mantém a soma ≤ 1");
    // (3) a BASE apaga: todas descem para 0
    p.paintLayer = 0;
    sculptStamp(tc, p, 0.0f, 0.0f, 0.0f);
    EXPECT_MSG(nearEq(tc.weightSum(32, 32), 0.0f, 1e-4f),
               "sculpt_paint_layers: a camada BASE apaga a pintura");
    // (4) a grelha gémea: nasce do tamanho certo e o resize PRESERVA os pesos
    TerrainComp t2;
    EXPECT_MSG(t2.w[0].size() == 65u * 65u &&
                   t2.w[2].size() == 65u * 65u,
               "sculpt_paint_layers: as grelhas de peso nascem gémeas");
    t2.setWeight(1, 5, 5, 0.75f);
    t2.resize(3, 3);
    EXPECT_MSG(nearEq(t2.weightAt(1, 5, 5), 0.75f, 1e-5f),
               "sculpt_paint_layers: o resize PRESERVA os pesos do rect");
    // (5) o .goni: os pesos viajam quantizados e o round-trip fecha
    {
        Scene a;
        const Handle h = a.create("Chao");
        a.get(h)->addComponent<Transform3D>();
        TerrainComp* ta = a.get(h)->addComponent<TerrainComp>();
        ta->setWeight(2, 32, 32, 0.87654f);
        ta->texLayer[1] = "assets/grama.png";
        const std::string dump = SceneSerializer::dump(a);
        EXPECT_MSG(countSub(dump, "\"w2\"") == 1 &&
                       countSub(dump, "\"tex3\"") == 1,
                   "sculpt_paint_layers: o peso e a textura da camada viajam");
        EXPECT_MSG(countSub(dump, "\"w1\"") == 0,
                   "sculpt_paint_layers: a camada sem peso NÃO viaja (o "
                   "silêncio dos defaults)");
        Scene b;
        SceneSerializer::LoadCtx ctx;
        ASSERT(SceneSerializer::loadText(b, dump, ctx));
        const TerrainComp* tb =
            b.get(b.find("Chao"))->getComponent<TerrainComp>();
        ASSERT(tb != nullptr);
        EXPECT_MSG(std::fabs(tb->weightAt(2, 32, 32) - 0.87654f) <= 5e-3f,
                   "sculpt_paint_layers: o peso volta quantizado a 2 "
                   "decimais (|w−w'| ≤ 5e-3)");
        EXPECT_MSG(tb->texLayer[1] == "assets/grama.png",
                   "sculpt_paint_layers: a textura da camada volta");
        // um "w" com comprimento errado é IGNORADO (a defesa do "h")
        Scene c;
        const std::string evil =
            "{\"tics\":[{\"id\":0,\"name\":\"Chao\",\"active\":true,"
            "\"parent\":-1,\"components\":[{\"type\":\"TerrenoComp\","
            "\"w1\":[1.0,2.0]}]}]}";
        ASSERT(SceneSerializer::loadText(c, evil, ctx));
        const TerrainComp* tcd =
            c.get(c.find("Chao"))->getComponent<TerrainComp>();
        ASSERT(tcd != nullptr);
        EXPECT_MSG(!tcd->anyWeightNonZero(1),
                   "sculpt_paint_layers: o \"w\" estranho é ignorado");
    }
    // (6) o undo da PINTURA: a pincelada de pesos desfaz-se (o feed inteiro)
    {
        Scene s;
        const Handle h = s.create("Chao");
        s.get(h)->addComponent<Transform3D>();
        TerrainComp* ts = s.get(h)->addComponent<TerrainComp>();
        SculptFeed f;
        SculptUndoStack undo;
        f.before = ts->heights;
        for (u32 k = 0; k < TerrainComp::kTexLayers - 1; ++k) {
            f.beforeW[k] = ts->w[k];
        }
        f.stroking = true;   // (o feed correu — aqui o pin isola o release)
        // uma pincelada de PINTURA direta
        SculptParams pp;
        pp.tool = SculptTool::Paint;
        pp.paintLayer = 1;
        pp.radius = 1.0f;
        pp.strength = 4.0f;
        pp.falloff = 0.0f;
        sculptStamp(*ts, pp, 0.0f, 0.0f, 0.0f);
        // o release do feed: o rect + as regiões (a MESMA conta do release)
        u32 x0 = 0, z0 = 0, x1 = 0, z1 = 0;
        bool any = false;
        const u32 W = ts->gridX();
        for (u32 z = 0; z < ts->gridZ(); ++z) {
            for (u32 x = 0; x < W; ++x) {
                const size_t i = static_cast<size_t>(z) * W + x;
                const bool ch = f.before[i] != ts->heights[i] ||
                                f.beforeW[0][i] != ts->w[0][i];
                if (ch) {
                    if (!any) { x0 = x1 = x; z0 = z1 = z; any = true; }
                    else {
                        if (x < x0) x0 = x;
                        if (x > x1) x1 = x;
                        if (z < z0) z0 = z;
                        if (z > z1) z1 = z;
                    }
                }
            }
        }
        EXPECT_MSG(any, "sculpt_paint_layers: a pincelada de pintura tocou");
        terrain::SculptGrid b, a;
        terrain::SculptGrid *bPtr = &b, *aPtr = &a;
        (void)bPtr; (void)aPtr;
        const u32 rw = x1 - x0 + 1;
        for (u32 z = z0; z <= z1; ++z) {
            for (u32 x = x0; x <= x1; ++x) {
                const size_t src = static_cast<size_t>(z) * W + x;
                const size_t dst = static_cast<size_t>(z - z0) * rw +
                                   static_cast<size_t>(x - x0);
                b.h.push_back(f.before[src]);
                b.w[0].push_back(f.beforeW[0][src]);
                a.h.push_back(ts->heights[src]);
                a.w[0].push_back(ts->w[0][src]);
            }
        }
        EXPECT_MSG(undo.push(h, "Chao", x0, z0, x1, z1, b, a),
                   "sculpt_paint_layers: o push da pintura entra");
        const Handle uh = undo.undo(s);
        EXPECT_MSG(uh == h && nearEq(ts->weightAt(1, 32, 32), 0.0f, 1e-6f),
                   "sculpt_paint_layers: o undo da pincelada APAGA a pintura");
    }
}

// ---- PIN terrain_physics_ground (fase/terreno T4: o chão do heightfield) ----
TEST(terrain_physics_ground) {
    // uma esfera RIGID que cai sobre um MONTE pousa no TOPO dele (não no
    // plano y=0) — o repouso vertical do heightfield
    Scene s;
    const Handle hTer = s.create("Chao");
    Tic* tTer = s.get(hTer);
    Transform3D* trT = tTer->addComponent<Transform3D>();
    trT->updateWorld();
    TerrainComp* tc = tTer->addComponent<TerrainComp>();
    tc->setHeight(32, 32, 2.0f);   // o monte no centro local (0,0)
    const Handle hB = s.create("Bola");
    Tic* tB = s.get(hB);
    Transform3D* trB = tB->addComponent<Transform3D>();
    trB->pos = Vec3{0.0f, 6.0f, 0.0f};   // ACIMA do monte (topo a 2.0)
    trB->updateWorld();
    BodyComp* bc = tB->addComponent<BodyComp>();
    bc->type = BodyType::Rigid;
    bc->shape = phys::Sphere{{0.0f, 0.0f, 0.0f}, 0.5f};
    phys::PhysicsSystem ps;
    ps.enabled = true;
    for (int i = 0; i < 240; ++i) {
        ps.tick(s, 1.0f / 60.0f);
    }
    EXPECT_MSG(std::fabs(trB->pos.y - 2.5f) < 0.05f,
               "terrain_physics_ground: a bola POUSA no topo do monte "
               "(2.0 + r 0.5 — o repouso vertical do heightfield)");
    // e sem terreno ela pousava no plano de sempre? (o pin da F4 segue —
    // este só aferra que o TERRENO manda no chão)
    EXPECT_MSG(bc->grounded, "terrain_physics_ground: a bola fica grounded");
    // o transform DESLOCADO: a altura segue o terreno (mundo→local)
    trT->pos = Vec3{10.0f, 0.0f, 0.0f};
    trT->updateWorld();
    const Handle hC = s.create("Bola2");
    Tic* tC = s.get(hC);
    Transform3D* trC = tC->addComponent<Transform3D>();
    trC->pos = Vec3{10.0f, 6.0f, 0.0f};
    trC->updateWorld();
    BodyComp* bc2 = tC->addComponent<BodyComp>();
    bc2->type = BodyType::Rigid;
    bc2->shape = phys::Sphere{{0.0f, 0.0f, 0.0f}, 0.5f};
    for (int i = 0; i < 240; ++i) {
        ps.tick(s, 1.0f / 60.0f);
    }
    EXPECT_MSG(std::fabs(trC->pos.y - 2.5f) < 0.05f,
               "terrain_physics_ground: o terreno DESLOCADO também apanha a "
               "bola (o mundo→local do transform)");
}
