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
    EXPECT_MSG(std::string(t->name) == "Terreno",
               "terrain_preset: o nome do TIC é «Terreno»");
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
    EXPECT_MSG(std::string(presetName(PresetKind::Terreno)) == "Terreno",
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
