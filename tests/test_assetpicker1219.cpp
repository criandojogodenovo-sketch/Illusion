// tests/test_assetpicker1219.cpp — 1.2.19 (a fase de paridade do dono ·
// Bloco G): O PICKER DE ASSETS + O HEIGHTMAP DO TERRENO PELA PONTE.
//
// Os prints do dono (C33 1.2.9): «não consigo atribuir a malha importada
// ao Player» e «não dá para importar terreno». Os pins da fase:
//   · A MATEMÁTICA PURA do applyHeightmap (o resample BILINEAR da imagem
//     à grelha global: os cantos exatos, o centro do xadrez a 0, a
//     defesa dos inputs tortos e o markAllDirty que re-sobe os chunks).
//   · O OP assetAssign (o picker do Inspector): o envelope
//     handle/kind/slot/rel viaja INTEIRO ao Host (a FONTE ÚNICA vive no
//     main — o applyAssetPick de sempre); o eco ok traz a msg e a cena
//     fica SUJA; a RECUSA honesta ecoa fsErr com a mensagem EXATA; o
//     kind desconhecido recusa NA BRIDGE (o Host NEM é chamado).
//   · O OP terrainHeightmap com PNG REAL: o encodePngRgba escreve o
//     xadrez, o Host lê+decodifica+aplica (o MESMO trio do main.cpp:
//     fileapi::readAll + loadPng + applyHeightmap) — as alturas nascem
//     nos cantos com a amplitude pedida e o eco diz o que entrou.
//   · O CATÁLOGO no snapshot: o objeto aditivo "assets" publica as
//     MESMAS listas do seletor C++ (assetCount/assetAt) com o teto 256.
//
// MUTAÇÕES (coladas no RELATORIO-1.2.19.md):
//   M-Ga — o assetAssign devolve fsOk mesmo na recusa do Host →
//          o pin 2 vermelho (a UI mostraria sucesso a mentir).
//   M-Gb — o applyHeightmap esquece o markAllDirty →
//          o pin 1 vermelho (os chunks ficariam com a geometria velha).
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>   // getcwd (o staged ABSOLUTO do contrato do fsImport)

#include "assets/Assets.h"          // RawImage
#include "assets/PngLoader.h"       // loadPng (o decode REAL do device)
#include "components/MeshRenderer.h"
#include "components/TerrainComp.h"
#include "components/Transform3D.h"
#include "core/Json.h"
#include "core/Scene.h"
#include "editor-bridge/EditorBridge.h"
#include "platform/EngineLog.h"
#include "platform/FileApi.h"       // fileapi::readAll/writeAll
#include "render/ThumbPng.h"        // encodePngRgba (o PNG do fixture vivo)
#include "FakeStorage.h"

using namespace vv;

namespace {

u64 rawOf(Handle h) {
    return (static_cast<u64>(h.generation) << 32) | h.index;
}

// o fsResult do reqId (o molde do test_animimport1216 — a UI correlaciona
// PELO reqId; aqui lê-se o mesmo sítio)
Json fsReplyOf(u64 reqId) {
    const std::string snap = bridge::snapshotCopy();
    Json root;
    if (Json::parse(snap.c_str(), snap.size(), root)) {
        if (const auto* results = root.find("fsResults")) {
            for (const Json& r : results->items) {
                const auto* req = r.find("reqId");
                if (req && req->type == Json::Type::Number &&
                    req->number == static_cast<double>(reqId)) {
                    return r;
                }
            }
        }
    }
    return {};
}

bool replyOk(const Json& r, const char** errOut = nullptr) {
    const auto* ok = r.find("ok");
    if (ok && ok->type == Json::Type::Bool && ok->boolean) return true;
    if (errOut != nullptr) {
        const auto* e = r.find("err");
        *errOut = e && e->type == Json::Type::String ? e->string.c_str()
                                                     : "<sem eco>";
    }
    return false;
}

std::string replyMsg(const Json& r) {
    if (const auto* d = r.find("data")) {
        if (const auto* m = d->find("msg")) {
            return m->type == Json::Type::String ? m->string : std::string();
        }
    }
    return std::string();
}

// ---- o REGISTO do Host stub (o que chegou à FONTE ÚNICA) ----------------
struct HostLog1219 {
    bool   called = false;
    Handle handle{};
    char   kind[16] = "";
    u32    slot = 999;
    char   rel[128] = "";
    bool   reply = true;
    char   msg[96] = "aplicado";
    int    terCalls = 0;
    char   terPath[256] = "";
    f32    terAmp = -1.0f;
};
HostLog1219 g_log1219;
FakeStorage* g_storage1219 = nullptr;

// o Host do assetAssign: REGISTA o envelope e responde o programado
bool stubAssignAsset(Handle tic, const char* kind, u32 slot,
                     const char* rel, char* outMsg, size_t msgCap) {
    g_log1219.called = true;
    g_log1219.handle = tic;
    std::snprintf(g_log1219.kind, sizeof(g_log1219.kind), "%s",
                  kind ? kind : "");
    g_log1219.slot = slot;
    std::snprintf(g_log1219.rel, sizeof(g_log1219.rel), "%s",
                  rel ? rel : "");
    std::snprintf(outMsg, msgCap, "%s", g_log1219.msg);
    return g_log1219.reply;
}

// o Host do terrainHeightmap: o TRIO REAL do main.cpp (readAll + loadPng
// + applyHeightmap) sobre a cena do teste — o caminho do device sem o
// shell do main
Scene* g_scene1219 = nullptr;
bool stubTerrainHeightmap(Handle tic, const char* absPath, f32 amp,
                          char* outMsg, size_t msgCap) {
    ++g_log1219.terCalls;
    std::snprintf(g_log1219.terPath, sizeof(g_log1219.terPath), "%s",
                  absPath ? absPath : "");
    g_log1219.terAmp = amp;
    Tic* t = g_scene1219 ? g_scene1219->get(tic) : nullptr;
    TerrainComp* ter = t ? t->getComponent<TerrainComp>() : nullptr;
    if (ter == nullptr) {
        std::snprintf(outMsg, msgCap, "O TIC não é um Terreno.");
        return false;
    }
    std::vector<u8> bytes;
    if (!fileapi::readAll(absPath, bytes) || bytes.empty()) {
        std::snprintf(outMsg, msgCap, "O ficheiro não foi lido.");
        return false;
    }
    RawImage img;
    std::string perr;
    if (!loadPng(bytes.data(), bytes.size(), img, perr) || !img.ok()) {
        std::snprintf(outMsg, msgCap, "O ficheiro não é um PNG válido.");
        return false;
    }
    ter->applyHeightmap(img.rgba.data(), img.width, img.height, amp);
    std::snprintf(outMsg, msgCap, "heightmap %ux%u aplicado",
                  (unsigned)img.width, (unsigned)img.height);
    return true;
}

// o catálogo do Host (as MESMAS listas do seletor C++)
int g_meshCount1219 = 0;
int g_texCount1219 = 0;
u32 stubAssetCount(const char* kind) {
    if (kind == nullptr) return 0;
    if (std::strcmp(kind, "mesh") == 0) {
        return static_cast<u32>(g_meshCount1219);
    }
    if (std::strcmp(kind, "texture") == 0) {
        return static_cast<u32>(g_texCount1219);
    }
    return 0;
}
const char* stubAssetAt(const char* kind, u32 i) {
    if (kind == nullptr) return nullptr;
    static char buf[32];
    if (std::strcmp(kind, "mesh") == 0 &&
        static_cast<int>(i) < g_meshCount1219) {
        std::snprintf(buf, sizeof(buf), "assets/m%u.gmesh",
                      static_cast<unsigned>(i));
        return buf;
    }
    if (std::strcmp(kind, "texture") == 0 &&
        static_cast<int>(i) < g_texCount1219) {
        std::snprintf(buf, sizeof(buf), "assets/t%u.gtext",
                      static_cast<unsigned>(i));
        return buf;
    }
    return nullptr;
}

void rmrfLocal(const char* dir) {
    std::string cmd = "rm -rf '";
    cmd += dir;
    cmd += "'";
    if (std::system(cmd.c_str()) != 0) {
        // best-effort (o dir pode não existir — é o pretendido)
    }
}

} // namespace

// ---------------------------------------------------------------------------
// PIN 1 — A MATEMÁTICA PURA DO applyHeightmap (GL-free, a grelha de sempre)
// ---------------------------------------------------------------------------
TEST(heightmap1219_a_matematica_pura_do_resample) {
    // o xadrez 2×2 RGBA: preto/branco em cima, branco/preto em baixo —
    // os CANTOS da grelha mapeiam EXATAMENTE aos cantos da imagem e o
    // CENTRO é a média bilinear das 4 (0.5 → altura 0)
    TerrainComp ter;   // 2×2 chunks de fábrica → grelha 65×65
    EXPECT(ter.gridX() == 65 && ter.gridZ() == 65);
    EXPECT(ter.gridOk());
    const u8 xadrez[16] = {
        0, 0, 0, 255,   255, 255, 255, 255,
        255, 255, 255, 255,   0, 0, 0, 255,
    };
    const f32 amp = 4.0f;
    ter.applyHeightmap(xadrez, 2, 2, amp);
    // os 4 cantos: (lum−0.5)×amp com o lum EXATO do pixel do canto
    EXPECT_MSG(test::nearEqF(ter.heightAt(0, 0), -0.5f * amp, 1e-4f),
               "canto (0,0) = preto → -amp/2");
    EXPECT_MSG(test::nearEqF(ter.heightAt(64, 0), 0.5f * amp, 1e-4f),
               "canto (64,0) = branco → +amp/2");
    EXPECT_MSG(test::nearEqF(ter.heightAt(0, 64), 0.5f * amp, 1e-4f),
               "canto (0,64) = branco → +amp/2");
    EXPECT_MSG(test::nearEqF(ter.heightAt(64, 64), -0.5f * amp, 1e-4f),
               "canto (64,64) = preto → -amp/2");
    // o centro: a média bilinear do xadrez é 0.5 → altura 0
    EXPECT_MSG(test::nearEqF(ter.heightAt(32, 32), 0.0f, 1e-4f),
               "o centro do xadrez = 0.5 → altura 0");
    // a meio da aresta de cima: lerp(preto, branco, 0.5) = 0.5 → 0
    EXPECT_MSG(test::nearEqF(ter.heightAt(32, 0), 0.0f, 1e-4f),
               "o meio da aresta = 0");
    // a amplitude escala LINEARMENTE (a mesma imagem com amp 8 dobra)
    TerrainComp ter8;
    ter8.applyHeightmap(xadrez, 2, 2, 8.0f);
    EXPECT(test::nearEqF(ter8.heightAt(0, 0), -4.0f, 1e-4f));

    // o cinza-médio 0x80 ≈ 0 (a Rec.709 do canal verde pesa 0.7152 —
    // um pixel (0x80,0x80,0x80) tem lum 128/255 e a altura é a MINÚSCULA
    // diferença até 0.5 — a patch fica EM VOLTA da origem)
    const u8 meio[16] = {0x80, 0x80, 0x80, 255, 0x80, 0x80, 0x80, 255,
                         0x80, 0x80, 0x80, 255, 0x80, 0x80, 0x80, 255};
    TerrainComp terMeio;
    terMeio.applyHeightmap(meio, 2, 2, 10.0f);
    const f32 esperado = (128.0f / 255.0f - 0.5f) * 10.0f;
    EXPECT(test::nearEqF(terMeio.heightAt(0, 0), esperado, 1e-4f));
    EXPECT(std::fabs(esperado) < 0.2f);   // «em volta da origem»

    // AS DEFESAS: null/zero não tocam na grelha; o amp torto vira 1.0
    TerrainComp terDef;
    terDef.setHeight(3, 3, 1.25f);
    terDef.clearDirty();
    terDef.applyHeightmap(nullptr, 2, 2, 4.0f);
    terDef.applyHeightmap(xadrez, 0, 2, 4.0f);
    terDef.applyHeightmap(xadrez, 2, 0, 4.0f);
    EXPECT_MSG(test::nearEqF(terDef.heightAt(3, 3), 1.25f, 1e-5f),
               "as entradas tortas não mexem na grelha");
    EXPECT(!terDef.chunkDirty(0));   // nem marcam chunks
    const f32 nanAmp = std::nanf("");
    terDef.applyHeightmap(xadrez, 2, 2, nanAmp);
    EXPECT_MSG(test::nearEqF(terDef.heightAt(0, 0), -0.5f, 1e-4f),
               "o amp NaN vira 1.0 (a defesa de sempre)");

    // O MARKALLDIRTY (M-Gb): os 4 chunks de uma grelha 2×2 ficam sujos —
    // o render re-sobe a geometria TODA (a imagem muda a patch inteira)
    TerrainComp terDirty;
    EXPECT(terDirty.chunkCount() == 4);
    terDirty.clearDirty();
    terDirty.applyHeightmap(xadrez, 2, 2, amp);
    EXPECT_MSG(terDirty.chunkDirty(0) && terDirty.chunkDirty(1) &&
                   terDirty.chunkDirty(2) && terDirty.chunkDirty(3),
               "o import suja TODOS os chunks (a geometria re-sobe)");
}

// ---------------------------------------------------------------------------
// PIN 2 — O OP assetAssign: o envelope viaja INTEIRO à FONTE ÚNICA; o eco
// ok traz a msg e a cena SUJA; a recusa ecoa a mensagem EXATA; o kind
// desconhecido recusa NA BRIDGE (o Host NEM é chamado)
// ---------------------------------------------------------------------------
TEST(assetpicker1219_o_op_assetassign_pela_ponte) {
    bridge::shutdown();
    rmrfLocal("test-assetpicker1219-logs");
    EXPECT(vv::elog::init("test-assetpicker1219-logs"));

    Scene scene;
    FakeStorage storage;
    g_storage1219 = &storage;
    const Handle hPlayer = scene.create("Player");
    scene.get(hPlayer)->addComponent<Transform3D>();
    scene.get(hPlayer)->addComponent<MeshRenderer>();
    Handle selected = hPlayer;
    g_log1219 = HostLog1219{};
    g_scene1219 = &scene;

    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    host.storage = []() -> ProjectStorage* { return g_storage1219; };
    host.assignAsset = &stubAssignAsset;
    host.terrainHeightmap = &stubTerrainHeightmap;
    bridge::install(host);

    // (a) o happy path: o mesh do catálogo entra no Player
    std::snprintf(g_log1219.msg, sizeof(g_log1219.msg), "mesh aplicado");
    std::string cmd =
        "{\"op\":\"assetAssign\",\"handle\":" + std::to_string(rawOf(hPlayer)) +
        ",\"kind\":\"mesh\",\"slot\":0,\"rel\":\"assets/boneco.gmesh\","
        "\"reqId\":5219}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    Json eco = fsReplyOf(5219);
    const char* err = nullptr;
    EXPECT_MSG(replyOk(eco, &err), "o eco ok veio (%s)", err);
    EXPECT(replyMsg(eco) == "mesh aplicado");
    EXPECT_MSG(g_log1219.called, "o Host (a FONTE ÚNICA) foi chamado");
    EXPECT(g_log1219.handle == hPlayer);
    EXPECT(std::string(g_log1219.kind) == "mesh");
    EXPECT(std::string(g_log1219.rel) == "assets/boneco.gmesh");
    // a cena ficou SUJA (o autosave vê a atribuição como edição)
    EXPECT(bridge::snapshotCopy().find("\"dirty\":true") != std::string::npos);

    // (b) o slot viaja (a textura do material 3: texEmissive)
    g_log1219 = HostLog1219{};
    std::snprintf(g_log1219.msg, sizeof(g_log1219.msg), "textura aplicada");
    cmd = "{\"op\":\"assetAssign\",\"handle\":" + std::to_string(rawOf(hPlayer)) +
          ",\"kind\":\"texture\",\"slot\":3,\"rel\":\"assets/brilho.gtext\","
          "\"reqId\":5220}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    EXPECT(replyOk(fsReplyOf(5220)));
    EXPECT(g_log1219.slot == 3);
    EXPECT(std::string(g_log1219.kind) == "texture");

    // (c) o rel vazio (LIMPAR a ref) viaja INTEIRO — o none de 1.ª classe
    g_log1219 = HostLog1219{};
    cmd = "{\"op\":\"assetAssign\",\"handle\":" + std::to_string(rawOf(hPlayer)) +
          ",\"kind\":\"mesh\",\"slot\":0,\"rel\":\"\",\"reqId\":5221}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    EXPECT(replyOk(fsReplyOf(5221)));
    EXPECT(g_log1219.called);
    EXPECT(std::string(g_log1219.rel).empty());

    // (d) A RECUSA HONESTA: o Host devolve false + a mensagem — o eco é
    // fsErr com a mensagem EXATA (nunca um sucesso fingido)
    g_log1219 = HostLog1219{};
    g_log1219.reply = false;
    std::snprintf(g_log1219.msg, sizeof(g_log1219.msg),
                  "'assets/x.gmesh' não está no catálogo — importe-o na aba "
                  "Assets primeiro.");
    cmd = "{\"op\":\"assetAssign\",\"handle\":" + std::to_string(rawOf(hPlayer)) +
          ",\"kind\":\"mesh\",\"slot\":0,\"rel\":\"assets/x.gmesh\","
          "\"reqId\":5222}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    eco = fsReplyOf(5222);
    EXPECT_MSG(!replyOk(eco, &err), "a recusa ecoa fsErr (%s)",
               err ? err : "?");
    EXPECT(err != nullptr &&
           std::string(err).find("não está no catálogo") != std::string::npos);

    // (e) o kind DESCONHECIDO recusa NA BRIDGE — o Host NEM é chamado (o
    // «clip» da aba Áudio não passa pelo seletor de malhas)
    g_log1219 = HostLog1219{};
    cmd = "{\"op\":\"assetAssign\",\"handle\":" + std::to_string(rawOf(hPlayer)) +
          ",\"kind\":\"clip\",\"slot\":0,\"rel\":\"audio/x.gi\",\"reqId\":5223}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    eco = fsReplyOf(5223);
    EXPECT_MSG(!replyOk(eco, &err), "o kind clip recusa (%s)", err ? err : "?");
    EXPECT(!g_log1219.called);

    // (f) o handle TORTO recusa sem chegar ao Host
    cmd = "{\"op\":\"assetAssign\",\"handle\":999999,\"kind\":\"mesh\","
          "\"slot\":0,\"rel\":\"assets/a.gmesh\",\"reqId\":5224}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    EXPECT(!replyOk(fsReplyOf(5224)));

    bridge::shutdown();
    vv::elog::shutdown();
}

// ---------------------------------------------------------------------------
// PIN 3 — O OP terrainHeightmap com PNG REAL: o encodePngRgba escreve o
// xadrez, o Host lê+decodifica+aplica (o TRIO do main.cpp) — as alturas
// nascem com a amplitude pedida e o TIC sem TerrenoComp recusa honesto
// ---------------------------------------------------------------------------
TEST(heightmap1219_o_op_terrainheightmap_com_png_real) {
    bridge::shutdown();
    rmrfLocal("test-assetpicker1219-logs");
    EXPECT(vv::elog::init("test-assetpicker1219-logs"));

    // o PNG do fixture VIVO: o xadrez 2×2 codificado pelo MESMO encoder
    // das miniaturas (zlib/CRC puros — o decode pelo loadPng do device)
    const u8 xadrez[16] = {
        0, 0, 0, 255,   255, 255, 255, 255,
        255, 255, 255, 255,   0, 0, 0, 255,
    };
    const std::vector<u8> png = vv::thumb::encodePngRgba(xadrez, 2, 2);
    EXPECT(png.size() > 8);
    // o contrato do src é o MESMO do fsImport: um caminho ABSOLUTO (o
    // staged do picker SAF vive no cache privado da app)
    char cwdBuf[512] = ".";
    (void)getcwd(cwdBuf, sizeof(cwdBuf));
    const std::string staged =
        std::string(cwdBuf) + "/test-heightmap1219-staged/terreno.png";
    EXPECT(fileapi::writeAll(staged, png.data(), png.size()));

    Scene scene;
    FakeStorage storage;
    g_storage1219 = &storage;
    const Handle hTer = scene.create("Terreno");
    Tic* tTer = scene.get(hTer);
    tTer->addComponent<Transform3D>();
    TerrainComp* ter = tTer->addComponent<TerrainComp>();
    EXPECT(ter != nullptr && ter->gridOk());
    const Handle hSem = scene.create("SemTerreno");
    scene.get(hSem)->addComponent<Transform3D>();
    Handle selected = hTer;
    g_log1219 = HostLog1219{};
    g_scene1219 = &scene;

    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    host.storage = []() -> ProjectStorage* { return g_storage1219; };
    host.assignAsset = &stubAssignAsset;
    host.terrainHeightmap = &stubTerrainHeightmap;
    bridge::install(host);

    // (a) o import pelo caminho da ponte: amp 6 → cantos ±3
    std::string cmd =
        "{\"op\":\"terrainHeightmap\",\"handle\":" + std::to_string(rawOf(hTer)) +
        ",\"src\":\"" + staged + "\",\"amp\":6,\"reqId\":5319}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    Json eco = fsReplyOf(5319);
    const char* err = nullptr;
    EXPECT_MSG(replyOk(eco, &err), "o eco ok veio (%s)", err);
    EXPECT(replyMsg(eco).find("heightmap 2x2") != std::string::npos);
    EXPECT(g_log1219.terCalls == 1);
    EXPECT(g_log1219.terAmp == 6.0f);
    EXPECT_MSG(test::nearEqF(ter->heightAt(0, 0), -3.0f, 1e-4f),
               "o canto (0,0) do PNG real = -amp/2");
    EXPECT_MSG(test::nearEqF(ter->heightAt(64, 0), 3.0f, 1e-4f),
               "o canto (64,0) do PNG real = +amp/2");
    EXPECT(test::nearEqF(ter->heightAt(32, 32), 0.0f, 1e-4f));
    // a cena SUJA + os chunks TODOS sujos (a re-escultura da patch inteira)
    EXPECT(bridge::snapshotCopy().find("\"dirty\":true") != std::string::npos);
    EXPECT(ter->chunkDirty(0) && ter->chunkDirty(3));

    // (b) o TIC SEM TerrenoComp: a recusa honesta (nunca um crash)
    cmd = "{\"op\":\"terrainHeightmap\",\"handle\":" + std::to_string(rawOf(hSem)) +
          ",\"src\":\"" + staged + "\",\"amp\":6,\"reqId\":5320}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    eco = fsReplyOf(5320);
    EXPECT_MSG(!replyOk(eco, &err), "sem TerrenoComp recusa (%s)",
               err ? err : "?");
    EXPECT(err != nullptr && std::string(err).find("Terreno") != std::string::npos);

    // (c) o caminho RELATIVO recusa (o contrato é o staged ABSOLUTO do
    // picker SAF — o MESMO perfil do fsImport)
    cmd = "{\"op\":\"terrainHeightmap\",\"handle\":" + std::to_string(rawOf(hTer)) +
          ",\"src\":\"assets/nada.png\",\"amp\":6,\"reqId\":5321}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    EXPECT(!replyOk(fsReplyOf(5321)));

    // (d) o ficheiro AUSENTE: a recusa honesta do readAll
    cmd = "{\"op\":\"terrainHeightmap\",\"handle\":" + std::to_string(rawOf(hTer)) +
          ",\"src\":\"/tmp/nao-existe-1219.png\",\"amp\":6,\"reqId\":5322}";
    EXPECT(bridge::enqueueCommand(cmd.data(), cmd.size()));
    bridge::frameTick(0.1f);
    EXPECT(!replyOk(fsReplyOf(5322)));

    bridge::shutdown();
    vv::elog::shutdown();
    rmrfLocal("test-heightmap1219-staged");
}

// ---------------------------------------------------------------------------
// PIN 4 — O CATÁLOGO "assets" NO SNAPSHOT: as listas do seletor C++ com a
// ORDEM preservada e o teto 256 (o MESMO orçamento do objeto audio)
// ---------------------------------------------------------------------------
TEST(assetpicker1219_o_catalogo_no_snapshot) {
    bridge::shutdown();
    rmrfLocal("test-assetpicker1219-logs");
    EXPECT(vv::elog::init("test-assetpicker1219-logs"));

    Scene scene;
    FakeStorage storage;
    g_storage1219 = &storage;
    Handle selected = Handle::invalid();
    g_meshCount1219 = 2;
    g_texCount1219 = 1;
    g_log1219 = HostLog1219{};

    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    host.storage = []() -> ProjectStorage* { return g_storage1219; };
    host.assetCount = &stubAssetCount;
    host.assetAt = &stubAssetAt;
    bridge::install(host);
    bridge::frameTick(0.1f);

    const std::string snap = bridge::snapshotCopy();
    Json root;
    EXPECT(Json::parse(snap.c_str(), snap.size(), root));
    const auto* assets = root.find("assets");
    EXPECT_MSG(assets != nullptr, "o objeto aditivo \"assets\" publica");
    if (assets != nullptr) {
        const auto* meshes = assets->find("meshes");
        const auto* textures = assets->find("textures");
        EXPECT(meshes != nullptr && meshes->items.size() == 2);
        EXPECT(textures != nullptr && textures->items.size() == 1);
        if (meshes != nullptr && meshes->items.size() == 2) {
            EXPECT(meshes->items[0].string == "assets/m0.gmesh");
            EXPECT(meshes->items[1].string == "assets/m1.gmesh");
        }
        if (textures != nullptr && textures->items.size() == 1) {
            EXPECT(textures->items[0].string == "assets/t0.gtext");
        }
    }

    // o TETO 256: um catálogo gigante publica 256 (o orçamento do snapshot)
    g_meshCount1219 = 300;
    bridge::frameTick(0.1f);
    const std::string snap2 = bridge::snapshotCopy();
    Json root2;
    EXPECT(Json::parse(snap2.c_str(), snap2.size(), root2));
    if (const auto* a2 = root2.find("assets")) {
        if (const auto* m2 = a2->find("meshes")) {
            EXPECT_MSG(m2->items.size() == 256,
                       "o teto do catálogo é 256 (veio %zu)",
                       m2->items.size());
        } else {
            EXPECT(false);
        }
    } else {
        EXPECT(false);
    }

    // sem o Host de catálogo o objeto NÃO publica (a bridge velha segue
    // byte a byte — o decode Kotlin mostra o vazio honesto)
    bridge::shutdown();
    bridge::Host hostSemCatalogo;
    hostSemCatalogo.scene = &scene;
    hostSemCatalogo.selected = &selected;
    hostSemCatalogo.storage = []() -> ProjectStorage* { return g_storage1219; };
    bridge::install(hostSemCatalogo);
    bridge::frameTick(0.1f);
    EXPECT(bridge::snapshotCopy().find("\"assets\"") == std::string::npos);

    bridge::shutdown();
    vv::elog::shutdown();
}
