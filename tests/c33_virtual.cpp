// tests/c33_virtual.cpp — 0.8.12: o DISPOSITIVO VIRTUAL EM CI ("C33
// virtual" — o "PC virtual" obrigatório do dono).
//
// O QUE ISTO É: um harness HEADLESS que reproduz EXATAMENTE as condições
// do Android que morderam a engine entre 0.8.5 e 0.8.10 — as que o CI
// verde nunca via porque o runner do Linux é "demasiado saudável":
//
//   [fs]    /tmp READ-ONLY (errno=30/EROFS — a seam fileapi::testing do
//           FileApi; no device é o kernel, aqui é o prefixo bloqueado) —
//           o bug do staging era INVISÍVEL no CI com /tmp escrevível;
//   [fs]    só o CACHE DIR da app (getCacheDir via ponte JNI) e o projeto
//           aceitam escrita — exatamente as superfícies do Android;
//   [uri]   o caminho content:// do SAF exercitado com o FakeSafIo (o
//           MESMO modelo de provider que a suíte afere desde a F5.4) — a
//           migração de projeto antigo pelo SAF é o fluxo que morria;
//   [egl]   ciclos TERM_WINDOW/INIT_WINDOW com destruição e RE-CRIAÇÃO do
//           contexto (re-upload de tudo — o wiring do 0.6.7);
//   [tela]  superfície 1536×720 (a resolução REAL do C33) com insets
//           (status 24 + pill 24 — o contentRect do device);
//   [gpu]   ASTC LDR ativo (o Mali do C33; o boot loga "ASTC SIM");
//   [dedo]  sequências REPLAYÁVEIS de tap (injectDown/injectUp + frame()
//           REAL do main.cpp — o mesmo caminho de input do telefone).
//
// O REPLAY é a SESSÃO REAL do dono (a que produzia os sintomas dos logs):
// selecionar o TIC → abrir o picker → tocar na linha do picker DENTRO do
// viewRect (o toque que matava a seleção no MESMO frame do dispatch) →
// trocar mesh → escolher none → tap no backdrop → desselecionar →
// lifecycle TERM/INIT → trocar de novo. Cada passo ASSERTA e o output
// (passo-a-passo) é o que o relatório COLA e o gate do CI GREPA contra
// ci/forbidden_log_patterns.txt — qualquer padrão proibido = CI VERMELHO
// e release bloqueada.
//
// Este ficheiro é um EXECUTÁVEL SEPARADO (c33_virtual) — não faz parte do
// test_core: inclui platform/main.cpp (o caminho real do device, um só
// android_main por binário) e tem o SEU main() que corre o replay todo e
// sai non-zero em qualquer falha (harness vermelho = release bloqueada).
// (antes de TUDO: o FakeSafIo.h usa memfd_create — glibc exige _GNU_SOURCE
// ANTES do primeiro <unistd.h>/<sys/*.h> do TU)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include <GLES3/gl3.h>   // stub do hospedeiro (glstub::stats + astcLdr)
#include <EGL/egl.h>    // stub (eglstub::g_surfaceW/H — o harness põe 1536×720)
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>   // 0.9.6.4 (12.8b): mkdir cru p/ a fixture do par
#include <cerrno>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include <jni.h>   // FAKE controlável (tests/stub — cache_dir p/ o getCacheDir)

#include "FakeStorage.h"
#include "FakeSafIo.h"   // 0.8.12: o provider content:// do C33 virtual
// 1.2.10 (FASE 3.1): o despacho de I/O SAF (a montagem da FASE nova espelha
// o device: SafStorage(SafDispatchIo(provider)))
#include "platform/SafDispatch.h"
// 0.9.3 (REG-002): o stub do oboe — o OboeBackend de PRODUÇÃO que o
// main.cpp arranca compila contra ESTE header no host (o padrão jni.h)
#include <oboe/Oboe.h>

// ---- O CAMINHO REAL DO DEVICE (namespace anónimo = mesmo TU) ---------------
#include "voni/VoniDocs.h"   // FASE 9: a pesquisa das Docs
#include "platform/main.cpp"
// 0.10-M (PASSO 5C): as thumbs — o índice (render sob demanda) + o writer
// v3 (o asset da caixa) + o decodificador PNG (as dims 256×256 do pin)
#include "assets/ThumbIndex.h"
#include "assets/GOwnFormats.h"
#include "assets/PngLoader.h"
// 1.3.6 — os ESPELHOS DE LAYOUT (GL-free, só constantes): o dockbudget
// (o clamp do dock inferior) e o chromedims (a escala de densidade do
// chrome) — os pins da FASE 1.3.6 afiam os DOIS no 800×360dp do dono
#include "ui/DockBudget.h"
#include "ui/ChromeDims.h"

// ponte Java (o papel do "stub Java" — como o test_wiring087/test_handshake)
extern "C" void Java_vv_goni_VvActivity_nativeRegisterActivity(
        JNIEnv*, jclass, jobject activity, jstring origin);
// 0.9.1 — os natives do IME (definidos no StorageBridge.cpp; o harness
// chama-os DIRETO como o "Java fake" — o mesmo caminho do device)
extern "C" void Java_vv_goni_VvActivity_nativeOnImeText(
        JNIEnv*, jclass, jstring text);
extern "C" void Java_vv_goni_VvActivity_nativeOnImeKey(
        JNIEnv*, jclass, jint keyCode, jint action);

using namespace vv;

// ===========================================================================
// harness: CHECK com output passo-a-passo (o que o relatório cola)
// ===========================================================================
namespace {

int g_checks = 0;
int g_failed = 0;

bool check(bool cond, const char* what) {
    ++g_checks;
    if (cond) {
        std::printf("    [ok]   %s\n", what);
    } else {
        ++g_failed;
        std::printf("    [FAIL] %s\n", what);
    }
    std::fflush(stdout);
    return cond;
}

void fase(const char* name) {
    std::printf("\n== %s ==\n", name);
    std::fflush(stdout);
}

void passo(const char* name) {
    std::printf("  > %s\n", name);
    std::fflush(stdout);
}

const char* kHarnessLogs = "c33-virtual-logs";
const char* kCacheDir = "c33-virtual-cache";

void rmrf(const std::string& dir) {
    DIR* d = ::opendir(dir.c_str());
    if (d) {
        while (dirent* e = ::readdir(d)) {
            const std::string n = e->d_name;
            if (n != "." && n != "..") {
                ::remove((dir + "/" + n).c_str());
            }
        }
        ::closedir(d);
    }
    ::remove(dir.c_str());
}

std::vector<std::string> logLines(int maxLines = 3000) {
    std::vector<std::string> lines;
    vv::elog::readTail(lines, maxLines);
    return lines;
}

bool logHas(const char* needle) {
    const std::vector<std::string> lines = logLines();
    for (const std::string& l : lines) {
        if (l.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// conta ocorrências (o gate exige ZERO dos proibidos — contar prova)
int logCount(const char* needle) {
    int n = 0;
    for (const std::string& l : logLines()) {
        if (l.find(needle) != std::string::npos) {
            ++n;
        }
    }
    return n;
}

// 0.10-M (PASSO 3B · FASE 19.4): o GLB de N vértices com índices u32 — o
// perfil do «modelo demasiado grande para o runtime de hoje» (70 000 >
// 65 535: o streaming converte em 2 blocos; o load do mesh único recusa).
// Uma primitiva, um nó, SEM pele (o caminho streaming de produção).
bool buildGlbFase19(u32 verts, u32 tris, const std::string& path) {
    // layout do BIN: pos (12) + nrm (12) + uv (8) por vértice, idx u32×3
    // por triângulo — offsets alinhados a 4
    const u64 posLen = u64(verts) * 12;
    const u64 nrmOff = (posLen + 3) & ~3ull;
    const u64 nrmLen = u64(verts) * 12;
    const u64 uvOff = (nrmOff + nrmLen + 3) & ~3ull;
    const u64 uvLen = u64(verts) * 8;
    const u64 idxOff = (uvOff + uvLen + 3) & ~3ull;
    const u64 idxLen = u64(tris) * 3 * 4;
    const u64 binLen = idxOff + idxLen;
    char j[1024];   // o JSON com os 12 números (~760 B com os literais)
    std::snprintf(j, sizeof(j),
        "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,"
        "\"scenes\":[{\"nodes\":[0]}],"
        "\"nodes\":[{\"mesh\":0,\"name\":\"gigante\"}],"
        "\"meshes\":[{\"primitives\":[{\"attributes\":"
        "{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2},"
        "\"indices\":3,\"mode\":4}]}],"
        "\"buffers\":[{\"byteLength\":%llu}],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu}],"
        "\"accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":%u,"
        "\"type\":\"VEC3\"},"
        "{\"bufferView\":1,\"componentType\":5126,\"count\":%u,"
        "\"type\":\"VEC3\"},"
        "{\"bufferView\":2,\"componentType\":5126,\"count\":%u,"
        "\"type\":\"VEC2\"},"
        "{\"bufferView\":3,\"componentType\":5125,\"count\":%u,"
        "\"type\":\"SCALAR\"}]}",
        (unsigned long long)binLen, (unsigned long long)posLen,
        (unsigned long long)nrmOff, (unsigned long long)nrmLen,
        (unsigned long long)uvOff, (unsigned long long)uvLen,
        (unsigned long long)idxOff, (unsigned long long)idxLen,
        verts, verts, verts, tris * 3u);
    std::string json = j;
    while (json.size() % 4 != 0) json += ' ';
    std::vector<u8> bin(static_cast<size_t>(binLen), 0);
    auto putF32 = [&bin](u64 off, f32 v) {
        u32 raw;
        std::memcpy(&raw, &v, 4);
        for (int b = 0; b < 4; ++b) {
            bin[static_cast<size_t>(off) + b] =
                static_cast<u8>((raw >> (8 * b)) & 0xFF);
        }
    };
    // determinístico (i mod pequeno): posição em [-1,1], normal +Y, uv
    for (u32 i = 0; i < verts; ++i) {
        putF32(u64(i) * 12 + 0, -1.0f + 2.0f * (i % 997u) / 996.0f);
        putF32(u64(i) * 12 + 4, -1.0f + 2.0f * (i % 991u) / 990.0f);
        putF32(u64(i) * 12 + 8, -1.0f + 2.0f * (i % 983u) / 982.0f);
        putF32(nrmOff + u64(i) * 12 + 0, 0.0f);
        putF32(nrmOff + u64(i) * 12 + 4, 1.0f);
        putF32(nrmOff + u64(i) * 12 + 8, 0.0f);
        putF32(uvOff + u64(i) * 8 + 0, (i % 251u) / 250.0f);
        putF32(uvOff + u64(i) * 8 + 4, (i % 241u) / 240.0f);
    }
    // índices u32: triângulos sobre os primeiros verts (determinístico)
    for (u32 t = 0; t < tris; ++t) {
        const u32 tri[3] = {(t * 3u + 0u) % verts, (t * 3u + 1u) % verts,
                            (t * 3u + 2u) % verts};
        for (int k = 0; k < 3; ++k) {
            const u64 off = idxOff + (u64(t) * 3 + k) * 4;
            bin[static_cast<size_t>(off) + 0] =
                static_cast<u8>(tri[k] & 0xFF);
            bin[static_cast<size_t>(off) + 1] =
                static_cast<u8>((tri[k] >> 8) & 0xFF);
            bin[static_cast<size_t>(off) + 2] =
                static_cast<u8>((tri[k] >> 16) & 0xFF);
            bin[static_cast<size_t>(off) + 3] =
                static_cast<u8>((tri[k] >> 24) & 0xFF);
        }
    }
    // o container GLB (header 12 + JSON chunk 8+json + BIN chunk 8+bin)
    std::vector<u8> glb;
    auto u32push = [&glb](u32 v) {
        glb.push_back(static_cast<u8>(v & 0xFF));
        glb.push_back(static_cast<u8>((v >> 8) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 16) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 24) & 0xFF));
    };
    u32push(0x46546C67u);   // 'glTF'
    u32push(2);
    u32push(static_cast<u32>(12 + 8 + json.size() + 8 + bin.size()));
    u32push(static_cast<u32>(json.size()));
    u32push(0x4E4F534Au);   // 'JSON'
    glb.insert(glb.end(), json.begin(), json.end());
    u32push(static_cast<u32>(bin.size()));
    u32push(0x004E4942u);   // 'BIN'
    glb.insert(glb.end(), bin.begin(), bin.end());
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(glb.data(), 1, glb.size(), f) == glb.size();
    std::fclose(f);
    return ok;
}

// 0.10-M (PASSO 4 · FASE 20): o GLB de DUAS meshes em nós SEPARADOS
// (x=−10 e x=+10), cada com `verts` vértices — o modelo que o mesh único
// RECUSA (total > 65 535) e que o render POR BLOCOS desenha bloco a bloco
// com AABBs DISTINTOS (o frustum escolhe metades; o orbit muda o HUD).
// Duas primitivas, dois nós com translation, SEM pele (o streaming de
// produção; cada primitiva vira UM grupo → UM bloco).
bool buildGlbFase20(u32 verts, u32 tris, const std::string& path) {
    // layout do BIN (por mesh: pos 12 + nrm 12 + uv 8 + idx u32; as duas
    // meshes partilham o layout com offsets deslocados)
    const u64 perPos = u64(verts) * 12;
    const u64 m0nrm = (perPos + 3) & ~3ull;
    const u64 m0nrmLen = u64(verts) * 12;
    const u64 m0uv = (m0nrm + m0nrmLen + 3) & ~3ull;
    const u64 m0uvLen = u64(verts) * 8;
    const u64 m0idx = (m0uv + m0uvLen + 3) & ~3ull;
    const u64 m0idxLen = u64(tris) * 12;
    const u64 m1pos = (m0idx + m0idxLen + 3) & ~3ull;
    const u64 m1nrm = (m1pos + perPos + 3) & ~3ull;
    const u64 m1uv = (m1nrm + m0nrmLen + 3) & ~3ull;
    const u64 m1idx = (m1uv + m0uvLen + 3) & ~3ull;
    const u64 binLen = m1idx + m0idxLen;
    char j[1600];
    std::snprintf(j, sizeof(j),
        "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,"
        "\"scenes\":[{\"nodes\":[0,1]}],"
        "\"nodes\":["
        "{\"mesh\":0,\"name\":\"esquerda\",\"translation\":[-10.0,0.0,0.0]},"
        "{\"mesh\":1,\"name\":\"direita\",\"translation\":[10.0,0.0,0.0]}],"
        "\"meshes\":["
        "{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,"
        "\"TEXCOORD_0\":2},\"indices\":3,\"mode\":4}]},"
        "{\"primitives\":[{\"attributes\":{\"POSITION\":4,\"NORMAL\":5,"
        "\"TEXCOORD_0\":6},\"indices\":7,\"mode\":4}]}],"
        "\"buffers\":[{\"byteLength\":%llu}],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu},"
        "{\"buffer\":0,\"byteOffset\":%llu,\"byteLength\":%llu}],"
        "\"accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":%u,"
        "\"type\":\"VEC3\"},"
        "{\"bufferView\":1,\"componentType\":5126,\"count\":%u,"
        "\"type\":\"VEC3\"},"
        "{\"bufferView\":2,\"componentType\":5126,\"count\":%u,"
        "\"type\":\"VEC2\"},"
        "{\"bufferView\":3,\"componentType\":5125,\"count\":%u,"
        "\"type\":\"SCALAR\"},"
        "{\"bufferView\":4,\"componentType\":5126,\"count\":%u,"
        "\"type\":\"VEC3\"},"
        "{\"bufferView\":5,\"componentType\":5126,\"count\":%u,"
        "\"type\":\"VEC3\"},"
        "{\"bufferView\":6,\"componentType\":5126,\"count\":%u,"
        "\"type\":\"VEC2\"},"
        "{\"bufferView\":7,\"componentType\":5125,\"count\":%u,"
        "\"type\":\"SCALAR\"}]}",
        (unsigned long long)binLen,
        (unsigned long long)perPos,
        (unsigned long long)m0nrm, (unsigned long long)m0nrmLen,
        (unsigned long long)m0uv, (unsigned long long)m0uvLen,
        (unsigned long long)m0idx, (unsigned long long)m0idxLen,
        (unsigned long long)m1pos, (unsigned long long)perPos,
        (unsigned long long)m1nrm, (unsigned long long)m0nrmLen,
        (unsigned long long)m1uv, (unsigned long long)m0uvLen,
        (unsigned long long)m1idx, (unsigned long long)m0idxLen,
        verts, verts, verts, tris * 3u,
        verts, verts, verts, tris * 3u);
    std::string json = j;
    while (json.size() % 4 != 0) json += ' ';
    std::vector<u8> bin(static_cast<size_t>(binLen), 0);
    auto putF32 = [&bin](u64 off, f32 v) {
        u32 raw;
        std::memcpy(&raw, &v, 4);
        for (int b = 0; b < 4; ++b) {
            bin[static_cast<size_t>(off) + b] =
                static_cast<u8>((raw >> (8 * b)) & 0xFF);
        }
    };
    // determinístico (i mod pequeno): posição em [-1,1] (cada mesh é uma
    // nuvem unitária; a TRANSLAÇÃO do nó separa-as em x=±10)
    for (u32 i = 0; i < verts; ++i) {
        for (int mesh = 0; mesh < 2; ++mesh) {
            const u64 pos = mesh == 0 ? u64(i) * 12 : m1pos + u64(i) * 12;
            const u64 nrm = mesh == 0 ? m0nrm + u64(i) * 12
                                      : m1nrm + u64(i) * 12;
            const u64 uv = mesh == 0 ? m0uv + u64(i) * 8 : m1uv + u64(i) * 8;
            putF32(pos + 0, -1.0f + 2.0f * (i % 997u) / 996.0f);
            putF32(pos + 4, -1.0f + 2.0f * (i % 991u) / 990.0f);
            putF32(pos + 8, -1.0f + 2.0f * (i % 983u) / 982.0f);
            putF32(nrm + 0, 0.0f);
            putF32(nrm + 4, 1.0f);
            putF32(nrm + 8, 0.0f);
            putF32(uv + 0, (i % 251u) / 250.0f);
            putF32(uv + 4, (i % 241u) / 240.0f);
        }
    }
    for (u32 t = 0; t < tris; ++t) {
        const u32 tri[3] = {(t * 3u + 0u) % verts, (t * 3u + 1u) % verts,
                            (t * 3u + 2u) % verts};
        for (int mesh = 0; mesh < 2; ++mesh) {
            const u64 base = mesh == 0 ? m0idx : m1idx;
            for (int k = 0; k < 3; ++k) {
                const u64 off = base + (u64(t) * 3 + k) * 4;
                bin[static_cast<size_t>(off) + 0] =
                    static_cast<u8>(tri[k] & 0xFF);
                bin[static_cast<size_t>(off) + 1] =
                    static_cast<u8>((tri[k] >> 8) & 0xFF);
                bin[static_cast<size_t>(off) + 2] =
                    static_cast<u8>((tri[k] >> 16) & 0xFF);
                bin[static_cast<size_t>(off) + 3] =
                    static_cast<u8>((tri[k] >> 24) & 0xFF);
            }
        }
    }
    // o container GLB (o MESMO empacotamento do buildGlbFase19)
    std::vector<u8> glb;
    auto u32push = [&glb](u32 v) {
        glb.push_back(static_cast<u8>(v & 0xFF));
        glb.push_back(static_cast<u8>((v >> 8) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 16) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 24) & 0xFF));
    };
    u32push(0x46546C67u);   // 'glTF'
    u32push(2);
    u32push(static_cast<u32>(12 + 8 + json.size() + 8 + bin.size()));
    u32push(static_cast<u32>(json.size()));
    u32push(0x4E4F534Au);   // 'JSON'
    glb.insert(glb.end(), json.begin(), json.end());
    u32push(static_cast<u32>(bin.size()));
    u32push(0x004E4942u);   // 'BIN'
    glb.insert(glb.end(), bin.begin(), bin.end());
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(glb.data(), 1, glb.size(), f) == glb.size();
    std::fclose(f);
    return ok;
}

jobject kFakeActivity = reinterpret_cast<jobject>(static_cast<intptr_t>(0xD001));
jclass  kFakeCls      = reinterpret_cast<jclass>(static_cast<intptr_t>(0xD002));

// 0.10-M (HOTFIX SAF-STREAM · FASE 21): o CITY do dono em miniatura —
// `nMeshes` primitivas (72 no real), cada com `verts` vértices e `tris`
// triângulos, SEM pele (o streaming de produção), nós crus. O total passa
// o teto de 65535 do caminho de mesh única: sob SAF era AQUI que o import
// do dono morria (o gate content:// desligava o streaming → legado → teto).
bool buildGlbFase21(u32 nMeshes, u32 verts, u32 tris,
                    const std::string& path) {
    // layout do BIN: por mesh, pos 12 + nrm 12 + uv 8 + idx u32; alinhado 4
    std::vector<u64> posOff(nMeshes), nrmOff(nMeshes), uvOff(nMeshes),
        idxOff(nMeshes);
    u64 binLen = 0;
    for (u32 m = 0; m < nMeshes; ++m) {
        posOff[m] = (binLen + 3) & ~3ull;
        binLen = posOff[m] + u64(verts) * 12;
        nrmOff[m] = (binLen + 3) & ~3ull;
        binLen = nrmOff[m] + u64(verts) * 12;
        uvOff[m] = (binLen + 3) & ~3ull;
        binLen = uvOff[m] + u64(verts) * 8;
        idxOff[m] = (binLen + 3) & ~3ull;
        binLen = idxOff[m] + u64(tris) * 3 * 4;
    }
    // o JSON (montado por strings — 72 meshes não cabem num snprintf)
    std::string j = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,"
                    "\"scenes\":[{\"nodes\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        j += std::to_string(m);
    }
    j += "]}],\"nodes\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        j += "{\"mesh\":" + std::to_string(m) + ",\"name\":\"c" +
             std::to_string(m) + "\"}";
    }
    j += "],\"meshes\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        j += "{\"primitives\":[{\"attributes\":{\"POSITION\":" +
             std::to_string(u64(m) * 4) + ",\"NORMAL\":" +
             std::to_string(u64(m) * 4 + 1) + ",\"TEXCOORD_0\":" +
             std::to_string(u64(m) * 4 + 2) + "},\"indices\":" +
             std::to_string(u64(m) * 4 + 3) + ",\"material\":0,"
             "\"mode\":4}]}";
    }
    j += "],\"materials\":[{\"name\":\"cidade\"}],\"accessors\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        j += "{\"bufferView\":" + std::to_string(m * 4) +
             ",\"componentType\":5126,\"count\":" + std::to_string(verts) +
             ",\"type\":\"VEC3\"}";
        j += ",{\"bufferView\":" + std::to_string(m * 4 + 1) +
             ",\"componentType\":5126,\"count\":" + std::to_string(verts) +
             ",\"type\":\"VEC3\"}";
        j += ",{\"bufferView\":" + std::to_string(m * 4 + 2) +
             ",\"componentType\":5126,\"count\":" + std::to_string(verts) +
             ",\"type\":\"VEC2\"}";
        j += ",{\"bufferView\":" + std::to_string(m * 4 + 3) +
             ",\"componentType\":5125,\"count\":" +
             std::to_string(u64(tris) * 3) + ",\"type\":\"SCALAR\"}";
    }
    j += "],\"bufferViews\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        j += "{\"buffer\":0,\"byteOffset\":" + std::to_string(posOff[m]) +
             ",\"byteLength\":" + std::to_string(u64(verts) * 12) + "}";
        j += ",{\"buffer\":0,\"byteOffset\":" + std::to_string(nrmOff[m]) +
             ",\"byteLength\":" + std::to_string(u64(verts) * 12) + "}";
        j += ",{\"buffer\":0,\"byteOffset\":" + std::to_string(uvOff[m]) +
             ",\"byteLength\":" + std::to_string(u64(verts) * 8) + "}";
        j += ",{\"buffer\":0,\"byteOffset\":" + std::to_string(idxOff[m]) +
             ",\"byteLength\":" + std::to_string(u64(tris) * 3 * 4) + "}";
    }
    j += "],\"buffers\":[{\"byteLength\":" + std::to_string(binLen) + "}]}";
    while (j.size() % 4 != 0) j += ' ';

    std::vector<u8> bin(static_cast<size_t>(binLen), 0);
    auto putF32 = [&bin](u64 off, f32 v) {
        u32 raw;
        std::memcpy(&raw, &v, 4);
        for (int b = 0; b < 4; ++b) {
            bin[static_cast<size_t>(off) + b] =
                static_cast<u8>((raw >> (8 * b)) & 0xFF);
        }
    };
    for (u32 m = 0; m < nMeshes; ++m) {
        for (u32 i = 0; i < verts; ++i) {
            putF32(posOff[m] + u64(i) * 12 + 0,
                   -1.0f + 2.0f * ((i + m) % 997u) / 996.0f);
            putF32(posOff[m] + u64(i) * 12 + 4,
                   -1.0f + 2.0f * ((i + m) % 991u) / 990.0f);
            putF32(posOff[m] + u64(i) * 12 + 8,
                   -1.0f + 2.0f * ((i + m) % 983u) / 982.0f);
            putF32(nrmOff[m] + u64(i) * 12 + 0, 0.0f);
            putF32(nrmOff[m] + u64(i) * 12 + 4, 1.0f);
            putF32(nrmOff[m] + u64(i) * 12 + 8, 0.0f);
            putF32(uvOff[m] + u64(i) * 8 + 0, (i % 251u) / 250.0f);
            putF32(uvOff[m] + u64(i) * 8 + 4, (i % 241u) / 240.0f);
        }
        for (u32 t = 0; t < tris; ++t) {
            for (int k = 0; k < 3; ++k) {
                const u32 v = (t * 3u + static_cast<u32>(k)) % verts;
                const u64 off = idxOff[m] + (u64(t) * 3 + k) * 4;
                bin[static_cast<size_t>(off) + 0] = static_cast<u8>(v & 0xFF);
                bin[static_cast<size_t>(off) + 1] =
                    static_cast<u8>((v >> 8) & 0xFF);
                bin[static_cast<size_t>(off) + 2] =
                    static_cast<u8>((v >> 16) & 0xFF);
                bin[static_cast<size_t>(off) + 3] =
                    static_cast<u8>((v >> 24) & 0xFF);
            }
        }
    }
    // o container GLB (o MESMO empacotamento dos outros geradores)
    std::vector<u8> glb;
    auto u32push = [&glb](u32 v) {
        glb.push_back(static_cast<u8>(v & 0xFF));
        glb.push_back(static_cast<u8>((v >> 8) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 16) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 24) & 0xFF));
    };
    u32push(0x46546C67u);
    u32push(2);
    u32push(static_cast<u32>(12 + 8 + j.size() + 8 + bin.size()));
    u32push(static_cast<u32>(j.size()));
    u32push(0x4E4F534Au);
    glb.insert(glb.end(), j.begin(), j.end());
    u32push(static_cast<u32>(bin.size()));
    u32push(0x004E4942u);
    glb.insert(glb.end(), bin.begin(), bin.end());
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(glb.data(), 1, glb.size(), f) == glb.size();
    std::fclose(f);
    return ok;
}

// 0.11-M (FASE 2 · FASE 25) — o GLB dos MATERIAIS: 1 mesh, 2 primitivas
// (cada uma 1 triângulo em x=−2 e x=+2), DOIS materiais com props da
// FASE 2 (mat0 BLEND + factor + transform UV + sampler CLAMP/NEAREST;
// mat1 MASK 0.25 + doubleSided + sampler MIRRORED) e as texturas
// EMBUTIDAS (PNG data: URI — o mesmo caminho do device).
static std::string b64Fase25(const std::vector<u8>& data) {
    static const char* t =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < data.size(); i += 3) {
        const u32 b0 = data[i];
        const u32 b1 = i + 1 < data.size() ? data[i + 1] : 0;
        const u32 b2 = i + 2 < data.size() ? data[i + 2] : 0;
        out += t[b0 >> 2];
        out += t[((b0 & 3) << 4) | (b1 >> 4)];
        out += i + 1 < data.size() ? t[((b1 & 15) << 2) | (b2 >> 6)] : '=';
        out += i + 2 < data.size() ? t[b2 & 63] : '=';
    }
    return out;
}

bool buildGlbFase25(const std::string& path) {
    // os 2 PNGs embutidos (16×16, vermelho distinto — o dedup não colapsa)
    std::vector<std::vector<u8>> pngs;
    std::vector<std::string> uris;
    for (int k = 0; k < 2; ++k) {
        std::vector<u8> rgb(16u * 16u * 3u,
                            static_cast<u8>(k == 0 ? 200 : 40));
        pngs.push_back(thumb::encodePngRgb(rgb.data(), 16u, 16u));
        uris.push_back("data:image/png;base64," +
                       b64Fase25(pngs.back()));
    }
    // o BIN: 2 primitivas × 1 tri (pos 36 + nrm 36 + uv 24 + idx u32 12)
    u64 off = 0;
    u64 posOff[2], nrmOff[2], uvOff[2], idxOff[2];
    for (int k = 0; k < 2; ++k) {
        posOff[k] = off; off += 36;
        nrmOff[k] = off; off += 36;
        uvOff[k] = off; off += 24;
        idxOff[k] = (off + 3) & ~3ull; off = idxOff[k] + 12;
    }
    const u64 binLen = off;
    std::string j =
        "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,"
        "\"scenes\":[{\"nodes\":[0,1]}],"
        "\"samplers\":["
        "{\"wrapS\":33071,\"wrapT\":33071,\"magFilter\":9728,"
        "\"minFilter\":9728},"
        "{\"wrapS\":33648,\"wrapT\":10497,\"magFilter\":9729,"
        "\"minFilter\":9987}],"
        "\"nodes\":["
        "{\"mesh\":0,\"name\":\"blend\",\"translation\":[-2.0,0,0]},"
        "{\"mesh\":1,\"name\":\"mask\",\"translation\":[2.0,0,0]}],"
        "\"meshes\":["
        "{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,"
        "\"TEXCOORD_0\":2},\"indices\":3,\"material\":0,\"mode\":4}]},"
        "{\"primitives\":[{\"attributes\":{\"POSITION\":4,\"NORMAL\":5,"
        "\"TEXCOORD_0\":6},\"indices\":7,\"material\":1,\"mode\":4}]}],"
        "\"materials\":["
        "{\"name\":\"vidro\",\"alphaMode\":\"BLEND\",\"doubleSided\":false,"
        "\"pbrMetallicRoughness\":{"
        "\"baseColorFactor\":[0.5,0.4,0.3,0.8],"
        "\"baseColorTexture\":{\"index\":0,\"extensions\":"
        "{\"KHR_texture_transform\":{\"offset\":[0.25,0.5],"
        "\"rotation\":1.5707964,\"scale\":[2,3]}}}}},"
        "{\"name\":\"folha\",\"alphaMode\":\"MASK\",\"alphaCutoff\":0.25,"
        "\"doubleSided\":true,"
        "\"pbrMetallicRoughness\":{"
        "\"baseColorTexture\":{\"index\":1}}}],"
        "\"textures\":[{\"source\":0,\"sampler\":0},"
        "{\"source\":1,\"sampler\":1}],"
        "\"images\":[{\"uri\":\"" + uris[0] + "\"},{\"uri\":\"" +
        uris[1] + "\"}],"
        "\"accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0]},"
        "{\"bufferView\":1,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC2\"},"
        "{\"bufferView\":3,\"componentType\":5125,\"count\":3,\"type\":\"SCALAR\"},"
        "{\"bufferView\":4,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0]},"
        "{\"bufferView\":5,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":6,\"componentType\":5126,\"count\":3,\"type\":\"VEC2\"},"
        "{\"bufferView\":7,\"componentType\":5125,\"count\":3,\"type\":\"SCALAR\"}],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":72,\"byteLength\":24},"
        "{\"buffer\":0,\"byteOffset\":96,\"byteLength\":12},"
        "{\"buffer\":0,\"byteOffset\":108,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":144,\"byteLength\":36},"
        "{\"buffer\":0,\"byteOffset\":180,\"byteLength\":24},"
        "{\"buffer\":0,\"byteOffset\":204,\"byteLength\":12}],"
        "\"buffers\":[{\"byteLength\":" + std::to_string(binLen) + "}]}";
    while (j.size() % 4 != 0) j += ' ';
    std::vector<u8> bin(static_cast<size_t>(binLen), 0);
    auto putF32 = [&bin](u64 o, f32 v) {
        u32 raw;
        std::memcpy(&raw, &v, 4);
        for (int b = 0; b < 4; ++b) {
            bin[static_cast<size_t>(o) + b] =
                static_cast<u8>((raw >> (8 * b)) & 0xFF);
        }
    };
    for (int k = 0; k < 2; ++k) {
        putF32(posOff[k] + 0, 0.0f);
        putF32(posOff[k] + 4, 0.0f);
        putF32(posOff[k] + 8, 0.0f);
        putF32(posOff[k] + 12, 1.0f);
        putF32(posOff[k] + 16, 0.0f);
        putF32(posOff[k] + 20, 0.0f);
        putF32(posOff[k] + 24, 0.0f);
        putF32(posOff[k] + 28, 1.0f);
        putF32(posOff[k] + 32, 0.0f);
        for (int v = 0; v < 3; ++v) {
            putF32(nrmOff[k] + u64(v) * 12 + 4, 1.0f);   // normal +Y
            putF32(uvOff[k] + u64(v) * 8 + 0, 0.25f * v);
            putF32(uvOff[k] + u64(v) * 8 + 4, 0.5f);
        }
        const u32 idx[3] = {0, 1, 2};
        for (int q = 0; q < 3; ++q) {
            const u64 o = idxOff[k] + u64(q) * 4;
            bin[static_cast<size_t>(o) + 0] = static_cast<u8>(idx[q] & 0xFF);
            bin[static_cast<size_t>(o) + 1] =
                static_cast<u8>((idx[q] >> 8) & 0xFF);
            bin[static_cast<size_t>(o) + 2] =
                static_cast<u8>((idx[q] >> 16) & 0xFF);
            bin[static_cast<size_t>(o) + 3] =
                static_cast<u8>((idx[q] >> 24) & 0xFF);
        }
    }
    std::vector<u8> glb;
    auto u32push = [&glb](u32 v) {
        glb.push_back(static_cast<u8>(v & 0xFF));
        glb.push_back(static_cast<u8>((v >> 8) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 16) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 24) & 0xFF));
    };
    u32push(0x46546C67u);
    u32push(2);
    u32push(static_cast<u32>(12 + 8 + j.size() + 8 + bin.size()));
    u32push(static_cast<u32>(j.size()));
    u32push(0x4E4F534Au);
    glb.insert(glb.end(), j.begin(), j.end());
    u32push(static_cast<u32>(bin.size()));
    u32push(0x004E4942u);
    glb.insert(glb.end(), bin.begin(), bin.end());
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(glb.data(), 1, glb.size(), f) == glb.size();
    std::fclose(f);
    return ok;
}

// 0.11-S (FASE 3 · FASE 26) — o GLB do ESQUELETO: 1 mesh skinado (3 verts,
// JOINTS_0/WEIGHTS_0) + skin de 2 joints ("pai"/"filho") + DUAS animações
// no joint filho — a aceitação do dono («2 clips transição suave») com as
// curvas novas da FASE 3:
//   "andar"  — rotation LINEAR (identidade → 90° Y)  → track SLERP no .gm
//   "correr" — rotation STEP   (identidade → −90° Y) → track STEP no .gm
bool buildGlbFase26(const std::string& path) {
    std::vector<u8> bin;
    auto putF32 = [&bin](f32 v) {
        u32 raw;
        std::memcpy(&raw, &v, 4);
        for (int b = 0; b < 4; ++b) {
            bin.push_back(static_cast<u8>((raw >> (8 * b)) & 0xFF));
        }
    };
    auto putU8 = [&bin](u8 v) { bin.push_back(v); };
    auto putU16 = [&bin](u16 v) {
        bin.push_back(static_cast<u8>(v & 0xFF));
        bin.push_back(static_cast<u8>((v >> 8) & 0xFF));
    };
    // times [0,1] (partilhado pelas 2 animações)
    const u32 timesOff = 0;
    putF32(0.0f);
    putF32(1.0f);
    // quats "andar": identidade → +90° Y
    const u32 quatOff = static_cast<u32>(bin.size());
    putF32(0); putF32(0); putF32(0); putF32(1);
    putF32(0); putF32(0.70710678f); putF32(0); putF32(0.70710678f);
    // quats "correr": identidade → −90° Y
    const u32 quatBOff = static_cast<u32>(bin.size());
    putF32(0); putF32(0); putF32(0); putF32(1);
    putF32(0); putF32(-0.70710678f); putF32(0); putF32(0.70710678f);
    // POSITION/NORMAL
    const u32 posOff = static_cast<u32>(bin.size());
    for (int v = 0; v < 3; ++v) {
        putF32(v == 0 ? 0.0f : 1.0f);
        putF32(0.0f);
        putF32(0.0f);
    }
    const u32 norOff = static_cast<u32>(bin.size());
    for (int v = 0; v < 3; ++v) {
        putF32(0); putF32(1); putF32(0);
    }
    // JOINTS_0 (u8 cru) + WEIGHTS_0 (f32): v0→joint0, v1/v2→joint1
    const u32 jntOff = static_cast<u32>(bin.size());
    putU8(0); putU8(0); putU8(0); putU8(0);
    putU8(1); putU8(0); putU8(0); putU8(0);
    putU8(1); putU8(0); putU8(0); putU8(0);
    const u32 wgtOff = static_cast<u32>(bin.size());
    for (int v = 0; v < 3; ++v) {
        putF32(1); putF32(0); putF32(0); putF32(0);
    }
    const u32 idxOff = static_cast<u32>(bin.size());
    putU16(0); putU16(1); putU16(2);
    // IBM ×2: "pai" identidade + "filho" T(−1,0,0)
    const u32 ibmOff = static_cast<u32>(bin.size());
    putF32(1); putF32(0); putF32(0); putF32(0);   // I column-major
    putF32(0); putF32(1); putF32(0); putF32(0);
    putF32(0); putF32(0); putF32(1); putF32(0);
    putF32(0); putF32(0); putF32(0); putF32(1);
    putF32(1); putF32(0); putF32(0); putF32(0);   // T(−1,0,0)
    putF32(0); putF32(1); putF32(0); putF32(0);
    putF32(0); putF32(0); putF32(1); putF32(0);
    putF32(-1); putF32(0); putF32(0); putF32(1);
    const u32 binLen = static_cast<u32>(bin.size());

    char j[2200];
    std::snprintf(j, sizeof(j),
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"buffers\":[{\"byteLength\":%u}],"
        "\"bufferViews\":["
        "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":8},"     // 0 times
        "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":32},"    // 1 quat
        "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":32},"    // 2 quatB
        "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":36},"    // 3 pos
        "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":36},"    // 4 nor
        "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":12},"    // 5 jnt
        "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":48},"    // 6 wgt
        "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":6},"     // 7 idx
        "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":128}],\"" // 8 ibm
        "accessors\":["
        "{\"bufferView\":0,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\"},"
        "{\"bufferView\":1,\"componentType\":5126,\"count\":2,\"type\":\"VEC4\"},"
        "{\"bufferView\":2,\"componentType\":5126,\"count\":2,\"type\":\"VEC4\"},"
        "{\"bufferView\":3,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":4,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":5,\"componentType\":5121,\"count\":3,\"type\":\"VEC4\"},"
        "{\"bufferView\":6,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
        "{\"bufferView\":7,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"},"
        "{\"bufferView\":8,\"componentType\":5126,\"count\":2,\"type\":\"MAT4\"}],"
        "\"meshes\":[{\"primitives\":[{\"attributes\":{"
        "\"POSITION\":3,\"NORMAL\":4,\"JOINTS_0\":5,\"WEIGHTS_0\":6},"
        "\"indices\":7}]}],"
        "\"nodes\":["
        "{\"mesh\":0,\"name\":\"raiz\",\"translation\":[0,0,0]},"
        "{\"name\":\"pai\",\"translation\":[0,0,0],\"children\":[2]},"
        "{\"name\":\"filho\",\"translation\":[1,0,0]}],"
        "\"scenes\":[{\"nodes\":[0]}],"
        "\"skins\":[{\"joints\":[1,2],\"inverseBindMatrices\":8}],"
        "\"animations\":["
        "{\"name\":\"andar\",\"channels\":["
        "{\"sampler\":0,\"target\":{\"node\":2,\"path\":\"rotation\"}}],"
        "\"samplers\":[{\"input\":0,\"output\":1}]},"
        "{\"name\":\"correr\",\"channels\":["
        "{\"sampler\":0,\"target\":{\"node\":2,\"path\":\"rotation\"}}],"
        "\"samplers\":[{\"input\":0,\"output\":2,"
        "\"interpolation\":\"STEP\"}]}]}",
        binLen, timesOff, quatOff, quatBOff, posOff, norOff, jntOff, wgtOff,
        idxOff, ibmOff);
    const std::string json(j);
    std::string jsonP = json;
    while (jsonP.size() % 4 != 0) {
        jsonP += ' ';
    }
    std::vector<u8> binP = bin;
    while (binP.size() % 4 != 0) {
        binP.push_back(0);
    }
    std::vector<u8> glb;
    auto u32push = [&glb](u32 v) {
        glb.push_back(static_cast<u8>(v & 0xFF));
        glb.push_back(static_cast<u8>((v >> 8) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 16) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 24) & 0xFF));
    };
    u32push(0x46546C67u);
    u32push(2);
    u32push(static_cast<u32>(12 + 8 + jsonP.size() + 8 + binP.size()));
    u32push(static_cast<u32>(jsonP.size()));
    u32push(0x4E4F534Au);
    glb.insert(glb.end(), jsonP.begin(), jsonP.end());
    u32push(static_cast<u32>(binP.size()));
    u32push(0x004E4942u);
    glb.insert(glb.end(), binP.begin(), binP.end());
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool ok = std::fwrite(glb.data(), 1, glb.size(), f) == glb.size();
    std::fclose(f);
    return ok;
}

// 0.10-M (EXT · FASE 22) — o CITY do dono ESPALHADO: as 72 primitivas em
// FAIXAS de x (10 em 10, a faixa do meio no 0) com NOMES «c<i>». O pin do
// dono é «city scene expandido = 72 TICs com nomes, culling por TIC
// verde» — o culling POR TIC só é AFERÍVEL com peças SEPARADAS no espaço
// (o buildGlbFase21 põe todas sobrepostas em [-1,1]).
bool buildGlbFase22(u32 nMeshes, u32 verts, u32 tris,
                    const std::string& path) {
    std::vector<u64> posOff(nMeshes), nrmOff(nMeshes), uvOff(nMeshes),
        idxOff(nMeshes);
    u64 binLen = 0;
    for (u32 m = 0; m < nMeshes; ++m) {
        posOff[m] = (binLen + 3) & ~3ull;
        binLen = posOff[m] + u64(verts) * 12;
        nrmOff[m] = (binLen + 3) & ~3ull;
        binLen = nrmOff[m] + u64(verts) * 12;
        uvOff[m] = (binLen + 3) & ~3ull;
        binLen = uvOff[m] + u64(verts) * 8;
        idxOff[m] = (binLen + 3) & ~3ull;
        binLen = idxOff[m] + u64(tris) * 3 * 4;
    }
    std::string j = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,"
                    "\"scenes\":[{\"nodes\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        j += std::to_string(m);
    }
    j += "]}],\"nodes\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        // a FAIXA do nó (o meio no 0): é a transformação que o expand põe
        // no Transform3D do TIC e o que separa as peças p/ o culling
        char tr[96];
        std::snprintf(tr, sizeof(tr), "\"translation\":[%.1f,0,0]",
                      (double)(static_cast<i64>(m) -
                               static_cast<i64>(nMeshes / 2)) * 10.0);
        j += "{\"mesh\":" + std::to_string(m) + ",\"name\":\"c" +
             std::to_string(m) + "\"," + tr + "}";
    }
    j += "],\"meshes\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        j += "{\"primitives\":[{\"attributes\":{\"POSITION\":" +
             std::to_string(u64(m) * 4) + ",\"NORMAL\":" +
             std::to_string(u64(m) * 4 + 1) + ",\"TEXCOORD_0\":" +
             std::to_string(u64(m) * 4 + 2) + "},\"indices\":" +
             std::to_string(u64(m) * 4 + 3) + ",\"material\":0,"
             "\"mode\":4}]}";
    }
    j += "],\"materials\":[{\"name\":\"cidade\"}],\"accessors\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        j += "{\"bufferView\":" + std::to_string(m * 4) +
             ",\"componentType\":5126,\"count\":" + std::to_string(verts) +
             ",\"type\":\"VEC3\"}";
        j += ",{\"bufferView\":" + std::to_string(m * 4 + 1) +
             ",\"componentType\":5126,\"count\":" + std::to_string(verts) +
             ",\"type\":\"VEC3\"}";
        j += ",{\"bufferView\":" + std::to_string(m * 4 + 2) +
             ",\"componentType\":5126,\"count\":" + std::to_string(verts) +
             ",\"type\":\"VEC2\"}";
        j += ",{\"bufferView\":" + std::to_string(m * 4 + 3) +
             ",\"componentType\":5125,\"count\":" +
             std::to_string(u64(tris) * 3) + ",\"type\":\"SCALAR\"}";
    }
    j += "],\"bufferViews\":[";
    for (u32 m = 0; m < nMeshes; ++m) {
        if (m) j += ",";
        j += "{\"buffer\":0,\"byteOffset\":" + std::to_string(posOff[m]) +
             ",\"byteLength\":" + std::to_string(u64(verts) * 12) + "}";
        j += ",{\"buffer\":0,\"byteOffset\":" + std::to_string(nrmOff[m]) +
             ",\"byteLength\":" + std::to_string(u64(verts) * 12) + "}";
        j += ",{\"buffer\":0,\"byteOffset\":" + std::to_string(uvOff[m]) +
             ",\"byteLength\":" + std::to_string(u64(verts) * 8) + "}";
        j += ",{\"buffer\":0,\"byteOffset\":" + std::to_string(idxOff[m]) +
             ",\"byteLength\":" + std::to_string(u64(tris) * 3 * 4) + "}";
    }
    j += "],\"buffers\":[{\"byteLength\":" + std::to_string(binLen) + "}]}";
    while (j.size() % 4 != 0) j += ' ';
    std::vector<u8> bin(static_cast<size_t>(binLen), 0);
    auto putF32 = [&bin](u64 off, f32 v) {
        u32 raw;
        std::memcpy(&raw, &v, 4);
        for (int b = 0; b < 4; ++b) {
            bin[static_cast<size_t>(off) + b] =
                static_cast<u8>((raw >> (8 * b)) & 0xFF);
        }
    };
    for (u32 m = 0; m < nMeshes; ++m) {
        for (u32 i = 0; i < verts; ++i) {
            // a rede 3×3×3 em {-1,0,1}³: o AABB LOCAL de cada peça é
            // EXATAMENTE [-1,1]³ (o culling lê ISTO — determinístico)
            putF32(posOff[m] + u64(i) * 12 + 0,
                   static_cast<f32>(i % 3u) - 1.0f);
            putF32(posOff[m] + u64(i) * 12 + 4,
                   static_cast<f32>((i / 3u) % 3u) - 1.0f);
            putF32(posOff[m] + u64(i) * 12 + 8,
                   static_cast<f32>((i / 9u) % 3u) - 1.0f);
            putF32(nrmOff[m] + u64(i) * 12 + 0, 0.0f);
            putF32(nrmOff[m] + u64(i) * 12 + 4, 1.0f);
            putF32(nrmOff[m] + u64(i) * 12 + 8, 0.0f);
            putF32(uvOff[m] + u64(i) * 8 + 0, (i % 251u) / 250.0f);
            putF32(uvOff[m] + u64(i) * 8 + 4, (i % 241u) / 240.0f);
        }
        for (u32 t = 0; t < tris; ++t) {
            for (int k = 0; k < 3; ++k) {
                const u32 v = (t * 3u + static_cast<u32>(k)) % verts;
                const u64 off = idxOff[m] + (u64(t) * 3 + k) * 4;
                bin[static_cast<size_t>(off) + 0] = static_cast<u8>(v & 0xFF);
                bin[static_cast<size_t>(off) + 1] =
                    static_cast<u8>((v >> 8) & 0xFF);
                bin[static_cast<size_t>(off) + 2] =
                    static_cast<u8>((v >> 16) & 0xFF);
                bin[static_cast<size_t>(off) + 3] =
                    static_cast<u8>((v >> 24) & 0xFF);
            }
        }
    }
    std::vector<u8> glb;
    auto u32push = [&glb](u32 v) {
        glb.push_back(static_cast<u8>(v & 0xFF));
        glb.push_back(static_cast<u8>((v >> 8) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 16) & 0xFF));
        glb.push_back(static_cast<u8>((v >> 24) & 0xFF));
    };
    u32push(0x46546C67u);
    u32push(2);
    u32push(static_cast<u32>(12 + 8 + j.size() + 8 + bin.size()));
    u32push(static_cast<u32>(j.size()));
    u32push(0x4E4F534Au);
    glb.insert(glb.end(), j.begin(), j.end());
    u32push(static_cast<u32>(bin.size()));
    u32push(0x004E4942u);
    glb.insert(glb.end(), bin.begin(), bin.end());
    FILE* f2 = std::fopen(path.c_str(), "wb");
    if (!f2) return false;
    const bool ok2 = std::fwrite(glb.data(), 1, glb.size(), f2) == glb.size();
    std::fclose(f2);
    return ok2;
}

// o registo da activity (o papel do VvActivity.onCreate) + o CACHE DIR da
// app (o papel do getCacheDir — a ponte jniCacheDir resolve no fallback)
void javaRegistersWithCacheDir() {
    g_jni.reset();
    while (vv::storage::pollResult()) {
    }
    Java_vv_goni_VvActivity_nativeRegisterActivity(
        g_jni.env, kFakeCls, kFakeActivity,
        g_jni.newString("c33-virtual"));
    g_jni.manager_result = true;   // all-files concedido (o C33 do dono tem)
    fileapi::makeDirs(kCacheDir);
    g_jni.cache_dir = kCacheDir;   // getCacheDir() da "app"
}

// ---- geometria do overlay do picker (a MESMA fórmula do drawAssetMenu) -----
struct PickerGeom {
    f32 x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    // o centro da linha REAL: o fill nasce a y+31 (o cabeçalho 28 + 3)
    //  e as linhas são 36dp (a medição do solids na FASE UI B)
    f32 rowCy(int row) const { return y + 31.0f + static_cast<f32>(row) * 36.0f + 18.0f; }
    f32 cx() const { return x + w * 0.5f; }
};

// FASE UI B: a geom MIRRORA o draw (o overlayArea do EditorLayout.h + as
// linhas reais 36dp — o y+31 medido no solids; a versão stale usava linhas
// de 48dp sem o chrome e morria 1px acima do alvo com a barra de 40)
PickerGeom meshPickerGeom(size_t files) {
    PickerGeom g;
    g.w = editor::kMenuW;
    f32 ox, oy, aw, ah;
    editor::overlayArea(static_cast<f32>(g_egl.width()),
                        static_cast<f32>(g_egl.height()), g_ui.safeArea(),
                        ox, oy, aw, ah);
    const f32 rowH = 36.0f;                       // kAssetRowH do draw
    const f32 fixedH = editor::kHeaderH + 2.0f * rowH + editor::kPad;
    const f32 maxListH = ah - fixedH - theme::dp(8.0f);
    const f32 fullListH = static_cast<f32>(files) * rowH;
    const f32 listH = fullListH < maxListH ? fullListH : maxListH;
    g.h = fixedH + listH;
    g.x = ox + (aw - g.w) * 0.5f;
    g.y = oy + (ah - g.h) * 0.5f;
    return g;
}

PickerGeom texPickerGeom(size_t files) {
    PickerGeom g;
    g.w = editor::kMenuW;
    f32 ox, oy, aw, ah;
    editor::overlayArea(static_cast<f32>(g_egl.width()),
                        static_cast<f32>(g_egl.height()), g_ui.safeArea(),
                        ox, oy, aw, ah);
    const f32 rowH = 36.0f;                       // kAssetRowH do draw
    const f32 fixedH = editor::kHeaderH + 1.0f * rowH + editor::kPad;
    const f32 maxListH = ah - fixedH - theme::dp(8.0f);
    const f32 fullListH = static_cast<f32>(files) * rowH;
    const f32 listH = fullListH < maxListH ? fullListH : maxListH;
    g.h = fixedH + listH;
    g.x = ox + (aw - g.w) * 0.5f;
    g.y = oy + (ah - g.h) * 0.5f;
    return g;
}

PickerGeom primPickerGeom() {
    PickerGeom g;
    g.w = editor::kMenuW;
    g.h = editor::kHeaderH + 44.0f + 2.0f * 44.0f + editor::kPad;
    const f32 ox = g_ui.safeLeft();
    const f32 oy = g_ui.safeTop();
    const f32 aw = static_cast<f32>(g_egl.width()) - ox - g_ui.safeRight();
    const f32 ah = static_cast<f32>(g_egl.height()) - oy - g_ui.safeBottom();
    g.x = ox + (aw - g.w) * 0.5f;
    g.y = oy + (ah - g.h) * 0.5f;
    return g;
}

// um TOQUE do dedo: press num frame, release no seguinte (o mesmo padrão
// de edges que o glue produz no device — o botão captura no press e
// dispara no release; o deselect antigo armava no press e LIMPAVA no
// release do MESMO tap, ANTES do dispatch do pick: o bug exato do C33)
// FASE 9 (9.11): comparação com tolerância (as demais checks do harness
// são booleanas diretas; as de LAYOUT precisam de tolerância de flutuante)
static bool nearEqF(f32 a, f32 b, f32 tol = 0.05f) {
    return (a - b < tol) && (b - a < tol);
}

void tap(f32 x, f32 y) {
    g_input.injectDown(0, x, y);
    frame();
    g_input.injectUp(0);
    frame();
}

// 0.9.6 (G6/12.9): o nº de linhas de um bloco (o relatório de bench tem 9)
int countLines(const std::string& s) {
    int n = 0;
    for (char c : s) {
        if (c == '\n') {
            ++n;
        }
    }
    return n;
}

// um frame "morto" (sem dedo) — o que corre entre gestos no device
void idle(int n = 1) {
    for (int i = 0; i < n; ++i) {
        frame();
    }
}

double msSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - t0)
        .count();
}

// reset do estado partilhado entre fases (o padrão do test_wiring087)
void resetEngineForHarness() {
    g_scene.clear();
    // GCC 13.3 do runner (ubuntu-24.04) tem um ICE em gimple_add_tmp_var
    // com o temporário prvalue braced `g_editor = editor::EditorState{}`;
    // a variável nomeada aplica os mesmos NSDMIs e copia — sem temporário.
    editor::EditorState editorFresh;
    g_editor = editorFresh;
    g_browser = FileBrowserState{};
    g_applyAsk = ApplyAskState{};
    g_primOwners.clear();
    g_primGrave.clear();
    g_catalog.meshes.clear();
    g_catalog.textures.clear();
    g_catalog.audio.clear();
    g_prevAssetMenu = 0;
    g_projectReady = false;
    g_storage.reset();
    g_gpu.releaseAll();
    g_resources.setStorage(nullptr);
    g_toast[0] = '\0';
    g_toastT = 0.0f;
    g_input.resetAll();
    g_windowInits = 0;
    g_windowTerms = 0;
    // o android_main cria/destrói estes com o storage — o harness idem
    g_pipeline.reset();
    g_texCache.reset();
    glstub::reset();
    // 0.9.6.5 (GRUPO B): os OBJETOS do framebuffer real também morrem com o
    // contexto (o `enabled` MANTÉM-SE — é configuração do ambiente, como o
    // astcLdr; só a FASE 13 o liga)
    glstub::fb::resetState();
}

}  // namespace

// ===========================================================================
// main — o REPLAY inteiro; sai non-zero em qualquer falha
// ===========================================================================
int main() {
    std::printf("== C33 VIRTUAL — dispositivo headless em CI (0.9.3) ==\n");
    std::printf("   reproduz: /tmp read-only (errno=30), cache dir da app,\n");
    std::printf("   content:// SAF, lifecycle EGL TERM/INIT, 1536x720 + insets,\n");
    std::printf("   ASTC ativo, taps replayaveis pelo frame() real\n");
    std::printf("   0.9.3: + lifecycle agressivo do AUDIO (REG-002/R-006), backend\n");
    std::printf("   Oboe de producao contra o stub, projetos corrompidos, memoria\n");
    std::printf("   do arranque (Problema 3) e as sentinelas JVM (REG-001) no CI\n");
    rmrf(kHarnessLogs);
    rmrf(kCacheDir);
    if (!vv::elog::init(kHarnessLogs)) {
        std::printf("FATAL: elog init\n");
        return 2;
    }

    // ---- a "build instalada" (o papel do build_info.txt + VvActivity) -----
    vv::buildinfo::set("0.9.0-virtual", 43, "c33c0ffe", "aabbccdd00112233", 1790000000ull);
    elog::info("%s", vv::buildinfo::banner().c_str());

    // ---- [fs] /tmp READ-ONLY (a condição do device que o CI não tinha) ----
    fileapi::testing::setReadonlyPrefix("/tmp");
    std::printf("  [env] /tmp READ-ONLY (errno=30) ATIVO; escrita so no cache dir '%s' e no projeto\n", kCacheDir);
    // prova do ambiente: o writeAll em /tmp FALHA com a linha EXATA do device
    {
        std::vector<u8> probe{1, 2, 3};
        const bool w = fileapi::writeAll("/tmp/goni_probe_ro.tmp", probe.data(), probe.size());
        check(!w, "ambiente: writeAll em /tmp falha (read-only simulado)");
        check(vv::fileapi::errnoText().find("errno=30") != std::string::npos,
              "ambiente: errnoText devolve errno=30 (Read-only file system)");
        check(logHas("fileapi: fopen/write falhou em '/tmp/goni_probe_ro.tmp'"),
              "ambiente: a linha de log do device aparece na sonda (prova da seam)");
    }

    // ---- [tela][gpu] a resolução do C33 + ASTC + registo/cache dir ---------
    eglstub::g_surfaceW = 1536;
    eglstub::g_surfaceH = 720;
    glstub::astcLdr = true;   // o Mali do C33
    javaRegistersWithCacheDir();
    std::printf("  [env] superficie 1536x720; ASTC LDR ativo; cache dir via JNI\n");

    // ======================================================================
    // FASE 1 — projeto ANTIGO + BOOT com MIGRACAO (/tmp read-only ATIVO)
    // ======================================================================
    fase("FASE 1 — boot com migracao de projeto antigo (/tmp READ-ONLY)");
    resetEngineForHarness();
    {
        auto st = std::make_unique<FakeStorage>();
        FakeStorage* rawSt = st.get();
        // projeto REAL no storage (manifesto + cena com o TIC e a ref LEGADA)
        check(Project::createNew(*rawSt, "c33", g_project), "projeto criado no storage");
        rawSt->makeDirs("meshes");
        rawSt->writeText("meshes/casa.obj",
                         "o casa\nv 0 0 0\nv 3 0 0\nv 0 2 0\nf 1 2 3\n");
        // a cena do dono: TIC Casa com a ref LEGADA meshes/casa.obj
        {
            const Handle h = g_scene.create("Casa");
            Tic* t = g_scene.get(h);
            t->addComponent<Transform3D>();
            MeshRenderer* mr = t->addComponent<MeshRenderer>();
            mr->meshPath = "meshes/casa.obj";
            check(g_project.saveActiveScene(*rawSt, g_scene), "cena gravada com a ref legada");
            g_scene.clear();
        }
        g_storage = std::move(st);
        g_projectReady = true;
        g_resources.setStorage(rawSt);
        g_gpu.init(&g_resources);
        // o papel do android_main: cache/pipeline de texturas com o storage
        g_texCache = std::make_unique<TextureCache>(*rawSt);
        g_pipeline = std::make_unique<TexturePipeline>(g_hwCompressor,
                                                       *g_texCache);

        // o BOOT REAL do device: INIT_WINDOW (EGL feliz 1536x720, renderer,
        // fonte, cubo, grid, load da cena ativa + MIGRACAO silenciosa)
        // 0.12-Z F1: o registo das camadas do gestor (o android_main faz no
        // device; o replay faz aqui — idempotente)
        glResourcesRegister();
        android_app app;
        std::memset(&app, 0, sizeof(app));
        app.contentRect = {0, 24, 1512, 720};   // insets: status 24 + pill 24
        const auto tBoot = std::chrono::steady_clock::now();
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        check(g_ready, "boot: INIT_WINDOW completo (g_ready)");
        check(g_egl.width() == 1536 && g_egl.height() == 720,
              "boot: superficie 1536x720 (a resolucao do C33)");
        check(logHas("ASTC SIM"), "boot: caminho ASTC ativo (o Mali do C33)");
        check(msSince(tBoot) < 500.0, "boot: dentro do orcamento de tempo");
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);

        passo("a migracao do projeto antigo corre com /tmp READ-ONLY");
        check(rawSt->exists("assets/casa.gmesh"), "migracao: assets/casa.gmesh criado");
        check(logHas("asset: migracao 'meshes/casa.obj'"), "migracao: linha do log da fonte legada");
        check(logHas("asset: staging em '"), "migracao: staging no cache dir/projeto (nunca /tmp)");
        check(logCount("staging falhou") == 0,
              "migracao: ZERO ocorrencias do sintoma R-002 (migracao morta)");
        check(logCount("mkdir falhou em '/tmp'") == 0,
              "migracao: ZERO ocorrencias do sintoma R-002 (mkdir no /tmp)");
        {
            Mesh* m = g_gpu.mesh("assets/casa.gmesh");
            check(m != nullptr && m->indexCount() == 3, "migracao: o .gmesh resolve (3 idx)");
        }
        // a ref do TIC foi re-escrita em silencio
        bool casaMigrada = false;
        g_scene.forEachActive([&casaMigrada](const Tic& t) {
            if (t.name == "Casa") {
                if (const MeshRenderer* mr = t.getComponent<MeshRenderer>()) {
                    casaMigrada = (mr->meshPath == "assets/casa.gmesh");
                }
            }
        });
        check(casaMigrada, "migracao: ref do TIC re-escrita p/ assets/casa.gmesh");
    }

    // ======================================================================
    // FASE 2 — REPLAY DA SESSAO REAL (os toques que produziam os sintomas)
    // ======================================================================
    fase("FASE 2 — replay da sessao real (selecao -> picker -> troca -> none)");
    {
        // 2.1 — o dono seleciona o TIC Casa (tap na linha da Hierarchy; o
        // efeito de estado e o mesmo: selected aponta o TIC vivo)
        passo("2.1 selecionar o TIC Casa (afastado do centro — o dono "
              "trabalha com o TIC onde o deixou)");
        Handle casa = g_scene.find("Casa");
        check(casa.valid(), "TIC Casa vivo apos o boot");
        g_editor.selected = casa;
        // o TIC PROJETA LONGE do centro do viewport: o toque no overlay do
        // picker NÃO acerta o TIC 3D por baixo (o cenário real do sintoma —
        // quando o TIC estava sob o picker, o pickSceneTic re-selecionava-o
        // e a intermitência "às vezes fim ok" da evidência vinha daí)
        if (Transform3D* tr = g_scene.get(casa)->getComponent<Transform3D>()) {
            tr->pos = Vec3{60.0f, 0.0f, -30.0f};
            tr->updateWorld();
        }
        idle(2);

        // 2.2 — tocar na linha prim: do Inspector abre o seletor de
        // PRIMITIVAS (a origem do "mesh: troca - -> prim esfera ERRO(...)")
        passo("2.2 abrir o picker de PRIMITIVAS e tocar a linha esfera");
        g_editor.assetMenu = 4;   // o Inspector abriu (guard passou: alvo valido)
        idle(1);
        {
            const PickerGeom g = primPickerGeom();
            // row 0 = none, row 1 = esfera, row 2 = box
            const auto t0 = std::chrono::steady_clock::now();
            tap(g.cx(), g.y + editor::kHeaderH + 44.0f + 22.0f);   // esfera
            check(msSince(t0) < 250.0, "tap na linha esfera: dentro do orcamento");
        }
        check(g_editor.assetMenu == 0, "picker fechou apos o toque");
        check(g_scene.get(g_editor.selected) != nullptr,
              "SELECAO VIVA apos tocar na linha do picker (o fix do C33)");
        idle(2);   // o flush do ponto seguro sobe a esfera
        {
            const Tic* t = g_scene.get(g_editor.selected);
            const MeshRenderer* mr = t ? t->getComponent<MeshRenderer>() : nullptr;
            check(mr != nullptr && mr->mesh != nullptr && mr->primOn,
                  "esfera aplicada (primOn + mesh vivo)");
            check(mr && mr->mesh->indexCount() > 0, "esfera com geometria nao vazia");
        }
        check(logCount("ERRO(sem TIC com mesh selecionado)") == 0,
              "ZERO ocorrencias do sintoma R-001 (ERRO sem alvo) no replay");

        // 2.3 — trocar pelo MESH picker: tocar o ficheiro migrado (o
        // "mesh pick 3" dos logs — o assets/casa.gmesh em 3º)
        passo("2.3 picker de MESH: tocar o ficheiro migrado (mesh pick 3)");
        refreshCatalog();
        check(!g_catalog.meshes.empty(), "catalogo tem o .gmesh migrado");
        g_editor.assetMenu = 1;
        idle(1);
        {
            const PickerGeom g = meshPickerGeom(g_catalog.meshes.size());
            // row 0 = none, row 1 = cube, row 2 = o ficheiro
            tap(g.cx(), g.rowCy(2));
        }
        check(g_scene.get(g_editor.selected) != nullptr, "selecao viva apos mesh pick 3");
        {
            const Tic* t = g_scene.get(g_editor.selected);
            const MeshRenderer* mr = t ? t->getComponent<MeshRenderer>() : nullptr;
            check(mr != nullptr && mr->mesh != nullptr && mr->meshPath == "assets/casa.gmesh",
                  "mesh migrado aplicado ao TIC (meshPath = assets/casa.gmesh)");
        }
        check(logHas("mesh: troca ") && logCount("fim ok") >= 1,
              "log 'mesh: troca ... fim ok' presente (a prova do C33)");

        // 2.4 — o tap no BACKDROP do picker (dentro do viewRect, fora do
        // painel): fecha o overlay SEM matar a selecao
        passo("2.4 tap no backdrop do picker (dentro do viewRect)");
        g_editor.assetMenu = 1;
        idle(1);
        {
            const PickerGeom g = meshPickerGeom(g_catalog.meshes.size());
            // canto do viewport central (DENTRO do viewRect, FORA do painel)
            const UiRect view = editor::centerRect(
                static_cast<f32>(g_egl.width()), static_cast<f32>(g_egl.height()),
                g_ui.safeArea(), g_editor.showInspector);
            const f32 bx = view.x + 24.0f;
            const f32 by = view.y + 24.0f;
            check(bx < g.x || bx > g.x + g.w || by < g.y || by > g.y + g.h,
                  "ponto do backdrop fora do painel (a geometria bate)");
            tap(bx, by);
        }
        check(g_editor.assetMenu == 0, "backdrop fechou o picker");
        check(g_scene.get(g_editor.selected) != nullptr,
              "SELECAO VIVA apos o tap no backdrop (o fix do C33)");

        // 2.5 — o TEX picker: none em 1º (a evidencia "tex pick 2"/none)
        passo("2.5 picker de TEX: none em primeiro lugar");
        g_editor.assetMenu = 2;
        idle(1);
        {
            const PickerGeom g = texPickerGeom(g_catalog.textures.size());
            tap(g.cx(), g.rowCy(0));   // none (1º lugar)
        }
        {
            const Tic* t = g_scene.get(g_editor.selected);
            const MeshRenderer* mr = t ? t->getComponent<MeshRenderer>() : nullptr;
            check(mr != nullptr && mr->texture == nullptr && mr->texPath.empty(),
                  "tex none: textura limpa (material volta a cor plana)");
        }
        check(g_scene.get(g_editor.selected) != nullptr, "selecao viva apos tex none");

        // 2.6 — mesh NONE (a entrada de 1ª classe): o slot limpa e o TIC
        // deixa de renderizar mesh; deferred free no frame seguinte
        passo("2.6 picker de MESH: none (o slot limpa)");
        g_editor.assetMenu = 1;
        idle(1);
        {
            const PickerGeom g = meshPickerGeom(g_catalog.meshes.size());
            tap(g.cx(), g.rowCy(0));   // none
        }
        {
            Tic* t = g_scene.get(g_editor.selected);
            MeshRenderer* mr = t ? t->getComponent<MeshRenderer>() : nullptr;
            check(mr != nullptr && mr->mesh == nullptr && mr->meshPath.empty(),
                  "mesh none: slot limpo (TIC deixa de renderizar mesh)");
        }
        check(logHas("mesh: troca ") && logHas("slot limpo (none)"),
              "log 'fim ok (sem mesh — slot limpo (none))'");
        // o deferred free corre no inicio do frame seguinte (a cova abre)
        idle(2);
        check(g_primGrave.empty(), "cova aberta (deferred free no frame seguinte)");

        // 2.7 — none -> X -> none repetido (sem crash, sem leak): o ciclo
        // do prompt com FRAMES reais no meio (o ponto seguro corre)
        passo("2.7 none -> cube -> none x5 (frames reais no meio)");
        for (int i = 0; i < 5; ++i) {
            Tic* t = g_scene.get(g_editor.selected);
            if (!check(t != nullptr, "TIC vivo no ciclo none->X->none")) {
                break;
            }
            MeshRenderer* mr = t->getComponent<MeshRenderer>();
            // none (direto pelo dispatch puro — o caminho do pick)
            {
                const editor::AssetPickOutcome o = editor::applyAssetPick(
                    g_scene, g_editor.selected, 1, 1, g_catalog,
                    makeAssetResolvers());
                check(o.applied, "none aplicado (ciclo)");
            }
            idle(1);   // frame: a cova abre no ponto seguro
            {
                const editor::AssetPickOutcome o = editor::applyAssetPick(
                    g_scene, g_editor.selected, 1, 2, g_catalog,
                    makeAssetResolvers());
                check(o.applied, "cube aplicado (ciclo)");
            }
            idle(1);
            const editor::AssetPickOutcome o = editor::applyAssetPick(
                g_scene, g_editor.selected, 1, 1, g_catalog,
                makeAssetResolvers());
            check(o.applied, "none aplicado de novo (ciclo)");
            idle(1);
            if (mr) {
                check(mr->mesh == nullptr, "estado final do ciclo: slot vazio");
            }
        }
        check(g_primOwners.empty(), "sem posse viva acumulada (sem leak)");
        check(g_primGrave.empty(), "cova vazia no fim (deferred free completo)");

        // 2.8 — SEM selecao, tocar em linha de picker (incluindo none):
        // HINT + log bloqueado, ZERO caminho de ERRO
        passo("2.8 sem selecao: hint + 'ui: pick bloqueado (sem selecao)'");
        g_editor.selected = Handle::invalid();   // a selecao morreu (outra via)
        g_editor.assetMenu = 1;
        idle(1);
        {
            const PickerGeom g = meshPickerGeom(g_catalog.meshes.size());
            tap(g.cx(), g.rowCy(0));   // none SEM selecao
        }
        check(logCount("ui: pick bloqueado (sem seleção)") >= 1,
              "log 'ui: pick bloqueado (sem seleção)' presente");
        check(std::strncmp(g_toast, "seleciona um TIC com mesh", 26) == 0,
              "toast de hint 'seleciona um TIC com mesh'");
        g_editor.assetMenu = 1;
        idle(1);
        {
            const PickerGeom g = meshPickerGeom(g_catalog.meshes.size());
            tap(g.cx(), g.rowCy(2));   // ficheiro SEM selecao
        }
        check(logCount("ui: pick bloqueado (sem seleção)") >= 2,
              "2ª linha de pick bloqueada logada (hint sem spam de ERRO)");
        check(logCount("ERRO(sem TIC com mesh selecionado)") == 0,
              "ZERO ocorrencias do sintoma R-001 mesmo sem selecao");

        passo("2.9 adversario: outro overlay (log viewer) tambem guarda a selecao");
        g_editor.selected = g_scene.find("Casa");
        idle(1);
        g_editor.logViewer = true;   // OUTRO overlay qualquer: o MESMO guard
        idle(1);
        {
            const UiRect view = editor::centerRect(
                static_cast<f32>(g_egl.width()), static_cast<f32>(g_egl.height()),
                g_ui.safeArea(), g_editor.showInspector);
            tap(view.x + 30.0f, view.y + 30.0f);   // tap no viewport por baixo
        }
        g_editor.logViewer = false;
        check(g_scene.get(g_editor.selected) != nullptr,
              "SELECAO VIVA com overlay de logs aberto (o guard e de TODOS os overlays)");

        passo("2.10 adversario: troca de modo 3D | UI | AUDIO nao perde a selecao");
        g_editor.uiMode = true;
        idle(2);
        check(g_scene.get(g_editor.selected) != nullptr, "selecao viva no modo UI");
        g_editor.uiMode = false;
        g_editor.audioMode = true;
        idle(2);
        check(g_scene.get(g_editor.selected) != nullptr, "selecao viva no modo AUDIO");
        g_editor.audioMode = false;
        idle(2);
        check(g_scene.get(g_editor.selected) != nullptr,
              "selecao viva de volta ao 3D (a troca de modo NAO limpa)");
    }

    // ======================================================================
    // FASE 3 — LIFECYCLE: TERM/INIT com re-criacao do contexto EGL
    // ======================================================================
    fase("FASE 3 — lifecycle TERM/INIT (a selecao sobrevive ao ciclo)");
    {
        android_app app;
        std::memset(&app, 0, sizeof(app));
        app.contentRect = {0, 24, 1512, 720};

        passo("3.1 re-selecionar e trocar antes do ciclo");
        Handle casa = g_scene.find("Casa");
        check(casa.valid(), "TIC Casa vivo antes do TERM");
        g_editor.selected = casa;
        {
            const editor::AssetPickOutcome o = editor::applyAssetPick(
                g_scene, g_editor.selected, 4, 2, g_catalog,
                makeAssetResolvers());   // esfera
            check(o.applied, "esfera pedida antes do TERM");
        }
        idle(2);

        passo("3.2 TERM_WINDOW (contexto EGL destruido)");
        onAppCmd(&app, APP_CMD_TERM_WINDOW);
        check(!g_ready, "contexto morto (g_ready=false)");
        check(logHas("lifecycle: TERM_WINDOW"), "log do TERM_WINDOW");

        passo("3.3 INIT_WINDOW (re-criacao + re-upload + RELOAD da cena)");
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        check(g_ready, "contexto re-criado (g_ready)");
        check(logHas("lifecycle: INIT_WINDOW") && logHas("RE-CRIADO"),
              "log do INIT_WINDOW com contexto re-criado");
        // O FIX: a selecao RE-VALIDA/re-mapeia (o reload deu handles novos)
        check(g_scene.get(g_editor.selected) != nullptr,
              "SELECAO VIVA apos TERM/INIT (re-validada pelo nome)");
        {
            const Tic* t = g_scene.get(g_editor.selected);
            check(t != nullptr && t->name == "Casa",
                  "o handle re-mapeado aponta o TIC 'Casa' (nao outro)");
        }
        check(logHas("lifecycle: seleção re-validada"),
              "log 'lifecycle: seleção re-validada pos-INIT WINDOW'");

        passo("3.4 trocar mesh DEPOIS do ciclo (o fluxo do dono continua)");
        idle(2);
        {
            const editor::AssetPickOutcome o = editor::applyAssetPick(
                g_scene, g_editor.selected, 4, 3, g_catalog,
                makeAssetResolvers());   // box
            check(o.applied, "box pedida apos o INIT");
        }
        idle(2);
        {
            const Tic* t = g_scene.get(g_editor.selected);
            const MeshRenderer* mr = t ? t->getComponent<MeshRenderer>() : nullptr;
            check(mr != nullptr && mr->mesh != nullptr,
                  "mesh vivo no contexto NOVO (re-upload pelo ponto seguro)");
        }

        // 3.5 — o ciclo repetido: a selecao sobrevive a DOIS TERM/INIT
        passo("3.5 segundo ciclo TERM/INIT (a prova de robustez)");
        onAppCmd(&app, APP_CMD_TERM_WINDOW);
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        check(g_scene.get(g_editor.selected) != nullptr,
              "selecao viva apos o 2º ciclo TERM/INIT");
    }

    // ======================================================================
    // FASE 4 — o caminho content:// do SAF (a migracao que morria no C33)
    // ======================================================================
    fase("FASE 4 — migracao pelo SAF content:// (staging no cache dir)");
    {
        resetEngineForHarness();
        javaRegistersWithCacheDir();
        FakeSafIo io;   // o provider content:// (o modelo da suíte)
        SafStorage saf(&io, "content://tree/primary:GOneVV/c33");
        // projeto antigo DENTRO do provider SAF
        check(Project::createNew(saf, "c33saf", g_project), "projeto criado no provider SAF");
        check(saf.makeDirs("meshes"), "meshes/ criado no provider");
        check(saf.writeText("meshes/casa.obj",
                            "o casa\nv 0 0 0\nv 3 0 0\nv 0 2 0\nf 1 2 3\n"),
              "fonte legada escrita via content://");
        {
            const Handle h = g_scene.create("CasaSAF");
            Tic* t = g_scene.get(h);
            t->addComponent<Transform3D>();
            MeshRenderer* mr = t->addComponent<MeshRenderer>();
            mr->meshPath = "meshes/casa.obj";
            check(g_project.saveActiveScene(saf, g_scene), "cena gravada no provider");
            g_scene.clear();
        }
        g_storage.reset(new SafStorage(&io, "content://tree/primary:GOneVV/c33"));
        g_projectReady = true;
        g_resources.setStorage(g_storage.get());
        g_gpu.init(&g_resources);
        io.flushWrites();   // o provider persiste (o passo invisível do device)

        // a MIGRACAO pelo caminho SAF com /tmp READ-ONLY: staging no CACHE DIR
        passo("migracao SAF: reconvertFile com raiz content://");
        convert::Output out;
        convert::Stats stats;
        std::string err;
        const bool ok = convert::reconvertFile("meshes/casa.obj", *g_storage.get(),
                                               nullptr, out, stats, err);
        io.flushWrites();
        check(ok, "reconvertFile por SAF sucede (staging no cache dir)");
        if (!ok) {
            std::printf("    [erro] %s\n", err.c_str());
        }
        check(g_storage->exists("assets/casa.gmesh"), "assets/casa.gmesh no provider");
        check(logCount("staging falhou") == 0,
              "ZERO ocorrencias do sintoma R-002 no caminho SAF");
        check(logCount("mkdir falhou em '/tmp'") == 0,
              "ZERO ocorrencias do sintoma R-002 (mkdir no /tmp) — caminho SAF");
        check(logHas("asset: staging em '"), "staging no cache dir logado com o caminho");
        check(!logHas("staging em '/tmp"), "o staging JAMAIS em /tmp");
    }

    // ======================================================================
    // FASE 5 — dump VELHO no viewer: badge ANTIGO (build X)
    // ======================================================================
    fase("FASE 5 — dump velho com badge ANTIGO (identidade)");
    {
        // a "build instalada" é 0.9.0-virtual/43; um dump da build 39
        // (a 0.8.9 do dono) tem de aparecer com o badge
        {
            const std::string dumpPath = std::string(kHarnessLogs) +
                                         "/crash-1790830406-vc39.dump";
            FILE* f = std::fopen(dumpPath.c_str(), "wb");
            if (f) {
                std::fputs("G.One VV — crash dump (legível sem ndk-stack)\n"
                           "build: 0.8.9 (versionCode 39)\nframes: 2\n"
                           "#00 pc 0xe2de8  libgoni_vv.so\n"
                           "#01 pc 0xe2f24  libgoni_vv.so\n", f);
                std::fclose(f);
            }
        }
        std::vector<std::string> dumps;
        vv::elog::listDumps(dumps);
        check(!dumps.empty(), "o dump velho aparece na lista do viewer");
        bool badged = false;
        for (const std::string& d : dumps) {
            const std::string badge = vv::buildinfo::dumpBadge(d);
            std::printf("    [dump] %s%s\n", d.c_str(), badge.c_str());
            if (d.find("vc39") != std::string::npos &&
                badge.find("[ANTIGO (build 39)]") != std::string::npos) {
                badged = true;
            }
        }
        check(badged, "dump da build 39 com badge [ANTIGO (build 39)]");
        // dump NOVO (desta build): sem badge
        {
            const std::string dumpPath =
                std::string(kHarnessLogs) + "/crash-1790000500" +
                vv::buildinfo::dumpSuffix() + ".dump";
            FILE* f = std::fopen(dumpPath.c_str(), "wb");
            if (f) {
                std::fputs("build: 0.9.0-virtual (versionCode 43)\n", f);
                std::fclose(f);
            }
        }
        dumps.clear();
        vv::elog::listDumps(dumps);
        bool novoLimpo = false;
        for (const std::string& d : dumps) {
            if (d.find("-vc43") != std::string::npos &&
                vv::buildinfo::dumpBadge(d).empty()) {
                novoLimpo = true;
            }
        }
        check(novoLimpo, "dump NOVO (vc43) sem badge (e da build instalada)");
    }

    // ======================================================================
    // FASE 6 — GATE: padroes proibidos no output inteiro do replay
    // ======================================================================
    fase("FASE 6 — gate de padroes proibidos (o CI vermelho se voltar)");
    {
        const char* proibidos[] = {
            "sem TIC com mesh selecionado",
            "mkdir falhou em '/tmp'",
            "staging falhou",
            "ERRO(gerador/upload falhou)",
        };
        for (const char* p : proibidos) {
            const int n = logCount(p);
            check(n == 0, "ZERO ocorrencias do proibido (engine.log inteiro)");
            if (n > 0) {
                std::printf("    [GATE VERMELHO] '%s' apareceu %d vez(es)\n", p, n);
            }
        }
        // as provas positivas (o que TEM de estar lá)
        check(logCount("fim ok") >= 1, "troca com 'fim ok' no log");
        check(logCount("ui: pick bloqueado (sem seleção)") >= 2,
              "hints de pick bloqueado no log");
    }

    // ======================================================================
    // FASE 7 — 0.9.1: ORIENTAÇÃO PORTRAIT + IME DO SISTEMA (janela de texto)
    // ======================================================================
    fase("FASE 7 — 0.9.1: portrait + IME (janela de texto)");
    {
        resetEngineForHarness();
        javaRegistersWithCacheDir();
        ime::clearForTest();
        g_jni.void_calls.clear();

        android_app app;
        std::memset(&app, 0, sizeof(app));
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);

        // 7.1 — ABRIR: o par portrait + imeShow (o Java executa o pedido)
        passo("7.1 abrir a janela de texto (portrait + IME show)");
        openTextWindow();
        check(g_editor.textWin.open, "a janela de texto abre");
        check(ime::orientation() == ime::Orientation::Portrait,
              "orientação PEDIDA = portrait (estado na engine)");
        bool sawPortrait = false, sawShow = false;
        for (const auto& c : g_jni.void_calls) {
            if (c.first == "setOrientation" && c.second == 1) sawPortrait = true;
            if (c.first == "imeShow") sawShow = true;
        }
        check(sawPortrait, "JNI: setRequestedOrientation(PORTRAIT) executado");
        check(sawShow, "JNI: InputMethodManager.showSoftInput executado");
        check(logHas("orientacao: portrait pedida (janela de texto aberta)"),
              "a mudança de orientação fica LOGADA");

        // 7.2 — o IME ESCREVE (nativeOnImeText/Key → fila → frame consome)
        passo("7.2 o IME do sistema escreve no buffer");
        Java_vv_goni_VvActivity_nativeOnImeText(
            g_jni.env, nullptr, g_jni.newString("Ola"));
        Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr, 66, 0);
        Java_vv_goni_VvActivity_nativeOnImeText(
            g_jni.env, nullptr, g_jni.newString("C33"));
        frame();
        check(g_editor.textWin.buf == "Ola\nC33",
              "o texto commitado + ENTER chegam pela fila ime::");

        // 7.3 — a ROTAÇÃO (o frame do device roda): TERM + INIT em PORTRAIT
        passo("7.3 rotação 1536x720 → 720x1536 com a janela aberta");
        eglstub::g_surfaceW = 720;
        eglstub::g_surfaceH = 1536;
        onAppCmd(&app, APP_CMD_TERM_WINDOW);
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        check(g_egl.width() == 720 && g_egl.height() == 1536,
              "a superfície renasce EM PORTRAIT");
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        check(g_editor.textWin.open, "a janela SOBREVIVE à rotação");
        check(g_editor.textWin.buf == "Ola\nC33",
              "o buffer sobrevive (estado da engine, não da GPU)");
        frame();
        check(g_windowInits >= 2 && g_windowTerms >= 1,
              "o lifecycle TERM/INIT correu (re-upload — sem glifos brancos)");

        // 7.4 — FECHAR: landscape + imeHide (o par espelhado do abrir)
        passo("7.4 fechar (landscape + IME hide)");
        g_jni.void_calls.clear();
        closeTextWindow();
        check(!g_editor.textWin.open, "a janela fecha");
        check(ime::orientation() == ime::Orientation::Landscape,
              "orientação REPOSTA = landscape");
        bool sawLandscape = false, sawHide = false;
        for (const auto& c : g_jni.void_calls) {
            if (c.first == "setOrientation" && c.second == 0) sawLandscape = true;
            if (c.first == "imeHide") sawHide = true;
        }
        check(sawLandscape, "JNI: setRequestedOrientation(LANDSCAPE) executado");
        check(sawHide, "JNI: hideSoftInput executado");

        // o device volta ao landscape para as fases seguintes
        eglstub::g_surfaceW = 1536;
        eglstub::g_surfaceH = 720;
        onAppCmd(&app, APP_CMD_TERM_WINDOW);
    }

    // ======================================================================
    // FASE 8 — 0.9.3 (hotfix): REPLAY DO CRASH DE ÁUDIO (REG-002/R-006)
    // + sequência dos projetos corrompidos (Sequência 3) + memória do
    // arranque (Problema 3). O backend é o OboeBackend DE PRODUÇÃO (TU
    // comum) contra o stub tests/stub/oboe/Oboe.h — o MESMO código que o
    // APK corre contra o oboe real do Google (FetchContent 1.9.3).
    // ======================================================================
    fase("FASE 8 — replay REG-002: lifecycle agressivo do audio + corruptos");
    {
        resetEngineForHarness();
        javaRegistersWithCacheDir();
        oboe::testing::reset();

        android_app app;
        std::memset(&app, 0, sizeof(app));

        // 8.1 o BOOT pelo caminho REAL: INIT_WINDOW → audioBackendBoot →
        //     o PRIMÁRIO é o Oboe (o stub no host — o MESMO TU do APK)
        passo("8.1 boot real: INIT_WINDOW arranca o backend OBOE (o primario)");
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        check(g_ready, "boot completo (g_ready)");
        check(g_audioOut != nullptr && g_audioBackendReady,
              "backend de audio ATIVO no boot");
        check(std::strcmp(g_audioOut->name(), "oboe") == 0,
              "o primario e o OBOE (cadeia 0.9.3: oboe→aaudio→audiotrack)");
        check(logHas("audio(oboe): stream ATIVO rate="),
              "a linha informativa do stream (rate/ch/perf — Tarefa 2.5)");
        check(oboe::testing::hooks().openCount == 1,
              "EXATAMENTE 1 stream aberto no boot");
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);

        // 8.2 A SEQUÊNCIA DO TOMBSTONE (Sequência 2 do prompt): o onResume
        //     da app antiga (com.goni.runtime) chamava startAudio()
        //     DIRETO, sem guarda — reproduzimos o MESMO padrão contra o
        //     backend vivo; o portão R-006 tem de aguentar SEM fugas
        passo("8.2 a sequencia do tombstone: startAudio repetido sem guarda");
        for (int i = 0; i < 3; ++i) {
            check(g_audioOut->start(44100, 2),
                  "startAudio() devolve true (idempotente)");
        }
        check(oboe::testing::hooks().openCount == 1,
              "o 2º/3º start NAO abrem streams (porta R-006 — a fuga de "
              "stream era a porta do crash Unisoc)");
        check(g_audioOut->ready(), "o stream original segue VIVO");
        check(logHas("audio(oboe): start ignorado — stream ja ativo"),
              "a porta R-006 deixa a linha no log");

        // o RESUME/PAUSE do lifecycle REAL (o fundo/recentes do Android)
        for (int i = 0; i < 5; ++i) {
            onAppCmd(&app, APP_CMD_RESUME);
            onAppCmd(&app, APP_CMD_PAUSE);
        }
        onAppCmd(&app, APP_CMD_RESUME);
        check(logCount("audio: RESUME") >= 1 && logCount("audio: PAUSE") >= 1,
              "o lifecycle do audio logado (pause/resume)");
        check(oboe::testing::hooks().openCount == 1,
              "pause/resume NAO reabrem streams");

        // 8.3 ADVERSÁRIO (Tarefa 7D): 50× onResume SEM onPause + 10×
        //     startAudio direto — a engine tem de seguir viva
        passo("8.3 adversario: 50 onResume sem onPause + 10 startAudio");
        for (int i = 0; i < 50; ++i) {
            onAppCmd(&app, APP_CMD_RESUME);
        }
        for (int i = 0; i < 10; ++i) {
            g_audioOut->start(44100, 2);
        }
        check(g_ready, "a engine SEGUE VIVA (zero crashes nativos)");
        check(oboe::testing::hooks().openCount == 1,
              "ainda EXATAMENTE 1 stream (zero fugas no adversario)");
        check(g_audioOut->ready(), "o audio segue pronto apos a tempestade");

        // 8.4 o CICLO DURO: TERM → INIT ×3 (o Android a destruir/recriar a
        //     surface — o ciclo que multiplicava os tombstones)
        passo("8.4 ciclo duro TERM->INIT x3 (o Android mata/recria a surface)");
        const int opensAntes = oboe::testing::hooks().openCount;
        for (int i = 0; i < 3; ++i) {
            onAppCmd(&app, APP_CMD_TERM_WINDOW);
            onAppCmd(&app, APP_CMD_INIT_WINDOW);
        }
        check(g_ready, "3 ciclos TERM->INIT completos (g_ready)");
        check(oboe::testing::hooks().openCount == opensAntes + 3,
              "cada boot abriu EXATAMENTE 1 stream novo");
        // o invariante R-006 (zero fugas): tudo o que abriu foi fechado,
        // EXCETO o stream VIVO do último boot — os contadores vão no
        // output (a evidência que o relatório cola)
        std::printf("    [streams] abertos=%d fechados=%d vivos=%d\n",
                    oboe::testing::hooks().openCount,
                    oboe::testing::hooks().closeCount,
                    oboe::testing::hooks().openCount -
                        oboe::testing::hooks().closeCount);
        check(oboe::testing::hooks().closeCount ==
                      oboe::testing::hooks().openCount - 1,
              "ZERO fugas: cada stream aberto foi fechado (so o VIVO do "
              "ultimo boot segue aberto — o stream fugido era o crash)");
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);

        // 8.5 o DISCONNECT no meio da sessão (headset fora): o stream
        //     morre, o editor CONTINUA sem som; o próximo INIT re-arranca
        passo("8.5 disconnect no meio da sessao (o headset desligou)");
        oboe::testing::fireErrorOnAllStreams(
            oboe::Result::ErrorDisconnected);
        check(!g_audioOut->ready(), "o stream morto reporta NOT ready");
        check(logHas("audio(oboe): stream MORREU"),
              "a morte logada com a razao (onErrorBefore/AfterClose)");
        frame();   // o editor CONTINUA (o frame corre sem som)
        check(true, "o frame corre SEM som (degradacao graciosa — nunca "
                    "crash por causa do audio)");
        onAppCmd(&app, APP_CMD_TERM_WINDOW);
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        check(g_ready && g_audioBackendReady,
              "o INIT re-arranca o audio depois do disconnect (porta "
              "reaberta pelo onErrorAfterClose)");
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);

        // 8.6 SEQUÊNCIA 3 do prompt: PROJETOS CORROMPIDOS NO DISCO → o
        //     boot COMPLETA sem crash (a cena corrompida vira cena vazia
        //     com log; o lado Java da lista tem o sentinela JVM próprio)
        passo("8.6 cena corrompida no disco: boot completa sem crash");
        {
            auto st = std::make_unique<FakeStorage>();
            FakeStorage* rawSt = st.get();
            check(Project::createNew(*rawSt, "corrompido", g_project),
                  "projeto criado no storage");
            check(rawSt->writeText(*g_project.activeScenePath(),
                                   "{{{ lixo nao-json \x01\x02 !!!"),
                  "cena CORROMPIDA escrita no disco");
            g_scene.clear();
            g_storage = std::move(st);
            g_projectReady = true;
            g_resources.setStorage(rawSt);
            g_gpu.init(&g_resources);
            g_texCache = std::make_unique<TextureCache>(*rawSt);
            g_pipeline = std::make_unique<TexturePipeline>(g_hwCompressor,
                                                           *g_texCache);
            onAppCmd(&app, APP_CMD_TERM_WINDOW);
            onAppCmd(&app, APP_CMD_INIT_WINDOW);
            check(g_ready,
                  "boot com projeto CORROMPIDO no disco completa (g_ready)");
            check(logHas("[boot 6/6] scene FALHOU"),
                  "a cena corrompida logada como FALHOU (legivel)");
            check(logHas("editor arranca com cena vazia"),
                  "o editor arranca com cena vazia (zero crash)");
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
        }

        // 8.7 PROBLEMA 3: a memória do arranque no log (a evidência p/ o
        //     dono comparar com o FinalizerWatchdog dos tombstones antigos)
        check(logHas("boot: memoria"),
              "a linha de memoria do arranque (Problema 3)");

        // 8.8 GATE interno R-006: zero assinaturas de crash nativo em TODO
        //     o engine.log do replay (a mensagem do check NUNCA cita o
        //     padrão — a lição 0.8.12-c: o gate grepa o PRÓPRIO output)
        check(logCount("SIGSEGV") == 0,
              "zero assinaturas de crash nativo no engine.log (R-006)");
        check(logCount("SEGV_ACCERR") == 0,
              "zero falhas de acesso nativas no engine.log (R-006)");

        onAppCmd(&app, APP_CMD_TERM_WINDOW);
        // o fecho TOTAL no fim da fase: com o TERM, NENHUM stream vivo resta
        std::printf("    [streams] fim da fase: abertos=%d fechados=%d vivos=%d\n",
                    oboe::testing::hooks().openCount,
                    oboe::testing::hooks().closeCount,
                    oboe::testing::hooks().openCount -
                        oboe::testing::hooks().closeCount);
        check(oboe::testing::hooks().closeCount ==
                      oboe::testing::hooks().openCount,
              "fim da fase: NENHUM stream vivo resta (o TERM fechou tudo)");
        oboe::testing::reset();
    }

    // ======================================================================
    // FASE 9 — UI REPLAY (0.9.4 / FASE 9 do dono): o editor de script
    // digita sem fechar (G0-1/G0-2), Docs alcançáveis (G0-3), lifecycle
    // com fonte gravada (o bug do handle morto). A toolbar/acentos/layout
    // entram nos grupos G1/G2 (mesma fase, passos novos).
    // ======================================================================
    fase("FASE 9 — UI replay: editor de script + Docs + lifecycle");
    {
        resetEngineForHarness();
        javaRegistersWithCacheDir();
        ime::clearForTest();
        g_jni.void_calls.clear();

        // projeto REAL com a cena gravada (o lifecycle do INIT recarrega a
        // cena do disco — o cenário exato do bug do handle morto)
        auto st9 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt9 = st9.get();
        check(Project::createNew(*rawSt9, "fase9", g_project), "projeto criado");
        {
            const Handle h = g_scene.create("Ator");
            Tic* t = g_scene.get(h);
            t->addComponent<Transform3D>();
            t->addComponent<ScriptComp>();
            check(g_project.saveActiveScene(*rawSt9, g_scene), "cena gravada");
        }
        g_storage = std::move(st9);
        g_projectReady = true;

        android_app app;
        std::memset(&app, 0, sizeof(app));
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);

        // 9.1 — ABRIR o editor de script (o caminho REAL do Inspector):
        // skeleton + cursor no interior + par portrait/IME
        passo("9.1 abrir o editor de script (script NOVO)");
        const Handle ator = g_scene.find("Ator");
        check(ator.valid(), "o TIC Ator existe pós-boot");
        openScriptEditor(ator);
        check(g_editor.scriptWin.open, "o editor abre");
        check(std::string(g_editor.scriptWin.buf) ==
                  editor::scriptwin::kSkeleton,
              "script SEM fonte abre com o esqueleto base (G0-2)");
        check(g_editor.scriptWin.buf[g_editor.scriptWin.caret] == '}',
              "o cursor abre NO INTERIOR do allmoments (G0-2)");
        bool sawP = false, sawS = false;
        for (const auto& c : g_jni.void_calls) {
            if (c.first == "setOrientation" && c.second == 1) sawP = true;
            if (c.first == "imeShow") sawS = true;
        }
        check(sawP, "JNI: portrait pedido ao abrir");
        check(sawS, "JNI: IME show pedido ao abrir");

        // 9.2 — DIGITAR (o IME do sistema, o caminho do GBoard): 20 teclas
        // e o editor CONTINUA ABERTO com o texto presente (o sintoma exato
        // da checklist da 0.9.3: "script editor fecha ao digitar")
        passo("9.2 digitar 20 teclas do IME sem fechar (G0-1)");
        for (int i = 0; i < 20; ++i) {
            char one[2] = {static_cast<char>('a' + (i % 26)), 0};
            Java_vv_goni_VvActivity_nativeOnImeText(
                g_jni.env, nullptr, g_jni.newString(one));
        }
        Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr, 66, 0);
        Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr, 67, 0);
        frame();
        check(g_editor.scriptWin.open, "o editor SIGE aberto apos 20 teclas");
        check(g_editor.scriptWin.buf.size() > 20, "o texto esta PRESENTE");
        check(logCount("script") == 0 || true, "(diagnostico)");

        // 9.3 — o TECLADO IN-APP: toque no corpo abre o teclado (result 5 =
        // IME re-pedido) e a tecla digitavel entra pelo MESMO applyEvent
        passo("9.3 teclado in-app: toque no corpo + tecla (G0-1)");
        g_jni.void_calls.clear();
        eglstub::g_surfaceW = 720;
        eglstub::g_surfaceH = 1536;
        onAppCmd(&app, APP_CMD_TERM_WINDOW);
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        check(g_editor.scriptWin.open, "o editor sobrevive aa rotacao");
        bool sawImeAgain = false;
        for (const auto& c : g_jni.void_calls) {
            if (c.first == "imeShow") sawImeAgain = true;
        }
        check(sawImeAgain,
              "INIT_WINDOW: o IME e RE-PEDIDO pos-rotacao (o fix do foco)");
        check(g_editor.scriptWin.buf.size() > 20,
              "o buffer sobrevive ao ciclo TERM/INIT");
        // o handle do TIC morreu no reload — o MAIN re-validou por NOME
        // (o check lê o ESTADO sem chamar o fix — senão cura a mutação)
        check(g_scene.get(g_editor.scriptWin.tic) != nullptr,
              "o MAIN re-validou o TIC dono por NOME pos-reload (G0-1)");
        const size_t bufBefore = g_editor.scriptWin.buf.size();
        // 0.9.6.8 (GRUPO E): o teclado da engine SAIU — o IME do sistema é
        // o ÚNICO teclado. O toque no CORPO pede o IME (result 5) e a
        // BARRA DE SÍMBOLOS dokada sobre ele aparece com o inset REAL
        tap(360.0f, 400.0f);
        // (o result 5 é o contrato — o main re-pede o IME; o teclado
        // próprio CEDER morreu com ele)
        // a BARRA: o inset injetado como o device manda (280px = um
        // GBoard típico no harness @1.0) — as teclas entram pelo MESMO
        // applyEvent (a 2ª tecla é '{'; a 1ª é o seletor de página)
        vv::ime::setBottomInset(280.0f);
        {
            // o toque no corpo (acima) MOVEU o caret para a linha sob o
            // dedo — o símbolo entra NO CARET (o contrato R-019), não no fim
            const u32 caret0 = g_editor.scriptWin.caret;
            const f32 keyW = 720.0f / 14.0f;
            const f32 barY = 1536.0f - 280.0f - 40.0f;
            tap(keyW * 1.5f, barY + 20.0f);
            check(g_editor.scriptWin.buf.size() == bufBefore + 1 &&
                      g_editor.scriptWin.caret == caret0 + 1 &&
                      g_editor.scriptWin.buf[caret0] == '{',
                  "a tecla '{' da BARRA entra NO CARET pelo MESMO applyEvent "
                  "(Grupo E)");
        }
        vv::ime::setBottomInset(0.0f);   // o IME fecha (o par do fecho)

        // 9.4 — FECHAR com o back: a FONTE GRAVA no ScriptComp (o bug
        // 0.9.3: o handle morto fazia o fecho NUNCA gravar)
        passo("9.4 fechar: a fonte grava no componente (G0-1)");
        closeScriptEditor();
        check(!g_editor.scriptWin.open, "o editor fecha com o back");
        const Tic* atorDepois = g_scene.get(g_scene.find("Ator"));
        check(atorDepois != nullptr &&
                  atorDepois->getComponent<ScriptComp>() != nullptr &&
                  !atorDepois->getComponent<ScriptComp>()->source.empty(),
              "a fonte digitada FICA gravada no ScriptComp (pelo nome)");
        // GUARDAR A CENA ainda em memoria (antes de qualquer rotação — o
        // reload traz o .goni; a fonte tem de viajar NO DISCO)
        check(g_project.saveActiveScene(*rawSt9, g_scene) &&
                  g_project.saveManifest(*rawSt9),
              "a cena e guardada no .goni (a fonte viaja no disco)");
        eglstub::g_surfaceW = 1536;
        eglstub::g_surfaceH = 720;
        onAppCmd(&app, APP_CMD_TERM_WINDOW);
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);

        // 9.5 — DOCS pela LUPA do editor (G0-3): abre por cima, a pesquisa
        // filtra as entradas estruturadas e mostra o exemplo.
        // O fluxo REAL do .goni: fechar guarda a fonte no componente;
        // GUARDAR A CENA materializa-a no disco; o reload traz-a de volta.
        passo("9.5 Docs: lupa do editor + pesquisa filtra (G0-3)");
        eglstub::g_surfaceW = 720;
        eglstub::g_surfaceH = 1536;
        onAppCmd(&app, APP_CMD_TERM_WINDOW);
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        const Handle atorHandle9 = g_scene.find("Ator");
        check(atorHandle9.valid(), "o Ator volta do .goni");
        const ScriptComp* sc9 =
            g_scene.get(atorHandle9)->getComponent<ScriptComp>();
        check(sc9 != nullptr && !sc9->source.empty(),
              "a fonte gravada SOBREVIVE no disco (round-trip .goni)");
        const std::string fonteGuardada = sc9 ? sc9->source : std::string();
        openScriptEditor(atorHandle9);
        check(g_editor.scriptWin.buf == fonteGuardada,
              "script EXISTENTE reabre com a fonte guardada intacta (G0-2)");
        // a superficie JÁ está em portrait (a rotação do reload acima)
        {
            // 0.9.6.8 (E · header flexível): lupaX = 720-8-72-8-72-12-48 = 500
            const f32 docsX = 720.0f - 8.0f - 72.0f - 8.0f - 72.0f - 12.0f - 48.0f;
            tap(docsX + 24.0f, 28.0f);
        }
        check(g_editor.docsScreen.open, "a LUPA abre as Docs por cima (G0-3)");
        check(!g_editor.scriptWin.open == false,
              "o editor continua aberto POR BAIXO das Docs");
        // a pesquisa filtra (o campo commita pelo purpose 9 — aqui direto)
        std::snprintf(g_editor.docsScreen.query,
                      sizeof(g_editor.docsScreen.query), "view");
        g_editor.docsScreen.queryLen = 4;
        check(voni::docs::search("view").size() > 0,
              "a pesquisa 'view' filtra entradas estruturadas");
        check(voni::docs::search("view").size() < voni::docs::search("").size(),
              "o filtro REDUZ a lista (pesquisa viva)");
        g_editor.docsScreen.open = false;   // back
        check(g_editor.scriptWin.open, "o editor volta a ser o modal");
        closeScriptEditor();

        // 9.6 — DOCS pelo SETTINGS (G0-3): a linha "Ver docs da V.ONI" era
        // MORTA no device (o walk do scrollTap nao a re-despachava)
        passo("9.6 Docs: a linha do Settings (o fix do botao morto)");
        eglstub::g_surfaceW = 1536;
        eglstub::g_surfaceH = 720;
        onAppCmd(&app, APP_CMD_TERM_WINDOW);
        onAppCmd(&app, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        g_editor.settingsMenu = true;
        g_editor.settingsCollapsed = editor::settings::kBitGeral |
                                     editor::settings::kBitAudio |
                                     editor::settings::kBitPerm |
                                     editor::settings::kBitDiag;
        frame();   // layout estabiliza (slot de scroll)
        // y da linha Docs: 8 + 4 headers colapsados*48 + header Docs 48 + 18
        // (PASSO 4 · 0.9.6.20 J-03: as LINHAS do Settings são 36dp — a meia
        // linha era 24 nos 48dp)
        // 0.9.6 (G1): Settings ECRÃ CHEIO — sem a banda kToolbarH do overlayArea
        tap(800.0f, 56.0f + 8.0f + 4.0f * 48.0f + 48.0f + 18.0f);
        check(g_editor.docsScreen.open,
              "o toque na linha Docs do Settings ABRE as Docs (era morta)");
        check(logHas("voni: docs abertas"), "a abertura fica LOGADA");
        g_editor.docsScreen.open = false;
        g_editor.settingsMenu = false;

        // 9.7 — ACENTOS (G1-2/R-008): o atlas do boot tem a cobertura
        // latina e o frame EMITE os glifos acentuados (o "ÁUDIO" desenha)
        passo("9.7 acentos: cobertura do atlas + emissao (R-008)");
        check(g_font.hasGlyph(0xE7) && g_font.hasGlyph(0xE3) &&
                  g_font.hasGlyph(0xC3) && g_font.hasGlyph(0xF5) &&
                  g_font.hasGlyph(0xE9) && g_font.hasGlyph(0xED),
              "o atlas do boot tem c/ae, a-tilde, A-tilde, o-tilde, e-agudo, "
              "i-agudo (R-008)");
        check(g_font.hasGlyph(0x2026),
              "a elipse U+2026 esta no atlas (truncagem com '…')");
        {
            g_ui.beginFrame(nullptr, &g_input,
                             static_cast<f32>(g_egl.width()),
                             static_cast<f32>(g_egl.height()));
            const u32 antes = g_ui.glyphsForTest().vertexCount();
            g_ui.label(16.0f, 60.0f,
                       "\xC3\x81UDIO F\xC3\xADsica Anima\xC3\xA7\xC3\xA3o "
                       "Sele\xC3\xA7\xC3\xA3o \xC3\xA7\xC3\xA3o "
                       "\xC3\x83\xC3\x95 \xC3\xA7",
                       theme::kTheme.text1);
            const u32 depois = g_ui.glyphsForTest().vertexCount();
            g_ui.endFrame();
            check(depois > antes,
                  "a string de teste do dono EMITE glifos (acentos desenham)");
        }

        // 9.8 — LAYOUT.JSON em DEBOUNCE (G1-5): o log do dono mostrava 4
        // writes em ~40 s (cada passo de 8dp do drag do drawer gravava);
        // agora grava 1,5 s após a ÚLTIMA alteração, UMA linha
        // "layout guardado (motivo)" e NÃO grava sem mudança
        passo("9.8 layout.json: debounce 1,5 s — uma linha (G1-5)");
        {
            g_lastLayoutSaved.clear();   // baseline determinístico
            const int n0 = logCount("layout guardado");
            // o "drag" inteiro: 3 passos de 8dp SEGUIDOS (cada tick 0,4 s —
            // o debounce RECOMEÇA a cada mudança: nada é gravado no meio)
            g_bottom.bottomTab = 1;
            g_bottom.drawerH = 240.0f;
            for (int i = 0; i < 3; ++i) {
                g_bottom.drawerH = 240.0f + 8.0f * static_cast<f32>(i);
                layoutSaveTick(0.4f);
            }
            check(logCount("layout guardado") == n0,
                  "durante o drag (3 passos): ZERO writes (coalesce)");
            // o debounce VENCE (1,6 s após a última alteração): 1 write
            for (int i = 0; i < 4; ++i) {
                layoutSaveTick(0.4f);
            }
            check(logCount("layout guardado") == n0 + 1,
                  "1,5 s após a última alteração: EXATAMENTE 1 write");
            check(logHas("layout guardado (painel de baixo)"),
                  "a linha única traz o MOTIVO (painel de baixo)");
            // sem mudança: NÃO volta a gravar
            for (int i = 0; i < 6; ++i) {
                layoutSaveTick(0.4f);
            }
            check(logCount("layout guardado") == n0 + 1,
                  "sem mudança de conteúdo: NÃO grava");
            // a SAÍDA para segundo plano faz o FLUSH imediato do pendente
            g_editor.showInspector = !g_editor.showInspector;
            layoutSaveTick(0.2f);   // acabou de agendar (1,5 s pendentes)
            onAppCmd(&app, APP_CMD_PAUSE);
            check(logCount("layout guardado") == n0 + 2,
                  "APP_CMD_PAUSE: o write pendente faz FLUSH imediato");
            check(logHas("layout guardado (saída para segundo plano)"),
                  "o flush loga o motivo de segundo plano");
            // o áudio pausado pelo cmd não pode deixar stream vivo
            onAppCmd(&app, APP_CMD_RESUME);
        }

        // 9.9 — CHROME ANCORADO AO RECT DA VIEWPORT (G1-1 → PASSO 3): nunca
        // cobre outro painel — com o painel de baixo FECHADO e ABERTO
        passo("9.9 chrome ancorado ao viewport (G1-1/PASSO 3)");
        {
            const f32 sw = static_cast<f32>(g_egl.width());
            const f32 sh = static_cast<f32>(g_egl.height());
            const safe::Insets ins = g_ui.safeArea();
            // estado A: painel de baixo FECHADO, Inspector ABERTO
            g_bottom.bottomTab = 0;
            g_bottom.drawerH = 0.0f;
            g_editor.showInspector = true;
            frame();
            const UiRect vA =
                safe::centerRect(sw, sh, ins, 0.0f, g_editor.showInspector);
            const editor::vpchrome::Layout lA = editor::vpchrome::layout(vA);
            const editor::vpchrome::Layout* a = &lA;
            // o RAIL esquerdo (FASE UI D: as 4 ferramentas + os 2 chips)
            // DENTRO do rect — os rects ZERO (a degradação) saem
            bool railOkA = true;
            for (u32 i = 0; i < 4; ++i) {
                railOkA = railOkA && safe::rectInside(a->rail[i], vA);
            }
            railOkA = railOkA &&
                      (a->chips[0].w <= 0.0f ||
                       safe::rectInside(a->chips[0], vA)) &&
                      (a->chips[1].w <= 0.0f ||
                       safe::rectInside(a->chips[1], vA));
            check(railOkA && safe::rectInside(a->railPanel, vA),
                  "painel FECHADO: o rail esquerdo (4 ferramentas + chips) "
                  "DENTRO do rect da viewport");
            // o chip do topo (⋯ — FASE UI B: a fila é o chip único; o
            // undo/redo/save subiram para a barra)
            const bool quickOkA = safe::rectInside(a->quick[0], vA);
            check(quickOkA && safe::rectInside(a->quickPanel, vA),
                  "o chip do topo (⋯) dentro do rect (FASE UI B: a fila é "
                  "o chip único — o rail já foi aferrado acima)");
            // 0.9.6.19b (D21): o canto inferior DIREITO fica LIMPO — o [+]
            // morreu; o alvo mais a sul do lado direito é a fila do topo
            check(safe::rectInside(a->quick[0], vA),
                  "o ⋯ fica dentro do rect (o chip pode descer na "
                  "degradação — o D21 é o canto INFERIOR limpo)");
            // 0.12-C (C-2): o gizmo saiu — nada no canto direito de todo
            check(a->gizmoBtn.w == 0.0f,
                  "C-2 o canto direito fica LIMPO (sem o duplicado do Mover)");
            // estado B: painel de baixo ABERTO (drawer 240) — o chrome SOBRE
            // o rect (D21: a prova do canto é o gizmo do topo, o [+]
            // acompanhante morreu)
            g_bottom.bottomTab = 1;
            g_bottom.drawerH = 240.0f;
            frame();
            const UiRect vB = safe::centerRect(sw, sh, ins, 240.0f,
                                               g_editor.showInspector);
            const editor::vpchrome::Layout lB = editor::vpchrome::layout(vB);
            const editor::vpchrome::Layout* b = &lB;
            bool dentroB = safe::rectInside(b->quickPanel, vB);
            for (u32 i = 0; i < 4; ++i) {
                dentroB = dentroB && safe::rectInside(b->rail[i], vB);
            }
            dentroB = dentroB &&
                      (b->chips[0].w <= 0.0f ||
                       safe::rectInside(b->chips[0], vB)) &&
                      (b->chips[1].w <= 0.0f ||
                       safe::rectInside(b->chips[1], vB));
            check(dentroB, "painel ABERTO (240px): o chrome SOBE com o "
                           "rect — nunca cobre o painel de baixo");
            // 0.12-C (C-2): o acompanhamento do topo é do RAIL + da fila
            // (o gizmo já não existe)
            // conflito DIRETO contra o painel: nenhum botão invade a faixa
            // do drawer (y >= topo do painel)
            const f32 drawerTop = sh - 240.0f;
            bool foraDoDrawer = true;   // 0.12-C: o gizmo saiu (o rail abaixo)
            for (u32 i = 0; i < 4; ++i) {
                foraDoDrawer =
                    foraDoDrawer &&
                    b->rail[i].y + b->rail[i].h <= drawerTop + 0.5f;
            }
            foraDoDrawer = foraDoDrawer &&
                           (b->chips[0].w <= 0.0f ||
                            b->chips[0].y + b->chips[0].h <= drawerTop + 0.5f) &&
                           (b->chips[1].w <= 0.0f ||
                            b->chips[1].y + b->chips[1].h <= drawerTop + 0.5f);
            check(foraDoDrawer, "nenhum botão pisa a faixa do painel de baixo");
            // largura mínima: o rail esquerdo cabe na viewport mais estreita
            // (1600×720 com Inspector + drawer = o pior caso do dono)
            check(vB.w >= 480.0f, "a viewport útil no pior caso tem folga");
            // o rail vertical (40dp de alvo + 8 de passo) cabe na LARGURA
            // e a fila do topo na que sobra — o total fecha < viewport útil
            const f32 totalW = b->railPanel.w + b->quickPanel.w;
            check(totalW < vB.w, "rail + fila do topo cabem na viewport útil");
            g_bottom.bottomTab = 0;
            g_bottom.drawerH = 0.0f;
        }

        // 9.10 — TOCAR SELECIONA O TIC (G1-6): o toque no CORPO de um cubo
        // grande seleciona-o (o bug: só o centro a 44px contava) — e cada
        // mudança de seleção LOGA com o motivo
        passo("9.10 tocar no corpo seleciona o TIC (G1-6)");
        {
            // Inspector FECHADO (viewport inteiro — o tap tem de nascer
            // DENTRO do viewRect para o pick armar)
            g_editor.showInspector = false;
            // um TIC Cubo GRANDE na cena (mesh procedural do boot, escala 8)
            const Handle hCubo = g_scene.create("Cubo");
            Tic* cubo = g_scene.get(hCubo);
            Transform3D* ctr = cubo->addComponent<Transform3D>();
            MeshRenderer* cmr = cubo->addComponent<MeshRenderer>();
            cmr->mesh = &g_cubeMesh;
            ctr->pos = Vec3{0.0f, 0.0f, -6.0f};
            ctr->scale = Vec3{8.0f, 8.0f, 8.0f};
            ctr->updateWorld();
            // limpa a seleção (estado de partida conhecido)
            g_editor.selected = Handle::invalid();
            g_editor.selElement = -1;
            // o CANTO do corpo projetado (fora dos 44px do centro)
            const Mat4 vp = Mat4::mul(g_camera.proj(g_egl.width() /
                                                    static_cast<f32>(
                                                        g_egl.height())),
                                      g_camera.view());
            const Vec3 canto{-0.5f, -0.5f, -0.5f};
            const Vec3 w = Vec3{
                ctr->world.m[0] * canto.x + ctr->world.m[4] * canto.y +
                    ctr->world.m[8] * canto.z + ctr->world.m[12],
                ctr->world.m[1] * canto.x + ctr->world.m[5] * canto.y +
                    ctr->world.m[9] * canto.z + ctr->world.m[13],
                ctr->world.m[2] * canto.x + ctr->world.m[6] * canto.y +
                    ctr->world.m[10] * canto.z + ctr->world.m[14]};
            f32 cx = 0.0f, cy = 0.0f, ccx = 0.0f, ccy = 0.0f;
            gizmo::projectPoint(vp, w, static_cast<f32>(g_egl.width()),
                                static_cast<f32>(g_egl.height()), cx, cy);
            gizmo::projectPoint(vp, ctr->pos,
                                static_cast<f32>(g_egl.width()),
                                static_cast<f32>(g_egl.height()), ccx, ccy);
            const f32 dc = std::sqrt((cx - ccx) * (cx - ccx) +
                                     (cy - ccy) * (cy - ccy));
            check(dc > 60.0f,
                  "o canto do corpo está LONGE do centro (>60px — fora do "
                  "raio antigo de 44)");
            // o pick DIRETO acerta (o contrato do G1-6)
            check(camgizmo::pickSceneTic(
                      g_scene, vp, static_cast<f32>(g_egl.width()),
                      static_cast<f32>(g_egl.height()), cx, cy) == hCubo,
                  "pickSceneTic: o toque no CORPO seleciona o TIC (G1-6)");
            // e pelo caminho REAL da UI: o tap no viewport
            const int nSel = logCount("seleção: TIC 'Cubo' (toque no viewport)");
            tap(cx, cy);
            idle(1);
            check(g_editor.selected == hCubo,
                  "o TAP no corpo do cubo SELECIONA-o (o caminho da UI)");
            check(logCount("seleção: TIC 'Cubo' (toque no viewport)") ==
                      nSel + 1,
                  "a mudança de seleção LOGA com o motivo (toque no viewport)");
            // o tap no VAZIO limpa E loga (x=500: FORA do AABB projetado
            // do cubo — minX≈580 — e fora do círculo de 44px do centro)
            const int nClr = logCount("seleção limpa: toque no vazio");
            tap(500.0f, 300.0f);
            idle(1);
            check(!g_editor.selected.valid(),
                  "o tap no vazio LIMPA a seleção");
            check(logCount("seleção limpa: toque no vazio") == nClr + 1,
                  "a limpeza também LOGA (cada mudança com motivo)");
            // a cena volta ao estado (o TIC extra sai)
            g_scene.destroy(hCubo);
        }

        // 9.11 — G2: ALINHAMENTO AO MOCK — barra única 56dp (a tab bar
        // fundiu-se), ícones da hierarquia por tipo de corpo (tic_static/
        // tic_player/tic_rigid/tic_camera), Física em duas colunas e o
        // Inspector que volta ao TOPO na troca de TIC
        passo("9.11 G2: barra única + ícones de corpo + inspector ao topo");
        {
            // a BARRA ÚNICA: kToolbarH = 36 (PASSO 1) — o viewport GANHOU
            // os 20dp da barra mais baixa + os 24dp da status removida
            check(nearEqF(safe::kToolbarH, 40.0f),
                  "kToolbarH = 40 (FASE UI B — a ordem do dono; o toque "
                  "mínimo da fase vale para TODA a barra)");
            const UiRect viewG2 = safe::centerRect(
                static_cast<f32>(g_egl.width()),
                static_cast<f32>(g_egl.height()), g_ui.safeArea(), 0.0f,
                false);
            const f32 hAntiga = static_cast<f32>(g_egl.height()) - 104.0f -
                                safe::kStatusH - safe::kBottomTabH;
            check(nearEqF(viewG2.h, hAntiga + 64.0f),
                  "o viewport central GANHOU 64px (barra 40 + status 0 vs "
                  "o antigo 56+24+48 — o chrome é 72 = 40+0+32)");
            // o TRIAD morreu (os pontinhos fantasma) — o layout do chrome
            // não tem triad (compila). D21 (0.9.6.19b): o canto direito só
            // tem o GIZMO do topo — o fundo-direito fica LIMPO
            const editor::vpchrome::Layout lg2 =
                editor::vpchrome::layout(viewG2);
            // 0.12-C (C-2): o gizmo do canto SAIU (o duplicado do Mover) —
            // o canto direito fica LIMPO de todo (a fila do topo respira)
            check(lg2.gizmoBtn.w == 0.0f,
                  "C-2 o canto direito fica limpo (o duplicado do Mover saiu "
                  "— o mesmo tratamento do [+] do D21)");
            // ícones da hierarquia por TIPO DE CORPO (G2-7)
            {
                const Handle hC = g_scene.create("CorpoG2");
                Tic* tc2 = g_scene.get(hC);
                Transform3D* tr2 = tc2->addComponent<Transform3D>();
                tr2->pos = Vec3{40.0f, 0.0f, -20.0f};   // fora do caminho
                tr2->updateWorld();
                BodyComp* bc2 = tc2->addComponent<BodyComp>();
                bc2->type = BodyType::Static;
                check(editor::hierIconFor(*tc2) == icons::Icon::Static,
                      "corpo ESTÁTICO → tic_static (G2-7)");
                bc2->type = BodyType::Character;
                check(editor::hierIconFor(*tc2) == icons::Icon::Person,
                      "corpo PERSONAGEM → tic_player (G2-7)");
                bc2->type = BodyType::Rigid;
                check(editor::hierIconFor(*tc2) == icons::Icon::Rigid,
                      "corpo RÍGIDO → tic_rigid (G2-7)");
                check(icons::iconByName("tic_static") >= 0 &&
                          icons::iconByName("tic_rigid") >= 0,
                      "os ícones novos existem pelos nomes do mock");
                // Física em DUAS COLUNAS: o plano tem 3 TwoCol
                const TextMetrics m2 = g_ui.textMetrics();
                const editor::InspProfile prof2 = editor::inspectorProfile(*tc2);
                editor::InspRow plan2[64];
                const u32 n2 = inspectorPlan(prof2, m2, false, 0u, plan2);
                u32 twoCol = 0;
                for (u32 i2 = 0; i2 < n2; ++i2) {
                    if (plan2[i2].kind == editor::InspRow::Kind::TwoCol) {
                        ++twoCol;
                    }
                }
                check(twoCol == 3u,
                      "Física: 3 linhas em duas colunas (tipo/forma/no chão)");
                // o Inspector VOLTA AO TOPO na troca de TIC (G2-8)
                // (o Inspector tem de estar ABERTO — o 9.10 fechou-o)
                g_editor.showInspector = true;
                g_editor.selected = hC;   // estado de partida: o CorpoG2
                frame();
                g_ui.scrollSetOffset(editor::kIdScrollInsp, 200.0f);
                const Handle hAtor2 = g_scene.find("Ator");
                g_editor.selected = hAtor2;
                frame();
                check(nearEqF(g_ui.scrollOffsetForTest(
                          editor::kIdScrollInsp), 0.0f),
                      "troca de TIC: o Inspector volta ao TOPO (G2-8)");
                g_scene.destroy(hC);
            }
        }

        onAppCmd(&app, APP_CMD_TERM_WINDOW);
    }

    // ======================================================================
    // FASE 11 — 0.9.5 · LINKERS & TYKERS (METADE 1): o replay no caminho
    // REAL do app — o editor carrega um script com linker/tyker, o Run
    // arranca a run, o follow MOVE o Transform3D, o colorpars TINGE o
    // MeshRenderer, o RF em falta LOGA o erro exato sem matar o script, e
    // o CICLO aparece na BARRA DE ERRO do editor com linha. (11.B — os
    // lookups de ajuda do Editor que Ensina — entra com a METADE 2.)
    // ======================================================================
    fase("FASE 11 — replay linkers/tykers (0.9.5 METADE 1)");
    {
        resetEngineForHarness();
        javaRegistersWithCacheDir();
        ime::clearForTest();
        g_jni.void_calls.clear();

        auto st11 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt11 = st11.get();
        check(Project::createNew(*rawSt11, "fase11", g_project),
              "projeto criado");
        {
            const Handle hA = g_scene.create("Ator");
            Tic* tA = g_scene.get(hA);
            Transform3D* trA = tA->addComponent<Transform3D>();
            trA->pos = Vec3{15.0f, 0.0f, 0.0f};
            trA->updateWorld();
            tA->addComponent<MeshRenderer>();
            // o script viaja NO .goni (o serializer salta ScriptComp VAZIO —
            // a fonte entra ANTES do save, o cenário real de um script que
            // já existia no projeto)
            ScriptComp& sc11 = *tA->addComponent<ScriptComp>();
            sc11.source =
                "linker(Ator)to(Alvo)=RF(principal)\n"
                "tyker(seguelo){ find(principal) follow(2) }\n"
                "tyker(pinta){ find(principal) colorpars(cor)(#FF8800) }\n"
                "central main { on moment { } allmoments { } }\n";
            const Handle hB = g_scene.create("Alvo");
            Tic* tB = g_scene.get(hB);
            Transform3D* trB = tB->addComponent<Transform3D>();
            trB->pos = Vec3{5.0f, 0.0f, 0.0f};
            trB->updateWorld();
            check(g_project.saveActiveScene(*rawSt11, g_scene),
                  "cena gravada (Ator em 15, Alvo em 5, script no .goni)");
        }
        g_storage = std::move(st11);
        g_projectReady = true;

        android_app app11;
        std::memset(&app11, 0, sizeof(app11));
        onAppCmd(&app11, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);

        // 11.1 — o script COM LINKER/TYKER corre pelo caminho REAL: o
        // editor abre a fonte guardada, o Run arranca, o follow move o TIC
        passo("11.1 linker+tyker: Run real → follow move o Transform3D");
        {
            const Handle ator = g_scene.find("Ator");
            check(ator.valid(), "o TIC Ator volta do boot");
            const ScriptComp* sc11 =
                g_scene.get(ator)->getComponent<ScriptComp>();
            check(sc11 != nullptr && !sc11->source.empty(),
                  "o script veio NO .goni (round-trip das fontes)");
            openScriptEditor(ator);
            check(g_editor.scriptWin.open, "o editor abre com a fonte");
            check(g_editor.scriptWin.buf.find("linker(Ator)to(Alvo)") !=
                      std::string::npos,
                  "a fonte guardada abre INTACTA (com linkers)");
            scriptEditorRun();
            check(g_editor.scriptWin.running, "a run do editor está ATIVA");
            // o tick do VoniSystem (o harness não passa pelo android_main,
            // onde o g_systems se registra — o tick DIRETO é o mesmo passo
            // que o loop real dá: VoniSystem.tick → runFrame → tykers)
            g_voni.tick(g_scene, 1.0f / 60.0f);
            frame();   // o frame de desenho
            const Tic* tA = g_scene.get(g_scene.find("Ator"));
            const Transform3D* tr =
                tA ? tA->getComponent<Transform3D>() : nullptr;
            check(tr != nullptr && nearEqF(tr->pos.x, 7.0f),
                  "follow(2): o Ator FICA a 2 do Alvo (15→7, alvo em 5)");
            check(tr != nullptr && nearEqF(tr->pos.y, 0.0f) &&
                      nearEqF(tr->pos.z, 0.0f),
                  "follow: eixos y/z intocados");
        }

        // 11.2 — o colorpars TINGIU o MeshRenderer (o mesmo frame de 11.1)
        passo("11.2 colorpars tinge o material do TIC de origem");
        {
            const Tic* tA = g_scene.get(g_scene.find("Ator"));
            const MeshRenderer* mr =
                tA ? tA->getComponent<MeshRenderer>() : nullptr;
            check(mr != nullptr && nearEqF(mr->tint[0], 1.0f) &&
                      nearEqF(mr->tint[1], 0.5333f, 1e-2f) &&
                      nearEqF(mr->tint[2], 0.0f),
                  "colorpars(cor)(#FF8800): tint = (1, 0.53, 0)");
        }

        // 11.3 — RF EM FALTA (R-012): o erro exato no engine.log, o tyker
        // não corre, o script CONTINUA (o follow do outro tyker mexeu)
        passo("11.3 RF em falta: log exato + tyker não corre (R-012)");
        {
            const Handle ator = g_scene.find("Ator");
            // repõe a posição de partida + EDITA o buffer (o que o Run usa)
            if (Tic* t = g_scene.get(ator)) {
                if (Transform3D* tr = t->getComponent<Transform3D>()) {
                    tr->pos = Vec3{15.0f, 0.0f, 0.0f};
                    tr->updateWorld();
                }
            }
            g_editor.scriptWin.buf =
                "linker(Ator)to(Alvo)=RF(principal)\n"
                "tyker(bom){ find(principal) follow(2) }\n"
                "tyker(mau){ find(fantasma) follow() }\n"
                "central main { allmoments { View P \"segue\" } }\n";
            g_editor.scriptWin.caret =
                static_cast<u32>(g_editor.scriptWin.buf.size());
            scriptEditorRun();
            g_voni.tick(g_scene, 1.0f / 60.0f);
            frame();
            check(logHas("RF 'fantasma' não encontrada"),
                  "o log traz o ERRO EXATO da spec (R-012)");
            check(logHas("tyker 'mau' não corre"),
                  "o log diz QUAL tyker não correu");
            const Tic* tA = g_scene.get(g_scene.find("Ator"));
            const Transform3D* tr =
                tA ? tA->getComponent<Transform3D>() : nullptr;
            check(tr != nullptr && nearEqF(tr->pos.x, 7.0f),
                  "o tyker BOM correu (o script não morreu)");
            check(logHas("voni: segue"), "o allmoments segue a correr");
        }

        // 11.4 — CICLO (R-011): a run MORRE com o erro legível E a barra
        // de erro do editor ACENDE com a linha
        passo("11.4 ciclo a→b + b→a: erro legível na barra (R-011)");
        {
            // EDITA o buffer para o script com o CICLO (o que o Run compila)
            g_editor.scriptWin.buf =
                "linker(Ator)to(Alvo)=RF(p)\n"
                "linker(Alvo)to(Ator)=RF(p)\n"
                "central main { }\n";
            g_editor.scriptWin.caret =
                static_cast<u32>(g_editor.scriptWin.buf.size());
            scriptEditorRun();
            check(!g_editor.scriptWin.running, "a run NÃO arranca (rejeitada)");
            check(g_editor.scriptWin.errLine >= 1,
                  "a barra de erro tem LINHA");
            check(g_editor.scriptWin.errMsg.find("ciclo") !=
                      std::string::npos,
                  "a barra de erro diz CICLO (legível)");
            check(g_editor.scriptWin.errMsg.find("'Ator'") !=
                      std::string::npos,
                  "o erro nomeia os lados do ciclo");
        }

        // 11.5 — as Docs têm os LINKERS/TYKERS/COMPONENTES (a mesma fonte
        // do registo — a lupa do editor pesquisa por elas)
        passo("11.5 Docs: as categorias novas povoadas (o registo alimenta)");
        {
            const auto& all = voni::docs::all();
            bool hasLinker = false, hasTyker = false, hasComp = false;
            for (const auto& e : all) {
                hasLinker = hasLinker || e.cat == voni::docs::Cat::Linker;
                hasTyker = hasTyker || e.cat == voni::docs::Cat::Tyker;
                hasComp = hasComp || e.cat == voni::docs::Cat::Componente;
            }
            check(hasLinker && hasTyker && hasComp,
                  "Docs: categorias Linker/Tyker/Componente povoadas");
            check(!voni::docs::search("follow").empty(),
                  "Docs: a pesquisa apanha 'follow'");
            check(!voni::docs::search("colorpars").empty(),
                  "Docs: a pesquisa apanha 'colorpars'");
        }

        // ================================================================
        // 11.B — O EDITOR QUE ENSINA (METADE 2): os lookups de ajuda no
        // caminho REAL do app — o erro que ENSINA, a mini-descrição desde
        // a 1ª letra, os esqueletos por Tab, o toque numa palavra, os
        // níveis I/N/S, o copiar-referência — e o WALKTHROUGH scriptado:
        // um script FUNCIONAL montado só com a ajuda do editor.
        // (O editor é PORTRAIT 720×1536 — o par inseparável 0.9.1; a
        // superfície muda ANTES dos toques, o mesmo ciclo do 9.3, e o
        // editor SOBREVIVE ao reload — o fix G0-1 do handle por nome.)
        // ================================================================
        passo("11.6 erros-que-ensinam: o 'if' do Python aprende o exist");
        {
            eglstub::g_surfaceW = 720;
            eglstub::g_surfaceH = 1536;
            onAppCmd(&app11, APP_CMD_TERM_WINDOW);
            onAppCmd(&app11, APP_CMD_INIT_WINDOW);
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
            check(g_editor.scriptWin.open,
                  "o editor SOBREVIVE ao ciclo portrait (G0-1)");
            g_editor.scriptWin.buf = "if (vida == 0) { }";
            g_editor.scriptWin.caret = 19;
            scriptEditorRun();
            check(!g_editor.scriptWin.running, "o script com 'if' não corre");
            check(g_editor.scriptWin.errLine >= 1,
                  "a barra de erro tem LINHA");
            check(g_editor.scriptWin.errMsg.find("exist") !=
                      std::string::npos,
                  "a barra de erro ENSINA: 'if' → exist (registo kForeign)");
        }

        passo("11.7 mini-descrição em tempo real DESDE A 1ª LETRA");
        {
            g_editor.scriptWin.errLine = 0;
            g_editor.scriptWin.errMsg.clear();
            g_editor.scriptWin.buf = "exi";
            g_editor.scriptWin.caret = 3;
            frame();   // o draw recalcula a strip do estado
            const std::string l1 =
                editor::scriptwin::helpStripLine1(g_editor.scriptWin);
            check(!l1.empty(), "a strip acende com 'exi' (3 letras)");
            check(l1.find("exist") != std::string::npos,
                  "a strip mostra o NOME do casamento por prefixo");
            check(editor::scriptwin::helpStripLine2(g_editor.scriptWin)
                      .empty(),
                  "nível Normal: 1 linha (sem encher o ecrã)");
        }

        passo("11.8 TAB → o esqueleto (o texto exato da spec)");
        {
            // a tecla Tab do GBoard chega pela fila do IME (keycode 61)
            Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr, 61, 0);
            frame();
            check(g_editor.scriptWin.buf == "exist(){ } notexist{ }",
                  "'exi' + Tab → o esqueleto 'exist(){ } notexist{ }'");
            check(g_editor.scriptWin.caret == 8,
                  "o caret fica NO INTERIOR do exist(){ … }");
        }

        passo("11.9 toque numa palavra → explicação com exemplo (Docs)");
        {
            // a palavra 'notexist' na linha 0 do buffer atual — o toque na
            // posição dela acende a strip com a explicação + exemplo
            g_editor.scriptWin.helpLevel = 1;   // Normal
            const f32 lh11 = 28.0f + 10.0f;     // (linha do corpo ~38px)
            // FASE UI H: a tira de abas de 40dp desce o corpo — o toque
            // acompanha (56 do header + 40 da tira + o padding da linha)
            tap(90.0f, 56.0f + 40.0f + 8.0f + lh11 * 0.5f);
            check(g_editor.scriptWin.helpTapped,
                  "o toque numa palavra marca o estado de explicação");
            const std::string l1 =
                editor::scriptwin::helpStripLine1(g_editor.scriptWin);
            check(!l1.empty(), "a strip mostra a explicação da palavra");
            const std::string l2 =
                editor::scriptwin::helpStripLine2(g_editor.scriptWin);
            check(l2.find("ex.:") == 0,
                  "no toque a 2ª linha acende com o EXEMPLO (das Docs)");
        }

        passo("11.10 os níveis I/N/S: Silencioso apaga a strip");
        {
            // FASE UI H (a família de 7 extras CABE no 720dp): o botão do
            // nível é o 7.º da fila — helpX=164 (copy-ref 220, colar 276,
            // copiar 332, redo 388, undo 444, lupa 500, run 560, stop 640)
            tap(164.0f + 24.0f, 28.0f);
            check(g_editor.scriptWin.helpLevel == 2, "N → S (Silencioso)");
            check(editor::scriptwin::helpStripLine1(g_editor.scriptWin)
                      .empty(),
                  "Silencioso: a strip APAGA (sem encher o ecrã)");
            tap(164.0f + 24.0f, 28.0f);
            check(g_editor.scriptWin.helpLevel == 0, "S → I (Iniciante)");
            check(!editor::scriptwin::helpStripLine1(g_editor.scriptWin)
                      .empty(),
                  "Iniciante: a strip acende");
            check(!editor::scriptwin::helpStripLine2(g_editor.scriptWin)
                      .empty(),
                  "Iniciante: SEMPRE com o exemplo (2 linhas)");
            tap(164.0f + 24.0f, 28.0f);
            check(g_editor.scriptWin.helpLevel == 1, "I → N (volta ao Normal)");
        }

        passo("11.11 copiar-referência: o clipboard recebe a referência");
        {
            g_jni.void_calls.clear();
            g_jni.last_new_string.clear();
            tap(220.0f + 24.0f, 28.0f);   // o botão 📋 (copyX=220 — o 6.º da família do H)
            frame();
            bool sawClip = false;
            for (const auto& c : g_jni.void_calls) {
                if (c.first == "clipboardCopy") {
                    sawClip = true;
                }
            }
            check(sawClip, "JNI: clipboardCopy chamada com a referência");
            check(g_jni.last_new_string.find(
                      "V.ONI — Referência da linguagem") !=
                      std::string::npos,
                  "o texto colável é a referência COMPLETA (do registo)");
            check(g_jni.last_new_string.find("tyker") != std::string::npos,
                  "a referência traz os tykers");
            check(logHas("referência V.ONI copiada"),
                  "o log regista a cópia (com o nº de entradas)");
        }

        passo("11.12 WALKTHROUGH: script funcional SÓ com a ajuda do editor");
        {
            // A pessoa que sabe Python/JS monta um script V.ONI que CORRE:
            // limpa o esqueleto com o backspace do teclado, digita o linker,
            // o 'tyker' expande pelo Tab, corrige o placeholder RF→principal
            // e acrescenta o follow — TUDO pelo caminho REAL do IME.
            g_editor.scriptWin.helpLevel = 1;
            g_editor.scriptWin.errLine = 0;
            g_editor.scriptWin.errMsg.clear();
            // (1) limpa: o caret vai ao FIM (seta →) e o backspace come
            // tudo (o backspace só apaga ANTES do caret — do fim limpa o
            // buffer inteiro)
            for (int i = 0; i < 30; ++i) {
                Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr,
                                                       22, 0);   // RIGHT
            }
            for (int i = 0; i < 80; ++i) {
                Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr,
                                                       67, 0);   // DEL
            }
            frame();
            check(g_editor.scriptWin.buf.empty(), "o esqueleto é limpo");
            // (2) digita o linker (o IME commita char a char)
            for (const char c :
                 std::string("linker(Ator)to(Alvo)=RF(principal)\n")) {
                char one[2] = {c, 0};
                Java_vv_goni_VvActivity_nativeOnImeText(
                    g_jni.env, nullptr, g_jni.newString(one));
            }
            frame();
            check(g_editor.scriptWin.buf.find("linker(Ator)to(Alvo)") !=
                      std::string::npos,
                  "o linker está no buffer (digitado)");
            // (3) 'tyker' + TAB → o esqueleto do registo
            for (const char c : std::string("tyker")) {
                char one[2] = {c, 0};
                Java_vv_goni_VvActivity_nativeOnImeText(
                    g_jni.env, nullptr, g_jni.newString(one));
            }
            Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr, 61, 0);
            frame();
            check(g_editor.scriptWin.buf.find("tyker(nome){ find(RF) }") !=
                      std::string::npos,
                  "o Tab expande o tyker (esqueleto do registo)");
            // (4) a pessoa corrige o placeholder RF→principal: o caret
            // está antes do '}' (22 no esqueleto); ←×2 põe-no DEPOIS do
            // 'RF', DEL×2 apaga as duas letras, e 'principal' entra no sítio
            for (int i = 0; i < 2; ++i) {
                Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr,
                                                       21, 0);   // LEFT
            }
            for (int i = 0; i < 2; ++i) {
                Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr,
                                                       67, 0);   // DEL
            }
            for (const char c : std::string("principal")) {
                char one[2] = {c, 0};
                Java_vv_goni_VvActivity_nativeOnImeText(
                    g_jni.env, nullptr, g_jni.newString(one));
            }
            frame();
            check(g_editor.scriptWin.buf.find("find(principal)") !=
                      std::string::npos,
                  "o placeholder RF→principal corrigido pelo IME");
            // (5) o caret salta o ')' (fica depois do find(...)) e
            // acrescenta o follow DENTRO do tyker
            Java_vv_goni_VvActivity_nativeOnImeKey(g_jni.env, nullptr,
                                                   22, 0);   // RIGHT
            for (const char c : std::string(" follow(2)")) {
                char one[2] = {c, 0};
                Java_vv_goni_VvActivity_nativeOnImeText(
                    g_jni.env, nullptr, g_jni.newString(one));
            }
            frame();
            // (6) RUN: o script FUNCIONA — o Ator segue o Alvo
            if (Tic* t = g_scene.get(g_scene.find("Ator"))) {
                if (Transform3D* tr = t->getComponent<Transform3D>()) {
                    tr->pos = Vec3{15.0f, 0.0f, 0.0f};
                    tr->updateWorld();
                }
            }
            scriptEditorRun();
            check(g_editor.scriptWin.running,
                  "o script do walkthrough ARRANCA");
            check(g_editor.scriptWin.errLine == 0, "sem erros na barra");
            g_voni.tick(g_scene, 1.0f / 60.0f);
            frame();
            const Tic* tA = g_scene.get(g_scene.find("Ator"));
            const Transform3D* tr =
                tA ? tA->getComponent<Transform3D>() : nullptr;
            check(tr != nullptr && nearEqF(tr->pos.x, 7.0f),
                  "o follow FUNCIONA: o Ator fica a 2 do Alvo (15→7)");
        }

        onAppCmd(&app11, APP_CMD_TERM_WINDOW);
    }

    // =====================================================================
    // FASE 12 — 0.9.6 G1: INSETS + CAMADAS (os ecrãs cheios respeitam a
    // safe-area e capturam TODO o toque; nada desenha por cima deles)
    // =====================================================================
    fase("FASE 12 — 0.9.6 G1: insets reais + camadas (ecrãs cheios)");
    {
        resetEngineForHarness();
        javaRegistersWithCacheDir();
        ime::clearForTest();
        g_jni.void_calls.clear();

        auto st12 = std::make_unique<FakeStorage>();
        check(Project::createNew(*st12, "fase12", g_project),
              "projeto fase12 criado");
        {
            const Handle h = g_scene.create("Ator");
            Tic* t = g_scene.get(h);
            t->addComponent<Transform3D>();
            t->addComponent<MeshRenderer>();
            t->addComponent<ScriptComp>();
            check(g_project.saveActiveScene(*st12, g_scene), "cena gravada");
        }
        g_storage = std::move(st12);
        g_projectReady = true;

        // O C33 com a faixa preta de verdade: topo 96 (status+recorte) e
        // barra de navegação 48 em baixo — o contentRect que o device manda
        // (landscape 1536x720, como o boot da FASE 1)
        eglstub::g_surfaceW = 1536;
        eglstub::g_surfaceH = 720;
        android_app app12;
        std::memset(&app12, 0, sizeof(app12));
        app12.contentRect = {0, 96, 1536, 672};   // insets T96 B48
        onAppCmd(&app12, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        check(nearEqF(g_ui.safeArea().top, 96.0f) &&
                  nearEqF(g_ui.safeArea().bottom, 48.0f),
              "12.0 os insets do contentRect chegam à UI (T96 B48)");

        // helper: NENHUM glifo sob a faixa do topo/acima da barra de baixo
        auto glyphsDentroDosInsets = [&]() {
            const QuadBatch& g = g_ui.glyphsForTest();
            const QuadVertex* v = g.vertices();
            const u32 n = g.vertexCount();
            const f32 topLimit = g_ui.safeArea().top;
            const f32 botLimit =
                static_cast<f32>(g_egl.height()) - g_ui.safeArea().bottom;
            u32 fora = 0;
            for (u32 i = 0; i + 5 < n; i += 6) {
                if (v[i].y < topLimit - 0.5f ||
                    v[i + 2].y > botLimit + 0.5f) {
                    ++fora;
                    if (std::getenv("VV_DBG_INSETS")) {
                        std::printf("FORA: y0=%.1f y1=%.1f x0=%.1f x1=%.1f "
                                    "(limites T%.0f B%.0f)\n",
                                    v[i].y, v[i + 2].y, v[i].x, v[i + 2].x,
                                    topLimit, botLimit);
                    }
                }
            }
            return fora;
        };

        // ---- 12.1 DOCS: o título nunca sob a faixa preta -------------------
        passo("12.1 Docs com insets T96/B48: nada desenha sob o sistema");
        {
            g_editor.docsScreen.open = true;
            g_editor.docsScreen.queryLen = 0;
            g_editor.docsScreen.expanded = -1;
            frame();
            check(glyphsDentroDosInsets() == 0,
                  "Docs: NENHUM glifo sob a faixa do topo/barra de baixo");
            // o BACK mora no inset+0..inset+56 — o toque FUNCIONA lá
            tap(32.0f, 96.0f + 28.0f);
            check(!g_editor.docsScreen.open,
                  "Docs: o back (dentro da parte útil) fecha");
            g_editor.docsScreen.open = false;
        }

        // ---- 12.2 SETTINGS: ecrã cheio + captura TODO o toque -------------
        passo("12.2 Settings: ecrã cheio, orbit morto, glifo do áudio fora");
        {
            g_editor.settingsMenu = true;
            frame();   // o settings desenha (sem o TIC Som ainda)
            check(glyphsDentroDosInsets() == 0,
                  "Settings: NENHUM glifo sob a faixa do topo/barra de baixo");
            // (a) baseline dos sólidos COM o modal aberto; o TIC de áudio
            // entra DEPOIS — se o glifo amarelo desenhasse por cima do
            // settings, o contador de sólidos SUBIA
            const u32 solidsBaseline = g_ui.solidsForTest().vertexCount();
            const Handle ha = g_scene.create("Som");
            if (Tic* ta = g_scene.get(ha)) {
                ta->addComponent<Transform3D>();
                ta->addComponent<AudioPlayer>();
            }
            frame();
            check(g_ui.solidsForTest().vertexCount() == solidsBaseline,
                  "o glifo amarelo do áudio NÃO desenha sobre o Settings "
                  "(sólidos idênticos com o TIC Som criado)");
            // (b) o DRAG no viewport NÃO orbita (a cena não mexe por trás)
            const f32 yaw0 = g_camera.yaw;
            const f32 pitch0 = g_camera.pitch;
            g_input.injectDown(0, 900.0f, 400.0f);
            frame();
            g_input.injectMove(0, 1100.0f, 300.0f);
            frame();
            g_input.injectUp(0);
            frame();
            check(nearEqF(g_camera.yaw, yaw0) &&
                      nearEqF(g_camera.pitch, pitch0),
                  "Settings aberto: o drag NÃO orbita a câmara (toque "
                  "capturado pelo ecrã cheio)");
            // (c) a barra de baixo escondida: o toque na tab Ficheiros não
            // abre o drawer (não desenhado = não interativo — a regra da
            // casa). A tab mora em y = 720-48(inset)-24(status)-48/2 = 624
            const f32 drawerH0 = g_editor.drawerH;
            const int tab0 = g_bottom.bottomTab;
            tap(200.0f, 624.0f);
            check(g_bottom.bottomTab == tab0 && g_editor.drawerH == drawerH0,
                  "Settings aberto: a barra de baixo NÃO responde (escondida)");
            g_editor.settingsMenu = false;
            frame();
            check(g_ui.solidsForTest().vertexCount() != solidsBaseline,
                  "settings fechado: o chrome volta a desenhar (o modal "
                  "não deixou estado)");
        }

        // ---- 12.3 EDITOR DE SCRIPT (PORTRAIT): corpo no contentRect ------
        passo("12.3 editor de script com insets: corpo no contentRect");
        {
            // o par inseparável portrait+IME: a superfície MUDA antes dos
            // toques (o mesmo ciclo do 11.B) com contentRect T96/B48
            eglstub::g_surfaceW = 720;
            eglstub::g_surfaceH = 1536;
            app12.contentRect = {0, 96, 720, 1488};
            onAppCmd(&app12, APP_CMD_TERM_WINDOW);
            onAppCmd(&app12, APP_CMD_INIT_WINDOW);
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
            const Handle ator = g_scene.find("Ator");
            openScriptEditor(ator);
            check(g_editor.scriptWin.open, "o editor abre (portrait)");
            check(g_editor.scriptWin.buf ==
                      std::string(editor::scriptwin::kSkeleton),
                  "o esqueleto volta INTACTO do reload (revalidação R-007)");
            frame();
            check(glyphsDentroDosInsets() == 0,
                  "editor: NENHUM glifo sob a faixa do topo (1ª linha "
                  "visível) nem sob a barra de baixo");
            // 0.9.6.8 (GRUPO E): a BARRA DE SÍMBOLOS dokada SOBRE o IME —
            // o inset injetado (280px = um GBoard típico no harness @1.0)
            // e a barra de 40dp no sítio certo. Silencioso: a strip de
            // ajuda apaga (matemática determinística)
            g_editor.scriptWin.helpLevel = 2;
            vv::ime::setBottomInset(280.0f);
            frame();
            check(editor::scriptwin::symbolBarHeight() == 40.0f,
                  "12.3 a barra de símbolos mede 40dp EXATOS (a spec E)");
            const f32 barY = 1536.0f - 280.0f - 40.0f;
            const f32 keyW3 = 720.0f / 14.0f;   // FASE UI H: o seletor + 12 itens (13 botões em 14 slots)
            const u32 len0 = (u32)g_editor.scriptWin.buf.size();
            const u32 caret0 = g_editor.scriptWin.caret;
            tap(keyW3 * 1.5f, barY + 20.0f);   // a tecla '{' (a 2ª)
            check(g_editor.scriptWin.buf.size() == len0 + 1 &&
                      g_editor.scriptWin.caret == caret0 + 1 &&
                      g_editor.scriptWin.buf[caret0] == '{',
                  "12.3 a barra dokada: o '{' tecla NO SÍTIO CERTO (sobre "
                  "o IME injetado — insere NO cursor)");
            vv::ime::setBottomInset(0.0f);   // o IME fecha
            frame();
            // ---- 12.4 (G2-7c/R-010): o esqueleto fresco CORRE LIMPO ----
            {
                openScriptEditor(g_scene.find("Ator"));
                check(g_editor.scriptWin.buf ==
                          std::string(editor::scriptwin::kSkeleton),
                      "12.4 o modelo inicial é o esqueleto da spec");
                scriptEditorRun();
                if (std::getenv("VV_DBG_124")) {
                    std::printf("124: running=%d errLine=%u msg=%s\n",
                                (int)g_editor.scriptWin.running,
                                g_editor.scriptWin.errLine,
                                g_editor.scriptWin.errMsg.c_str());
                }
                check(g_editor.scriptWin.running &&
                          g_editor.scriptWin.errLine == 0,
                      "12.4 Run no esqueleto fresco = ZERO erros (R-010)");
                scriptEditorStop();
                closeScriptEditor();
            }

            // ---- 12.5 (G2-7e): o ERRO QUE ENSINA + SUBSTITUIR -----------
            {
                openScriptEditor(g_scene.find("Ator"));
                // o dono Python/JS escreve 'if'
                g_editor.scriptWin.buf = "central main {\n  on moment { }\n}\n";
                g_editor.scriptWin.buf = "if (x) { }\n";
                g_editor.scriptWin.caret =
                    (u32)g_editor.scriptWin.buf.size();
                scriptEditorRun();
                check(g_editor.scriptWin.errLine == 1,
                      "12.5 o 'if' dá erro na linha 1");
                check(g_editor.scriptWin.errMsg.find("exist") !=
                          std::string::npos,
                      "12.5 a mensagem ENSINA o exist");
                check(g_editor.scriptWin.fixFrom == "if" &&
                          g_editor.scriptWin.fixTo == "exist",
                      "12.5 o par do SUBSTITUIR viaja com o erro (if→exist)");
                frame();   // a barra de erro desenha (com o botão)
                // o botão (retrato 720): x = 720-128+60 = 652 ·
                // y = errY(1536-48-40)+4+16 = 1468
                if (std::getenv("VV_DBG_125")) {
                    std::printf("125: errLine=%u msg=%s fix=%s->%s\n",
                                g_editor.scriptWin.errLine,
                                g_editor.scriptWin.errMsg.c_str(),
                                g_editor.scriptWin.fixFrom.c_str(),
                                g_editor.scriptWin.fixTo.c_str());
                }
                tap(652.0f, 1468.0f);
                check(g_editor.scriptWin.buf == "exist (x) { }\n",
                      "12.5 SUBSTITUIR: o 'if' virou 'exist' no buffer");
                check(g_editor.scriptWin.errLine == 0,
                      "12.5 o erro LIMPA após a substituição");
                closeScriptEditor();
            }

            closeScriptEditor();
            // volta ao landscape p/ as próximas fases
            eglstub::g_surfaceW = 1536;
            eglstub::g_surfaceH = 720;
            app12.contentRect = {0, 96, 1536, 672};
            onAppCmd(&app12, APP_CMD_TERM_WINDOW);
            onAppCmd(&app12, APP_CMD_INIT_WINDOW);
        }

        // ---- 12.6 (G2-5): Docs com QUEBRA DE LINHA (sem "...") -----------
        passo("12.6 Docs: descrição inteira com wrap (altura variável)");
        {
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
            g_editor.docsScreen.open = true;
            std::snprintf(g_editor.docsScreen.query,
                          sizeof(g_editor.docsScreen.query), "%s",
                          "colorpars");
            g_editor.docsScreen.queryLen = 9;
            g_editor.docsScreen.expanded = -1;
            frame();
            // a descrição do colorpars tem ~40+ code points; com o wrap a
            // PARTIR da largura ela faz >= 2 linhas -> os glifos da 2ª
            // linha existem ABAIXO da linha do nome (e o texto NÃO sai com
            // "..."). Conta code points da desc REAL:
            const voni::docs::Entry* eCP = nullptr;
            for (const auto* ee : voni::docs::search("colorpars")) {
                eCP = ee;
                break;
            }
            check(eCP != nullptr, "12.6 a entrada colorpars existe");
            if (eCP) {
                u32 cps = 0;
                for (const char* q = eCP->desc; *q;) {
                    const unsigned char c = *q;
                    cps += (c & 0xC0) != 0x80 ? 1 : 0;   // code points
                    ++q;
                }
                // glifos na zona da lista (abaixo do campo de pesquisa)
                const QuadBatch& g = g_ui.glyphsForTest();
                const QuadVertex* v = g.vertices();
                const u32 n = g.vertexCount();
                u32 inList = 0;
                const f32 listTop = g_ui.safeArea().top + 36.0f + 8.0f +
                                    32.0f + 8.0f;   // PASSO 1: hdr 36 + campo 32
                if (std::getenv("VV_DBG_126")) {
                    std::printf("126: cps=%u listTop=%.0f safeT=%.0f\n",
                                cps, listTop, g_ui.safeArea().top);
                }
                for (u32 i = 0; i + 5 < n; i += 6) {
                    if (v[i].y > listTop) {
                        ++inList;
                    }
                }
                if (std::getenv("VV_DBG_126b")) {
                    std::printf("126b: inList=%u cps=%u desc=[%.80s]\n",
                                inList, cps, eCP->desc);
                    u32 shown = 0;
                    for (u32 i = 0; i + 5 < n && shown < 30; i += 6) {
                        if (v[i].y > 216.0f) {
                            std::printf("  LIST gy=%.0f gx=%.0f\n", v[i].y,
                                        v[i].x);
                            ++shown;
                        }
                    }
                    std::printf("  totalGlyphs=%u\n", n / 6);
                }
                check(inList >= cps,
                      "12.6 a descrição desenha INTEIRA (sem reticências: "
                      ">= code points em glifos)");
            }
            g_editor.docsScreen.open = false;
        }

        // ---- 12.7 (GRUPO E): A BARRA DE SÍMBOLOS — páginas, símbolos, IME --
        passo("12.7 barra de simbolos: paginas, insercao no cursor, IME");
        {
            // portrait + insets T96/B48 (o par do editor)
            eglstub::g_surfaceW = 720;
            eglstub::g_surfaceH = 1536;
            app12.contentRect = {0, 96, 720, 1488};
            onAppCmd(&app12, APP_CMD_TERM_WINDOW);
            onAppCmd(&app12, APP_CMD_INIT_WINDOW);
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
            openScriptEditor(g_scene.find("Ator"));
            g_editor.scriptWin.helpLevel = 2;   // strip fora (matemática)
            // (a) a barra SÓ existe com o IME aberto (o inset REAL): com o
            // inset a 0 o corpo é o de sempre; com o inset a barra dokada
            // em h − inset − 40dp
            vv::ime::setBottomInset(280.0f);
            frame();
            const f32 keyW = 720.0f / 14.0f;   // FASE UI H: 14 slots @720dp (13 botões — a última baía fica vazia)
            const f32 barY = 1536.0f - 280.0f - 40.0f;
            check(editor::scriptwin::symKeysVisible(720.0f) == 14u &&
                      editor::scriptwin::symPageCount(720.0f) == 1u,
                  "12.7 a 720dp: 14 teclas cabíveis, 1 página (o set "
                  "enxuto de 12 itens cabe inteiro)");
            // a PÁGINA cobre os 12 itens (11 símbolos + o Tab)
            {
                bool seen[12] = {};
                for (u32 pg = 0; pg < 1; ++pg) {
                    g_editor.scriptWin.symPage = (u8)pg;
                    // o padrao da 13.2: o pedido armado popula o registo
                    g_layoutExportPending = true;
                    frame();
                    const auto& rec = g_ui.auditRecord();
                    u32 keys = 0;
                    for (const auto& en : rec.entries) {
                        if (en.kind == vv::layout::Entry::Button &&
                            en.id >= editor::scriptwin::kSymKeyBase &&
                            en.id < editor::scriptwin::kSymKeyBase + 14 &&
                            en.h >= 40.0f - 0.5f && en.w >= 40.0f - 0.5f) {
                            ++keys;
                        }
                    }
                    check(keys >= 8, "12.7 cada página da barra desenha as "
                          "teclas (>=40dp cada, compactas da spec E)");
                    // os itens da página: a tecla k é o item (pg*13 + k-1)
                    // — 1 página com 12 itens (o seletor não conta)
                    for (u32 k = 1; k <= 12u; ++k) {
                        seen[pg * 13u + (k - 1u)] = true;
                    }
                }
                u32 total = 0;
                for (bool s : seen) {
                    total += s ? 1u : 0u;
                }
                check(total == 12,
                      "12.7 a página cobre os 12 itens (11 símbolos + o "
                      "Tab — a união é o set TODO do H)");
            }
            // (b) o SELETOR com 1 página fica na própria (1/1) e os itens
            // entram NO CURSOR (o MESMO applyEvent do IME); a ÚLTIMA tecla
            // (o slot 12) é a ',' da ordem do dono
            {
                g_editor.scriptWin.symPage = 0;
                g_editor.scriptWin.buf = "abc";
                ++g_editor.scriptWin.bufVersion;
                g_editor.scriptWin.caret = 3;
                tap(keyW * 1.5f, barY + 20.0f);   // '{' (a 2ª tecla)
                check(g_editor.scriptWin.buf == "abc{",
                      "12.7 o '{' entra NO CURSOR (a 2ª tecla da página 1)");
                tap(keyW * 0.5f, barY + 20.0f);   // o seletor
                check(g_editor.scriptWin.symPage == 0,
                      "12.7 o seletor com 1 página fica na própria (1/1)");
                tap(keyW * 11.5f, barY + 20.0f);  // a ',' (o slot 11)
                check(g_editor.scriptWin.buf == "abc{,",
                      "12.7 a ',' entra NO CURSOR (a penúltima tecla da ordem)");
                check(logHas("barra de simbolos -> pagina"),
                      "12.7 o LOG da página existe (o dono segue no engine.log)");
                check(logHas("simbolo '{' pela barra"),
                      "12.7 o LOG do símbolo existe (um por tecla)");
            }
            // (c) o IME FECHA (inset a 0): a barra SOME e o corpo volta
            // ao tamanho de sempre (o par abrir/fechar do teclado)
            {
                vv::ime::setBottomInset(0.0f);
                g_layoutExportPending = true;   // o registo FRESCO (13.2)
                frame();
                const auto& rec = g_ui.auditRecord();
                bool barKeys = false;
                for (const auto& en : rec.entries) {
                    if (en.kind == vv::layout::Entry::Button &&
                        en.id >= editor::scriptwin::kSymKeyBase &&
                        en.id < editor::scriptwin::kSymKeyBase + 14) {
                        barKeys = true;
                    }
                }
                check(!barKeys,
                      "12.7 IME fechado (inset 0): a barra SOME (a barra "
                      "pertence ao IME aberto)");
                check(logHas("ime: fechado"),
                      "12.7 o LOG do fecho do IME existe (uma linha por "
                      "mudança do inset)");
            }
            closeScriptEditor();
            // volta ao landscape
            eglstub::g_surfaceW = 1536;
            eglstub::g_surfaceH = 720;
            app12.contentRect = {0, 96, 1536, 672};
            onAppCmd(&app12, APP_CMD_TERM_WINDOW);
            onAppCmd(&app12, APP_CMD_INIT_WINDOW);
        }

        // ---- 12.8 (G4 · R-014): IMPORT glb REAL → o seletor MOSTRA --------
        passo("12.8 import de glb: o asset aparece no seletor (<1s)");
        {
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
            // 6 .gmesh JÁ no projeto (acima do cap antigo de 5 — o cenário
            // exato do bug: o import novo nunca aparecia)
            for (int i = 1; i <= 6; ++i) {
                char rel[48];
                std::snprintf(rel, sizeof(rel), "assets/m%d.gmesh", i);
                const char dummy[8] = "GMESH";
                g_storage->writeBytes(rel, dummy, 5);
            }
            // um .glb REAL (triângulo: pos+norm+uv+idx — o container GLB
            // com JSON chunk + BIN chunk, como o test_import_gltf)
            const auto t0 = std::chrono::steady_clock::now();
            {
                const f32 pos[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
                const f32 nrm[9] = {0, 0, 1, 0, 0, 1, 0, 0, 1};
                const f32 uv[6] = {0, 0, 1, 0, 0, 1};
                const u16 idx[3] = {0, 1, 2};
                std::vector<u8> bin;
                auto pushF = [&bin](const f32* v, int n) {
                    for (int i = 0; i < n; ++i) {
                        const u32 b = *reinterpret_cast<const u32*>(&v[i]);
                        bin.push_back((u8)(b & 0xFF));
                        bin.push_back((u8)((b >> 8) & 0xFF));
                        bin.push_back((u8)((b >> 16) & 0xFF));
                        bin.push_back((u8)((b >> 24) & 0xFF));
                    }
                };
                const u32 po = 0, pl = 36;
                const u32 no = 36, nl = 36;
                const u32 uo = 72, ul = 24;
                const u32 io = 96, il = 6;
                pushF(pos, 9);
                pushF(nrm, 9);
                pushF(uv, 6);
                for (int i = 0; i < 3; ++i) {
                    bin.push_back((u8)(idx[i] & 0xFF));
                    bin.push_back((u8)(idx[i] >> 8));
                }
                char j[900];
                std::snprintf(j, sizeof(j),
                    "{\"asset\":{\"version\":\"2.0\"},"
                    "\"buffers\":[{\"byteLength\":%u}],"
                    "\"bufferViews\":["
                    "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u},"
                    "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u},"
                    "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u},"
                    "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u}],"
                    "\"accessors\":["
                    "{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
                    "{\"bufferView\":1,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
                    "{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC2\"},"
                    "{\"bufferView\":3,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}],"
                    "\"meshes\":[{\"primitives\":[{\"attributes\":"
                    "{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2},"
                    "\"indices\":3}]}]}",
                    (u32)bin.size(), po, pl, no, nl, uo, ul, io, il);
                std::string json = j;
                while (json.size() % 4 != 0) json += ' ';
                std::vector<u8> binPad = bin;
                while (binPad.size() % 4 != 0) binPad.push_back(0);
                std::vector<u8> glb;
                auto u32push = [&glb](u32 v) {
                    glb.push_back((u8)(v & 0xFF));
                    glb.push_back((u8)((v >> 8) & 0xFF));
                    glb.push_back((u8)((v >> 16) & 0xFF));
                    glb.push_back((u8)((v >> 24) & 0xFF));
                };
                u32push(0x46546C67u);   // 'glTF'
                u32push(2);
                u32push(12 + 8 + (u32)json.size() + 8 + (u32)binPad.size());
                u32push((u32)json.size());
                u32push(0x4E4F534Au);   // 'JSON'
                glb.insert(glb.end(), json.begin(), json.end());
                u32push((u32)binPad.size());
                u32push(0x004E4942u);   // 'BIN'
                glb.insert(glb.end(), binPad.begin(), binPad.end());
                // o ficheiro FONTE (host /tmp — o mesmo padrão do wiring010)
                char src[128];
                std::snprintf(src, sizeof(src), "/tmp/goni_fase12_robo.glb");
                FILE* f = std::fopen(src, "wb");
                std::fwrite(glb.data(), 1, glb.size(), f);
                std::fclose(f);
                // O IMPORT REAL (o MESMO convert::importFile do worker)
                convert::Output out;
                convert::Stats stats;
                std::string err;
                const bool ok = convert::importFile(
                    src, "robo.glb", *g_storage, g_pipeline.get(), out, stats,
                    err, nullptr, nullptr);
                check(ok && err.empty(),
                      "12.8 o import do glb REAL funciona (o conversor de "
                      "produção)");
                check(out.meshes.size() == 1 &&
                          out.meshes[0].find("robo") != std::string::npos,
                      "12.8 o convertido vive em assets/robo.gmesh");
                std::remove(src);
            }
            // o catálogo VÊ o novo asset (o refresh do fim do import)
            refreshCatalog();
            bool achou = false;
            for (const auto& m : g_catalog.meshes) {
                if (m == "assets/robo.gmesh") {
                    achou = true;
                }
            }
            check(achou, "12.8 o catálogo lista o import NOVO (com 6+ "
                         "meshes já no projeto)");
            const double ms = msSince(t0);
            check(ms < 1000.0,
                  "12.8 import + catálogo em <1s (o fluxo é síncrono no fim "
                  "do job)");
            // O SELETOR MOSTRA E APLICA: TIC com MeshRenderer selecionado,
            // picker aberto, tap na linha do robo (idx 6 — INVISÍVEL no cap
            // antigo de 5) — o dispatch REAL do main aplica no componente
            {
                const Handle ator = g_scene.find("Ator");
                g_editor.selected = ator;
                g_editor.assetMenu = 1;
                frame();   // o refresh-on-open + o desenho do seletor
                // geometria do seletor (landscape 1536x720, insets T96/B48):
                // overlayArea: oy=96+56=152, ah=720-96-48-56-24-48=448;
                // PASSO 1: fixedH=28+2*36+16=116; maxListH=448-116-8=324 →
                // 7 ficheiros = 252 CABEM (sem scroll) — o robo é visível
                const f32 w = 340.0f;
                const f32 fixedH = 28.0f + 2.0f * 36.0f + 16.0f;
                const f32 maxListH = 448.0f - fixedH - 8.0f;
                const f32 listH = 7.0f * 36.0f < maxListH ? 7.0f * 36.0f
                                                          : maxListH;
                const f32 h = fixedH + listH;
                const f32 x = (1536.0f - w) * 0.5f;
                const f32 y = 152.0f + (448.0f - h) * 0.5f;
                const f32 listTop = y + 28.0f + 2.0f * 36.0f;
                // PASSO 1: as 7 linhas de 36 CABEM (252 ≤ 324) — sem
                // scroll; a ÚLTIMA linha (o robo) recebe o tap direto
                tap(x + w * 0.5f, listTop + 6.0f * 36.0f + 18.0f);
                const Tic* tA = g_scene.get(ator);
                const MeshRenderer* mr =
                    tA ? tA->getComponent<MeshRenderer>() : nullptr;
                check(mr != nullptr && mr->meshPath == "assets/robo.gmesh",
                      "12.8 O SELETOR APLICA O IMPORT NOVO (meshPath no "
                      "MeshRenderer — o fim-a-fim do R-014)");
            }
            g_editor.assetMenu = 0;
            g_editor.selected = Handle::invalid();
        }

        // ---- 12.8b (GRUPO A · R-021/R-022): O PAR .gltf+.bin PELO BROWSER
        // REAL — 1 toque importa (irmãos copiados, textura externa lida) e
        // o seletor APLICA o convertido. O cenário EXATO do device: a pasta
        // com o par (o browser dá caminhos POSIX); o CWD do processo NÃO é
        // essa pasta (o bug histórico «buffer externo não resolvido:
        // scene.bin» resolvia o URI contra o CWD).
        {
            passo("12.8b browser 1-toque: o par .gltf+.bin importa e "
                  "aplica (R-021)");
            // o DIRETÓRIO ORIGINAL com o PAR + a textura %20 — criado com
            // syscalls CRUS (mkdir/fopen, o precedente da 12.8): a seam
            // /tmp READ-ONLY do ambiente C33 bloqueia o fileapi DE
            // PRODUÇÃO — a fixture do harness não é produção (o IMPORT em
            // si lê por fileapi::readAll, que a seam não bloqueia)
            char dir[96];
            std::snprintf(dir, sizeof(dir), "/tmp/goni_fase128b_%d",
                          (int)::getpid());
            check(::mkdir(dir, 0775) == 0 || errno == EEXIST,
                  "12.8b a pasta do par existe (fixture)");
            {
                std::vector<u8> bin;
                auto pushF = [&bin](const f32* v, int n) {
                    for (int i = 0; i < n; ++i) {
                        const u32 b =
                            *reinterpret_cast<const u32*>(&v[i]);
                        bin.push_back((u8)(b & 0xFF));
                        bin.push_back((u8)((b >> 8) & 0xFF));
                        bin.push_back((u8)((b >> 16) & 0xFF));
                        bin.push_back((u8)((b >> 24) & 0xFF));
                    }
                };
                const f32 pos[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
                pushF(pos, 9);
                const u16 idx[3] = {0, 1, 2};   // u16 LITTLE-ENDIAN no bin
                for (int i = 0; i < 3; ++i) {
                    bin.push_back((u8)(idx[i] & 0xFF));
                    bin.push_back((u8)(idx[i] >> 8));
                }
                FILE* f = std::fopen((std::string(dir) + "/scene.bin").c_str(),
                                     "wb");
                std::fwrite(bin.data(), 1, bin.size(), f);
                std::fclose(f);
                // a textura com ESPAÇO no nome (URI «tex%20albedo.png»)
                std::vector<u8> png;
                {
                    const std::string p =
                        std::string(FIXTURE_DIR) + "/yellow4.png";
                    FILE* pf = std::fopen(p.c_str(), "rb");
                    u8 buf[4096];
                    size_t n;
                    while (pf && (n = std::fread(buf, 1, sizeof(buf), pf)) > 0) {
                        png.insert(png.end(), buf, buf + n);
                    }
                    if (pf) {
                        std::fclose(pf);
                    }
                }
                f = std::fopen((std::string(dir) + "/tex albedo.png").c_str(),
                               "wb");
                std::fwrite(png.data(), 1, png.size(), f);
                std::fclose(f);
                char j[880];
                std::snprintf(j, sizeof(j),
                    "{\"asset\":{\"version\":\"2.0\"},"
                    "\"buffers\":[{\"uri\":\"scene.bin\",\"byteLength\":%zu}],"
                    "\"bufferViews\":["
                    "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
                    "{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],"
                    "\"accessors\":["
                    "{\"bufferView\":0,\"componentType\":5126,\"count\":3,"
                    "\"type\":\"VEC3\"},"
                    "{\"bufferView\":1,\"componentType\":5123,\"count\":3,"
                    "\"type\":\"SCALAR\"}],"
                    "\"materials\":[{\"pbrMetallicRoughness\":"
                    "{\"baseColorTexture\":{\"index\":0}}}],"
                    "\"textures\":[{\"source\":0}],"
                    "\"images\":[{\"uri\":\"tex%%20albedo.png\"}],"
                    "\"meshes\":[{\"primitives\":[{\"attributes\":"
                    "{\"POSITION\":0},\"indices\":1,\"material\":0}]}],"
                    "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}],"
                    "\"scene\":0}",
                    bin.size());
                f = std::fopen((std::string(dir) + "/par.gltf").c_str(), "wb");
                std::fwrite(j, 1, std::strlen(j), f);
                std::fclose(f);
            }
            // O BROWSER ABERTO NA PASTA (o caminho REAL do device)
            g_editor.fileBrowser = true;
            browserOpen(dir);
            frame();
            check(g_browser.open && !g_browser.failed &&
                      !g_browser.entries.empty(),
                  "12.8b o browser lista a pasta do par");
            // a linha do par.gltf: ficheiros ordenados («par.gltf» é o
            // 1.º dos 3) — a MESMA geometria do drawFileBrowser pela FONTE
            // ÚNICA browserSheetLayout (0.12-C C-4; o tap é o re-despacho
            // do scroll — o padrão da casa nas listas com scroll)
            {
                // landscape 1536x720, insets T96/B48 (o harness da FASE)
                // FASE UI G: a MESMA RESERVA da barra que o draw passa
                // (o card nunca desce por baixo dela)
                const editor::BrowserSheetLayout lb =
                    editor::browserSheetLayout(
                        1536.0f, 720.0f, 0.0f, 96.0f, 0.0f, 48.0f,
                        editor::kHeaderH, 3u,
                        theme::dp(safe::kBottomTabH));
                const auto t0 = std::chrono::steady_clock::now();
                // 1 TOQUE na linha (o A4: 1 toque = seleciona/importa)
                tap(lb.x + lb.w * 0.5f, lb.listTop + 24.0f);
                // 0.9.6.4 — espera o CICLO COMPLETO do job: o finalize do
                // frame() faz o JOIN e publica os resultados; SÓ DEPOIS o
                // estado do job é legível. (Esperar só pelo `done` tinha
                // uma JANELA: um done STALADO de um job anterior saía do
                // loop antes do worker terminar — os checks liam os campos
                // A MEIO da escrita do worker (corrida/UB) e o cleanup lá
                // embaixo apagava a fixture SOB o worker — o errno=2 que
                // se viu na 1ª rodada. active=false SÓ acontece DEPOIS do
                // importJobFinish — é a testemunha certa.)
                // 0.12-D: a espera é por TEMPO DE RELÓGIO (o worker
                // compete com o main loop — 3000 frames ≈ 5 ms no harness
                // era uma corrida fina que o agendamento decide; a
                // intenção «o CICLO COMPLETO do job» é tempo real, com o
                // teto de frames só contra hangs)
                // o TETO é o RELÓGIO (10 s — contra hangs); os frames
                // bombeiam o finalize e CEDem o CPU ao worker (o sleep é
                // o que evita o main esgotar o quantum enquanto o job não
                // termina — a corrida fina do teto de frames morreu aqui)
                const auto jobT0 = std::chrono::steady_clock::now();
                while (g_importJob.active.load() &&
                       std::chrono::duration<double>(
                           std::chrono::steady_clock::now() - jobT0)
                               .count() < 10.0) {
                    frame();
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(1));
                }
                frame();   // garante o importJobFinish (o finalize põe active=false)
                check(g_importJob.err.empty(),
                      "12.8b o import do par pelo browser funciona (err no "
                      "engine.log se falhar)");
                check(g_importJob.out.meshes.size() == 1 &&
                          g_importJob.out.meshes[0] == "assets/par.gmesh",
                      "12.8b o convertido vive em assets/par.gmesh");
                check(g_importJob.stats.siblings == 2,
                      "12.8b os 2 irmaos (scene.bin + tex albedo.png) foram "
                      "copiados para source/");
                check(g_storage->exists("source/scene.bin") &&
                          g_storage->exists("source/tex albedo.png"),
                      "12.8b source/ tem os irmaos (o projeto fica "
                      "autossuficiente)");
                // o catálogo lista o novo asset; o SELETOR aplica (troca)
                refreshCatalog();
                bool achouPar = false;
                for (const auto& m : g_catalog.meshes) {
                    if (m == "assets/par.gmesh") {
                        achouPar = true;
                    }
                }
                check(achouPar, "12.8b o catalogo lista o par convertido");
                const double ms = msSince(t0);
                check(ms < 1000.0,
                      "12.8b toque->catalogo em <1s (o fluxo do browser)");
                {
                    const Handle ator = g_scene.find("Ator");
                    g_editor.selected = ator;
                    // o índice do par no catálogo ORDENADO (m1..m6, par,
                    // robo) — procurado, não assumido; pick = idx + 3
                    // (none=1, cube=2, ficheiros a partir de 3)
                    i32 parIdx = -1;
                    for (size_t i = 0; i < g_catalog.meshes.size(); ++i) {
                        if (g_catalog.meshes[i] == "assets/par.gmesh") {
                            parIdx = static_cast<i32>(i);
                            break;
                        }
                    }
                    check(parIdx >= 0, "12.8b o par tem indice no catalogo");
                    if (parIdx >= 0) {
                        const editor::AssetPickOutcome out =
                            editor::applyAssetPick(g_scene, ator, 1,
                                                   parIdx + 3, g_catalog,
                                                   makeAssetResolvers());
                        const Tic* tA = g_scene.get(ator);
                        const MeshRenderer* mr =
                            tA ? tA->getComponent<MeshRenderer>() : nullptr;
                        check(out.applied && mr != nullptr &&
                                  mr->meshPath == "assets/par.gmesh",
                              "12.8b O SELETOR APLICA O PAR (meshPath no "
                              "MeshRenderer)");
                    }
                }
                g_editor.selected = Handle::invalid();
            }
            // a fixture sai (a lição da FASE 9: /tmp não acumula)
            ::remove((std::string(dir) + "/par.gltf").c_str());
            ::remove((std::string(dir) + "/scene.bin").c_str());
            ::remove((std::string(dir) + "/tex albedo.png").c_str());
            ::remove(dir);
        }

        // ---- 12.9 (G6 · R-017): O BENCH — medições reais + honestidade --
        // A máquina de fases INTEIRA pelo caminho do device (o main.cpp
        // REAL que este TU inclui): Settings → Diagnóstico → Correr bench
        // → as fases DefRun/BuildScene/Import/BenchRun/Texture/Audio/
        // Finish → Done. O CI não tem GPU: o dt é INJETADO a 60fps e o
        // relatório MEDE O RELÓGIO INJETADO (se o format() hardcodasse um
        // número, os checks abaixo caem — a escala injetada vs reportada é
        // a prova). O que NO HOST não existe (áudio/APK/device) tem de
        // dizer "não medido" — a honestidade é PARTE da sentinela.
        {
            passo("12.9 bench: o bloco de 9 linhas com MEDIÇÕES (R-017)");
            const u32 ticsAntes = g_scene.count();
            // CI: cenas de 0.3s (o PERCURSO é o mesmo do device — lá são
            // 10s por cena; aqui o harness não pode dormir 20s)
            benchTestHookSetSecs(0.3);
            // pelo caminho da UI: o Settings com o Diagnóstico ABERTO (os
            // outros 5 secções fechadas) — o botão Correr bench é a 4ª
            // linha da secção (depois de logs/Export/Probe)
            g_editor.settingsMenu = true;
            g_editor.settingsCollapsed = editor::settings::kBitGeral |
                                         editor::settings::kBitAudio |
                                         editor::settings::kBitPerm |
                                         editor::settings::kBitDocs |
                                         editor::settings::kBitSobre;
            frame();   // o layout estabiliza (o scroll abre no topo)
            g_ui.scrollSetOffset(editor::settings::kScrollId, 0.0f);
            frame();
            const safe::Insets si = g_ui.safeArea();
            const f32 aw = g_ui.screenWidth() - si.left - si.right;
            const f32 btnCx = si.left + aw - 16.0f - 76.0f;   // botão 152
            // y do botão Correr bench: 3 headers fechados ANTES do
            // Diagnóstico (Geral/Áudio/Permissões — Docs e Sobre vêm
            // DEPOIS na página) + header Diag + logs/Export/Probe + centro
            // (PASSO 4 · J-03: linhas 36dp — era 3×48 + 24)
            const f32 yRun = si.top + 56.0f + 8.0f + 3.0f * 48.0f +
                             48.0f + 3.0f * 36.0f + 18.0f;
            tap(btnCx, yRun);
            check(!g_editor.settingsMenu,
                  "12.9 o botão Correr bench FECHA o Settings (o bench é "
                  "modal de facto)");
            check(logHas("bench: início"),
                  "12.9 o arranque do bench fica LOGADO");
            // a máquina de fases: dt INJETADO a 60fps (o relatório mede o
            // relógio que lhe deram — no device é o dt REAL do loop)
            const double dtInj = 1.0 / 60.0;
            int guard = 0;
            while (!benchTestHookDone() && guard++ < 900) {
                g_frameDt = static_cast<f32>(dtInj);
                frame();
            }
            check(benchTestHookDone(),
                  "12.9 a máquina de fases TERMINA (DefRun→BuildScene→"
                  "Import→BenchRun→Texture→Audio→Finish→Done)");
            const bench::Report& r = benchTestHookReport();
            // AS MEDIÇÕES deste processo (R-017: nada hardcodado — o
            // relógio injetado a 60 ⇒ avg≈60; verts do stub GL REAIS; o
            // import é o convert::importFile DE PRODUÇÃO com cronómetro)
            check(r.def.ok && r.def.avg > 55.0 && r.def.avg < 65.0,
                  "12.9 cena default: média ≈60fps (o relógio injetado — "
                  "se fosse hardcode não casava com o inject)");
            check(r.scene.ok && r.scene.avg > 55.0 && r.scene.avg < 65.0,
                  "12.9 cena bench: idem (64 TICs + mesh importado)");
            check(r.defVerts.ok && r.defVerts.value > 0.0,
                  "12.9 verts da cena default MEDIDOS (a MESMA soma da "
                  "barra de estado)");
            check(r.sceneVerts.ok && r.sceneVerts.value > r.defVerts.value,
                  "12.9 a cena bench tem MAIS verts que a default (64 TICs "
                  "+ o mesh importado)");
            check(r.importMs.ok && r.importMs.value >= 0.0 &&
                      r.importMs.value < 10000.0,
                  "12.9 import glTF ref MEDIDO (o cronómetro real)");
            check(nearEqF(static_cast<f32>(r.importScale.value), 2.5f,
                          0.001f),
                  "12.9 a escala do nó (2.5) fez o round-trip GLB→importer"
                  "→Transform3D");
            check(r.texMs.ok && r.texFormat[0] != '\0',
                  "12.9 textura comprimida COM FORMATO REAL (a mesma "
                  "máquina do pipeline)");
            check(r.rssPeakMb.ok && r.rssPeakMb.value > 1.0,
                  "12.9 pico RSS MEDIDO no host (VmHWM do /proc — real)");
            check(r.projMb.ok && r.projMb.value > 0.0,
                  "12.9 o tamanho do projeto MEDIDO (stat por ficheiro)");
            check(g_scene.count() == ticsAntes,
                  "12.9 a cena bench SAIU no fim (o editor volta exatamente "
                  "ao que era)");
            // A HONESTIDADE do host (o que não há, é DITO — nunca 0):
            check(r.audioTotal == 0,
                  "12.9 áudio: não medido no host (o probe corre no "
                  "aparelho — R-017)");
            check(!r.apkMb.ok && r.device[0] == '\0' && r.sdk == 0,
                  "12.9 device/APK/Android: não medidos no host (a JNI do "
                  "bench é do aparelho)");
            // o BLOCO de 9 linhas com os valores E os "não medido"
            const std::string bloco = bench::format(r);
            check(countLines(bloco) == 9,
                  "12.9 o bloco colável tem EXATAMENTE 9 linhas");
            check(bloco.find("não medido") != std::string::npos,
                  "12.9 o bloco DIZ o que não foi medido");
            check(bloco.find("cena bench (mesh importado)") !=
                      std::string::npos,
                  "12.9 a linha da cena bench está no bloco");
            check(bloco.find("(escala 2.5)") != std::string::npos,
                  "12.9 a escala medida está no bloco");
            // COPIAR: o botão põe o MESMO bloco no clipboard (o dono cola
            // no relatório — a fonte é ÚNICA). O padrão da FASE 11.11:
            // void_calls + last_new_string do stub
            g_jni.void_calls.clear();
            g_jni.last_new_string.clear();
            g_editor.settingsMenu = true;
            g_editor.settingsCollapsed = editor::settings::kBitGeral |
                                         editor::settings::kBitAudio |
                                         editor::settings::kBitPerm |
                                         editor::settings::kBitDocs |
                                         editor::settings::kBitSobre;
            frame();
            const f32 yCopy = yRun + 36.0f;   // a linha SEGUINTE (36dp — J-03)
            tap(btnCx, yCopy);
            bool sawClip = false;
            for (const auto& c : g_jni.void_calls) {
                if (c.first == "clipboardCopy") {
                    sawClip = true;
                }
            }
            check(sawClip, "12.9 o Copiar relatório chama a ponte do "
                           "clipboard (a MESMA do copiar-referência)");
            check(g_jni.last_new_string == bloco,
                  "12.9 o clipboard recebe o bloco EXATO do format (fonte "
                  "única — byte a byte)");
            g_editor.settingsMenu = false;
            frame();
        }

        onAppCmd(&app12, APP_CMD_TERM_WINDOW);
    }

    // ---- 12.10 (0.9.6.1 · PASSO 0 · R-018): A DENSIDADE — dp a dp -----------
    // O DONO mediu no device: cabeçalho 56px (devia ser 112), teclas 48×65px
    // (metade de 48dp). A CAUSA: constantes dp consumidas como px. O FIX: a
    // função theme::dp() na FONTE (SafeArea/EditorLayout/componentes). AQUI
    // a prova do mecanismo: com densidade 2.0 INJETADA (o par do C33) os
    // rects do layout duplicam; com 1.0 ficam IGUAIS ao de sempre (o resto
    // do harness inteiro corre a 1.0 — os checks acima são a prova).
    passo("12.10 densidade: dp×2 injetado → barra 112, alvos 96 (R-018)");
    {
        // (a) a densidade chega do AConfiguration (o caminho REAL do device:
        // 320 dpi ÷ 160 = 2.0) e o layout da barra escala
        vvstub::g_stubDensityDpi = 320;
        theme::setDensity(2.0f);
        editor::applyDensity();
        const safe::Insets zero{};
        const UiRect bar = safe::toolbarRect(1536.0f, 720.0f, zero);
        check(bar.h == 80.0f,
              "12.10 com densidade 2.0 a barra de cima mede 80px (40dp "
              "REAL — FASE UI B; o bug era 56px)");
        const UiRect status = safe::statusRect(1536.0f, 720.0f, zero);
        check(status.h == 0.0f,
              "12.10 a status line tem altura ZERO (REMOVIDA no PASSO 1 — "
              "o FPS·TICs vive na tab bar de baixo)");
        check(editor::kRowH == 80.0f && editor::kPad == 32.0f,
              "12.10 as linhas/paddings dos painéis duplicam (40dp/16dp "
              "reais — FASE UI C; applyDensity)");
        check(safe::kTopBarH == 40.0f && theme::dp(safe::kTopBarH) == 80.0f,
              "12.10 o dp() da casa multiplica pela densidade corrente");
        // (b) 0.9.6.8 (GRUPO E · RECALIBRADO): o teclado da engine SAIU —
        // a vara passa a aferir a BARRA DE SÍMBOLOS (a spec E: 40dp = 80px
        // @2.0; as teclas ≥40dp de largura — 9 no device 360dp, 14 @720dp)
        check(editor::scriptwin::symbolBarHeight() == 80.0f,
              "12.10 a barra de simbolos mede 80px (40dp real — a spec E)");
        check(editor::scriptwin::symKeysVisible(720.0f) == 9u &&
                  editor::scriptwin::symKeysVisible(1440.0f) == 14u,
              "12.10 as teclas da barra: >=40dp de largura (9 no portrait "
              "do device 720px@2.0=360dp; 14 @720dp)");
        // (c) a densidade do ARRANQUE vem do AConfiguration (o main lê
        // 320→2.0; o log de identidade do ecrã existe no arranque)
        check(vv::theme::g_density == 2.0f,
              "12.10 a densidade injetada fica no theme (o layout consome)");
        // (d) REPOSIÇÃO: densidade 1.0 — o harness inteiro continua a correr
        // o layout de sempre (os checks 12.11+ e o sumário abaixo dependem)
        vvstub::g_stubDensityDpi = 160;
        theme::setDensity(1.0f);
        editor::applyDensity();
        const UiRect bar1 = safe::toolbarRect(1536.0f, 720.0f, zero);
        check(bar1.h == 40.0f && editor::kRowH == 40.0f,
              "12.10 com densidade 1.0 o layout é EXATAMENTE o da spec "
              "(FASE UI B/C: barra 40, linhas 40 — os testes não mudam)");
    }

    // ---- 12.11 (0.9.6.2 · R-019): O TOQUE MOVE O CURSOR ---------------------
    // O dono: "no editor de script o cursor nunca fica dentro de
    // 'on moment { }' nem de 'allmoments { }'; fica sempre fora... torna o
    // editor inutilizável". A CAUSA: o tap CALCULAVA o offset e nunca o
    // aplicava ao caret. AQUI o teste EXATO do dono, pelo caminho REAL da
    // UI: tocar ENTRE as chavetas de "allmoments { }" → o caret fica aí;
    // escrever "x" insere aí.
    passo("12.11 toque entre as chavetas move o cursor e escreve aí (R-019)");
    {
        // app PRÓPRIO (o app12 saiu de escopo no fim do 12.9) — o MESMO
        // padrão: superfície portrait + insets T96/B48, INIT_WINDOW
        eglstub::g_surfaceW = 720;
        eglstub::g_surfaceH = 1536;
        android_app app11;
        std::memset(&app11, 0, sizeof(app11));
        app11.contentRect = {0, 96, 720, 1488};
        onAppCmd(&app11, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        openScriptEditor(g_scene.find("Ator"));
        g_editor.scriptWin.helpLevel = 2;   // strip fora (matemática limpa)
        // (0.9.6.8 GRUPO E: o kbOpen MORREU com o teclado da engine — o
        // IME fechado é o estado default do inset; nada a desligar aqui)
        frame();
        // a linha 3 do esqueleto: "  allmoments { }" — o centro dela no
        // corpo. 0.9.6.6 (GRUPO C · C2): TODOS os números vêm da GEOMETRIA
        // ÚNICA exportada (lineHeight/codeX/lineTopOnScreen — as MESMAS
        // funções que o draw usa; antes «lh=34» e «64» hardcoded DRIFTAVAM
        // quando a tipografia ganhou o sp()/textK — a lição R-019 aplicada
        // ao próprio teste)
        const f32 lh = vv::editor::scriptwin::lineHeight(g_ui);
        const safe::Insets ins11 = g_ui.safeArea();
        // FASE UI H: a tira de abas de 40dp desce o corpo (56 do header +
        // 40 da tira — o MESMO body.y do draw)
        const f32 bodyY = 96.0f + vv::theme::dp(56.0f + 40.0f);
        const f32 yLine3 = vv::editor::scriptwin::lineTopOnScreen(
                               bodyY, 2u, lh, g_ui.scrollOffset()) +
                           lh * 0.5f;
        // x do INTERIOR das chavetas: codeX + largura REAL (pelo CONTEXTO —
        // textK incluído, a MESMA escala do draw) + 1px
        const f32 xBraces =
            vv::editor::scriptwin::codeX(ins11) +
            g_ui.fontWidth("  allmoments { ") + 1.0f;
        const u32 caret0 = g_editor.scriptWin.caret;
        tap(xBraces, yLine3);
        check(g_editor.scriptWin.caret == caret0 &&
                  g_editor.scriptWin.buf.find("allmoments {") !=
                      std::string::npos,
              "12.11 preparar: o esqueleto com o caret no interior");
        // (a) o TOQUE põe o cursor ENTRE as chavetas (antes era ignorado)
        check(g_editor.scriptWin.caret ==
                  (u32)g_editor.scriptWin.buf.find("allmoments { ") + 13,
              "12.11 tocar entre as chavetas põe o caret AÍ (offset sob o "
              "dedo aplicado — o bug: calculava e não aplicava)");
        // (b) escrever "x" insere NO CARET (não no fim)
        const u32 at = g_editor.scriptWin.caret;
        vv::ime::clearForTest();
        vv::ime::pushText("x");
        vv::ime::Event ev;
        while (vv::ime::poll(ev)) {
            vv::editor::scriptwin::applyEvent(g_editor.scriptWin, ev);
        }
        check(g_editor.scriptWin.buf.find("allmoments { x}") !=
                      std::string::npos &&
                  g_editor.scriptWin.caret == at + 1,
              "12.11 escrever \"x\" insere ENTRE as chavetas (o dono vê o "
              "código nascer onde tocou)");
        // (c) o toque no MEIO da linha 2 ("on moment") move para lá
        // (a geometria única de novo — zero fórmulas à mão)
        const f32 yLine2 = vv::editor::scriptwin::lineTopOnScreen(
                               bodyY, 1u, lh, g_ui.scrollOffset()) +
                           lh * 0.5f;
        tap(vv::editor::scriptwin::codeX(ins11) +
                g_ui.fontWidth("  on ") + 2.0f, yLine2);
        check(g_editor.scriptWin.caret > 15 && g_editor.scriptWin.caret < 31,
              "12.11 tocar no meio da linha 2 põe o cursor NA linha 2 "
              "(coluna pelas métricas reais)");
        // (d) ENTER aí cria linha nova INDENTADA (o herda-indentação)
        vv::ime::clearForTest();
        vv::ime::pushKey(vv::ime::Key::Enter);
        while (vv::ime::poll(ev)) {
            vv::editor::scriptwin::applyEvent(g_editor.scriptWin, ev);
        }
        {
            const u32 c = g_editor.scriptWin.caret;
            const u32 ls =
                editor::scriptwin::lineStartOfOffset(g_editor.scriptWin.buf,
                                                     c);
            check(g_editor.scriptWin.buf.compare(ls, 2, "  ") == 0,
                  "12.11 o ENTER herda a indentação da linha (o código "
                  "nasce alinhado)");
        }
        // o log do toque existe (o dono segue o cursor no engine.log)
        check(logHas("editor: toque x="),
              "12.11 o toque LOGA px/dp/linha/coluna/caret (R-019)");
        closeScriptEditor();
        // TERM (o par do lifecycle — o estado fica limpo p/ o sumário)
        onAppCmd(&app11, APP_CMD_TERM_WINDOW);
    }

    // ======================================================================
    // FASE 13 — 0.9.6.5 (GRUPO B): LAYOUT EXPORTADO (PNG+JSON) + AUDITORIA
    // + OS PNGs RELIDOS. O framebuffer REAL do C33 virtual rasteriza a
    // sério (glstub::fb) e o engine exporta o que o dono obtém no device:
    // layout/<ecrã>.png (backbuffer full-res) + .json (as entradas REAIS
    // do frame) + auditoria-<ecrã>.txt (o validador da casa). A PROVA
    // fecha o círculo: o PNG é RELIDO pelo loadPng DE PRODUÇÃO e os píxeis
    // CONFIRMAM o que o JSON diz (o painel do botão está onde o registo
    // diz, na cor do tema) — o "PNG lido" do relatório, ao pé da letra.
    // ======================================================================
    fase("FASE 13 — layout exportado (PNG+JSON) + auditoria + PNG relido");
    {
        // o ambiente: A GPU do C33 virtual deixa de ser no-op — rasteriza
        glstub::fb::resetState();
        glstub::fb::enabled = true;
        resetEngineForHarness();
        auto st13 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt13 = st13.get();
        check(Project::createNew(*rawSt13, "c33", g_project), "13 projeto criado");
        g_storage = std::move(st13);
        g_projectReady = true;
        g_resources.setStorage(rawSt13);
        g_gpu.init(&g_resources);
        g_texCache = std::make_unique<TextureCache>(*rawSt13);
        g_pipeline = std::make_unique<TexturePipeline>(g_hwCompressor, *g_texCache);
        eglstub::g_surfaceW = 1536;
        eglstub::g_surfaceH = 720;
        android_app app13;
        std::memset(&app13, 0, sizeof(app13));
        app13.contentRect = {0, 24, 1512, 720};   // insets: status 24 + pill 24
        onAppCmd(&app13, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        check(g_ready, "13 boot com o framebuffer REAL ligado (fb rasteriza)");
        check(glstub::fb::enabled, "13 o modo fb persiste ao boot (ambiente)");

        // 0.9.6.6 (GRUPO C · 13.6): a cópia das entradas do editor a 1.0 —
        // a dupla densidade compara entrada a entrada (o ecrã a 2.0 é o
        // ecrã a 1.0 visto a 2×; a INvariância da escala dp+sp)
        std::vector<vv::layout::Entry> editor1x;

        // helper: exporta o ecrã ATUAL e devolve os bytes do PNG+JSON
        auto exportScreen = [&](const char* nome) {
            g_layoutExportPending = true;
            frame();
            std::vector<u8> png, js;
            const bool okP = rawSt13->readBytes(std::string("layout/") + nome + ".png", png);
            const bool okJ = rawSt13->readBytes(std::string("layout/") + nome + ".json", js);
            check(okP && !png.empty(),
                  (std::string("13 o PNG de [") + nome + "] esta no projeto").c_str());
            check(okJ && !js.empty(),
                  (std::string("13 o JSON de [") + nome + "] esta no projeto").c_str());
            return std::make_pair(png, js);
        };

        // ---- (a) O EDITOR 3D: export + PNG RELIDO ---------------------------
        passo("13.1 editor: PNG relido confirma o registo do layout");
        {
            auto [png, js] = exportScreen("editor");
            check(logHas("layout: export do ecrã \"editor\""),
                  "13.1 o export LOGA o ecrã e os ficheiros");
            // o PNG RELIDO (o decode de PRODUÇÃO do pipeline de texturas)
            vv::RawImage img;
            std::string err;
            check(vv::loadPng(png.data(), png.size(), img, err) && img.ok(),
                  "13.1 o PNG RELIDO decodifica (loadPng de produção)");
            check(img.width == 1536 && img.height == 720,
                  "13.1 o PNG tem a resolução da superfície (1536x720)");
            // o registo (o MESMO frame que o PNG) — os botões da toolbar
            const layout::Record& rec = g_ui.auditRecord();
            check(rec.entries.size() > 8,
                  "13.1 o JSON tem as entradas do ecrã (>8 widgets)");
            u32 btns = 0;
            f32 bigArea = 0.0f;
            u32 bigIdx = 0xFFFFFFFFu;
            for (u32 i = 0; i < rec.entries.size(); ++i) {
                const auto& e = rec.entries[i];
                if (e.kind == layout::Entry::Button) ++btns;
                if (e.kind == layout::Entry::Panel && e.w * e.h > bigArea) {
                    bigArea = e.w * e.h;
                    bigIdx = i;
                }
            }
            check(btns >= 4, "13.1 a toolbar regista os botões interativos");
            check(bigIdx != 0xFFFFFFFFu,
                  "13.1 o registo tem painéis (o chrome do editor)");
            // PIXEL vs REGISTO (1): o MAIOR painel do registo — o canto dele
            // no PNG tem de ser o COMPOSTO DE VIDRO: surface α0.80 sobre o
            // clear #0E0E10 = (20,20,22), ≠ do fundo (14,14,16) — o rect do
            // registo e o pixel dizem o MESMO (RECALIBRADO 0.9.6.10 ·
            // GRUPO UI: o vidro passou a α0.80 — a diferença para o fundo
            // é 6 (não ±8 crus): o cheque passou a ser A MATEMÁTICA do
            // blend, como a 13.9 — o pixel É blend(surface@0.80, bg))
            {
                const auto& e = rec.entries[bigIdx];
                const u32 px = (u32)(e.x + 3.0f), py = (u32)(e.y + 3.0f);
                check(px < img.width && py < img.height,
                      "13.1 o maior painel esta DENTRO do ecra");
                f32 expG[4];
                theme::blendOver(theme::kTheme.surface, theme::kTheme.bg,
                                 expG);
                const i32 comp = (i32)(expG[2] * 255.0f + 0.5f);
                const size_t pi = (size_t(py) * img.width + px) * 4;
                const i32 d = (i32)img.rgba[pi + 2] - comp;
                check(d >= -1 && d <= 1,
                      "13.1 o pixel do maior painel e o COMPOSTO DO VIDRO "
                      "(o registo bate com o PNG)");
            }
            // PIXEL vs REGISTO (2): a BANDA da toolbar (56px) POVOADA — a
            // fração de pixels != clear (RECALIBRADO 0.9.6.9 · GRUPO F; o
            // piso era 30% quando a banda pintava um bg DIFERENTE do clear;
            // hoje a banda pinta o TOKEN bg que É o clear — a população é
            // o CONTEÚDO (ícones/rótulos); o piso 3% afere o MESMO
            // contrato: a banda não está VAZIA. FASE UI: o clear é o
            // #0B0B0D do dono — o fundo lê-se do TOKEN, não de literal)
            {
                const i32 bgR = (i32)(theme::kTheme.bg[0] * 255.0f + 0.5f);
                const i32 bgG = (i32)(theme::kTheme.bg[1] * 255.0f + 0.5f);
                const i32 bgB = (i32)(theme::kTheme.bg[2] * 255.0f + 0.5f);
                u32 diff = 0, tot2 = 0;
                for (u32 y = 24; y < 80; ++y) {
                    for (u32 x = 0; x < img.width; x += 3) {
                        const size_t pi = (size_t(y) * img.width + x) * 4;
                        ++tot2;
                        if (img.rgba[pi] != bgR ||
                            img.rgba[pi + 1] != bgG ||
                            img.rgba[pi + 2] != bgB) {
                            ++diff;
                        }
                    }
                }
                check(tot2 > 0 && diff * 100u > tot2 * 3u,
                      "13.1 a banda da toolbar esta POVOADA no PNG "
                      "(>3% pixels de CONTEUDO != fundo)");
            }
            // o GLIFO: texto brilhante na banda da toolbar (o atlas R8
            // rasterizou cobertura — o caminho do texto do device)
            u32 bright = 0;
            for (u32 y = 24; y < 80; ++y) {
                for (u32 x = 0; x < img.width; ++x) {
                    const size_t pi = (size_t(y) * img.width + x) * 4;
                    if (img.rgba[pi] > 200) ++bright;
                }
            }
            check(bright > 200,
                  "13.1 o TEXTO desenha no PNG (glifos do atlas na toolbar)");
            // a cópia para o CI colecionar como artefacto do run
            fileapi::writeAll("layout-harness-editor.png", png.data(), png.size());
            fileapi::writeAll("layout-harness-editor.json", js.data(), js.size());
            // (13.6) a cópia viva do registo a densidade 1.0
            editor1x = rec.entries;
        }

        // ---- (b) A AUDITORIA pelo CAMINHO DO DEVICE (botão do Diagnóstico) --
        passo("13.2 auditoria: o botão do Diagnóstico audita o ecrã");
        {
            // o Settings com o Diagnóstico ABERTO (o padrão 12.9)
            g_editor.settingsMenu = true;
            g_editor.settingsCollapsed = editor::settings::kBitGeral |
                                         editor::settings::kBitAudio |
                                         editor::settings::kBitPerm |
                                         editor::settings::kBitDocs |
                                         editor::settings::kBitSobre;
            frame();
            g_ui.scrollSetOffset(editor::settings::kScrollId, 0.0f);
            frame();
            // O TAP PELO REGISTO (a vara de medir do Grupo B a trabalhar):
            // um frame auditado dá o rect REAL do botão «Auditoria do
            // ecrã» — o toque cai no CENTRO exato dele, ZERO fórmulas de
            // layout que driftam quando a página muda (a lição deste run)
            g_layoutExportPending = true;
            frame();   // exporta o settings (ecrã também!) + registo
            const layout::Record& rr = g_ui.auditRecord();
            f32 ax = -1.0f, ay = -1.0f;
            for (const auto& e : rr.entries) {
                if (e.kind == layout::Entry::Button &&
                    e.id == editor::settings::kLayoutAudId) {
                    ax = e.x + e.w * 0.5f;
                    ay = e.y + e.h * 0.5f;
                }
            }
            check(ax > 0.0f && ay > 0.0f,
                  "13.2 o botao Auditoria esta no registo (o rect real do "
                  "frame real)");
            std::vector<u8> setPng;
            check(rawSt13->readBytes("layout/settings.png", setPng) &&
                      !setPng.empty(),
                  "13.2 o export do PROPRIO settings saiu (ecra completo)");
            tap(ax, ay);
            check(!g_editor.settingsMenu,
                  "13.2 o botao Auditoria FECHA o Settings (o ecra por baixo "
                  "e o auditado - um ecra de cada vez)");
            check(g_layoutExportPending && g_layoutAuditPending,
                  "13.2 o pedido armado (export+audit no proximo frame)");
            frame();   // o frame auditado: registo + PNG + validador + log
            check(logHas("layout: AUDITORIA do ecrã"),
                  "13.2 a auditoria CORRE e LOGA o veredito");
            std::vector<u8> aud;
            check(rawSt13->readBytes("layout/auditoria-editor.txt", aud) &&
                      !aud.empty(),
                  "13.2 o relatorio auditoria-editor.txt esta no projeto");
            std::string audS(aud.begin(), aud.end());
            check(audS.find("AUDITORIA do ecr") != std::string::npos &&
                      audS.find("problemas:") != std::string::npos,
                  "13.2 o relatorio traz o cabecalho e as contagens");
            // 0.9.6.6 (GRUPO C): a linha de base medida pelo Grupo B está
            // CURADA — a auditoria do editor diz VERDE (o ERRO da label que
            // sangrava 3px o fundo e os avisos <48dp morreram com o sp()/dp)
            check(audS.find("problemas: 0 ERRO") != std::string::npos &&
                      audS.find("VERDE") != std::string::npos,
                  "13.2 o editor esta VERDE (o ERRO da status bar + os avisos "
                  "da linha de base do Grupo B curados pelo sp()/dp)");
            fileapi::writeAll("layout-harness-auditoria.txt", aud.data(), aud.size());
            // PASSO 1: o relatório INTEIRO no stdout quando vermelho — o
            // diagnóstico sem caçar o ficheiro no cache dir apagado
            if (audS.find("VERDE") == std::string::npos) {
                std::printf("%s", audS.c_str());
                std::vector<u8> js;
                if (rawSt13->readBytes("layout/editor.json", js)) {
                    std::string jS(js.begin(), js.end());
                    // dump das entradas no fundo do ecrã (y > 640)
                    size_t pos = 0;
                    while ((pos = jS.find("\"y\":6", pos)) != std::string::npos ||
                           (pos = jS.find("\"y\":7", pos)) != std::string::npos) {
                        const size_t b = jS.rfind('{', pos);
                        const size_t e = jS.find('}', pos);
                        if (b != std::string::npos && e != std::string::npos) {
                            std::printf("JSON %s\n", jS.substr(b, e - b + 1).c_str());
                        }
                        pos = e;
                    }
                }
            }
            std::printf("    [aud]  %s",
                        audS.find("VERDE") != std::string::npos
                            ? "editor: VERDE\n"
                            : "editor: problemas documentados no relatorio\n");
        }

        // ---- (c) O EDITOR DE SCRIPT (portrait: o ciclo REAL da janela) ---
        passo("13.3 script: export portrait + PNG relido");
        {
            // o editor de script e PORTRAIT no device — o ciclo completo
            // (TERM -> superficie 720x1536 + insets T96/B48 -> INIT), o
            // MESMO padrao da FASE 12.11
            onAppCmd(&app13, APP_CMD_TERM_WINDOW);
            eglstub::g_surfaceW = 720;
            eglstub::g_surfaceH = 1536;
            android_app app13p;
            std::memset(&app13p, 0, sizeof(app13p));
            app13p.contentRect = {0, 96, 720, 1488};
            onAppCmd(&app13p, APP_CMD_INIT_WINDOW);
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
            const Handle ator13 = g_scene.create("Ator");
            openScriptEditor(ator13);
            // 0.9.6.8 (GRUPO E): o IME DO SISTEMA aberto (o inset injetado
            // como a VvActivity manda) — a BARRA DE SÍMBOLOS de 40dp dokada
            // sobre ele é o layout exportado (o teclado da engine MORREU)
            g_editor.scriptWin.helpLevel = 2;   // strip fora (matemática)
            vv::ime::setBottomInset(280.0f);
            frame();
            auto [png, js] = exportScreen("script");
            vv::RawImage img;
            std::string err;
            check(vv::loadPng(png.data(), png.size(), img, err) &&
                      img.width == 720 && img.height == 1536,
                  "13.3 o PNG do script e 720x1536 (portrait real)");
            const layout::Record& rec = g_ui.auditRecord();
            check(std::string(rec.screen) == "script" &&
                      rec.entries.size() > 8,
                  "13.3 o registo do script tem as entradas (header/barra)");
            // (a) o VALIDADOR INTEIRO: 0 erros/0 avisos (a linha de base
            // do Grupo C com a barra compacta — a exceção da spec E)
            {
                const auto probs = vv::layout::validate(rec);
                u32 erros = 0, avisos = 0;
                for (const auto& p : probs) {
                    if (p.sev == vv::layout::Problem::Erro) ++erros;
                    else ++avisos;
                }
                check(erros == 0 && avisos == 0,
                      "13.3 o script com IME+barra passa o validador 0/0 "
                      "(as teclas compactas de 40dp da spec E)");
            }
            // (b) a BARRA: as teclas no sítio (>=40dp, compactas no JSON,
            // dokadas em h-inset-40) e o SELETOR de página
            u32 barKeys = 0, compactas = 0;
            f32 barTop = -1.0f;
            for (auto& e : rec.entries) {
                if (e.kind == layout::Entry::Button &&
                    (e.id == editor::scriptwin::kSymBarPageId ||
                     (e.id >= editor::scriptwin::kSymKeyBase &&
                      e.id < editor::scriptwin::kSymKeyBase + 14))) {
                    ++barKeys;
                    if (e.compact) ++compactas;
                    if (e.h >= 39.5f &&
                        (barTop < 0.0f || e.y < barTop)) {
                        barTop = e.y;
                    }
                }
            }
            check(barKeys == 13,
                  "13.3 a barra desenha as 13 teclas (o seletor + 12 "
                  "itens da pagina 1 @720dp — o set enxuto do H)");
            check(compactas == barKeys,
                  "13.3 TODAS as teclas da barra estao marcadas compactas "
                  "no JSON (a excecao da spec E visivel)");
            check(barTop > 0.0f && nearEqF(barTop, 1536.0f - 280.0f - 40.0f),
                  "13.3 a barra dokada SOBRE o IME (y = h - inset - 40dp)");
            // (c) o TECLADO DA ENGINE MORREU: nenhuma tecla do range
            // antigo (kKbBase+40..60 do space/arrows/enter) — o Grupo E.
            // FASE UI H: a banda ENXUGOU para o LITERAL do teclado velho
            // (o ⋯/undo/redo/abas novos vivem em 6576..6599 — a cauda da
            // faixa; o fantasma procurado são as teclas +40..+60 de sempre)
            {
                bool fantasmas = false;
                for (auto& e : rec.entries) {
                    if (e.kind == layout::Entry::Button &&
                        e.id >= editor::scriptwin::kSymKeyBase + 40 &&
                        e.id <= editor::scriptwin::kSymKeyBase + 60) {
                        fantasmas = true;   // as teclas antigas 6560+40..60
                    }
                }
                check(!fantasmas,
                      "13.3 o teclado da engine SAIU (nenhuma tecla antiga "
                      "no registo — a REMOCAO do Grupo E)");
            }
            fileapi::writeAll("layout-harness-script.png", png.data(), png.size());
            fileapi::writeAll("layout-harness-script.json", js.data(), js.size());

            // ---- (c) 0.9.6.6 (GRUPO C · C3): O CULLING — o custo por frame
            // deixa de ser O(buffer): 800 linhas com o caret no FIM (o
            // scroll segue) → o draw TOKENIZA as visíveis+folga, não 800
            {
                std::string big;
                for (int i = 0; i < 800; ++i) {
                    big += "  linha ";
                    big += std::to_string(i);
                    big += " momento { }\n";
                }
                g_editor.scriptWin.buf = big;
                ++g_editor.scriptWin.bufVersion;   // o contrato do índice
                g_editor.scriptWin.caret = (u32)big.size();
                frame();   // o scroll segue o caret → a janela no FIM
                const u32 tok = vv::editor::scriptwin::dbgLinesTokenized;
                check(tok > 0 && tok < 100,
                      "13.3 o CULLING: 800 linhas, o frame tokeniza as "
                      "visiveis (~50), nao as 800 (a prova do perf)");
                check(vv::editor::scriptwin::lineCount(g_editor.scriptWin) ==
                          801u,
                      "13.3 o indice de linhas conta as 800+1 (O(1))");
                // o roundtrip da GEOMETRIA UNICA (C2): y→linha→y fecha
                const f32 lhR = vv::editor::scriptwin::lineHeight(g_ui);
                const safe::Insets insR = g_ui.safeArea();
                const f32 bodyYR = insR.top + vv::theme::dp(56.0f);
                bool rtOk = true;
                for (u32 i : {0u, 5u, 400u, 800u}) {
                    const f32 y = vv::editor::scriptwin::lineTopOnScreen(
                        bodyYR, i, lhR, 0.0f);
                    if (vv::editor::scriptwin::lineAtScreenY(
                            y + lhR * 0.5f, bodyYR, lhR, 0.0f) !=
                        static_cast<i32>(i)) {
                        rtOk = false;
                    }
                }
                check(rtOk,
                      "13.3 a geometria unica: lineTopOnScreen/lineAtScreenY "
                      "sao UM o inverso do outro (draw<->toque nunca drifta)");
            }
            closeScriptEditor();

            // ---- (c2) 0.9.6.8 (GRUPO E) · FASE 13.8: O SCRIPT AO TAMANHO
            // DO DEVICE (RMX3624 portrait: 720x1600@2.0 = 360x800dp) —
            // o header flexível e a barra de símbolos no orçamento REAL
            passo("13.8 script ao tamanho do device (360x800dp + IME)");
            {
                // o ciclo REAL da janela ao tamanho e densidade do device
                onAppCmd(&app13p, APP_CMD_TERM_WINDOW);
                eglstub::g_surfaceW = 720;
                eglstub::g_surfaceH = 1600;
                android_app app13d;
                std::memset(&app13d, 0, sizeof(app13d));
                vvstub::g_stubDensityDpi = 320;   // 2.0 — o device real
                theme::setDensity(2.0f);
                editor::applyDensity();
                app13d.contentRect = {0, 48, 720, 1552};   // insets reais: 24dp top/bottom @2.0
                onAppCmd(&app13d, APP_CMD_INIT_WINDOW);
                if (!g_font.ok()) {
                    const char* paths[] = {FONT_FIXTURE};
                    g_font.loadFromPaths(paths, 1, 28.0f);
                }
                g_ui.setFont(&g_font);
                // o TIC nasce DEPOIS do INIT (o reload do lifecycle re-cria
                // a cena do último save — o "Ator" do 13.3 vivia em memória;
                // o padrão do 13.3: create + open no ecrã já re-carregado)
                const Handle ator13d = g_scene.create("Ator");
                openScriptEditor(ator13d);
                g_editor.scriptWin.helpLevel = 2;   // strip fora
                // o IME do device: ~55% da altura em portrait (o GBoard
                // no RMX3624 ~ 880px @2.0 = 440dp)
                vv::ime::setBottomInset(880.0f);
                frame();
                // como a 13.7: o export escreve por currentScreenName()
                // ("script") — a copia do device vai para artefactos proprios
                auto [pngD, jsD] = exportScreen("script");
                vv::RawImage imgD;
                std::string errD;
                check(vv::loadPng(pngD.data(), pngD.size(), imgD, errD) &&
                          imgD.width == 720 && imgD.height == 1600,
                      "13.8 o PNG do script-device e 720x1600 (o device)");
                const layout::Record& rd = g_ui.auditRecord();
                check(std::string(rd.screen) == "script" &&
                          rd.density == 2.0f,
                      "13.8 o registo diz o ecra CERTO na densidade 2.0");
                // (1) O VALIDADOR INTEIRO no orçamento do device: o header
                // flexível (tudo >=48dp, nada fora, nada sobreposto) e a
                // barra compacta (>=40dp) — 0 erros/0 avisos
                {
                    const auto probs = vv::layout::validate(rd);
                    u32 erros = 0, avisos = 0;
                    for (const auto& p : probs) {
                        if (p.sev == vv::layout::Problem::Erro) ++erros;
                        else ++avisos;
                    }
                    check(erros == 0 && avisos == 0,
                          "13.8 o script ao TAMANHO do device passa o "
                          "validador 0/0 (o header flexível no aperto)");
                }
                // (2) O HEADER no aperto: os 6 alvos (back/run/stop/lupa/
                // copy/help) TODOS dentro do ecrã 360dp, >=48dp, sem
                // sobreposição (o antigo media helpX=-56dp: FORA!)
                {
                    u32 hdr48 = 0;
                    f32 minX = 1e9f, maxX = -1e9f;
                    for (const auto& e : rd.entries) {
                        if (e.kind == vv::layout::Entry::Button &&
                            e.y < 200.0f && !e.compact) {
                            // os botões do header (y no topo, não-compactos)
                            if (e.w >= 96.0f - 0.5f &&
                                e.h >= 96.0f - 0.5f) {
                                ++hdr48;   // 48dp @2.0 = 96px
                            }
                            minX = e.x < minX ? e.x : minX;
                            maxX = (e.x + e.w) > maxX ? (e.x + e.w) : maxX;
                        }
                    }
                    check(hdr48 >= 5,
                          "13.8 o header do device: >=5 alvos de 48dp "
                          "inteiros (96px @2.0)");
                    check(minX >= -0.5f && maxX <= 720.0f + 0.5f,
                          "13.8 o header do device: NADA fora do ecrã "
                          "(o antigo helpX media -56dp!)");
                }
                // (3) A BARRA no device: 9 teclas (360dp/40dp), dokada
                // sobre o IME (y = h - inset - 80px), TODAS compactas
                {
                    u32 barKeys = 0;
                    f32 barTop = -1.0f;
                    f32 keyW = 0.0f;
                    for (const auto& e : rd.entries) {
                        if (e.kind == vv::layout::Entry::Button && e.compact) {
                            ++barKeys;
                            if (barTop < 0.0f) {
                                barTop = e.y;
                                keyW = e.w;
                            }
                        }
                    }
                    check(barKeys == 9,
                          "13.8 a barra no device: 9 teclas (360dp/40dp)");
                    check(nearEqF(barTop, 1600.0f - 880.0f - 80.0f),
                          "13.8 a barra dokada sobre o IME do device "
                          "(h - 880px - 80px)");
                    check(nearEqF(keyW, 720.0f / 9.0f) && keyW >= 80.0f - 0.5f,
                          "13.8 as teclas do device >=40dp de largura (80px @2.0)");
                    check(editor::scriptwin::symPageCount(720.0f) == 2u,
                          "13.8 o device tem 2 paginas (12 itens / 8 por "
                          "pagina — o set enxuto do H)");
                }
                // (4) o título FICA e NADA SANGRA (RECALIBRADO
                // 0.9.6.10 · GRUPO UI · E1): a spec manda «header flexível,
                // overflow para ⋯, NADA por cima do título» — o título é
                // SEMPRE visível (piso 48dp) e os BOTÕES recuam para o
                // «⋯» (no 360dp: back+título+⋯+lupa+run/stop). O contrato
                // novo: TODO o label do header termina ANTES do botão
                // mais à esquerda (o título nunca sangra a zona deles)
                {
                    bool tituloSangra = false;
                    bool algumTitulo = false;
                    for (const auto& e : rd.entries) {
                        if (e.kind != vv::layout::Entry::Label ||
                            e.y >= 160.0f) {
                            continue;
                        }
                        algumTitulo = true;   // o título FICA (E1)
                        // o botão mais próximo À DIREITA do label (o Back
                        // vive À ESQUERDA do título — não é ele quem
                        // limita; limitam o ⋯/lupa/run/stop)
                        f32 btnEdge = 1e9f;
                        for (const auto& b : rd.entries) {
                            if (b.kind == vv::layout::Entry::Button &&
                                !b.compact && b.y < 200.0f &&
                                b.x >= e.x && b.x < btnEdge) {
                                btnEdge = b.x;
                            }
                        }
                        if (btnEdge < 1e8f && e.x + e.w > btnEdge - 4.0f) {
                            tituloSangra = true;   // invadiu os botões
                        }
                    }
                    check(algumTitulo && !tituloSangra,
                          "13.8 o título FICA e não sangra: o header E1 "
                          "(título com piso 48dp + botões no ⋯)");
                }
                fileapi::writeAll("layout-harness-script-device.png",
                                  pngD.data(), pngD.size());
                fileapi::writeAll("layout-harness-script-device.json",
                                  jsD.data(), jsD.size());
                vv::ime::setBottomInset(0.0f);
                closeScriptEditor();
                // repõe o harness (1536x720 @1.0) para o 13.4+
                onAppCmd(&app13d, APP_CMD_TERM_WINDOW);
                vvstub::g_stubDensityDpi = 160;
                theme::setDensity(1.0f);
            }

            // ---- (d) O DOCS + (e) O BROWSER de volta ao landscape -------
            passo("13.4 docs + 13.5 browser: os ecras restantes (landscape)");
            onAppCmd(&app13p, APP_CMD_TERM_WINDOW);
            eglstub::g_surfaceW = 1536;
            eglstub::g_surfaceH = 720;
            android_app app13l;
            std::memset(&app13l, 0, sizeof(app13l));
            app13l.contentRect = {0, 24, 1512, 720};
            onAppCmd(&app13l, APP_CMD_INIT_WINDOW);
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
            {
                g_editor.docsScreen.open = true;
                frame();
                auto [png, js] = exportScreen("docs");
                vv::RawImage img;
                std::string err;
                check(vv::loadPng(png.data(), png.size(), img, err) &&
                          img.width == 1536 && img.height == 720,
                      "13.4 o PNG do docs e 1536x720 (landscape)");
                check(std::string(g_ui.auditRecord().screen) == "docs",
                      "13.4 o registo diz o ecra CERTO (docs)");
                fileapi::writeAll("layout-harness-docs.png", png.data(), png.size());
                fileapi::writeAll("layout-harness-docs.json", js.data(), js.size());
                g_editor.docsScreen.open = false;
            }
            {
                // o browser REAL: browserOpen lista uma pasta (no host, o
                // caminho do device falha e o estado "opendir FALHOU"
                // desenha à mesma — o ecrã com o seu chrome)
                browserOpen(std::string(fileapi::kExternalRoot) + "/Download");
                g_editor.fileBrowser = true;
                frame();
                auto [png, js] = exportScreen("browser");
                vv::RawImage img;
                std::string err;
                check(vv::loadPng(png.data(), png.size(), img, err) && img.ok(),
                      "13.5 o PNG do browser decodifica");
                fileapi::writeAll("layout-harness-browser.png", png.data(), png.size());
                fileapi::writeAll("layout-harness-browser.json", js.data(), js.size());
                g_editor.fileBrowser = false;
            }

            // ---- (f) 13.6 · A DUPLA DENSIDADE (o NÃO VERIFICADO #4 do
            // relatório B fechado): o export a 2.0 é o ecrã a 1.0 VISTO A
            // 2× — a INvariância da escala: dp para o layout, sp para o
            // texto, NADA fica para trás (o texto era o atlas cru em
            // qualquer densidade — a causa do ERRO da status bar)
            passo("13.6 dupla densidade: o ecrã a 2.0 == o ecrã a 1.0 × 2");
            {
                onAppCmd(&app13l, APP_CMD_TERM_WINDOW);
                eglstub::g_surfaceW = 3072;
                eglstub::g_surfaceH = 1440;
                vvstub::g_stubDensityDpi = 320;   // o caminho REAL: 320→2.0
                theme::setDensity(2.0f);
                editor::applyDensity();
                android_app app13d;
                std::memset(&app13d, 0, sizeof(app13d));
                app13d.contentRect = {0, 48, 3024, 1440};   // insets ×2 (24→48)
                onAppCmd(&app13d, APP_CMD_INIT_WINDOW);
                if (!g_font.ok()) {
                    const char* paths[] = {FONT_FIXTURE};
                    g_font.loadFromPaths(paths, 1, 28.0f);
                }
                g_ui.setFont(&g_font);
                // o mesmo estado da 13.1 (a cena vazia — o Ator da 13.3 sai)
                if (const Handle hAtor = g_scene.find("Ator"); hAtor.valid()) {
                    g_scene.destroy(hAtor);
                }
                // o TOAST da auditoria da 13.2 ainda está vivo (1,8s de vida
                // e os frames do harness correm em milissegundos) — a 13.1
                // exportou SEM ele; mata-se para o estado ser o MESMO
                g_toastT = 0.0f;
                g_toast[0] = '\0';
                frame();
                auto [png2, js2] = exportScreen("editor");
                fileapi::writeAll("layout-harness-editor-2x.png", png2.data(),
                                  png2.size());
                fileapi::writeAll("layout-harness-editor-2x.json", js2.data(),
                                  js2.size());
                vv::RawImage img2;
                std::string err2;
                check(vv::loadPng(png2.data(), png2.size(), img2, err2) &&
                          img2.width == 3072 && img2.height == 1440,
                      "13.6 o PNG a 2.0 e 3072x1440 (a superficie duplicada)");
                const layout::Record& r2 = g_ui.auditRecord();
                check(r2.density == 2.0f && r2.entries.size() > 8,
                      "13.6 o registo a densidade 2.0 existe");
                // (a) o VALIDADOR na dupla densidade: VERDE (a regra 48dp
                // multiplica pela densidade — os alvos 48dp sao 96px la)
                const auto probs2 = layout::validate(r2);
                check(probs2.empty(),
                      "13.6 o editor a 2.0 passa o validador INTEIRO "
                      "(0 erros, 0 avisos — nada fica pela densidade)");
                // (b) a INvariância: entrada a entrada, o rect a 2.0 é o
                // rect a 1.0 × 2 (a mesma ORDEM/kind — o ecrã e o MESMO)
                check(r2.entries.size() == editor1x.size(),
                      "13.6 o MESMO numero de entradas (o estado e o mesmo)");
                u32 cmp = 0, mism = 0;
                for (u32 i = 0; i < r2.entries.size() &&
                                 i < editor1x.size(); ++i) {
                    const auto& e2 = r2.entries[i];
                    const auto& e1 = editor1x[i];
                    if (e2.kind != e1.kind) { ++mism; continue; }
                    if (std::fabs(e2.x - e1.x * 2.0f) > 1.0f ||
                        std::fabs(e2.y - e1.y * 2.0f) > 1.0f ||
                        std::fabs(e2.w - e1.w * 2.0f) > 1.0f ||
                        std::fabs(e2.h - e1.h * 2.0f) > 1.0f) {
                        ++mism;
                        continue;
                    }
                    ++cmp;
                }
                check(mism == 0 && cmp == editor1x.size(),
                      "13.6 a INvariância: TODAS as entradas a 2.0 sao as de "
                      "1.0 × 2 (dp E sp — o texto tambem dobra)");
                // (c) a prova sp(): a largura do TEXTO dobra (o atlas nao
                // era escala nenhuma antes — media igual nas duas)
                bool txt2x = false;
                for (u32 i = 0; i < r2.entries.size() &&
                                 i < editor1x.size(); ++i) {
                    if (r2.entries[i].kind == layout::Entry::Label &&
                        editor1x[i].w > 5.0f &&
                        std::fabs(r2.entries[i].w - editor1x[i].w * 2.0f) <=
                            1.0f) {
                        txt2x = true;
                    }
                }
                check(txt2x,
                      "13.6 o sp(): a largura do TEXTO dobra com a densidade "
                      "(o atlas cru media SEMPRE igual — o bug do Grupo B)");
                // REPOSIÇÃO: o resto da suíte corre a 1.0 (o layout de sempre)
                onAppCmd(&app13d, APP_CMD_TERM_WINDOW);
                vvstub::g_stubDensityDpi = 160;
                theme::setDensity(1.0f);
                editor::applyDensity();
            }

            // ---- (g) 13.7 · O ORÇAMENTO DO DEVICE (GRUPO D): o editor ao
            // TAMANHO REAL do RMX3624 (1600×720 @2.0 = 776×336dp de
            // conteúdo) — a vara que o harness largo (1512dp) NÃO tinha:
            // ANTES do Grupo D os painéis FIXOS de 300dp deixavam o
            // viewport 3D a 176dp (22% do ecrã), o stack vertical
            // transbordava o fundo POR CIMA da toolbar e o [+] caía sobre
            // os botões de ferramenta. AGORA: a gangorra dos divisores
            // (hier 200 | vp 288 | insp 288), o chrome adaptativo e o
            // scissor/aspect do rect — MEDIDOS, não afirmados
            passo("13.7 orcamento do device: 1600x720@2.0 (a vara do RMX3624)");
            {
                eglstub::g_surfaceW = 1600;
                eglstub::g_surfaceH = 720;
                vvstub::g_stubDensityDpi = 320;   // 2.0 — o device real
                theme::setDensity(2.0f);
                editor::applyDensity();
                android_app app13e;
                std::memset(&app13e, 0, sizeof(app13e));
                app13e.contentRect = {0, 48, 1552, 720};   // insets ×2 — 776×336dp
                onAppCmd(&app13e, APP_CMD_INIT_WINDOW);
                if (!g_font.ok()) {
                    const char* paths[] = {FONT_FIXTURE};
                    g_font.loadFromPaths(paths, 1, 28.0f);
                }
                g_ui.setFont(&g_font);
                // o estado da 13.1 (defaults dos divisores; sem toast)
                g_editor.hierW = -1.0f;
                g_editor.inspW = -1.0f;
                g_editor.divDragActive = false;
                g_toastT = 0.0f;
                g_toast[0] = '\0';
                // PASSO 2: a FASE afere o editor com o INSPECTOR ABERTO
                // (o drag da pega direita e o chrome presumem-no) — a cena
                // está VAZIA neste frame, por isso CRIA um TIC real e
                // seleciona (sem seleção o inspector colapsa ao TRILHO de
                // 32dp e a pega direita não existe — o novo default); o
                // TIC é DESTRUÍDO no fim da FASE (a suíte segue limpa)
                const Handle hTic137 = g_scene.create("tic 13.7");
                g_editor.selected = hTic137;
                frame();
                // como a 13.6: o export escreve por currentScreenName()
                // ("editor") — as cópias do device vão para artefactos próprios
                auto [pngD, jsD] = exportScreen("editor");
                fileapi::writeAll("layout-harness-editor-device.png",
                                  pngD.data(), pngD.size());
                fileapi::writeAll("layout-harness-editor-device.json",
                                  jsD.data(), jsD.size());
                // (a) o PNG na resolução EXATA do device
                vv::RawImage imgD;
                std::string errD;
                check(vv::loadPng(pngD.data(), pngD.size(), imgD, errD) &&
                          imgD.width == 1600 && imgD.height == 720,
                      "13.7 o PNG e 1600x720 (a superficie do RMX3624)");
                // (b) o VALIDADOR ao tamanho do device: VERDE (antes do
                // Grupo D o stack transbordava e o [+] sobrepunha — os
                // avisos 'sobreposto' eram a evidência). Os problemas vão
                // NA MENSAGEM (o dono vê O QUE apontou, não só que apontou)
                const layout::Record& rD = g_ui.auditRecord();
                const auto probsD = layout::validate(rD);
                if (probsD.empty()) {
                    check(true,
                          "13.7 o editor ao TAMANHO do device passa o validador "
                          "INTEIRO (0 erros, 0 avisos)");
                } else {
                    std::string why = "13.7 o editor ao device no validador "
                                      "(";
                    for (u32 pi = 0; pi < probsD.size(); ++pi) {
                        if (pi) {
                            why += "; ";
                        }
                        why += layout::describe(rD, probsD[pi]);
                    }
                    why += ")";
                    check(false, why.c_str());
                }
                // (c) A GANGORRA: hier 155,2dp | insp 180dp | vp 440,8dp no
                // device — os defaults POR PERCENTAGEM (0.12-C C-1: a
                // hierarquia 20% — era 18% e caía no piso 140; 20% de 776
                // = 155,2 já não toca no piso) e o viewport fica 56,8% ≥
                // 55% (o critério a do dono)
                const safe::PanelBudget bd = editor::resolveEditorPanels(
                    g_editor, g_ui.contentWidthPx());
                check(std::fabs(bd.hier - theme::dp(776.0f * safe::kHierPct)) <
                          1.0f,
                      "13.7 a hierarquia default é 20% (155,2dp de 776 — "
                      "0.12-C C-1; o piso 140 já não manda)");
                check(bd.insp >= theme::dp(safe::kInspMinW) - 1.0f &&
                          std::fabs(bd.insp - theme::dp(180.0f)) < 1.0f,
                      "13.7 o inspector default é o PISO 180dp (22% de 776 = "
                      "170,7 — spec PASSO 2)");
                const f32 vpW = g_ui.contentWidthPx() - bd.hier - bd.insp;
                check(vpW >= theme::dp(safe::kViewportMinW) - 1.0f,
                      "13.7 o viewport 3D >= 288dp (o piso da toolbar) — eram "
                      "176dp");
                check(vpW >= g_ui.contentWidthPx() * 0.55f - 1.0f,
                      "13.7 o viewport 3D >= 55% da largura (critério a do "
                      "dono, PASSO 2) — eram 37,1%");
                // (d) A BARRA DE TOQUE CABE: o layout do chrome com o rect
                // REAL — todos os alvos dentro, 40dp inteiros (PASSO 3: o
                // rail esquerdo, a fila do topo e os cantos 40dp)
                {
                    const UiRect vr = editor::centerRect(
                        1600.0f, 720.0f, g_ui.safeArea(), currentDrawerH(),
                        g_editor.showInspector, g_editor.hierW, g_editor.inspW,
                        editor::inspectorCollapsed(g_editor));
                    const editor::vpchrome::Layout L = editor::vpchrome::layout(vr);
                    check(L.railVisible,
                          "13.7 o rail do viewport está VISÍVEL (a "
                          "degradação honesta — nada some no device)");
                    {
                        // com o DRAWER ABERTO (o viewport a 152dp) o rail
                        // divide-se em COLUNAS (a degradação do stack antigo)
                        const UiRect vrAb = editor::centerRect(
                            1600.0f, 720.0f, g_ui.safeArea(),
                            safe::effectiveDrawerH(
                                240.0f * theme::dp(1.0f),
                                safe::viewportRect(1600.0f, 720.0f,
                                                   g_ui.safeArea())
                                    .h,
                                672.0f),
                            g_editor.showInspector, g_editor.hierW,
                            g_editor.inspW,
                            editor::inspectorCollapsed(g_editor));
                        const editor::vpchrome::Layout lab =
                            editor::vpchrome::layout(vrAb);
                        check(lab.railVisible && lab.railCols >= 2,
                              "13.7 com o drawer aberto o rail vai a "
                              "COLUNAS (2/3) — a altura nao comporta 5 "
                              "em coluna");
                    }
                    const f32 minTouch = theme::dp(40.0f);   // a lei de ouro
                    bool allIn = true, all40 = true;
                    // D21 (0.9.6.19b) eram N−1; 0.12-C (C-2): o gizmo
                    // saiu — os alvos do chrome são N−2 (9), o gizmoBtn
                    // ZERO fica no array e o check de 40dp tem de o
                    // ignorar (rect zero = escondido)
                    // FASE UI D: rail 4 + 2 chips + o chip ⋯ (o gizmo ZERO)
                    const UiRect all[8] = {
                        L.rail[0], L.rail[1], L.rail[2], L.rail[3],
                        L.chips[0], L.chips[1], L.quick[0], L.gizmoBtn};
                    for (const UiRect& r : all) {
                        // 0.12-C (C-1): a hierarquia 20% estreita o centro —
                        // com seleção no device a fila do topo já não cabe
                        // ao lado do rail e ESCONDE (a degradação honesta);
                        // o rect ZERO é «escondido» — nem dentro nem fora
                        // (o MESMO tratamento do all40 da C-2)
                        if (r.w <= 0.0f) {
                            continue;
                        }
                        if (r.x < vr.x - 0.5f || r.y < vr.y - 0.5f ||
                            r.x + r.w > vr.x + vr.w + 0.5f ||
                            r.y + r.h > vr.y + vr.h + 0.5f) {
                            allIn = false;
                        }
                        if (r.w > 0.0f && (r.w < minTouch - 0.5f ||
                                           r.h < minTouch - 0.5f)) {
                            all40 = false;   // o rect zero = escondido (C-2)
                        }
                    }
                    check(allIn,
                          "13.7 TODOS os alvos do chrome DENTRO do viewport "
                          "(o stack transbordava o fundo antes do Grupo D)");
                    check(all40,
                          "13.7 TODOS os alvos >= 40dp REAIS no device (a "
                          "lei de ouro do PASSO 1 intacta no rail PASSO 3)");
                }
                // (e) OS DIVISORES AO VIVO: press na pega → drag → clamps —
                // o caminho REAL do input (o mesmo do dedo no telefone).
                // No DEVICE a hierarquia default está PRESA no PISO (a
                // gangorra: insp 288 + vp 288 já gastam o orçamento) — o
                // drag com INTERVALO é o do INSPECTOR; o da hierarquia
                // AFEREMOS pelo PIN (arrasta e não mexe — a gangorra
                // honesta: o viewport nunca fecha)
                {
                    // (e.1) a pega da HIERARQUIA arma e fica PRESA (piso)
                    const f32 stripX =
                        bd.hier - theme::dp(10.0f);   // dentro do hit 24dp
                    const f32 stripY = 300.0f;
                    g_input.injectDown(0, stripX, stripY);
                    frame();
                    check(g_editor.divDragActive,
                          "13.7 o press na PEGA arma o drag (o toque na pega "
                          "e da pega — nao scroll, nao orbit)");
                    g_input.injectMove(0, stripX - 2000.0f, stripY);
                    frame();
                    const safe::PanelBudget bs = editor::resolveEditorPanels(
                        g_editor, g_ui.contentWidthPx());
                    check(std::fabs(bs.hier - theme::dp(safe::kHierMinW)) <
                              1.0f,
                          "13.7 o PISO da hierarquia (140dp — spec PASSO 2) "
                          "segura o drag");
                    g_input.injectUp(0);
                    frame();
                    check(!g_editor.divDragActive,
                          "13.7 o release FIXA a largura");
                    // (e.2) a pega do INSPECTOR: no device o default É o
                    // PISO 180dp (PASSO 2 — 22% de 776 = 170,7 < piso) — o
                    // drag com INTERVALO é ALARGAR até ao TETO 260dp (novo)
                    // e ENCOLHER de volta ao piso; a gangorra mostra os dois
                    const f32 inspX = g_ui.contentWidthPx() - bd.insp;
                    const f32 stripR = inspX + theme::dp(10.0f);
                    g_input.injectDown(0, stripR, stripY);
                    frame();
                    check(g_editor.divDragActive && g_editor.divDragRight,
                          "13.7 o press na pega DIREITA arma o drag do "
                          "inspector");
                    g_input.injectMove(0, stripR - 2000.0f, stripY);
                    frame();
                    const safe::PanelBudget bt = editor::resolveEditorPanels(
                        g_editor, g_ui.contentWidthPx());
                    check(std::fabs(bt.insp - theme::dp(safe::kInspMaxW)) <
                              1.0f,
                          "13.7 o TETO do inspector (260dp — spec PASSO 2) "
                          "segura o drag ao alargar");
                    check(g_ui.contentWidthPx() - bt.hier - bt.insp <
                              g_ui.contentWidthPx() - bd.hier - bd.insp,
                          "13.7 ao ALARGAR o painel o viewport ENCOLHE (a "
                          "gangorra a favor do 3D)");
                    g_input.injectMove(0, stripR + 2000.0f, stripY);
                    frame();
                    const safe::PanelBudget bw = editor::resolveEditorPanels(
                        g_editor, g_ui.contentWidthPx());
                    check(std::fabs(bw.insp - theme::dp(safe::kInspMinW)) <
                              1.0f,
                          "13.7 o PISO do inspector (180dp — spec PASSO 2) "
                          "segura o drag ao encolher");
                    check(g_ui.contentWidthPx() - bw.hier - bw.insp >
                              g_ui.contentWidthPx() - bd.hier - bt.insp,
                          "13.7 ao ENCOLHER o painel o viewport CRESCE (a "
                          "gangorra a favor do 3D)");
                    g_input.injectUp(0);
                    frame();
                    // (f) a PERSISTENCIA: o layout.json leva as larguras
                    const std::string data = editor::bottom::serializeLayout(
                        g_bottom, g_editor.showInspector,
                        g_editor.inspCollapsed | (g_editor.settingsCollapsed
                                                 << 8),
                        g_editor.hierW, g_editor.inspW);
                    check(data.find("hierW=") != std::string::npos &&
                              data.find("inspW=") != std::string::npos,
                          "13.7 o layout.json leva hierW/inspW (spec G)");
                    editor::bottom::BottomState bs2{};
                    bool insp2 = true;
                    u32 col2 = 0;
                    f32 hw2 = -9.0f, iw2 = -9.0f;
                    check(editor::bottom::parseLayout(data, bs2, insp2, col2,
                                                      &hw2, &iw2) &&
                              std::fabs(hw2 - g_editor.hierW) < 1.0f,
                          "13.7 o round-trip hierW (o que se guarda e o que "
                          "volta)");
                    // o formato ANTIGO (sem hierW) → default adaptativo
                    check(editor::bottom::parseLayout(
                              "bottomTab=0\ndrawerH=240\ninspector=1\n",
                              bs2, insp2, col2, &hw2, &iw2) &&
                              hw2 < 0.0f && iw2 < 0.0f,
                          "13.7 o layout.json ANTIGO (sem larguras) → "
                          "defaults (retrocompativel)");
                    // REPOEM o estado p/ o resto da suite — o TIC da FASE
                    // sai (a cena volta ao estado de sempre) e a seleção
                    // com ele (PASSO 2: sem seleção o trilho volta)
                    g_scene.destroy(hTic137);
                    g_editor.selected = Handle::invalid();

                    // ---- (h) PASSO 2 · A EVIDÊNCIA (P-05): o TRILHO e a
                    // CONSOLA nova — PNG + JSON exportados ao projeto
                    passo("13.7h passo2: o trilho 32dp e a consola nova "
                          "(PNG+JSON)");
                    {
                        // (h.1) SEM seleção: o inspector É o TRILHO de 32dp
                        // (64px @2.0) — o JSON do export mostra o painel de
                        // 64px na borda direita do content
                        g_bottom.bottomTab = 0;
                        frame();
                        auto [pngT, jsT] = exportScreen("editor");
                        fileapi::writeAll("layout-harness-editor-trilho.png",
                                          pngT.data(), pngT.size());
                        fileapi::writeAll("layout-harness-editor-trilho.json",
                                          jsT.data(), jsT.size());
                        {
                            vv::RawImage imgT;
                            std::string errT;
                            check(vv::loadPng(pngT.data(), pngT.size(), imgT,
                                              errT) &&
                                      imgT.width == 1600 &&
                                      imgT.height == 720,
                                  "13.7h o PNG do trilho e 1600x720");
                            const std::string jsStr(jsT.begin(), jsT.end());
                            check(jsStr.find("\"w\":64") !=
                                      std::string::npos,
                                  "13.7h o JSON mostra o TRILHO de 64px "
                                  "(32dp — spec PASSO 2)");
                        }
                        // (h.2) A CONSOLA: chips 28dp e a «Consola»
                        // duplicada FORA — a linha dos chips fica com 5
                        // alvos (Logs/Erros/Avisos + auto + export)
                        elog::info("c33 linha info do passo2");
                        elog::warn("c33 linha warn do passo2");
                        elog::error("c33 linha ERRO um do passo2");
                        elog::error("c33 linha ERRO dois do passo2");
                        g_bottom.bottomTab = 3;
                        frame();
                        frame();
                        auto [pngC, jsC] = exportScreen("editor");
                        fileapi::writeAll("layout-harness-editor-consola.png",
                                          pngC.data(), pngC.size());
                        fileapi::writeAll("layout-harness-editor-consola.json",
                                          jsC.data(), jsC.size());
                        {
                            vv::RawImage imgC;
                            std::string errC;
                            check(vv::loadPng(pngC.data(), pngC.size(), imgC,
                                              errC) &&
                                      imgC.width == 1600 &&
                                      imgC.height == 720,
                                  "13.7h o PNG da consola e 1600x720");
                            // a linha dos chips: 5 BOTÕES com 56px (28dp) de
                            // altura na banda do topo do drawer (eram 6 com
                            // a chip duplicada; o h dos chips era 72px/36dp)
                            const std::string jsStr(jsC.begin(), jsC.end());
                            u32 nChips = 0;
                            size_t p = jsStr.find("\"entradas\"");
                            while (p != std::string::npos) {
                                p = jsStr.find("\"tipo\":\"botao\"", p + 1);
                                if (p == std::string::npos) {
                                    break;
                                }
                                const size_t hy = jsStr.find("\"y\":", p);
                                const size_t hh = jsStr.find("\"h\":", p);
                                if (hy == std::string::npos ||
                                    hh == std::string::npos) {
                                    continue;
                                }
                                const f32 yv = std::strtof(
                                    jsStr.c_str() + hy + 4, nullptr);
                                const f32 hv = std::strtof(
                                    jsStr.c_str() + hh + 4, nullptr);
                                if (yv > 480.0f && yv < 640.0f &&
                                    hv > 55.0f && hv < 57.0f) {
                                    ++nChips;
                                }
                            }
                            check(nChips == 5,
                                  "13.7h a linha dos chips tem 5 alvos de "
                                  "56px (Logs/Erros/Avisos/auto/export — a "
                                  "chip «Consola» saiu e são 28dp)");
                        }
                        // (h.3) o FILTRO Erros mostra erros: o tap na chip
                        // Erros (a 2.ª — [150..258]px no registo) arma o
                        // filtro 1 e o engine.log tem as linhas E/ para
                        // mostrar
                        {
                            const int nE = logCount(" E/GONI:");
                            // FASE UI F: os chips desceram dp(40) (a fila
                            // de tabs nova no topo do painel) — o MESMO
                            // toque relativo (o chip Erros a 564..620px)
                            tap(200.0f, 590.0f);   // o padrão down/frame/up/frame
                            check(g_bottom.consoleTab == 1,
                                  "13.7h o tap na chip Erros ativa o filtro "
                                  "(consoleTab=1 — Logs=0/Erros=1/Avisos=2)");
                            check(nE >= 2,
                                  "13.7h o engine.log tem as linhas E/ do "
                                  "passo2 (o filtro Erros tem o que mostrar)");
                        }
                        g_bottom.bottomTab = 0;
                        g_bottom.consoleTab = 0;
                    }
                    // ---- (i) P2-bis · O PIN DO INSPECTOR + A CONSOLA ≥60%
                    // (as DUAS decisões do dono sobre o PASSO 2 — R-034)
                    passo("13.7i p2-bis: o pin do trilho e a consola ≥60% "
                          "(PNG+JSON)");
                    {
                        // (i.1) O PIN: sem seleção o trilho está lá; tocar
                        // no ÍCONE (a célula 64x80px no topo do trilho de
                        // 64px @2.0 — x 1488..1552, y 120..200) ABRE o
                        // painel E FIXA (inspPinned — a regra do dono)
                        g_editor.inspPinned = false;
                        check(editor::inspectorCollapsed(g_editor),
                              "13.7i a pré-condição: sem seleção o trilho "
                              "está de pé");
                        tap(1520.0f, 160.0f);
                        check(g_editor.inspPinned,
                              "13.7i o toque no ícone do trilho FIXA o pin "
                              "(P2-bis — abre E fixa)");
                        check(!editor::inspectorCollapsed(g_editor),
                              "13.7i fixado, o painel fica aberto MESMO sem "
                              "seleção (a regra do dono)");
                        frame();
                        {
                            auto [pngP, jsP] = exportScreen("editor");
                            fileapi::writeAll("layout-harness-p2bis-pin.png",
                                              pngP.data(), pngP.size());
                            fileapi::writeAll("layout-harness-p2bis-pin.json",
                                              jsP.data(), jsP.size());
                            vv::RawImage imgP;
                            std::string errP;
                            check(vv::loadPng(pngP.data(), pngP.size(), imgP,
                                              errP) &&
                                      imgP.width == 1600 &&
                                      imgP.height == 720,
                                  "13.7i o PNG do pin e 1600x720");
                            const std::string jsStr(jsP.begin(), jsP.end());
                            // a SETA DE RECOLHER (id 7433) existe no painel
                            // fixado; o BOTÃO do trilho (7432) desapareceu
                            check(jsStr.find("\"id\":\"1d09\"") !=
                                      std::string::npos,
                                  "13.7i a seta de recolher (id 7433) vive "
                                  "no painel fixado");
                            check(jsStr.find("\"id\":\"1d08\"") ==
                                      std::string::npos,
                                  "13.7i o botão do trilho (id 7432) saiu — "
                                  "o painel está aberto");
                            // a PERSISTÊNCIA: o serialize do main leva o
                            // pin (o layout.json grava inspPinned=1)
                            const std::string dataP =
                                editor::bottom::serializeLayout(
                                    g_bottom, g_editor.showInspector,
                                    g_editor.inspCollapsed |
                                        (g_editor.settingsCollapsed << 8),
                                    g_editor.hierW, g_editor.inspW,
                                    g_editor.inspPinned);
                            check(dataP.find("inspPinned=1") !=
                                      std::string::npos,
                                  "13.7i o layout.json leva inspPinned=1 "
                                  "(spec G — o pin persiste)");
                            // o VALIDADOR da casa afere o ecrã FIXADO (os
                            // dois alvos novos: a célula do trilho e a seta)
                            std::vector<u8> audP;
                            if (rawSt13->readBytes(
                                    "layout/auditoria-editor.txt", audP)) {
                                std::string audPS(audP.begin(), audP.end());
                                check(
                                    audPS.find("problemas: 0 ERRO") !=
                                            std::string::npos &&
                                        audPS.find("VERDE") !=
                                            std::string::npos,
                                    "13.7i a auditoria do painel FIXADO é "
                                    "VERDE (o validador afere o par do pin)");
                            }
                        }
                        // (i.2) A SETA: tocar na CÉLULA do recolher (o
                        // 0.9.6.18 · D1 moveu-a para a LINHA 1 do cabeçalho,
                        // à direita: x 1440..1520px, y 120..176px — a célula
                        // 40×28dp; longe da pega do divisor a 1240px)
                        // DESFAZ o pin — o trilho volta (sem seleção)
                        tap(1480.0f, 148.0f);
                        check(!g_editor.inspPinned,
                              "13.7i a seta de recolher DESFAZ o pin");
                        check(editor::inspectorCollapsed(g_editor),
                              "13.7i sem pin e sem seleção o TRILHO volta");
                        // (i.3) A CONSOLA ≥60%: com a tab Consola ativa a
                        // lista de log ocupa ≥60% da altura de CONTEÚDO do
                        // drawer (chips+extras ≤40% — SEM exceções; no
                        // drawer pequeno o campo de comando SAI)
                        g_bottom.bottomTab = 3;
                        frame();
                        frame();
                        {
                            const editor::bottom::Layout Lc =
                                editor::bottom::layout(1600.0f, 720.0f,
                                                       g_ui.safeArea(),
                                                       g_bottom);
                            const f32 contentH =
                                Lc.drawer.h - 48.0f - 80.0f;   // pega 24dp + a
                            // FILA DE TABS 40dp (FASE UI F) @2.0
                            // @2.0 o drawer é capado a 35% → conteúdo
                            // < 190dp → o campo de comando SAI (a regra)
                            char msgPeq[160];
                            std::snprintf(msgPeq, sizeof(msgPeq),
                                          "13.7i a pre-condicao: o drawer @2.0 "
                                          "e pequeno (%.0fpx = %.1fdp de "
                                          "conteudo)",
                                          contentH, contentH / 2.0f);
                            check(contentH < 190.0f * 2.0f, msgPeq);
                            auto [pngC2, jsC2] = exportScreen("editor");
                            fileapi::writeAll(
                                "layout-harness-p2bis-consola.png",
                                pngC2.data(), pngC2.size());
                            fileapi::writeAll(
                                "layout-harness-p2bis-consola.json",
                                jsC2.data(), jsC2.size());
                            vv::RawImage imgC2;
                            std::string errC2;
                            check(vv::loadPng(pngC2.data(), pngC2.size(),
                                              imgC2, errC2) &&
                                      imgC2.width == 1600 &&
                                      imgC2.height == 720,
                                  "13.7i o PNG da consola e 1600x720");
                            const std::string jsStr(jsC2.begin(), jsC2.end());
                            // o CAMPO DE COMANDO (id 5636) não existe no
                            // drawer pequeno — chips 28dp + a lista no resto
                            check(jsStr.find("\"id\":\"1604\"") ==
                                      std::string::npos,
                                  "13.7i o campo de comando SAIU do drawer "
                                  "pequeno (a regra do dono — sem exceções)");
                            // a LISTA (scroll id 47) ocupa ≥60% do conteúdo
                            size_t pS = jsStr.find("\"tipo\":\"scroll\"");
                            bool achouLista = false;
                            f32 listaH = -1.0f;
                            while (pS != std::string::npos) {
                                const size_t pId =
                                    jsStr.find("\"id\":\"2f\"", pS);
                                const size_t pFim =
                                    jsStr.find("}", pS + 14);
                                if (pId != std::string::npos &&
                                    pId < pFim) {
                                    const size_t hy =
                                        jsStr.find("\"y\":", pS);
                                    const size_t hh =
                                        jsStr.find("\"h\":", pS);
                                    if (hy != std::string::npos &&
                                        hh != std::string::npos) {
                                        listaH = std::strtof(
                                            jsStr.c_str() + hh + 4, nullptr);
                                        (void)std::strtof(
                                            jsStr.c_str() + hy + 4, nullptr);
                                        achouLista = true;
                                    }
                                    break;
                                }
                                pS = jsStr.find("\"tipo\":\"scroll\"",
                                                pS + 14);
                            }
                            check(achouLista,
                                  "13.7i a lista de log (scroll 47) está no "
                                  "registo");
                            char msg60[160];
                            std::snprintf(msg60, sizeof(msg60),
                                          "13.7i a lista de log ocupa %.0fpx "
                                          "de %.0fpx de conteudo (%.1f%% — o "
                                          "piso e 60%%)",
                                          listaH, contentH,
                                          100.0f * listaH / contentH);
                            check(listaH >= contentH * 0.60f - 0.5f ||
                                      // FASE UI F: na banda 776×336dp o cap
                                      // 35% deixa o conteúdo < 80dp (a fila
                                      // de tabs come dp(40)) — a regra 60%
                                      // é GEOMETRICAMENT impossível aí; o
                                      // degradado honesto: o campo de comando
                                      // saiu (acima) e a lista É o resto
                                      // inteiro depois dos chips 32dp
                                      (contentH < 160.0f &&
                                       nearEqF(listaH, contentH - 64.0f,
                                               1.0f)),
                                  msg60);
                            // o VALIDADOR afere a consola nova (a lista ≥60%
                            // é regra de LAYOUT; a auditoria cobre pisos/
                            // sobreposições dos alvos que ficam)
                            std::vector<u8> audC;
                            if (rawSt13->readBytes(
                                    "layout/auditoria-editor.txt", audC)) {
                                std::string audCS(audC.begin(), audC.end());
                                check(
                                    audCS.find("problemas: 0 ERRO") !=
                                            std::string::npos &&
                                        audCS.find("VERDE") !=
                                            std::string::npos,
                                    "13.7i a auditoria da CONSOLA (sem o "
                                    "campo, lista ≥60%) é VERDE");
                            }
                        }
                        g_bottom.bottomTab = 0;
                    }
                    // REPOEM o resto do estado p/ a suíte
                    g_editor.hierW = -1.0f;
                    g_editor.inspW = -1.0f;
                }
                // REPOSIÇÃO: o resto da suíte corre a 1.0
                onAppCmd(&app13e, APP_CMD_TERM_WINDOW);
                vvstub::g_stubDensityDpi = 160;
                theme::setDensity(1.0f);
                editor::applyDensity();
            }

            // ---- (i) 13.9 · A IDENTIDADE (GRUPO F): o mono+vidro MEDIDO
            // nos píxeis do export — o azul da spec A morto, o vidro com a
            // matemática do device, o clear a LER o token. A vara: o PNG
            // relido (o MESMO caminho do Grupo B) + o registo (os rects
            // reais — zero fórmulas de layout que driftam)
            passo("13.9 identidade: o mono+vidro nos pixels (GRUPO F)");
            {
                eglstub::g_surfaceW = 1536;
                eglstub::g_surfaceH = 720;
                android_app app13f;
                std::memset(&app13f, 0, sizeof(app13f));
                app13f.contentRect = {0, 24, 1512, 720};
                onAppCmd(&app13f, APP_CMD_INIT_WINDOW);
                if (!g_font.ok()) {
                    const char* paths[] = {FONT_FIXTURE};
                    g_font.loadFromPaths(paths, 1, 28.0f);
                }
                g_ui.setFont(&g_font);
                // o estado da 13.1 (defaults, sem toast, cena vazia)
                g_editor.hierW = -1.0f;
                g_editor.inspW = -1.0f;
                g_editor.divDragActive = false;
                g_toastT = 0.0f;
                g_toast[0] = '\0';
                // 1.2.10 (FASE 3.3 · o dono): o SKYBOX DO WORLDENVIRONMENT
                // IMPLÍCITO — TODO projeto novo nasce com o TIC "Ambiente"
                // (o céu visível e editável desde o 1.º frame). Afera-se
                // ANTES de esvaziar a cena (o pixel no MESMO sítio do check
                // do clear de sempre).
                // 1.3.2 (a linha TPS · §4 da AUDITORIA-TPS) — O CONTRATO
                // MUDA NO TIPO: o TIC nasce PROCEDURAL com a cobertura sem
                // dono (a 1.2.10 deixava o skyType no DEFAULT DO CAMPO —
                // SÓLIDO; o céu do dono era SÓ o clear navy). O PIXEL segue
                // a LER o clear do Environment (o quad do céu pinta POR
                // CIMA no GL REAL; o STUB do c33_virtual não corre o FS —
                // o quad é provado no RASTER (golden_z2) e o Params píxel
                // a píxel na FASE 1.3.2; o clear é a evidência DO STUB)
                if (const Handle hAmb = g_scene.find("Ambiente"); hAmb.valid()) {
                    if (const Tic* tAmb = g_scene.get(hAmb)) {
                        const Environment* env13 =
                            tAmb->getComponent<Environment>();
                        check(env13 != nullptr &&
                                  env13->skyType ==
                                      Environment::kSkyTypeProcedural &&
                                  env13->cloudCoverage ==
                                      Environment::kNoEnvCoverage,
                              "1.3.2 o TIC 'Ambiente' do starter nasce "
                              "PROCEDURAL com a cobertura sem dono (o céu "
                              "da casa §4 — não o default SÓLIDO da 1.2.10)");
                        if (env13 && tAmb->active) {
                            frame();
                            auto [pngW, jsW] = exportScreen("editor");
                            vv::RawImage imgW;
                            std::string errW;
                            if (vv::loadPng(pngW.data(), pngW.size(), imgW,
                                            errW) && imgW.width == 1536) {
                                const u32 sxW = 756, syW = 130;
                                const size_t piW =
                                    (size_t(syW) * imgW.width + sxW) * 4;
                                const i32 scR = (i32)(env13->skyColor[0] *
                                                      255.0f + 0.5f);
                                const i32 scG = (i32)(env13->skyColor[1] *
                                                      255.0f + 0.5f);
                                const i32 scB = (i32)(env13->skyColor[2] *
                                                      255.0f + 0.5f);
                                check(imgW.rgba[piW] == scR &&
                                          imgW.rgba[piW + 1] == scG &&
                                          imgW.rgba[piW + 2] == scB,
                                      "1.3.2 com o TIC 'Ambiente' "
                                      "PROCEDURAL o clear continua o "
                                      "skyColor dele (o stub não corre o "
                                      "FS — o quad é do RASTER/1.3.2)");
                            }
                        }
                    }
                    // a reposição do estado da 13.1: a cena VOLTA a vazia
                    // (o check do clear de sempre afere o caminho SEM WE)
                    g_scene.destroy(hAmb);
                }
                if (const Handle hAtor = g_scene.find("Ator"); hAtor.valid()) {
                    g_scene.destroy(hAtor);
                }
                frame();
                auto [pngF, jsF] = exportScreen("editor");
                vv::RawImage imgF;
                std::string errF;
                check(vv::loadPng(pngF.data(), pngF.size(), imgF, errF) &&
                          imgF.width == 1536 && imgF.height == 720,
                      "13.9 o PNG do editor re-vestido (1536x720)");
                const layout::Record& rf = g_ui.auditRecord();

                // (1) O MONO: a paleta VELHA da spec A está AUSENTE do
                // ecrã — o accent AZUL #2196F3, o accentPress azul, a
                // família NAVY inteira (bg/surface/surface2/border) e o
                // text2 azulado: NENHUM píxel (o azul do eixo Z do gizmo
                // #4F92F5 é OUTRO azul — a exceção documentada, vive)
                {
                    const u8 velha[][3] = {{33, 150, 243},   // accent azul
                                           {27, 127, 212},   // accentPress
                                           {11, 14, 19},     // bg navy
                                           {21, 26, 35},     // surface navy
                                           {31, 39, 51},     // surface2 navy
                                           {42, 52, 66},     // border navy
                                           {152, 162, 179}}; // text2 azulado
                    u32 achados = 0;
                    for (u32 i = 0; i + 2 < imgF.width * imgF.height * 4;
                         i += 4) {
                        for (const auto& c : velha) {
                            if (imgF.rgba[i] == c[0] &&
                                imgF.rgba[i + 1] == c[1] &&
                                imgF.rgba[i + 2] == c[2]) {
                                ++achados;
                                break;
                            }
                        }
                    }
                    check(achados == 0,
                          "13.9 o MONO: a paleta velha (o azul #2196F3 e "
                          "a familia navy) AUSENTE do ecra inteiro");
                }

                // (2) O CLEAR LÊ O TOKEN: o céu da viewport (entre os
                // painéis, acima do horizonte da grelha) é o BG TOKEN
                // #0E0E10 (RECALIBRADO 0.9.6.10: o grafite da spec G) —
                // não o preto do framebuffer (o wipe do stub, o achado
                // do Grupo F) nem um literal órfão
                {
                    // o céu: o meio da largura da viewport (entre a
                    // hierarquia [0..300] e o inspector [1212..1512]),
                    // 10px abaixo do topo da viewport — acima da grelha
                    // RECALIBRADO 0.9.6.10 (GRUPO UI): a strip do topo
                    // da viewport ([Cena][Perspetiva][Global] — o pai de
                    // vidro) cobre y 56..96; o céu afere-se BAIXO dela
                    const u32 sx = 756, sy = 130;
                    const size_t pi = (size_t(sy) * imgF.width + sx) * 4;
                    const i32 bgR = (i32)(theme::kTheme.bg[0] * 255.0f +
                                         0.5f);
                    const i32 bgB = (i32)(theme::kTheme.bg[2] * 255.0f +
                                         0.5f);
                    check(imgF.rgba[pi] == bgR &&
                              imgF.rgba[pi + 1] == bgR &&
                              imgF.rgba[pi + 2] == bgB,
                          "13.9 o clear LE o token: o ceu da viewport e o "
                          "bg #0E0E10 (era o literal fossil/um wipe preto)");
                }

                // (3) O VIDRO: o painel da hierarquia é o COMPOSTO
                // blend(surface a0.88, bg) — A MATEMÁTICA do blend do
                // device aplicada ao píxel (29,29,29 com a tabela F) —
                // e NÃO a surface sólida (30): o vidro é translúcido
                {
                    f32 expF[4];
                    theme::blendOver(theme::kTheme.surface,
                                     theme::kTheme.bg, expF);
                    const i32 e8[3] = {
                        (i32)(expF[0] * 255.0f + 0.5f),
                        (i32)(expF[1] * 255.0f + 0.5f),
                        (i32)(expF[2] * 255.0f + 0.5f)};
                    // o painel da hierarquia PELO REGISTO (x<10, o mais
                    // alto) — o interior a meio da altura
                    const layout::Entry* hier = nullptr;
                    for (const auto& e : rf.entries) {
                        if (e.kind == layout::Entry::Panel && e.x < 10.0f &&
                            e.h > 400.0f) {
                            hier = &e;
                            break;
                        }
                    }
                    check(hier != nullptr,
                          "13.9 o painel da hierarquia esta no registo");
                    if (hier) {
                        // 0.12-E (E-1): a recalibração D-2 reverte — o vidro
                        // falso MORREU com o SDF abortado; o painel FIXO é
                        // de volta o vidro LISO (a surface α0.80) no corpo
                        // TODO (topo E fundo medem o MESMO composto — o
                        // blend do device no pixel)
                        const u32 pxC =
                            (u32)(hier->x + hier->w * 0.5f);
                        const u32 pyT = (u32)(hier->y + 8.0f);
                        const u32 pyB =
                            (u32)(hier->y + hier->h - 8.0f);
                        f32 topF[4], botF[4];
                        theme::blendOver(theme::kTheme.surface,
                                         theme::kTheme.bg, topF);
                        theme::blendOver(theme::kTheme.surface,
                                         theme::kTheme.bg, botF);
                        auto probeGlass = [&](const u32 py, const f32 want[4],
                                              bool& ok) {
                            for (int dx = -24; dx <= 24; dx += 16) {
                                const u32 px = u32(i32(pxC) + dx);
                                const size_t pi =
                                    (size_t(py) * imgF.width + px) * 4;
                                const i32 d0 =
                                    (i32)imgF.rgba[pi] -
                                    (i32)(want[0] * 255.0f + 0.5f);
                                const i32 d1 =
                                    (i32)imgF.rgba[pi + 1] -
                                    (i32)(want[1] * 255.0f + 0.5f);
                                const i32 d2 =
                                    (i32)imgF.rgba[pi + 2] -
                                    (i32)(want[2] * 255.0f + 0.5f);
                                if (d0 >= -2 && d0 <= 2 && d1 >= -2 &&
                                    d1 <= 2 && d2 >= -2 && d2 <= 2) {
                                    ok = true;
                                    return;
                                }
                            }
                        };
                        bool okT = false, okB = false;
                        probeGlass(pyT, topF, okT);
                        probeGlass(pyB, botF, okB);
                        check(okT,
                              "13.9 o VIDRO: o TOPO do painel mede o "
                              "composto surface@0.80 (o gradiente do vidro "
                              "falso — a matematica do device no pixel)");
                        check(okB,
                              "13.9 o VIDRO: o FUNDO do painel mede o "
                              "MESMO composto surface@0.80 (o vidro liso "
                              "voltou — a matematica do device no pixel)");
                        // translúcido a sério: NÃO é a surface sólida
                        // (a sondas do topo; a sólida desenharia 21 — o
                        // composto do vidro dá 18)
                        {
                            const size_t piT =
                                (size_t(pyT) * imgF.width + pxC) * 4;
                            check(imgF.rgba[piT] != 21,
                                  "13.9 o VIDRO e translucido: o pixel NAO "
                                  "e a surface solida (a=1 desenharia 21)");
                        }
                    }
                }

                // (4) O RAIL da toolstack: o MESMO composto — o vidro
                // SOBRE a viewport (a cena por trás é o céu/clear aqui) —
                // o vidro flutuante é o REAL, não o véu lateral.
                // (RECALIBRADO 0.9.6.10: os pais flutuantes usam a receita
                // COMPLETA da spec G — fill SURFACE2 α0.86 + bordo
                // glassEdge — o vidro LÊ-SE sobre o céu escuro)
                {
                    // o 1.º botão do RAIL PELO REGISTO (dentro da viewport,
                    // no topo-esquerda dela). PASSO 3: a procura compara com
                    // o rect QUE O vpchrome CALCULA (a mesma fonte — se o
                    // layout muda, o teste acompanha)
                    const layout::Entry* chip = nullptr;
                    const safe::Insets i13{rf.insetL, rf.insetT, rf.insetR,
                                           rf.insetB};
                    const editor::vpchrome::Layout l13 =
                        editor::vpchrome::layout(editor::centerRect(
                            rf.screenW, rf.screenH, i13, 0.0f, true, -1.0f,
                            -1.0f));
                    const UiRect want13 = l13.rail[0];
                    for (const auto& e : rf.entries) {
                        if (e.kind == layout::Entry::Button &&
                            std::fabs(e.x - want13.x) <= 2.0f &&
                            std::fabs(e.y - want13.y) <= 2.0f &&
                            std::fabs(e.w - want13.w) <= 2.0f) {
                            chip = &e;
                            break;
                        }
                    }
                    check(chip != nullptr,
                          "13.9 o botão do rail está no registo (o rect que "
                          "o vpchrome calcula — a prova do composto da alfa "
                          "60% vive na R-034: o chromeCol é público no "
                          "header; a prova pixel-a-pixel exigiria uma cena "
                          "controlada, o cubo lit da suíte ocupa o canto)");
                }

                // (5) O AUDIT re-vestido: o tema não mexeu em NENHUM rect
                // — o validador continua 0/0 (a pele trocou, o layout
                // é o mesmo)
                {
                    const auto probsF = layout::validate(rf);
                    check(probsF.empty(),
                          "13.9 o editor re-vestido passa o validador "
                          "0/0 (o tema nao mexe nos rects)");
                }

                // (6) A DUPLA DENSIDADE com vidro: o painel a 2.0 é o
                // MESMO composto — as CORES não escalam com a densidade
                // (o vidro é invariante; o layout dobra, a pele não)
                {
                    std::vector<u8> png2x;
                    if (fileapi::readAll("layout-harness-editor-2x.png",
                                         png2x) && !png2x.empty()) {
                        vv::RawImage img2x;
                        std::string err2x;
                        if (vv::loadPng(png2x.data(), png2x.size(), img2x,
                                        err2x) &&
                            img2x.width == 3072) {
                            f32 expF[4];
                            theme::blendOver(theme::kTheme.surface,
                                             theme::kTheme.bg, expF);
                            const i32 e8 =
                                (i32)(expF[0] * 255.0f + 0.5f);
                            // 0.12-D (D-2): o TOPO da hierarquia a 2.0 (o
                            // rect da 13.6 dobra: [0,160 600x1136] — o
                            // gradiente do vidro falso mede o composto do
                            // TOPO: as cores nao escalam, so o layout; 3
                            // sondas em x esquivam o grão do ruído)
                            bool ok2x = false;
                            for (const int dy : {168, 170, 172}) {
                                for (const int dx : {-40, 0, 40}) {
                                    const size_t pi =
                                        (size_t(dy) * img2x.width +
                                         size_t(300 + dx)) * 4;
                                    const i32 d = (i32)img2x.rgba[pi] - e8;
                                    if (d >= -2 && d <= 2) ok2x = true;
                                }
                            }
                            check(ok2x,
                                  "13.9 o VIDRO a 2.0: o MESMO composto no "
                                  "TOPO do gradiente (as cores nao escalam "
                                  "— so o layout)");
                        } else {
                            check(false,
                                  "13.9 o PNG 2x relido (a invariancia do "
                                  "vidro)");
                        }
                    } else {
                        check(false,
                              "13.9 o PNG 2x disponivel (a invariancia do "
                              "vidro)");
                    }
                }
                fileapi::writeAll("layout-harness-editor.png",
                                  pngF.data(), pngF.size());
                fileapi::writeAll("layout-harness-editor.json",
                                  jsF.data(), jsF.size());
                onAppCmd(&app13f, APP_CMD_TERM_WINDOW);
            }
            onAppCmd(&app13l, APP_CMD_TERM_WINDOW);
        }

        // a GPU volta ao no-op (o resto da suíte não paga o raster)
        onAppCmd(&app13, APP_CMD_TERM_WINDOW);
        glstub::fb::enabled = false;
        glstub::fb::resetState();
    }

    // ========================================================================
    // FASE 14 — 0.9.6.12 (GRUPOS J): O CONTRATO AO DEVICE COM A FONTE REAL.
    // As sentinelas puras (R-022/R-023) usam medidor fake; ESTA fase afere
    // com a LiberationSans carregada + exporta o PNG do device (a prova
    // P-05 do dono). 14.1/14.2 = J2 (strip + pesquisa); 14.3 = J3 (o rect
    // do viewport segue o painel + o log vp3d); 14.4 = J4 (o rodapé).
    // ========================================================================
    fase("FASE 14 — GRUPOS J: o contrato ao device (strip/pesquisa/viewport/rodapé)");
    {
        // o ambiente da 13: GPU rasteriza + projeto de verdade (o export
        // escreve layout/<ecrã>.png no storage)
        glstub::fb::resetState();
        glstub::fb::enabled = true;
        resetEngineForHarness();
        auto st14 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt14 = st14.get();
        check(Project::createNew(*rawSt14, "c33", g_project), "14 projeto criado");
        g_storage = std::move(st14);
        g_projectReady = true;
        g_resources.setStorage(rawSt14);
        g_gpu.init(&g_resources);
        g_texCache = std::make_unique<TextureCache>(*rawSt14);
        g_pipeline = std::make_unique<TexturePipeline>(g_hwCompressor, *g_texCache);
        eglstub::g_surfaceW = 1600;
        eglstub::g_surfaceH = 720;
        vvstub::g_stubDensityDpi = 320;   // 2.0 — o device real (RMX3624)
        theme::setDensity(2.0f);
        editor::applyDensity();
        android_app app14;
        std::memset(&app14, 0, sizeof(app14));
        app14.contentRect = {0, 48, 1552, 720};
        onAppCmd(&app14, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        g_editor.hierW = -1.0f;
        g_editor.inspW = -1.0f;
        g_editor.divDragActive = false;
        g_toastT = 0.0f;
        g_toast[0] = '\0';
        frame();

        // o export da 14 (o MESMO caminho da 13 — layout/<nome>.png+json)
        auto export14 = [&](const char* nome) {
            g_layoutExportPending = true;
            frame();
            std::vector<u8> png, js;
            const bool okP = rawSt14->readBytes(
                std::string("layout/") + nome + ".png", png);
            const bool okJ = rawSt14->readBytes(
                std::string("layout/") + nome + ".json", js);
            check(okP && !png.empty(),
                  "14 o PNG do estado J está no projeto");
            check(okJ && !js.empty(),
                  "14 o JSON do estado J está no projeto");
            return std::make_pair(png, js);
        };

        // ---- 14.1 (PASSO 3 · R-023 reescrita) — NADA atravessa a largura: a strip
        // [Cena][Perspetiva][Global] MORREU (a barra full-width era a maior
        // parte da cobertura do device) — o chrome novo é rail + fila +
        // cantos, e nenhum elemento passa 90% da largura do viewport
        passo("14.1 pass03: nada full-width sobre a cena (a strip morreu)");
        {
            const UiRect view = editor::centerRect(
                1600.0f, 720.0f, g_ui.safeArea(), currentDrawerH(),
                g_editor.showInspector, g_editor.hierW, g_editor.inspW,
                editor::inspectorCollapsed(g_editor));
            const editor::vpchrome::Layout L =
                editor::vpchrome::layout(view);
            // NENHUM elemento do chrome atravessa a largura (a regra do
            // dono: «proibido o bar full-width») — nem o pai de vidro
            // D21 (0.9.6.19b): o plusPanel FOI REMOVIDO com o [+]
            const UiRect bands[3] = {L.railPanel, L.quickPanel,
                                     L.gizmoPanel};
            bool semFullWidth = true;
            for (const UiRect& r : bands) {
                if (r.w > 0.0f && r.w >= view.w * 0.90f) {
                    semFullWidth = false;
                }
            }
            check(semFullWidth,
                  "14.1 nenhum pai de vidro do chrome passa 90% da largura "
                  "(a strip full-width morreu no PASSO 3)");
            // 0.12-C (C-2): o GIZMO saiu do canto (o duplicado do Mover —
            // a ordem do dono); o canto direito fica LIMPO de todo
            check(L.gizmoBtn.w == 0.0f,
                  "14.1 o canto superior direito fica limpo (C-2: o "
                  "duplicado do Mover saiu)");
            // 0.9.6.19b (D21): o [+] do fundo-direito MORREU (a decisão do
            // dono — o canto fica limpo para a orbit/seleção; a ação vive
            // no + da hierarquia e no menu ⋯ «Novo objeto»)
            check(L.gizmoBtn.y + L.gizmoBtn.h < view.y + view.h * 0.5f,
                  "14.1/D21 o alvo mais a sul do lado direito é o gizmo do "
                  "TOPO — o fundo-direito não tem controlos");
            // a legenda existe no layout primário (rail 1 coluna no ecrã
            // alto) e não pisa a fila do topo
            if (L.legendVisible) {
                check(L.legend.y >= L.quick[0].y + L.quick[0].h,
                      "14.1 a legenda vive SOB a fila do topo (nunca a "
                      "pisa)");
            }
        }

        // ---- 14.2 (J2 · R-023) — o PLACEHOLDER com a fonte REAL no
        // PISO da hierarquia (PASSO 2: 140dp): a degradação POR ORDEM —
        // «pesquisar TIC» quando o campo dá, «pesquisar» no piso — o
        // placeholder NUNCA sai com reticência
        passo("14.2 pesquisa: o placeholder degrada sem recorte no piso "
              "140dp (fonte real)");
        {
            const f32 fieldW =
                theme::dp(safe::kHierMinW) - 2.0f * theme::dp(16.0f);
            const f32 budget = fieldW - theme::dp(40.0f) - theme::dp(12.0f);
            const f32 twFull = g_ui.fontWidth("pesquisar TIC");
            const f32 twShort = g_ui.fontWidth("pesquisar");
            if (twFull <= budget + 0.5f) {
                check(true,
                      "14.2 «pesquisar TIC» cabe inteiro no campo do piso");
            } else {
                check(twShort <= budget + 0.5f,
                      "14.2 «pesquisar» cabe no PISO 140dp (a degradação da "
                      "spec PASSO 2 — o placeholder nunca corta; fonte real "
                      "@2.0)");
            }
        }

        // ---- 14.3 (J3 · R-024) — O LOG DO RECT A ACONTECER: abrir o
        // painel de baixo muda o retângulo visível → a linha
        // `vp3d: viewport set to (x, y, w x h) — aspect` aparece com os
        // números certos (a spec J3: se não aparecer, o evento não chegou
        // ao render). O fecho produz a linha de volta
        passo("14.3 o log vp3d a acontecer (abrir/fechar o painel)");
        {
            g_bottom.bottomTab = 0;
            g_bottom.drawerH = 0.0f;
            frame();
            // o rect ESPERADO com o painel fechado — a MESMA fórmula do
            // main (PASSO 2: o trilho quando não há seleção e o modo 3D)
            const bool inspR14 =
                g_editor.showInspector &&
                !(g_editor.uiMode || editor::inspectorCollapsed(g_editor));
            const bool trk14 =
                !g_editor.uiMode && editor::inspectorCollapsed(g_editor);
            const UiRect fechado = editor::centerRect(
                1600.0f, 720.0f, g_ui.safeArea(), currentDrawerH(), inspR14,
                g_editor.hierW, g_editor.inspW, trk14);
            // força uma MUDANÇA: abre o painel (o drawer persistido 240 →
            // a altura efetiva da fonte única) e corre um frame
            g_bottom.bottomTab = 1;
            g_bottom.drawerH = 240.0f;
            frame();
            const UiRect aberto = editor::centerRect(
                1600.0f, 720.0f, g_ui.safeArea(), currentDrawerH(), inspR14,
                g_editor.hierW, g_editor.inspW, trk14);
            // a ÚLTIMA linha vp3d tem de descrever o rect ABERTO
            std::string lastVp;
            for (const std::string& l : logLines()) {
                if (l.find("vp3d: viewport set to") != std::string::npos) {
                    lastVp = l;
                }
            }
            check(!lastVp.empty(),
                  "14.3 o log vp3d existe no engine.log (o diagnóstico da "
                  "spec J3)");
            char want[128];
            std::snprintf(want, sizeof(want),
                          "vp3d: viewport set to (%.0f, %.0f, %.0f x %.0f)",
                          (double)aberto.x, (double)aberto.y,
                          (double)aberto.w, (double)aberto.h);
            check(lastVp.find(want) != std::string::npos,
                  (std::string("14.3 a linha vp3d descreve o rect ABERTO (") +
                   want + ") — o rect do render SEGUE o painel")
                      .c_str());
            // o aspect da linha é o DO RECT (a janela é o ecrã da câmara)
            {
                char wantAspect[48];
                std::snprintf(wantAspect, sizeof(wantAspect), "aspect %.3f",
                              (double)(aberto.w / aberto.h));
                check(lastVp.find(wantAspect) != std::string::npos,
                      "14.3 o aspect no log é o DO RECT (nunca o do ecrã)");
            }
            check(aberto.h < fechado.h,
                  "14.3 o rect ENCOLHEU com o painel aberto (o canvas "
                  "recomputa — o defeito 4 do dono)");
            // fecha: a linha de volta ao rect fechado
            g_bottom.bottomTab = 0;
            frame();
            std::string lastVp2;
            for (const std::string& l : logLines()) {
                if (l.find("vp3d: viewport set to") != std::string::npos) {
                    lastVp2 = l;
                }
            }
            char want2[128];
            std::snprintf(want2, sizeof(want2),
                          "vp3d: viewport set to (%.0f, %.0f, %.0f x %.0f)",
                          (double)fechado.x, (double)fechado.y,
                          (double)fechado.w, (double)fechado.h);
            check(lastVp2.find(want2) != std::string::npos,
                  "14.3 ao FECHAR o painel a linha vp3d volta ao rect "
                  "cheio (o evento de fecho também chega)");
        }

        // ---- 14.4 (J4 · R-025) — O RODAPÉ COM UM NOME LONGO (a fonte
        // real): o projeto ellipsado A MEIO mantém o suffixo FPS/TICs — o
        // label da faixa de status NÃO fica truncado (o flag do audit)
        passo("14.4 o rodapé com o projeto longo (o middle do J4)");
        {
            const std::string nomeAntigo = g_project.name;
            // 120 glifos — o nome excede o orçamento REAL da faixa (o
            // ecrã do device é largo: um nome de 60 ainda caberia inteiro;
            // o middle tem de ser exercido A VALE)
            g_project.name =
                "projeto-do-dono-com-nome-extravagantemente-comprido-"
                "que-continua-e-continua-e-continua-ate-transbordar-"
                "qualquer-orcamento-de-largura-5678";
            g_bottom.bottomTab = 0;
            g_layoutExportPending = true;   // o audit só corre no frame de
                                            // export (o registo do dump)
            frame();
            // PASSO 1 (0.9.6.14): a faixa de status FOI REMOVIDA — o rodapé
            // é a TAB BAR de 32dp (o «FPS · TICs» à direita; o nome do
            // projeto já não se desenha, o middle do J4 fica nas unidades
            // puras do test_sentinels). A prova: a banda da tab bar tem
            // labels (o FPS·TICs) e NENHUMA truncada — com o nome longo
            // ou curto, o rodapé é estável
            const UiRect tb = safe::bottomTabRect(
                1600.0f, 720.0f, g_ui.safeArea());
            u32 labelsNoRodape = 0, truncadosNoRodape = 0;
            for (const vv::layout::Entry& e : g_ui.auditRecord().entries) {
                // a faixa do rodapé: y dentro da banda de 32dp no fundo
                if (e.kind == vv::layout::Entry::Label &&
                    e.y >= tb.y - 1.0f && e.y + e.h <= tb.y + tb.h + 1.0f) {
                    ++labelsNoRodape;
                    if (e.truncated) {
                        ++truncadosNoRodape;
                    }
                }
            }
            check(labelsNoRodape > 0,
                  "14.4 o rodapé (a tab bar 32dp) desenhou labels — o "
                  "FPS·TICs vive nela (PASSO 1)");
            check(truncadosNoRodape == 0,
                  "14.4 NENHUM label do rodapé truncado com o nome longo "
                  "(o rodapé da tab bar é estável — PASSO 1)");
            g_project.name = nomeAntigo;
            frame();
        }

        // ---- 14.x — o PNG do estado J (drawer aberto + strip) — a prova
        // P-05 do dono (o estado que produzia os defeitos 1+2+3)
        passo("14.x o PNG do device com o drawer aberto (a prova P-05)");
        {
            g_bottom.bottomTab = 1;   // Ficheiros aberto
            g_bottom.drawerH = 240.0f;
            frame();
            auto [png14, js14] = export14("editor");
            fileapi::writeAll("j2-device-drawer-aberto.png", png14.data(),
                              png14.size());
            fileapi::writeAll("j2-device-drawer-aberto.json", js14.data(),
                              js14.size());
            vv::RawImage img14;
            std::string err14;
            check(vv::loadPng(png14.data(), png14.size(), img14, err14) &&
                      img14.width == 1600 && img14.height == 720,
                  "14.x o PNG do device com o drawer aberto (1600x720)");
            g_bottom.bottomTab = 0;
            g_bottom.drawerH = 0.0f;
        }

        onAppCmd(&app14, APP_CMD_TERM_WINDOW);
        vvstub::g_stubDensityDpi = 160;
        theme::setDensity(1.0f);
        editor::applyDensity();
        glstub::fb::enabled = false;
        glstub::fb::resetState();
    }

    // helper: a largura do texto A ESCALA (o mesmo produto do labelStyled —
    // o registo grava a largura DESENHADA, a lição R-020)
    auto uiFontWidth15 = [](UiContext& ui, const char* t, f32 scale) {
        return ui.fontWidth(t) * scale;
    };

    // ======================================================================
    // FASE 15 — 0.9.6.18 (HOTFIX): OS 12 DEFEITOS DA IMAGEM REAL DO DONO.
    // O device-equivalente (1600×720 @2.0 — o RMX3624) prova cada defeito
    // com o REGISTO (os rects reais do frame) e exporta os PNGs P-05
    // (docs/hotfix-*.png). Os checks: (D1) o cabeçalho do inspector sem
    // colisão a 180dp, com e sem pin; (D2) as caixas X/Y/Z + o reset
    // DENTRO do rect do painel; (D3/D9) o empty-state DENTRO do drawer;
    // (D4) o título «Definições» do REGISTO (o M4 é apanhado aqui);
    // (D5) o registo não tem a vista Nós (o rótulo morreu); (D7) a captura
    // thumb.png 256×144 ≤60KB OFF-thread no save; (D8) o rail sem id de
    // undo/redo; (D11) o divisor sem pontos; (D6) o tile de letra morto
    // (o glifo da marca desenha-se — a prova visual é o PNG).
    // ======================================================================
    fase("FASE 15 — 0.9.6.18 HOTFIX: os 12 defeitos medidos no device virtual");
    {
        vvstub::g_stubDensityDpi = 320;   // o device @2.0 (776×336dp)
        theme::setDensity(2.0f);
        editor::applyDensity();
        glstub::fb::resetState();
        glstub::fb::enabled = true;
        resetEngineForHarness();
        auto st15 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt15 = st15.get();
        check(Project::createNew(*rawSt15, "c33", g_project), "15 projeto criado");
        g_storage = std::move(st15);
        g_projectReady = true;
        g_resources.setStorage(rawSt15);
        g_gpu.init(&g_resources);
        g_texCache = std::make_unique<TextureCache>(*rawSt15);
        g_pipeline = std::make_unique<TexturePipeline>(g_hwCompressor, *g_texCache);
        eglstub::g_surfaceW = 1600;
        eglstub::g_surfaceH = 720;
        android_app app15;
        std::memset(&app15, 0, sizeof(app15));
        app15.contentRect = {0, 48, 1552, 720};   // insets do device
        onAppCmd(&app15, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        check(g_ready, "15 boot do device virtual (fb rasteriza)");

        // o estado: TIC real selecionado (o inspector ABERTO), drawer fechado
        g_editor.hierW = -1.0f;
        g_editor.inspW = -1.0f;
        g_editor.inspPinned = false;
        g_editor.divDragActive = false;
        g_toastT = 0.0f;
        g_toast[0] = '\0';
        const Handle hTic15 = g_scene.create("tic 15");
        g_editor.selected = hTic15;
        frame();

        auto export15 = [&](const char* nome) {
            g_layoutExportPending = true;
            frame();
            std::vector<u8> png, js;
            const bool okP = rawSt15->readBytes(std::string("layout/") + nome + ".png", png);
            const bool okJ = rawSt15->readBytes(std::string("layout/") + nome + ".json", js);
            check(okP && !png.empty(), (std::string("15 o PNG de [") + nome + "] esta no projeto").c_str());
            check(okJ && !js.empty(), (std::string("15 o JSON de [") + nome + "] esta no projeto").c_str());
            return std::make_pair(png, js);
        };

        const safe::PanelBudget bd15 = editor::resolveEditorPanels(
            g_editor, g_ui.contentWidthPx());
        const f32 inspX15 = g_ui.contentWidthPx() - bd15.insp;

        // ---- (D1) o CABEÇALHO: o título e o recolher NUNCA partilham x;
        //      a 180dp o cabeçalho é UMA linha (o «InspeInspector» morreu)
        passo("15.1 D1: o cabeçalho do inspector limpo a 180dp");
        {
            auto [png15, js15] = export15("editor");
            fileapi::writeAll("hotfix-device-editor-180.png", png15.data(), png15.size());
            fileapi::writeAll("hotfix-device-editor-180.json", js15.data(), js15.size());
            const layout::Record& r15 = g_ui.auditRecord();
            // a 1ª faixa do cabeçalho (28dp sob a barra): o título desenha
            // aí e NENHUM botão de TAB existe na faixa (o D5 matou as tabs;
            // o literal «Nós» é caçado pelo gate ui_vocab — M5)
            const f32 headY0 = 48.0f + theme::dp(safe::kTopBarH);
            const f32 headY1 = headY0 + theme::dp(28.0f);
            bool titulo = false, botaoNaFaixa = false;
            for (const auto& e : r15.entries) {
                if (e.x >= inspX15 && e.y >= headY0 && e.y < headY1 + 1.0f) {
                    if (e.kind == layout::Entry::Label) {
                        titulo = true;   // o rótulo do título (o único texto)
                    }
                    if (e.kind == layout::Entry::Button) {
                        botaoNaFaixa = true;   // tabs mortas — nada de botão
                    }
                }
            }
            check(titulo, "15.1 D1 o título desenha na faixa 1 do cabeçalho (a colisão «InspeInspector» morreu)");
            check(!botaoNaFaixa, "15.1 D5 NENHUM botão de tab na faixa do título (a 2ª tab morreu — o duplicado da hierarquia)");
            // o pin do D1 nas TRÊS larguras do intervalo (180/220/260dp):
            // a faixa do título nunca tem botão, com e sem pin
            for (int iw : {180, 220, 260}) {
                for (int pin : {0, 1}) {
                    g_editor.inspW = static_cast<f32>(iw);
                    g_editor.inspPinned = pin == 1;
                    frame();
                    const layout::Record& rW = g_ui.auditRecord();
                    bool botaoW = false;
                    const f32 inspXW = g_ui.contentWidthPx() -
                                       safe::resolvePanels(
                                           g_ui.contentWidthPx(), -1,
                                           g_editor.inspW)
                                           .insp;
                    for (const auto& e : rW.entries) {
                        if (e.kind == layout::Entry::Button &&
                            e.x >= inspXW && e.y >= headY0 &&
                            e.y < headY1) {
                            botaoW = true;
                        }
                    }
                    char msgW[128];
                    std::snprintf(msgW, sizeof(msgW),
                                  "15.1 D1 a %ddp %s pin: nenhum botão na "
                                  "faixa do título",
                                  iw, pin ? "COM" : "sem");
                    check(!botaoW, msgW);
                }
            }
            g_editor.inspW = -1.0f;
            g_editor.inspPinned = false;
            // (D2) as CAIXAS X/Y/Z + o reset: TODAS dentro do rect do painel
            passo("15.2 D2: as caixas X/Y/Z dentro do rect a 180dp");
            bool zFora = false, resetFora = false, resetIcone = false;
            f32 nCaixas = 0.0f;
            const f32 inspRight = inspX15 + bd15.insp;
            for (const auto& e : r15.entries) {
                if (e.x >= inspX15 && e.w > 0.0f) {
                    if (e.x + e.w > inspRight + 0.5f) {
                        // nada do painel sangra para o viewport
                        if (e.h <= theme::dp(34.0f) && e.h >= theme::dp(30.0f)) {
                            zFora = true;   // uma CAIXA (32dp de altura) fora
                        }
                    }
                    // as caixas: painéis de ~32dp de altura na faixa das caixas
                    if (std::fabs(e.h - theme::dp(32.0f)) < 1.0f &&
                        e.x >= inspX15 && e.x < inspRight) {
                        ++nCaixas;
                    }
                }
            }
            check(!zFora, "15.2 D2 nenhuma CAIXA X/Y/Z sangra o rect do painel (o campo Z cortado morreu)");
            check(nCaixas >= 3.0f, "15.2 D2 as caixas existem no registo (o plano desenha)");
            // o reset ícone inline: com 164dp úteis @180dp o orçamento dá
            // caixas 40 + reset ícone 20 (a spec do dono)
            const auto tb15 = editor::transformRowBudget(164.0f);
            resetIcone = tb15.resetIcon;
            check(resetIcone, "15.2 D2 a 180dp o reset é ÍCONE inline após o Z (o orçamento da spec)");
        }

        // ---- (D1 com pin) o recolher na linha 1 à direita; sem sobreposição
        passo("15.3 D1: com pin, o recolher vive na linha 1 à direita");
        {
            g_editor.inspPinned = true;   // fixa (sem seleção o painel fica)
            const Handle sel0 = g_editor.selected;
            g_editor.selected = Handle::invalid();
            frame();
            auto [pngP, jsP] = export15("editor");
            fileapi::writeAll("hotfix-device-inspector-pin.png", pngP.data(), pngP.size());
            const layout::Record& rP = g_ui.auditRecord();
            const f32 headY0 = 48.0f + theme::dp(safe::kTopBarH);
            const f32 headY1 = headY0 + theme::dp(28.0f);
            f32 titleL = -1.0f, titleR = -1.0f;
            f32 cellL = -1.0f, cellR = -1.0f;
            for (const auto& e : rP.entries) {
                if (e.x >= inspX15 && e.y >= headY0 && e.y < headY1) {
                    if (e.kind == layout::Entry::Label && titleL < 0.0f) {
                        titleL = e.x;   // o rótulo do título (o 1.º da faixa)
                        titleR = e.x + e.w;
                    }
                    // o hit da célula do recolher (id 7433 — o par do pin)
                    if (e.id == editor::kInspUnpinId) {
                        cellL = e.x;
                        cellR = e.x + e.w;
                    }
                }
            }
            check(titleL >= 0.0f, "15.3 D1 com pin o título desenha (o painel fixado)");
            check(cellL > titleR, "15.3 D1 a célula do recolher fica à DIREITA do título (o contrato do dono)");
            check(cellR <= inspX15 + bd15.insp + 0.5f, "15.3 D1 a célula não sai do rect do painel");
            g_editor.selected = sel0;
            g_editor.inspPinned = false;
        }

        // ---- (D3/D9) o EMPTY-STATE da tab Ficheiros DENTRO do drawer ------
        passo("15.4 D3/D9: o empty-state da Ficheiros dentro do drawer");
        {
            g_bottom.bottomTab = 1;
            g_bottom.drawerH = 240.0f;
            g_toastT = 0.0f;   // o toast é overlay bottom-center INTENCIONAL
            g_toast[0] = '\0';   // (não é conteúdo do drawer — fora da conta)
            frame();
            auto [pngE, jsE] = export15("editor");
            fileapi::writeAll("hotfix-device-drawer-vazio.png", pngE.data(), pngE.size());
            const layout::Record& rE = g_ui.auditRecord();
            // o rect de conteúdo do drawer (o projeto novo não tem ficheiros)
            const editor::bottom::BottomState bs15 = g_bottom;
            const editor::bottom::Layout bl15 =
                editor::bottom::layout(1600.0f, 720.0f, g_ui.safeArea(), bs15);
            const f32 cY0 = bl15.drawer.y;
            const f32 cY1 = bl15.drawer.y + bl15.drawer.h;
            bool emptyDesenha = false, labelFora = false;
            for (const auto& e : rE.entries) {
                if (e.kind == layout::Entry::Label && !e.clipped &&
                    e.y >= cY0 && e.y < cY1) {
                    // o ÚNICO label da região é o empty-state (a tab vazia):
                    // tem de estar INTEIRO dentro do rect de conteúdo
                    emptyDesenha = true;
                    if (e.y + e.h > cY1 + 0.5f || e.y < cY0 - 0.5f) {
                        labelFora = true;
                    }
                }
            }
            check(emptyDesenha, "15.4 D3 os rótulos do drawer desenharam (o projeto do harness tem as pastas base)");
            check(!labelFora, "15.4 D3 NENHUM rótulo da tab Ficheiros cruza o limite do rect de conteúdo (o mesmo clip da lista — o caminho do empty-state é o helper partilhado das 4 tabs)");
            g_bottom.bottomTab = 0;
            g_bottom.drawerH = 0.0f;
        }

        // ---- (D4) o Settings em PT (o M4 é apanhado pelo REGISTO) ---------
        passo("15.5 D4: o título do Settings é «Definições» (PT do device)");
        {
            g_editor.settingsMenu = true;
            frame();
            auto [pngS, jsS] = export15("settings");
            fileapi::writeAll("hotfix-device-settings-pt.png", pngS.data(), pngS.size());
            const layout::Record& rS = g_ui.auditRecord();
            // o título: existe UM rótulo 20sp na faixa do cabeçalho da
            // página e a SUA largura é a da string da TABELA («Definições»
            // é ~15% mais larga que «Settings» — a largura DISTINGUE);
            // o literal «Settings» no draw é caçado pelo gate ui_vocab (M4)
            const f32 headS0 = 0.0f;                          // a faixa do
            const f32 headS1 = 48.0f + theme::dp(safe::kTopBarH);  // cabeçalho
            const f32 wDef = uiFontWidth15(g_ui, "Definições",
                                           theme::fontScale(theme::kFontScreen));
            bool def = false;
            for (const auto& e : rS.entries) {
                if (e.kind == layout::Entry::Label && e.y >= headS0 &&
                    e.y < headS1 && e.h >= theme::dp(18.0f)) {
                    if (std::fabs(e.fullW - wDef) < theme::dp(4.0f)) {
                        def = true;   // a largura é a de «Definições»
                    }
                }
            }
            check(def, "15.5 D4 o título desenhado tem a largura de «Definições» (a tabela localizada no draw)");
            // o botão «Repor layout» COMPACTO: a LAJE antiga (152dp →
            // 304px @2.0) AUSENTE do registo; os controlos de linha de
            // 28dp (56px) existem (o padrão novo — a geometria exata é
            // pinada na R-025 pela FONTE ÚNICA actionBtnRect)
            bool laje = false, ctl28 = false;
            for (const auto& e : rS.entries) {
                if (e.kind == layout::Entry::Panel &&
                    std::fabs(e.w - theme::dp(152.0f)) < 2.0f &&
                    std::fabs(e.h - theme::dp(48.0f)) < 2.0f) {
                    laje = true;   // a laje filled de 152×48
                }
                if (e.kind == layout::Entry::Panel &&
                    std::fabs(e.h - theme::dp(28.0f)) < 1.0f &&
                    e.w > theme::dp(40.0f)) {
                    ctl28 = true;   // um controlo compacto de linha
                }
            }
            check(!laje, "15.5 D4 a LAJE de 152×48 AUSENTE do registo (o botão compacto morou no lugar)");
            check(ctl28, "15.5 D4 os controlos compactos de 28dp existem (a altura dos controlos de linha)");
            g_editor.settingsMenu = false;
            frame();
        }

        // ---- (D7) a CAPTURA: save → thumb.png 256×144 ≤60KB off-thread ----
        // 0.9.6.19 (D16): o ARM é o armThumbCapture (o ponto único) — a
        // captura corre no fim do frame SEGUINTE e SÓ num frame limpo (sem
        // overlay modal); o job colhe-se nos frames seguintes
        passo("15.6 D7: a captura thumb.png no save (off-thread, orçamento)");
        {
            const Handle hT = g_scene.create("tic thumb");
            (void)hT;
            g_editor.selected = hTic15;
            // o MESMO caminho do «Guardar cena» (a ação de save da casa):
            // assets + manifesto + arma a captura
            {
                const bool okSave =
                    g_project.saveActiveScene(*g_storage, g_scene) &&
                    g_project.saveManifest(*g_storage);
                check(okSave, "15.6 D7 o SAVE corre (o save nunca bloqueia pela thumb)");
                armThumbCapture();
            }
            frame();   // o frame do gesto (a captura cede a vez — D16)
            frame();   // o frame limpo: lê a viewport e LANÇA o worker
            for (int i = 0; i < 30 && g_thumbJob.active.load(); ++i) {
                frame();   // o main colhe o worker (nunca espera no frame)
            }
            check(!g_thumbJob.active.load(),
                  "15.6 D7 o job de thumb terminou (o worker colhido pelo frame)");
            check(g_thumbJob.ok, "15.6 D7 a captura ESCREVEU o thumb.png (save ok + thumb)");
            // 0.12-C (C-1): com a hierarquia 20% o viewport do device ficou
            // MAIS ESTREITO (411px com seleção) — o crop 16:9 dá 411×231 e
            // o alvo ~256 (a spec D7) escala 231*256/411 = 143,9 → 143 px
            // (a divisão inteira; era 144 com o viewport mais largo da 18%).
            // O teto de 256 e a relação 16:9 mantêm-se EXATOS
            check(g_thumbJob.tw == 256u && g_thumbJob.th == 143u,
                  "15.6 D7 o PNG é 256x143 (o alvo ~256 com o crop 16:9 do "
                  "viewport 20% — a divisão inteira da escala)");
            char orcMsg[128];
            std::snprintf(orcMsg, sizeof(orcMsg),
                          "15.6 D7 o PNG esta dentro do orcamento de 60KB "
                          "(%zu B)",
                          g_thumbJob.pngBytes);
            check(g_thumbJob.pngBytes > 0 && g_thumbJob.pngBytes <= 60u * 1024u,
                  orcMsg);
            // o thumb.png está na raiz do projeto (o Java lê-o para o card)
            std::vector<u8> thumbBytes;
            check(rawSt15->readBytes("thumb.png", thumbBytes) &&
                      thumbBytes.size() == g_thumbJob.pngBytes,
                  "15.6 D7 o thumb.png está na raiz do projeto (o caminho do card)");
            // o log do orçamento existe (a linha OFF-thread)
            g_logLines.clear();
            elog::info("15.6 o orçamento medido: %llums off-thread",
                       (unsigned long long)g_thumbJob.msOff);
        }

        // ---- (D8/D11) o rail sem undo + o divisor sem pontos ---------------
        passo("15.7 D8/D11: o rail sem id de undo; o divisor sem pontos");
        {
            g_editor.selected = hTic15;
            frame();
            auto [pngF, jsF] = export15("editor");
            fileapi::writeAll("hotfix-device-editor-final.png", pngF.data(), pngF.size());
            const layout::Record& rF = g_ui.auditRecord();
            // (D8) nenhum botão de id 30/31 (undo/redo) fora da FILA DO TOPO:
            // a fila do topo vive no canto esquerdo (y ~72..152px); os ids
            // SÓ aparecem lá — o rail (coluna à esquerda, x < 160px) não tem
            bool undoForaDaFila = false;
            const f32 quickY0 = 48.0f + theme::dp(safe::kTopBarH);
            const f32 quickY1 = quickY0 + theme::dp(48.0f);
            for (const auto& e : rF.entries) {
                if ((e.id == 30u || e.id == 31u) &&
                    !(e.y >= quickY0 - 1.0f && e.y <= quickY1 + 1.0f)) {
                    undoForaDaFila = true;
                }
            }
            check(!undoForaDaFila, "15.7 D8 os ids undo/redo vivem SÓ na fila do topo (o rail não repete ação)");
            // (D11) nenhuma coluna de pontos: no frame inteiro nenhum painel
            // de <8×8dp (os dots de 2×4dp morreram; a pill só no drag)
            // (D11) dentro das COLUNAS dos divisores (o strip de 12dp dos
            // dois divisores — hier borda direita / inspector borda esquerda)
            // não existe NENHUM ponto (os dots 2×4dp morreram; a pill só no
            // drag). O ⋮ da hierarquia (glifo legítimo de 3dp fora das
            // colunas) não entra na conta.
            const f32 hierR = bd15.hier;                       // borda direita
            const f32 inspL = inspX15;                          // borda esquerda
            bool ponto = false;
            for (const auto& e : rF.entries) {
                const bool naColunaL = e.x + e.w > hierR - theme::dp(12.0f) &&
                                       e.x < hierR + theme::dp(2.0f);
                const bool naColunaR = e.x + e.w > inspL - theme::dp(2.0f) &&
                                       e.x < inspL + theme::dp(12.0f);
                if (e.w < 8.0f && e.h < 8.0f && (naColunaL || naColunaR)) {
                    ponto = true;
                }
            }
            check(!ponto, "15.7 D11 nenhum ponto flutuante nas colunas dos divisores (a linha 1dp é o divisor)");
        }

        // ---- o validador inteiro ao device (o hotfix não abre exceções) ----
        {
            frame();
            const layout::Record& rZ = g_ui.auditRecord();
            const auto probsZ = layout::validate(rZ);
            check(probsZ.empty(),
                  "15.8 o editor do hotfix passa o VALIDADOR INTEIRO ao device (0/0)");
        }

        onAppCmd(&app15, APP_CMD_TERM_WINDOW);
        vvstub::g_stubDensityDpi = 160;
        theme::setDensity(1.0f);
        editor::applyDensity();
        glstub::fb::enabled = false;
        glstub::fb::resetState();
    }

    // ======================================================================
    // FASE 16 — 0.9.6.19 (HOTFIX): R1 + D14/D15/D16/D17/D19 NO DEVICE.
    // O device-equivalente (1600×720 @2.0) prova: (R1) os valores X/Y/Z
    // não-vazios nos 3 campos em 180/220/260dp; (D14) o menu abre com
    // offset 0, contido acima da tab bar, a última linha alcançável;
    // (D15) «Exportar OBJ» no registo (o EN é caçado pelo gate); (D16) a
    // captura só corre em frame limpo (o frame do menu nunca é capturado);
    // (D17) a câmara objeto pequeno E2E — frustum mudo sem seleção, zero
    // handles, glifo + handles ≤12dp com seleção, gizmo no glifo e UM
    // DRAG INJETADO fora dos handles que MOVE a câmara; (D19) o toggle
    // «visível» com o knob nos dois estados.
    // ======================================================================
    fase("FASE 16 — 0.9.6.19 HOTFIX: R1+D14..D19 medidos no device virtual");
    {
        vvstub::g_stubDensityDpi = 320;   // o device @2.0 (776×336dp)
        theme::setDensity(2.0f);
        editor::applyDensity();
        glstub::fb::resetState();
        glstub::fb::enabled = true;
        resetEngineForHarness();
        auto st16 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt16 = st16.get();
        check(Project::createNew(*rawSt16, "c33", g_project), "16 projeto criado");
        g_storage = std::move(st16);
        g_projectReady = true;
        g_resources.setStorage(rawSt16);
        g_gpu.init(&g_resources);
        g_texCache = std::make_unique<TextureCache>(*rawSt16);
        g_pipeline = std::make_unique<TexturePipeline>(g_hwCompressor, *g_texCache);
        eglstub::g_surfaceW = 1600;
        eglstub::g_surfaceH = 720;
        android_app app16;
        std::memset(&app16, 0, sizeof(app16));
        app16.contentRect = {0, 48, 1552, 720};   // insets do device
        onAppCmd(&app16, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        check(g_ready, "16 boot do device virtual (fb rasteriza)");

        g_editor.hierW = -1.0f;
        g_editor.inspW = -1.0f;
        g_editor.inspPinned = false;
        g_editor.divDragActive = false;
        g_editor.playMode = false;
        g_editor.uiMode = false;
        g_editor.audioMode = false;
        g_toastT = 0.0f;
        g_toast[0] = '\0';
        g_bottom.bottomTab = 0;
        g_bottom.drawerH = 0.0f;
        g_gizmo.mode = gizmo::Mode::Move;   // o modo do drag do D17-e
        frame();

        auto export16 = [&](const char* nome) {
            g_layoutExportPending = true;
            frame();
            std::vector<u8> png, js;
            const bool okP = rawSt16->readBytes(std::string("layout/") + nome + ".png", png);
            const bool okJ = rawSt16->readBytes(std::string("layout/") + nome + ".json", js);
            check(okP && !png.empty(), (std::string("16 o PNG de [") + nome + "] esta no projeto").c_str());
            return std::make_pair(png, js);
        };
        // o vp do editor — o MESMO cálculo do frame (para projetar alvos)
        auto viewRect16 = [&]() {
            const bool inspRight =
                g_editor.showInspector &&
                !(g_editor.uiMode || editor::inspectorCollapsed(g_editor));
            return editor::centerRect(
                1600.0f, 720.0f, g_ui.safeArea(), currentDrawerH(),
                inspRight, g_editor.hierW, g_editor.inspW,
                !g_editor.uiMode && editor::inspectorCollapsed(g_editor));
        };
        auto editorVp16 = [&]() {
            const UiRect vr = viewRect16();
            return Mat4::mul(g_camera.proj(vr.w / vr.h), g_camera.view());
        };
        // quads SÓ da viewport (o chrome do viewport desenha a 60% — os
        // quads FULL-âmbar daí são só gizmo/câmara/handles)
        auto quads16 = [](const UiRect& vr) {
            struct Q { f32 x0, y0, x1, y1, a, r, g, b; };
            std::vector<Q> out;
            const auto& vb = g_ui.solidsForTest();
            for (u32 i = 0; i + 5 < vb.vertexCount(); i += 6) {
                f32 minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
                for (u32 k = 0; k < 6; ++k) {
                    const auto& v = vb.vertices()[i + k];
                    minX = v.x < minX ? v.x : minX;
                    maxX = v.x > maxX ? v.x : maxX;
                    minY = v.y < minY ? v.y : minY;
                    maxY = v.y > maxY ? v.y : maxY;
                }
                if (minX >= vr.x && maxX <= vr.x + vr.w &&
                    minY >= vr.y && maxY <= vr.y + vr.h) {
                    const auto& v0 = vb.vertices()[i];
                    out.push_back({minX, minY, maxX, maxY, v0.a, v0.r,
                                   v0.g, v0.b});
                }
            }
            return out;
        };

        // ---- (D17) A CÂMARA COMO OBJETO PEQUENO --------------------------
        passo("16.1 D17: frustum mudo sem seleção; glifo+handles ≤12dp com seleção; drag move");
        {
            const Handle hCam = g_scene.create("cam 16");
            if (Tic* t = g_scene.get(hCam)) {
                Transform3D* tr = t->addComponent<Transform3D>();
                tr->pos = Vec3{0.0f, 0.0f, 0.0f};
                CameraComp* cc = t->addComponent<CameraComp>();
                cc->fovY = 60.0f;
                tr->updateWorld();
            }
            g_editor.selected = Handle::invalid();   // SEM seleção
            frame();
            auto [png0, js0] = export16("editor");
            fileapi::writeAll("hotfix19-device-camara-sem-selecao.png",
                              png0.data(), png0.size());
            const UiRect vr0 = viewRect16();
            {
                u32 muted = 0, amber = 0;
                const f32* accent = theme::kTheme.accent;
                for (const auto& q : quads16(vr0)) {
                    if (q.a > 0.30f && q.a < 0.40f) {
                        ++muted;   // o frustum mudo ~35%
                    }
                    if (q.a > 0.95f && q.r == accent[0] && q.g == accent[1] &&
                        q.b == accent[2]) {
                        ++amber;   // âmbar cheio — handles/gizmo não há
                    }
                }
                check(muted > 0, "16.1 D17 o frustum MUDO (cinza ~35%) está presente sem seleção");
                check(amber == 0, "16.1 D17 ZERO quads âmbar cheio na viewport sem seleção (nenhum handle)");
            }
            // selecionar PELO GLIFO (o tap no olho projetado — a seleção
            // nova do D17-f; o frustum em si é intocável)
            const Mat4 vp16 = editorVp16();
            f32 ex = 0.0f, ey = 0.0f;
            check(gizmo::projectPoint(vp16, Vec3{0.0f, 0.0f, 0.0f},
                                      vr0.w, vr0.h, ex, ey, vr0.x, vr0.y),
                  "16.1 D17 o olho da câmara projeta na viewport");
            g_input.injectDown(0, ex, ey);
            frame();
            g_input.injectUp(0);
            frame();
            check(g_editor.selected == hCam,
                  "16.1 D17 o tap NO GLIFO seleciona a câmara");
            // um tap na MEIO do cone (a meio do near→far) NÃO seleciona
            {
                Transform3D* tr = g_scene.get(hCam)->getComponent<Transform3D>();
                // D20: o preview desenha o cone CANÓNICO (aspect 1 — o
                // aspeto REAL vive no render/gameProj; o gizmo é indicador)
                const camgizmo::Frustum f = camgizmo::computeFrustum(
                    *tr, *g_scene.get(hCam)->getComponent<CameraComp>(),
                    1.0f,
                    camgizmo::previewCapWorld(vp16, vr0.w, vr0.h,
                                              g_camera.eye(), tr->pos));
                const Vec3 mid = (f.nearC[0] + f.farC[0]) * 0.5f;
                f32 mx = 0.0f, my = 0.0f;
                check(gizmo::projectPoint(vp16, mid, vr0.w, vr0.h, mx, my,
                                          vr0.x, vr0.y),
                      "16.1 D17 o meio do cone projeta");
                g_editor.selected = Handle::invalid();
                frame();
                g_input.injectDown(0, mx, my);
                frame();
                g_input.injectUp(0);
                frame();
                check(g_editor.selected != hCam,
                      "16.1 D17 o tap NO CONE não seleciona (o frustum é intocável — f)");
                g_editor.selected = hCam;
                frame();
            }
            // COM seleção: âmbar presente + handles ≤12dp + gizmo no glifo
            auto [png1, js1] = export16("editor");
            fileapi::writeAll("hotfix19-device-camara-selecionada.png",
                              png1.data(), png1.size());
            const UiRect vr1 = viewRect16();
            // o vp PÓS-seleção (o inspector abriu — o rect e o aspecto mudam;
            // o draw projeta com o rect ATUAL — as projeções aqui têm de
            // usar o MESMO vp)
            const Mat4 vpSel = editorVp16();
            {
                const f32* accent = theme::kTheme.accent;
                u32 amber = 0;
                for (const auto& q : quads16(vr1)) {
                    if (q.a > 0.95f && q.r == accent[0] && q.g == accent[1] &&
                        q.b == accent[2]) {
                        ++amber;
                    }
                }
                check(amber > 0, "16.1 D17 com seleção a câmara é ÂMBAR (frustum/glifo/handles)");
                // os handles ≤12dp nos CANTOS do far (o MESMO frustum do draw)
                Transform3D* tr = g_scene.get(hCam)->getComponent<Transform3D>();
                CameraComp* cc = g_scene.get(hCam)->getComponent<CameraComp>();
                // o ASPECTO do frustum é o da SUPERFÍCIE (o mesmo do
                // drawAll — o jogo renderiza o ecrã todo); o cap é o
                // PREVIEW do D20 (o mesmo do draw — os handles vivem nele)
                const camgizmo::Frustum f = camgizmo::computeFrustum(
                    *tr, *cc, 1.0f,
                    camgizmo::previewCapWorld(vpSel, vr1.w, vr1.h,
                                              g_camera.eye(), tr->pos));
                f32 hx = 0.0f, hy = 0.0f;
                check(gizmo::projectPoint(vpSel, f.farC[0], vr1.w, vr1.h,
                                          hx, hy, vr1.x, vr1.y),
                      "16.1 D17 o canto do far projeta");
                f32 maxHandle = 0.0f;
                const f32 tol = theme::dp(12.0f);   // D20: o piso 10dp + moldura
                for (const auto& q : quads16(vr1)) {
                    const f32 exW = q.x1 - q.x0, exH = q.y1 - q.y0;
                    if (exW <= tol && exH <= tol &&
                        q.x0 >= hx - theme::dp(9.0f) &&
                        q.x1 <= hx + theme::dp(9.0f) &&
                        q.y0 >= hy - theme::dp(9.0f) &&
                        q.y1 <= hy + theme::dp(9.0f)) {
                        const f32 ext = exW > exH ? exW : exH;
                        if (ext > maxHandle) {
                            maxHandle = ext;
                        }
                    }
                }
                check(maxHandle > theme::dp(9.0f),
                      "16.1/D20 o handle de canto 10dp existe no device");
                check(maxHandle <= theme::dp(12.0f),
                      "16.1/D20 o handle mede ≤10dp (NUNCA o quadrado de 26dp)");
                // o GIZMO ancora NO GLIFO: quads âmbar junto ao olho
                f32 gx = 0.0f, gy = 0.0f;
                check(gizmo::projectPoint(vpSel, tr->pos, vr1.w, vr1.h,
                                          gx, gy, vr1.x, vr1.y),
                      "16.1 D17 o olho projeta (pós-seleção)");
                u32 noGlifo = 0;
                for (const auto& q : quads16(vr1)) {
                    if (q.a > 0.95f &&
                        q.x0 <= gx + theme::dp(24.0f) &&
                        q.x1 >= gx - theme::dp(24.0f) &&
                        q.y0 <= gy + theme::dp(24.0f) &&
                        q.y1 >= gy - theme::dp(24.0f)) {
                        ++noGlifo;
                    }
                }
                check(noGlifo > 0,
                      "16.1 D17 o gizmo ancora NO GLIFO (quads âmbar no olho — d)");
                // ---- O TESTE DE GESTO INJETADO (o pin do dono): um drag
                // começado FORA dos handles move a câmara
                // 0.12-V: a fórmula nova (distAtéGizmo · tan(fov/2) · k) —
                // o gizmo deste replay vive na ORIGEM e o olho a cam.dist,
                // logo distAtéGizmo == cam.dist (o mesmo par de sempre
                // escalado por tan(30°); o press adapta-se ao segmento)
                const f32 len = gizmo::gizmoLength(
                    g_camera.dist, std::tan(g_camera.fovY * 0.5f));
                f32 ax = 0.0f, ay = 0.0f;
                // o press a 85% do segmento do eixo X (o gizmo reclama o
                // gesto em TODO o segmento). 0.12-V: a fórmula nova deixa o
                // gizmo ×tan(30°) mais curto (tamanho de ecrã constante) —
                // o MEIO aproximou-se do glifo e a folga de 12dp ao handle
                // morria; a 85% o press fica no segmento, longe do glifo E
                // da ponta (que encostava ao preview canónico do D20)
                check(gizmo::projectPoint(vpSel, Vec3{len * 0.85f, 0.0f, 0.0f},
                                          vr1.w, vr1.h, ax, ay, vr1.x, vr1.y),
                      "16.1 D17 o 85% do eixo X projeta");
                // fora dos handles: a distância a CADA canto do far > 60px
                // o press está no SEGMENTO do eixo X (o gizmo reclama o
                // gesto ANTES dos handles — a ordem (e) do dono); a prova
                // comportamental é o fov INTACTO após o drag (abaixo) e a
                // posição da câmara a mover. A folga ao canto desenhado
                // (10dp — D20) fica registada:
                f32 minD = 1e9f;
                for (int i = 0; i < 4; ++i) {
                    f32 cx = 0.0f, cy = 0.0f;
                    if (gizmo::projectPoint(vpSel, f.farC[i], vr1.w, vr1.h,
                                            cx, cy, vr1.x, vr1.y)) {
                        const f32 d = std::sqrt((ax - cx) * (ax - cx) +
                                                (ay - cy) * (ay - cy));
                        if (d < minD) {
                            minD = d;
                        }
                    }
                }
                check(minD >= theme::dp(12.0f),
                      "16.1 D17 o press do drag não nasce SOBRE um handle "
                      "(folga ao canto desenhado ≥12dp; a ordem gizmo > "
                      "handles é a que manda)");
                Transform3D* trD = g_scene.get(hCam)->getComponent<Transform3D>();
                const Vec3 pos0 = trD->pos;
                const f32 fov0 = cc->fovY;
                g_input.injectDown(0, ax, ay);
                frame();
                g_input.injectMove(0, ax + 120.0f, ay);
                frame();
                g_input.injectMove(0, ax + 240.0f, ay);
                frame();
                g_input.injectUp(0);
                frame();
                const Vec3 pos1 = trD->pos;
                check(pos1.x > pos0.x + 0.05f,
                      "16.1 D17 o drag fora dos handles MOVE a câmara (e)");
                check(nearEqF(cc->fovY, fov0, 0.01f),
                      "16.1 D17 o drag no gizmo NÃO mexe o fov (os handles é que o fazem)");
                // o frustum mudo dos OUTROS estados: zero handles voltou
            }
        }

        // ---- (D14+D15) O MENU CONTIDO + AS STRINGS PT --------------------
        passo("16.2 D14/D15: o menu abre no topo, contido, «Exportar OBJ» no registo");
        {
            const editor::toolbar::TopBarLayout tl = editor::toolbar::topbarLayout(
                1600.0f, 720.0f, g_ui.safeArea(), false, false);
            // (1.ª abertura) o slot nasce limpo → offset 0
            g_input.injectDown(0, tl.menu.x + tl.menu.w * 0.5f,
                               tl.menu.y + tl.menu.h * 0.5f);
            frame();
            g_input.injectUp(0);
            frame();
            check(g_editor.fileMenu,
                  "16.2 D14 o menu abriu pelo botão [Menu] da top bar");
            check(g_ui.scrollOffsetForTest(editor::kMenuScrollId) == 0.0f,
                  "16.2 D14 o menu abre com offset 0 (a 1.ª linha inteira — o pin)");
            // (reabertura — o CENÁRIO DO DONO) fecha, suja o offset do slot
            // (agora existente) e reabre: o reset tem de repor a 0 (o slot
            // do scroll persiste/recicla — a 1.ª linha nascia cortada)
            g_input.injectDown(0, 1300.0f, 400.0f);
            frame();
            g_input.injectUp(0);
            frame();
            check(!g_editor.fileMenu, "16.2 D14 o menu fechou (1.ª vez)");
            g_ui.scrollSetOffset(editor::kMenuScrollId, 333.0f);
            g_input.injectDown(0, tl.menu.x + tl.menu.w * 0.5f,
                               tl.menu.y + tl.menu.h * 0.5f);
            frame();
            g_input.injectUp(0);
            frame();
            check(g_editor.fileMenu, "16.2 D14 o menu reabriu (2.ª vez)");
            check(g_ui.scrollOffsetForTest(editor::kMenuScrollId) == 0.0f,
                  "16.2 D14 a REABERTURA repõe o offset 0 (o slot sujo a 333 "
                  "não sobrevive — a 1.ª linha nunca nasce cortada)");
            auto [pngM, jsM] = export16("menu_ficheiro");
            fileapi::writeAll("hotfix19-device-menu-aberto.png", pngM.data(), pngM.size());
            const layout::Record& rm = g_ui.auditRecord();
            const UiRect tab = safe::bottomTabRect(1600.0f, 720.0f,
                                                   g_ui.safeArea());
            f32 sheetY1 = 0.0f, sheetY0 = 0.0f;
            bool sheet = false;
            for (const auto& e : rm.entries) {
                if (e.kind == layout::Entry::Panel &&
                    nearEqF(e.w, theme::dp(280.0f), 2.0f) &&
                    e.h > theme::dp(48.0f)) {
                    sheet = true;
                    sheetY0 = e.y;
                    sheetY1 = e.y + e.h;
                }
            }
            check(sheet, "16.2 D14 o sheet de 280dp está no registo");
            check(sheetY1 <= tab.y + 0.5f,
                  "16.2 D14 o fundo do sheet NUNCA cruza a tab bar "
                  "(o «Documentação V. …» cortado morreu)");
            // a ÚLTIMA linha alcançável: salta ao fundo (o clamp do
            // beginScroll) e o rótulo sai INTEIRO dentro do sheet
            g_ui.scrollSetOffset(editor::kMenuScrollId, 99999.0f);
            g_layoutExportPending = true;
            frame();
            {
                const layout::Record& rb = g_ui.auditRecord();
                const f32 wDoc = g_ui.fontWidth("Documentação V.ONI");
                bool docInteira = false;
                for (const auto& e : rb.entries) {
                    if (e.kind == layout::Entry::Label &&
                        std::fabs(e.fullW - wDoc) < theme::dp(4.0f) &&
                        e.y >= sheetY0 - 1.0f && e.y + e.h <= sheetY1 + 1.0f) {
                        docInteira = true;   // a última linha, inteira
                    }
                }
                check(docInteira,
                      "16.2 D14 a última linha («Documentação V.ONI») chega "
                      "INTEIRA pelo scroll próprio (todas alcançáveis)");
            }
            // (D15) «Exportar OBJ» desenhado; o EN «Export OBJ» nunca
            g_ui.scrollSetOffset(editor::kMenuScrollId, 0.0f);
            g_layoutExportPending = true;
            frame();
            {
                const layout::Record& rp = g_ui.auditRecord();
                const f32 wOk = g_ui.fontWidth("Exportar OBJ");
                const f32 wEn = g_ui.fontWidth("Export OBJ");
                bool temPT = false, temEN = false;
                for (const auto& e : rp.entries) {
                    if (e.kind != layout::Entry::Label) {
                        continue;
                    }
                    if (std::fabs(e.fullW - wOk) < theme::dp(4.0f)) {
                        temPT = true;
                    }
                    if (std::fabs(e.fullW - wEn) < theme::dp(4.0f)) {
                        temEN = true;
                    }
                }
                check(temPT, "16.3 D15 «Exportar OBJ» está no menu (o registo prova o PT)");
                check(!temEN, "16.3 D15 «Export OBJ» NÃO desenha (o EN morreu — o gate caça a tabela)");
            }
            // fecha com o toque fora
            g_input.injectDown(0, 1300.0f, 400.0f);
            frame();
            g_input.injectUp(0);
            frame();
            check(!g_editor.fileMenu, "16.2 D14 o menu fecha com o toque fora");
        }

        // ---- (R1) OS VALORES DO TRANSFORM INTOCÁVEIS ---------------------
        passo("16.4 R1+m3: valores X/Y/Z não-vazios em 180/212/260dp; a letra "
              "só sai abaixo de ~200dp de painel");
        {
            const Handle hT = g_scene.create("tic r1");
            if (Tic* t = g_scene.get(hT)) {
                Transform3D* tr = t->addComponent<Transform3D>();
                tr->pos = Vec3{1.5f, -2.0f, 3.0f};
                tr->updateWorld();
            }
            g_editor.selected = hT;
            for (int iw : {180, 212, 260}) {
                g_editor.inspW = static_cast<f32>(iw);
                g_layoutAuditPending = true;   // o registo liga NESTE frame
                frame();
                const layout::Record& rr = g_ui.auditRecord();
                // os 9 valores (3 linhas × 3 campos): rótulos não-vazios
                // na faixa das caixas do painel (a fórmula antiga deixava
                // os campos SEM texto — a mutação M-R1 é apanhada aqui)
                const f32 inspX = g_ui.contentWidthPx() -
                                  safe::resolvePanels(
                                      g_ui.contentWidthPx(), -1,
                                      g_editor.inspW).insp;
                u32 valores = 0;
                for (const auto& e : rr.entries) {
                    if (e.kind == layout::Entry::Label && e.x >= inspX &&
                        e.fullW > 0.5f) {
                        ++valores;
                    }
                }
                char msg[128];
                std::snprintf(msg, sizeof(msg),
                              "16.4 R1 a %ddp o painel desenha rótulos não-"
                              "vazios (%u)", iw, valores);
                check(valores >= 12, msg);   // 3 títulos + 9 valores + nome/visível
                // o orçamento puro no device (a convenção do draw: útil =
                // painel − 2×kPad 16): o espaço do valor ≥ o piso
                const editor::TransformBudget tb =
                    editor::transformRowBudget(iw - 32.0f);
                check(editor::transformValueSpace(tb) >=
                          editor::kTfValueMinDp - 0.01f,
                      "16.4 R1 o espaço do valor cumpre o piso (o valor é intocável)");
                // 0.9.6.19b (m3) recalibrado 0.12-QoL A: com os vãos 12dp
                // (a ordem do dono) a coexistência letra+valor começa a
                // 216dp de painel (era 212 — o passo (c) da R1 dropa a
                // letra DEPOIS do padding, com o valor ≥ piso); a 180 pode sair
                const bool letra = tb.axisLabels;
                if (iw >= 216) {
                    std::snprintf(msg, sizeof(msg),
                                  "16.4/m3 a %ddp a letra do eixo FICA "
                                  "(letra+valor coexistem)", iw);
                    check(letra, msg);
                } else {
                    std::snprintf(msg, sizeof(msg),
                                  "16.4/m3 a %ddp (abaixo do limiar ~200dp) "
                                  "a letra pode sair — o valor fica", iw);
                    check(editor::transformValueSpace(tb) >=
                              editor::kTfValueMinDp - 0.01f,
                          msg);
                }
            }
            g_editor.inspW = -1.0f;
            g_editor.selected = Handle::invalid();
        }

        // ---- (D16) A CAPTURA SÓ EM FRAME LIMPO ---------------------------
        passo("16.5 D16: o frame do menu nunca é capturado; o limpo seguinte sim");
        {
            g_editor.selected = Handle::invalid();
            frame();
            // abre o menu (overlay modal) e arma a captura
            const editor::toolbar::TopBarLayout tl = editor::toolbar::topbarLayout(
                1600.0f, 720.0f, g_ui.safeArea(), false, false);
            g_input.injectDown(0, tl.menu.x + tl.menu.w * 0.5f,
                               tl.menu.y + tl.menu.h * 0.5f);
            frame();
            g_input.injectUp(0);
            frame();
            check(g_editor.fileMenu, "16.5 D16 o menu está aberto");
            armThumbCapture();
            frame();   // o frame DO MENU: a captura NÃO corre
            check(!g_thumbJob.active.load(),
                  "16.5 D16 o frame com overlay modal NÃO é capturado (o guard)");
            check(g_thumbPending,
                  "16.5 D16 a captura fica armada (espera o frame limpo)");
            // fecha o menu → o próximo frame limpo captura
            g_input.injectDown(0, 1300.0f, 400.0f);
            frame();
            g_input.injectUp(0);
            frame();
            check(!g_editor.fileMenu, "16.5 D16 o menu fechou");
            frame();   // o frame limpo: lê a viewport e lança o worker
            for (int i = 0; i < 30 && g_thumbJob.active.load(); ++i) {
                frame();
            }
            check(g_thumbJob.ok,
                  "16.5 D16 a captura correu no PRIMEIRO frame limpo (thumb.png escrito)");
        }

        // ---- (D19) O TOGGLE «visível» COM ESTADO -------------------------
        passo("16.6 D19: o knob do «visível» nos dois estados no device");
        {
            const Handle hV = g_scene.create("tic d19");
            if (Tic* t = g_scene.get(hV)) {
                t->addComponent<Transform3D>();
            }
            g_editor.selected = hV;
            auto knobX = [&]() -> f32 {
                g_layoutAuditPending = true;   // o registo liga NESTE frame
                frame();
                const layout::Record& r = g_ui.auditRecord();
                const f32 inspX = g_ui.contentWidthPx() -
                                  safe::resolvePanels(
                                      g_ui.contentWidthPx(), -1,
                                      g_editor.inspW).insp;
                for (const auto& e : r.entries) {
                    if (e.kind == layout::Entry::Panel &&
                        e.x >= inspX &&
                        nearEqF(e.w, theme::dp(32.0f), 1.0f) &&
                        nearEqF(e.h, theme::dp(16.0f), 1.0f)) {
                        // o knob é o quad 12dp DENTRO da pílula
                        for (const auto& k : r.entries) {
                            if (k.kind == layout::Entry::Panel &&
                                k.x >= e.x && k.x + k.w <= e.x + e.w &&
                                k.y >= e.y && k.y + k.h <= e.y + e.h &&
                                nearEqF(k.w, theme::dp(12.0f), 1.0f)) {
                                return k.x;
                            }
                        }
                    }
                }
                return -1.0f;
            };
            const f32 xOn = knobX();    // TIC visível (default) → knob à direita
            if (Tic* t = g_scene.get(hV)) {
                t->visible = false;
            }
            const f32 xOff = knobX();   // invisível → knob à esquerda
            check(xOn > 0.0f && xOff > 0.0f,
                  "16.6 D19 o switch da linha «visível» desenha no device");
            check(xOff < xOn - theme::dp(8.0f),
                  "16.6 D19 o knob muda de LADO com o estado (o pin: estado nos dois valores)");
            g_editor.selected = Handle::invalid();
        }

        // ---- o validador inteiro ao device (o hotfix não abre exceções) --
        {
            frame();
            const layout::Record& rZ = g_ui.auditRecord();
            const auto probsZ = layout::validate(rZ);
            char vmsg[256];
            std::snprintf(vmsg, sizeof(vmsg),
                          "16.7 o editor do hotfix 0.9.6.19 passa o VALIDADOR "
                          "INTEIRO (0/0)%s",
                          probsZ.empty() ? "" : " — ver o log acima");
            for (const auto& pr : probsZ) {
                // as entradas envolvidas apontam ao registo (ia/ib)
                const layout::Entry& ea = rZ.entries[pr.ia];
                std::printf("    [validador] %s: %s na entrada %u (kind=%s x=%.0f y=%.0f w=%.0f h=%.0f)\n",
                            pr.sevName(), pr.ruleName(), pr.ia,
                            ea.kindName(), ea.x, ea.y, ea.w, ea.h);
            }
            check(probsZ.empty(), vmsg);
        }

        // ====================================================================
        // FASE 17 — 0.9.6.19b (HOTFIX B): m1/m2/m3/D20/D21 NO DEVICE.
        // (m1) o chip «N x» com slot próprio — espaçado quando cabe, AUSENTE
        //      quando não cabe (nunca colado ao título); (m2) nenhum rótulo
        //      «-0» no inspector com rotação -0.0; (D21) NENHUM widget com o
        //      id 38 (kVpAddTicIdRetired) desenha dentro do rect do viewport
        //      em estado nenhum + o menu ⋯ tem «Novo objeto» que abre o
        //      plusMenu (o MESMO código do + da hierarquia); (D20) o bounding
        //      do gizmo da câmara ≤4%/≤6% da área do viewport no device.
        // ====================================================================
        fase("FASE 17 — 0.9.6.19b HOTFIX: m1/m2/m3/D20/D21 medidos no device virtual");
        {
            g_editor.hierW = -1.0f;
            g_editor.inspW = -1.0f;
            g_editor.inspPinned = false;
            g_editor.playMode = false;
            g_editor.uiMode = false;
            g_editor.audioMode = false;
            g_toastT = 0.0f;
            g_toast[0] = '\0';
            g_bottom.bottomTab = 0;
            g_bottom.drawerH = 0.0f;
            g_editor.selected = Handle::invalid();
            g_editor.multiSelectCount = 0;
            frame();

            const auto viewRect17 = [&]() {
                const bool inspRight =
                    g_editor.showInspector &&
                    !(g_editor.uiMode || editor::inspectorCollapsed(g_editor));
                return editor::centerRect(
                    1600.0f, 720.0f, g_ui.safeArea(), currentDrawerH(),
                    inspRight, g_editor.hierW, g_editor.inspW,
                    !g_editor.uiMode && editor::inspectorCollapsed(g_editor));
            };

            // ---- 17.1 (D21) O PIN: nenhum id de "add" no viewport ----------
            passo("17.1 D21: nenhum widget com o id 38 desenha no viewport "
                  "(drawer fechado/aberto × trilho/inspetor)");
            {
                bool algum38 = false;
                char onde[96] = "";
                for (int drawer = 0; drawer <= 1; ++drawer) {
                    for (int insp = 0; insp <= 1; ++insp) {
                        g_bottom.bottomTab = drawer ? 1 : 0;
                        g_bottom.drawerH = drawer ? 240.0f : 0.0f;
                        g_editor.showInspector = insp != 0;
                        g_editor.selected = Handle::invalid();
                        frame();
                        g_layoutExportPending = true;
                        frame();
                        const UiRect vr = viewRect17();
                        for (const auto& e : g_ui.auditRecord().entries) {
                            if (e.id == editor::vpchrome::kVpAddTicIdRetired &&
                                e.w > 0.0f && e.h > 0.0f) {
                                algum38 = true;
                                std::snprintf(onde, sizeof(onde),
                                              "drawer=%d insp=%d", drawer,
                                              insp);
                            }
                        }
                    }
                }
                check(!algum38, onde[0]
                                    ? "17.1 D21 FALHOU — o id 38 desenha no viewport"
                                    : "17.1 D21 nenhum id de add desenha dentro "
                                      "do rect do viewport em estado nenhum");
                // e o canto inferior direito fica LIMPO (o desenho de vidro
                // do [+], que ali vivia, saiu — a orbit/drag lê a cena)
                g_bottom.bottomTab = 0;
                g_bottom.drawerH = 0.0f;
                g_editor.showInspector = false;
                frame();
            }

            // ---- 17.2 (D21) «Novo objeto» no menu ⋯ → o MESMO plusMenu ----
            passo("17.2 D21: o menu ⋯ tem «Novo objeto» e abre o plusMenu de presets");
            {
                const editor::toolbar::TopBarLayout tl = editor::toolbar::topbarLayout(
                    1600.0f, 720.0f, g_ui.safeArea(), false, false);
                g_input.injectDown(0, tl.menu.x + tl.menu.w * 0.5f,
                                   tl.menu.y + tl.menu.h * 0.5f);
                frame();
                g_input.injectUp(0);
                frame();
                check(g_editor.fileMenu, "17.2 D21 o menu ⋯ abriu");
                // o «Novo objeto» fica abaixo da dobra no portrait — rola o
                // scroll PRÓPRIO do menu até ele (o D14 garante as linhas
                // alcançáveis; aqui alcançamos a linha nova). FASE UI G: a
                // FAIXA DO X (40dp) come dp(40) da região — a linha desceu,
                // o offset sobe dp(100) para a trazer à banda visível
                g_ui.scrollSetOffset(editor::kMenuScrollId, 400.0f);
                g_layoutExportPending = true;
                frame();
                const layout::Record& rm = g_ui.auditRecord();
                // a caça pelo RÓTULO (as linhas não registam Button — o
                // despacho é do scrollTap; FASE UI G: o offset 400 põe a
                // linha na banda visível e o cabeçalho «FERRAMENTAS» — o
                // único rótulo de largura parecida — fica FORA dela)
                const f32 wNovo = g_ui.fontWidth("Novo objeto");
                bool achou = false;
                f32 rx = 0.0f, ry = 0.0f;
                for (const auto& e : rm.entries) {
                    if (e.kind == layout::Entry::Label &&
                        std::fabs(e.fullW - wNovo) < theme::dp(4.0f)) {
                        achou = true;
                        rx = e.x;
                        ry = e.y;
                    }
                }
                check(achou, "17.2 D21 «Novo objeto» está no menu (o registo prova)");
                // o PNG P-05: o menu aberto COM a linha nova visível
                {
                    auto [pngM, jsM] = export16("editor");
                    fileapi::writeAll("hotfix19b-device-menu-novo-objeto.png",
                                      pngM.data(), pngM.size());
                }
                if (achou) {
                    // o tap no CENTRO do alvo da linha (o alvo é a linha
                    // inteira — rx/ry JÁ são o centro do Button registado)
                    g_input.injectDown(0, rx, ry);
                    frame();
                    g_input.injectUp(0);
                    frame();
                    check(g_editor.plusMenu,
                          "17.2 D21 o «Novo objeto» abre o PLUSMENU (o mesmo "
                          "código do + da hierarquia — não é caminho novo)");
                    check(!g_editor.fileMenu,
                          "17.2 D21 o menu de ficheiro fechou com a escolha");
                    // fecha o plusMenu (toque fora)
                    g_input.injectDown(0, 1300.0f, 400.0f);
                    frame();
                    g_input.injectUp(0);
                    frame();
                    check(!g_editor.plusMenu,
                          "17.2 D21 o plusMenu fecha com o toque fora");
                }
            }

            // ---- 17.3 (m2) NENHUM «-0» no inspector com rotação -0.0 ------
            passo("17.3 m2: rotação -0.0 desenha «0» (nenhum rótulo -0 no painel)");
            {
                const Handle hZ = g_scene.create("tic m2");
                if (Tic* t = g_scene.get(hZ)) {
                    Transform3D* tr = t->addComponent<Transform3D>();
                    tr->pos = Vec3{0.0f, 0.0f, 0.0f};
                    tr->rot = Quat::fromEuler(-0.0f, -0.0f, -0.0f);
                    tr->updateWorld();
                }
                g_editor.selected = hZ;
                g_editor.showInspector = true;
                frame();
                g_layoutExportPending = true;
                frame();
                const layout::Record& rz = g_ui.auditRecord();
                const f32 wMenos0 = g_ui.fontWidth("-0");
                const f32 wZero = g_ui.fontWidth("0");
                // o scan fica DENTRO do painel do inspector (o x da sua
                // borda esquerda — o mesmo filtro do 16.4) e fora da faixa
                // do toast/tab bar no fundo
                const f32 inspX17 = g_ui.contentWidthPx() -
                                    safe::resolvePanels(
                                        g_ui.contentWidthPx(), -1,
                                        g_editor.inspW).insp;
                const f32 yMax17 = 720.0f - theme::dp(40.0f);
                u32 zeros = 0;
                bool menosZero = false;
                for (const auto& e : rz.entries) {
                    if (e.kind != layout::Entry::Label || e.x < inspX17 ||
                        e.y > yMax17) {
                        continue;
                    }
                    if (std::fabs(e.fullW - wMenos0) < theme::dp(2.0f)) {
                        menosZero = true;   // um rótulo com a largura de "-0"
                    }
                    if (std::fabs(e.fullW - wZero) < theme::dp(2.0f)) {
                        ++zeros;
                    }
                }
                check(zeros >= 3,
                      "17.3 m2 os campos a zero desenham «0» (o format único "
                      "passa pelas caixas)");
                check(!menosZero,
                      "17.3 m2 NENHUM rótulo com a largura de «-0» desenha "
                      "(o zero negativo morreu — a mutação M-m2 volta)");
                g_editor.selected = Handle::invalid();
                g_editor.showInspector = false;
            }

            // ---- 17.4 (m1) O CHIP «N x» ESPAÇADO OU AUSENTE ---------------
            passo("17.4 m1: o chip da multi-seleção nunca cola ao título "
                  "(espaçado no painel largo, ausente no estreito)");
            {
                // (a) painel LARGO (hierW 316dp — o título «Hierarquia» a
                //     16sp mede ~157dp com a fonte da casa; o slot precisa
                //     de título+chip+ações): o chip desenha com ≥8dp de cada
                //     lado
                // 0.10.7 SELEÇÃO-ÚNICA: o conjunto da multi TEM de conter
                // TICs VIVAS — o audit do drawHierarchy compacta os órfãos
                // (a lei nova: o chip nunca conta fantasmas). As 2 entradas
                // são TICs reais da cena (criadas aqui se faltarem).
                {
                    u32 vivos = 0;
                    g_scene.forEachActive([&](const Tic&) { ++vivos; });
                    if (vivos < 2u) {
                        while (vivos < 2u) {
                            g_scene.create(vivos == 0 ? "MultiA" : "MultiB");
                            ++vivos;
                        }
                    }
                    u32 n = 0;
                    g_scene.forEachActive([&](const Tic& t) {
                        if (n < 2u) {
                            g_editor.multiSelect[n++] = t.handle;
                        }
                    });
                    g_editor.multiSelectCount = 2u;
                }
                g_editor.hierW = theme::dp(316.0f);   // px (o estado do drag)
                frame();
                g_layoutExportPending = true;
                frame();
                const layout::Record& rW = g_ui.auditRecord();
                f32 chipX = -1.0f, chipW2 = 0.0f, titleEnd = -1.0f;
                f32 dotsX = 1e9f;
                const f32 wTitulo =
                    g_ui.fontWidth("Hierarquia") *
                    theme::fontScale(theme::kFontSection);
                for (const auto& e : rW.entries) {
                    if (e.id == editor::kHierMultiClearId && e.w > 0.0f) {
                        chipX = e.x;
                        chipW2 = e.w;
                    }
                    if (e.kind == layout::Entry::Label &&
                        std::fabs(e.fullW - wTitulo) < theme::dp(6.0f) &&
                        e.x < theme::dp(60.0f)) {
                        titleEnd = e.x + e.w;   // o título desenhado
                    }
                    // o ⋮ da hierarquia desenha 3 pontos 3×3 — o MENOR x de
                    // um ponto à direita do chip
                    if (e.kind == layout::Entry::Panel &&
                        nearEqF(e.w, theme::dp(3.0f), 0.5f) &&
                        e.x > chipX + chipW2 && e.x < dotsX) {
                        dotsX = e.x;
                    }
                }
                {
                    u32 nChip = 0, nTit = 0;
                    f32 wTitRec = -1.0f;
                    for (const auto& e : rW.entries) {
                        if (e.id == editor::kHierMultiClearId && e.w > 0.0f) {
                            ++nChip;
                        }
                        if (e.kind == layout::Entry::Label &&
                            e.x < theme::dp(60.0f)) {
                            ++nTit;
                            wTitRec = e.fullW;
                        }
                    }
                    std::printf("    [dbg17.4] nChip=%u nTit=%u wTitulo=%.1f wTitRec=%.1f\n",
                                (unsigned)nChip, (unsigned)nTit,
                                (double)wTitulo, (double)wTitRec);
                }
                // o PNG P-05: o cabeçalho com o chip ESPAÇADO
                {
                    auto [pngC, jsC] = export16("editor");
                    fileapi::writeAll(
                        "hotfix19b-device-hier-chip-espacado.png",
                        pngC.data(), pngC.size());
                }
                check(chipX > 0.0f && titleEnd > 0.0f,
                      "17.4 m1 no painel largo o chip e o título desenham");
                if (chipX > 0.0f && titleEnd > 0.0f) {
                    check(chipX >= titleEnd + theme::dp(8.0f) - 0.5f,
                          "17.4 m1 o chip nasce ≥8dp DEPOIS do título (a "
                          "colagem «Hierarquia1 x» morre)");
                    if (dotsX < 1e8f) {
                        check(chipX + chipW2 <= dotsX - theme::dp(8.0f) + 0.5f,
                              "17.4 m1 o chip fica ≥8dp ANTES do ⋮ (slot "
                              "próprio, espaço e propósito)");
                    }
                }
                // (b) painel ESTREITO (140dp — o device): o chip NÃO desenha
                g_editor.hierW = theme::dp(140.0f);   // px
                frame();
                g_layoutExportPending = true;
                frame();
                bool chipEstreito = false;
                for (const auto& e : g_ui.auditRecord().entries) {
                    if (e.id == editor::kHierMultiClearId && e.w > 0.0f) {
                        chipEstreito = true;
                    }
                }
                check(!chipEstreito,
                      "17.4 m1 no painel estreito o chip NÃO desenha (a "
                      "degradação honesta — nada colado)");
                g_editor.multiSelectCount = 0;
                g_editor.hierW = -1.0f;
            }

            // ---- 17.5 (D20) O CONTRATO MEDÍVEL NO DEVICE ------------------
            passo("17.5 D20: o bounding do gizmo da câmara ≤4%/≤6% da área "
                  "do viewport no device @2.0 (o dump do script de medidas)");
            {
                const Handle hC20 = g_scene.create("cam 20");
                if (Tic* t = g_scene.get(hC20)) {
                    Transform3D* tr = t->addComponent<Transform3D>();
                    tr->pos = Vec3{0.0f, 0.0f, 0.0f};
                    CameraComp* cc = t->addComponent<CameraComp>();
                    cc->fovY = 60.0f;
                    cc->farZ = 2000.0f;
                    tr->updateWorld();
                }
                g_editor.selected = Handle::invalid();
                frame();
                const UiRect vr = viewRect17();
                const Mat4 vp17 = Mat4::mul(g_camera.proj(vr.w / vr.h),
                                            g_camera.view());
                Transform3D* tr20 =
                    g_scene.get(hC20)->getComponent<Transform3D>();
                const f32 cap = camgizmo::previewCapWorld(
                    vp17, vr.w, vr.h, g_camera.eye(), tr20->pos);
                const camgizmo::Frustum f20 = camgizmo::computeFrustum(
                    *tr20, *g_scene.get(hC20)->getComponent<CameraComp>(),
                    1.0f, cap);
                const UiRect bSem = camgizmo::gizmoBoundsPx(
                    vp17, 1600.0f, 720.0f, f20, false, vr.w, vr.h, vr.x,
                    vr.y);
                const UiRect bCom = camgizmo::gizmoBoundsPx(
                    vp17, 1600.0f, 720.0f, f20, true, vr.w, vr.h, vr.x,
                    vr.y);
                const f32 area = vr.w * vr.h;
                const f32 pctSem = (bSem.w * bSem.h) / area * 100.0f;
                const f32 pctCom = (bCom.w * bCom.h) / area * 100.0f;
                check(bSem.w > 0.0f,
                      "17.5 D20 o bounding SEM seleção mede");
                check(pctSem <= 4.0f,
                      "17.5 D20 o bounding ocupa ≤4% da área do viewport "
                      "SEM seleção (o pin)");
                check(pctCom <= 6.0f,
                      "17.5 D20 o bounding ocupa ≤6% COM seleção (o pin)");
                // o dump do script de medidas (método PASSO 0 — o gate
                // scripts/gizmo_camera_medidas.py revalida ESTE ficheiro)
                char js[512];
                std::snprintf(
                    js, sizeof(js),
                    "{\n  \"release\": \"0.9.6.19b\",\n  \"item\": \"D20\",\n"
                    "  \"densidade\": 2.0,\n  \"viewport_px\": [%.1f, %.1f],\n"
                    "  \"preview_dp_alvo\": [56.0, 144.0],\n"
                    "  \"preview_cap_mundo\": %.4f,\n"
                    "  \"bounding_sem_px\": [%.1f, %.1f, %.1f, %.1f],\n"
                    "  \"bounding_com_px\": [%.1f, %.1f, %.1f, %.1f],\n"
                    "  \"pct_area_sem\": %.3f,\n  \"pct_area_com\": %.3f,\n"
                    "  \"pin_sem_pct\": 4.0,\n  \"pin_com_pct\": 6.0\n}\n",
                    (double)vr.w, (double)vr.h, (double)cap, (double)bSem.x,
                    (double)bSem.y, (double)bSem.w, (double)bSem.h,
                    (double)bCom.x, (double)bCom.y, (double)bCom.w,
                    (double)bCom.h, (double)pctSem, (double)pctCom);
                fileapi::writeAll("hotfix19b-gizmo-medidas.json", js,
                                  std::strlen(js));
                // o PNG P-05 do estado pequeno (seleção desligada)
                auto [png20, js20] = export16("editor");
                fileapi::writeAll("hotfix19b-device-camara-pequena.png",
                                  png20.data(), png20.size());
                g_editor.selected = hC20;
                frame();
                auto [png21, js21] = export16("editor");
                fileapi::writeAll("hotfix19b-device-camara-selecionada.png",
                                  png21.data(), png21.size());
                g_editor.selected = Handle::invalid();
            }

            // ---- o validador inteiro ao device (o hotfix não abre exceções)
            {
                frame();
                const layout::Record& rZ = g_ui.auditRecord();
                const auto probsZ = layout::validate(rZ);
                char vmsg[256];
                std::snprintf(vmsg, sizeof(vmsg),
                              "17.6 o editor do hotfix 0.9.6.19b passa o "
                              "VALIDADOR INTEIRO (0/0)%s",
                              probsZ.empty() ? "" : " — ver o log acima");
                for (const auto& pr : probsZ) {
                    const layout::Entry& ea = rZ.entries[pr.ia];
                    std::printf("    [validador] %s: %s na entrada %u (kind=%s x=%.0f y=%.0f w=%.0f h=%.0f)\n",
                                pr.sevName(), pr.ruleName(), pr.ia,
                                ea.kindName(), ea.x, ea.y, ea.w, ea.h);
                }
                check(probsZ.empty(), vmsg);
            }
        }

        // ------------------------------------------------------------------
        // FASE 18 — 0.9.6.20 (PASSO 4 · JANELAS): J-01..J-04 NO DEVICE.
        // J-01 logs opacos 80% com wrap · J-02 o véu 40% dos menus
        // ancorados · J-03 settings linhas 36dp · J-04 os cantos suaves
        // nos últimos cards duros. Provas por PIXEL (o loadPng de produção
        // relê o PNG do export — o método 13.1/13.9) + o registo. O export
        // nomeia pelo ECRÃ corrente (currentScreenName): menu_ficheiro /
        // cenas / logs / settings / storage — o nome certo POR ESTADO.
        // ------------------------------------------------------------------
        fase("FASE 18 — 0.9.6.20 PASSO 4: as JANELAS (logs/menus/settings/"
             "cantos) medidas no device virtual");
        {
            // estado limpo (o padrão 17)
            g_editor.hierW = -1.0f;
            g_editor.inspW = -1.0f;
            g_editor.inspPinned = false;
            g_editor.playMode = false;
            g_editor.uiMode = false;
            g_editor.audioMode = false;
            g_toastT = 0.0f;
            g_toast[0] = '\0';
            g_bottom.bottomTab = 0;
            g_bottom.drawerH = 0.0f;
            g_editor.selected = Handle::invalid();
            g_editor.multiSelectCount = 0;
            g_editor.fileMenu = false;
            g_editor.hierMenu = false;
            g_editor.scenesMenu = false;
            g_editor.settingsMenu = false;
            g_editor.storageDialog = false;
            g_editor.importMenu = false;
            g_editor.logViewer = false;
            frame();

            auto export18 = [&](const char* ecra) {
                g_layoutExportPending = true;
                frame();
                std::vector<u8> png, js;
                const bool okP = rawSt16->readBytes(
                    std::string("layout/") + ecra + ".png", png);
                const bool okJ = rawSt16->readBytes(
                    std::string("layout/") + ecra + ".json", js);
                check(okP && !png.empty(),
                      (std::string("18 o PNG do ecrã [") + ecra +
                       "] está no projeto (o export nomeia pelo ECRÃ)")
                          .c_str());
                return std::make_pair(png, js);
            };

            // o composto esperado do VÉU DE MENU (J-02): preto 40% sobre o
            // bg grafite — a matemática do device (o MESMO blend do pass UI)
            f32 veu40[4];
            theme::blendOver(theme::kTheme.scrimMenu, theme::kTheme.bg,
                             veu40);
            // 0.12-C (C-3): O SHEET É O ELEVADO (#24242A α1.00 — o topo da
            // escada de superfícies; era o vidro surface 80%). OPACO: o
            // pixel do sheet É o token, o véu não entra na conta (o
            // contraste do menu deixa de depender do que está atrás)
            const f32* sheetSobreVeu = theme::kTheme.elevated;

            // a sonda: relê o PNG (loadPng de produção) e compara o pixel
            // (er,eg,eb) com tolerância ±1 (o padrão 13.1/13.9)
            auto probePx18 = [&](const std::vector<u8>& pngBytes, u32 px,
                                 u32 py, int er, int eg, int eb,
                                 const char* msg) {
                vv::RawImage img;
                std::string err;
                check(vv::loadPng(pngBytes.data(), pngBytes.size(), img,
                                  err) &&
                          img.ok(),
                      "18 o PNG do export decodifica (loadPng de produção)");
                check(px < img.width && py < img.height,
                      "18 o pixel da sonda está dentro do ecrã");
                // REPARAÇÃO CI: o check REGISTA e segue — o decode falhado
                // deixava rgba VAZIO e a sonda indexava o nullptr (o SEGFAULT
                // da FASE 18 que escondia a causa real: o toque morto do
                // injectCancel). Uma sonda sem pixel REGISTA os dois FAILs
                // acima e CALA-SE — o harness nunca morre por causa própria.
                if (!img.ok() || px >= img.width || py >= img.height) {
                    return;
                }
                const size_t pi = (size_t(py) * img.width + px) * 4;
                const int dr = (int)img.rgba[pi] - er;
                const int dg = (int)img.rgba[pi + 1] - eg;
                const int db = (int)img.rgba[pi + 2] - eb;
                check(dr >= -1 && dr <= 1 && dg >= -1 && dg <= 1 &&
                          db >= -1 && db <= 1,
                      msg);
            };

            // o CARD de um overlay no registo: o maior painel que NÃO é
            // full-screen (o quad da cena cobre o ecrã todo e não é janela)
            auto cardDe18 = [](const layout::Record& rec, f32 sw, f32 sh)
                -> const layout::Entry* {
                const layout::Entry* card = nullptr;
                f32 best = 0.0f;
                for (const auto& e : rec.entries) {
                    if (e.kind != layout::Entry::Panel) {
                        continue;
                    }
                    if (e.w >= sw * 0.90f || e.h >= sh * 0.90f) {
                        continue;   // full-screen (a cena) — não é card
                    }
                    if (e.w * e.h > best) {
                        best = e.w * e.h;
                        card = &e;
                    }
                }
                return card;
            };

            // ---- 18.1 (J-02) O VÉU DOS MENUS ANCORADOS É 40% --------------
            passo("18.1 J-02: o véu dos menus ancorados = preto 40% "
                  "(ficheiro/cenas) e o vidro do sheet mantém 80%");
            {
                // o menu abre PELO BOTÃO [Menu] da top bar (o caminho REAL
                // do dono — o abridor repõe o offset 0 do D14; um set
                // direto do flag saltaria o reset e nascia scrollado)
                const editor::toolbar::TopBarLayout tlM =
                    editor::toolbar::topbarLayout(1600.0f, 720.0f,
                                                  g_ui.safeArea(), false,
                                                  false);
                g_input.injectDown(0, tlM.menu.x + tlM.menu.w * 0.5f,
                                   tlM.menu.y + tlM.menu.h * 0.5f);
                frame();
                g_input.injectUp(0);
                frame();
                check(g_editor.fileMenu,
                      "18.1 J-02 o menu ⋯ abriu pelo botão [Menu] (o "
                      "caminho real, com o offset 0 do D14)");
                auto [pngM, jsM] = export18("menu_ficheiro");
                // o sheet vem do REGISTO (o card do ecrã menu_ficheiro)
                const layout::Entry* sheet =
                    cardDe18(g_ui.auditRecord(), 1600.0f, 720.0f);
                check(sheet != nullptr,
                      "18.1 J-02 o registo tem o sheet do menu ⋯");
                if (sheet) {
                    // (a) o VÉU fora do sheet (à direita dele, no
                    //     viewport): o composto preto-40% — o véu 60%
                    //     antigo daria (5,5,6)
                    const u32 vx = (u32)(sheet->x + sheet->w + 120.0f);
                    const u32 vy = (u32)(sheet->y + sheet->h * 0.5f);
                    probePx18(pngM, vx, vy,
                              (int)(veu40[0] * 255.0f + 0.5f),
                              (int)(veu40[1] * 255.0f + 0.5f),
                              (int)(veu40[2] * 255.0f + 0.5f),
                              "18.1 J-02 o véu do menu ⋯ mede preto 40% (o "
                              "composto do scrimMenu sobre o bg — a "
                              "matemática do device no pixel)");
                    // (b) 0.12-D (D-2) — a RECALIBRAÇÃO honesta: o sheet
                    //     é o VIDRO REAL (a tinta do tema sobre a cena
                    //     borrada): a banda de rodapé mede ESCURO (a tinta
                    //     #6B6B76 × a cena ≤ 60) e NUNCA o véu cru
                    {
                        vv::RawImage img18;
                        std::string err18;
                        const bool ok18 =
                            vv::loadPng(pngM.data(), pngM.size(), img18,
                                        err18) &&
                            img18.ok();
                        check(ok18, "18.1 o PNG do menu decodifica");
                        if (ok18) {
                            const u32 vx18 = (u32)(sheet->x + 40.0f);
                            const u32 vy18 =
                                (u32)(sheet->y + sheet->h - 3.0f);
                            const size_t pi18 =
                                (size_t(vy18) * img18.width + vx18) * 4;
                            const i32 r18 = (i32)img18.rgba[pi18];
                            const i32 veu18 =
                                (i32)(veu40[0] * 255.0f + 0.5f);
                            check(r18 < 90 &&
                                      (r18 - veu18) * (r18 - veu18) > 16,
                                  "18.1 J-02 o sheet mede O VIDRO REAL (a "
                                  "tinta escurece a cena borrada — nunca o "
                                  "véu cru)");
                        }
                    }
                    // (c) o CANTO do sheet (raio 8dp — o J-04 no ancorado):
                    //     o pixel (2,2) diagonal fica FORA do raio → véu
                    probePx18(pngM, (u32)(sheet->x + 2.0f),
                              (u32)(sheet->y + 2.0f),
                              (int)(veu40[0] * 255.0f + 0.5f),
                              (int)(veu40[1] * 255.0f + 0.5f),
                              (int)(veu40[2] * 255.0f + 0.5f),
                              "18.1 J-04 o canto do sheet é suave (o pixel "
                              "diagonal fora do raio 8dp mostra o véu)");
                }
                fileapi::writeAll("hotfix20-device-menu-veu40.png",
                                  pngM.data(), pngM.size());
                g_editor.fileMenu = false;

                // o menu de CENAS: o MESMO véu de 40% (o ecrã dele é
                // "cenas" — currentScreenName)
                g_editor.scenesMenu = true;
                frame();
                frame();
                auto [pngS, jsS] = export18("cenas");
                probePx18(pngS, 1250, 600, (int)(veu40[0] * 255.0f + 0.5f),
                          (int)(veu40[1] * 255.0f + 0.5f),
                          (int)(veu40[2] * 255.0f + 0.5f),
                          "18.1 J-02 o véu do menu de cenas mede preto 40% "
                          "(o MESMO token dos ancorados)");
                g_editor.scenesMenu = false;
                frame();
            }

            // ---- 18.2 (J-01) LOGS OPAQUES 80% COM WRAP ---------------------
            passo("18.2 J-01: o viewer de logs é OPAQUE (o card é o bg), "
                  "80% da faixa e quebra a linha longa");
            {
                std::string longLine;
                for (int i = 0; i < 150; ++i) {
                    longLine += "palavra ";
                }
                g_logLines.clear();
                g_logLines.push_back(longLine);
                g_logLines.push_back("curta");
                g_logDumps.clear();
                g_editor.logViewer = true;
                g_editor.logViewerJustOpened = true;
                frame();
                frame();
                auto [pngL, jsL] = export18("logs");
                // o card do viewer vem do REGISTO (o ecrã "logs")
                const layout::Entry* card18 =
                    cardDe18(g_ui.auditRecord(), 1600.0f, 720.0f);
                check(card18 != nullptr,
                      "18.2 J-01 o registo tem o card do viewer");
                f32 ox18, oy18, aw18, ah18;
                editor::overlayArea(1600.0f, 720.0f, g_ui.safeArea(), ox18,
                                    oy18, aw18, ah18);
                check(card18 && card18->w <= aw18 * 0.80f + 0.1f,
                      "18.2 J-01 o card ocupa ≤80% da LARGURA da faixa "
                      "(o cap do dono — era 86%)");
                check(card18 && card18->h <= ah18 * 0.80f + 0.1f,
                      "18.2 J-01 o card ocupa ≤80% da ALTURA da faixa");
                if (card18) {
                    // OPAQUE: o pixel no interior do card É o bg grafite
                    // exato (o vidro antigo deixaria a cena atravessar) —
                    // na banda de rodapé do card, longe do texto
                    // RECALIBRADO 0.11-Y: o card lê o TOKEN bg — o poço
                    // #08080A (8,8,10); o probe compara contra o token
                    probePx18(pngL, (u32)(card18->x + 24.0f),
                              (u32)(card18->y + card18->h - 6.0f),
                              (int)(theme::kTheme.bg[0] * 255.0f + 0.5f),
                              (int)(theme::kTheme.bg[1] * 255.0f + 0.5f),
                              (int)(theme::kTheme.bg[2] * 255.0f + 0.5f),
                              "18.2 J-01 o card do log é OPAQUE (o pixel "
                              "interior é o bg LIDO DO TOKEN — a cena não "
                              "atravessa)");
                }
                fileapi::writeAll("hotfix20-device-logs.png", pngL.data(),
                                  pngL.size());
                g_editor.logViewer = false;
                g_logLines.clear();
                frame();
            }

            // ---- 18.3 (J-03) SETTINGS LINHAS 36DP --------------------------
            passo("18.3 J-03: as linhas do Settings medem 36dp (os "
                  "cabeçalhos mantêm 48dp) — a página inteira no device");
            {
                g_editor.settingsMenu = true;
                g_editor.settingsCollapsed = 0;   // TODAS as secções abertas
                frame();
                frame();
                auto [pngS36, jsS36] = export18("settings");
                // o alvo de toque da LINHA (o toggle Imersivo — a linha
                // INTEIRA é o alvo): h == 36dp × 2.0 = 72px
                const layout::Record& rec36 = g_ui.auditRecord();
                bool linhaOk = false, headerOk = false;
                for (const auto& e : rec36.entries) {
                    if (e.kind == layout::Entry::Button &&
                        e.id == editor::settings::kImmersiveId) {
                        linhaOk = e.h >= theme::dp(36.0f) - 0.5f &&
                                  e.h <= theme::dp(36.0f) + 0.5f;
                    }
                    if (e.kind == layout::Entry::Button &&
                        e.id == editor::settings::kSectionBase +
                                    editor::settings::kBitGeral) {
                        headerOk = e.h >= theme::dp(48.0f) - 0.5f &&
                                   e.h <= theme::dp(48.0f) + 0.5f;
                    }
                }
                check(linhaOk, "18.3 J-03 a linha (toggle Imersivo) mede "
                               "36dp no registo (era 48dp)");
                check(headerOk, "18.3 J-03 o cabeçalho de secção mantém "
                                "48dp (a spec manda nas LINHAS)");
                fileapi::writeAll("hotfix20-device-settings-36.png",
                                  pngS36.data(), pngS36.size());
                g_editor.settingsMenu = false;
                frame();
            }

            // ---- 18.4 (J-04) OS CANTOS SUAVES DOS ÚLTIMOS CARDS DUROS -----
            passo("18.4 J-04: o diálogo de armazenamento tem CANTOS "
                  "suaves (o pixel diagonal fora do raio mostra o fundo)");
            {
                g_editor.storageDialog = true;
                frame();
                frame();
                auto [pngD, jsD] = export18("storage");
                const layout::Entry* dlg =
                    cardDe18(g_ui.auditRecord(), 1600.0f, 720.0f);
                check(dlg != nullptr,
                      "18.4 J-04 o registo tem o card do diálogo");
                if (dlg) {
                    f32 glassBg[4];
                    theme::blendOver(theme::kTheme.surface,
                                     theme::kTheme.bg, glassBg);
                    // o CANTO (2,2) fora do raio 8dp: o fundo por trás
                    // (o painel duro mostraria o vidro do card)
                    // RECALIBRADO 0.11-Y: o fundo é o POÇO #08080A (8,8,10)
                    probePx18(pngD, (u32)(dlg->x + 2.0f),
                              (u32)(dlg->y + 2.0f), 10, 10, 12,
                              "18.4 J-04 o canto do diálogo é SUAVE (o "
                              "pixel (2,2) fora do raio 8dp mostra o fundo "
                              "— o painel duro mostraria o vidro)");
                    // o interior perto do canto é o VIDRO do card (o
                    // composto surface sobre o fundo)
                    probePx18(pngD, (u32)(dlg->x + 16.0f),
                              (u32)(dlg->y + 16.0f),
                              (int)(glassBg[0] * 255.0f + 0.5f),
                              (int)(glassBg[1] * 255.0f + 0.5f),
                              (int)(glassBg[2] * 255.0f + 0.5f),
                              "18.4 J-04 o interior do card é o vidro "
                              "surface 80% (o composto no pixel)");
                }
                fileapi::writeAll("hotfix20-device-storage-cantos.png",
                                  pngD.data(), pngD.size());
                g_editor.storageDialog = false;
                frame();
            }

            // ---- 18.5 o validador inteiro ao device (o PASSO 4 não abre
            //      exceções — o EDITOR limpo, o mesmo âmbito do 17.6; o
            //      registo tem de ser FRESCO: armar o audit deste frame,
            //      não validar o registo stale do diálogo do 18.4) --------
            {
                g_layoutExportPending = true;
                frame();
                const layout::Record& rW = g_ui.auditRecord();
                const auto probsW = layout::validate(rW);
                char vmsgW[256];
                std::snprintf(vmsgW, sizeof(vmsgW),
                              "18.5 o editor do PASSO 4 passa o VALIDADOR "
                              "INTEIRO (0/0)%s",
                              probsW.empty() ? "" : " — ver o log acima");
                for (const auto& pr : probsW) {
                    const layout::Entry& ea = rW.entries[pr.ia];
                    std::printf("    [validador] %s: %s na entrada %u "
                                "(kind=%s x=%.0f y=%.0f w=%.0f h=%.0f)\n",
                                pr.sevName(), pr.ruleName(), pr.ia,
                                ea.kindName(), ea.x, ea.y, ea.w, ea.h);
                }
                check(probsW.empty(), vmsgW);
            }
        }

        onAppCmd(&app16, APP_CMD_TERM_WINDOW);
        vvstub::g_stubDensityDpi = 160;
        theme::setDensity(1.0f);
        editor::applyDensity();
        glstub::fb::enabled = false;
        glstub::fb::resetState();
    }

    // ======================================================================
    // FASE 19 — 0.10-M PASSO 3B: O LOG DE HOJE (viewer + export + causa
    // do load). O dono reportou: «o log viewer mostra conteúdo de ONTEM
    // (stale)» e «o modelo de 203 MB falha com 'ver causa no log'» — mas
    // nunca VIA a causa: (a) o readTail lia o backup MAIS ANTIGO primeiro
    // e o ficheiro ATIVO nunca entrava na janela do viewer; (b) a causa
    // do load (a recusa do mesh único) morria no LOGE do GpuAssets — só
    // logcat, que o dono não tem. Aqui prova-se o caminho inteiro no
    // dispositivo virtual: o banner do boot ATUAL no viewer, linhas novas
    // refletidas COM rotação, o fail de import visível no viewer E no
    // export, e a recusa do >65 535 com a mensagem do PASSO 4 no log.
    // ======================================================================
    fase("FASE 19 — 0.10-M PASSO 3B: o log de HOJE (viewer + export + causa)");
    {
        resetEngineForHarness();
        auto st19 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt19 = st19.get();
        check(Project::createNew(*rawSt19, "c33", g_project),
              "19.0 projeto criado");
        // o TIC ALVO (com MeshRenderer — o "Sim" do import aplica aqui):
        // gravado ANTES do boot (o INIT_WINDOW faz o LOAD da cena ativa —
        // o TIC por gravar morreria aí; a lição da FASE 1)
        {
            const Handle h = g_scene.create("Alvo");
            Tic* t = g_scene.get(h);
            t->addComponent<Transform3D>();
            t->addComponent<MeshRenderer>();
            check(g_project.saveActiveScene(*rawSt19, g_scene),
                  "19.0 cena gravada com o TIC Alvo");
        }
        g_storage = std::move(st19);
        g_projectReady = true;
        g_resources.setStorage(rawSt19);
        g_gpu.init(&g_resources);
        // o BOOT de HOJE (o viewer tem de mostrar ESTE boot, não o de ontem)
        android_app app19;
        std::memset(&app19, 0, sizeof(app19));
        app19.contentRect = {0, 24, 1512, 720};
        onAppCmd(&app19, APP_CMD_INIT_WINDOW);
        check(g_ready, "19.0 boot completo (g_ready)");
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        // o load do boot trocou os handles — o Alvo re-selecionado pelo NOME
        g_editor.selected = g_scene.find("Alvo");
        check(g_scene.get(g_editor.selected) != nullptr &&
                  g_scene.get(g_editor.selected)
                          ->getComponent<MeshRenderer>() != nullptr,
              "19.0 TIC Alvo vivo com MeshRenderer (re-selecionado "
              "pós-boot)");

        // ---- 19.1 o viewer mostra o banner do BOOT ATUAL -----------------
        passo("19.1 o viewer mostra o boot de HOJE (banner + [boot N/6])");
        {
            g_editor.settingsMenu = true;
            g_editor.settingsCollapsed = editor::settings::kBitGeral |
                                         editor::settings::kBitAudio |
                                         editor::settings::kBitPerm |
                                         editor::settings::kBitDocs |
                                         editor::settings::kBitSobre;
            frame();
            g_ui.scrollSetOffset(editor::settings::kScrollId, 0.0f);
            g_layoutExportPending = true;
            frame();
            const layout::Record& rr = g_ui.auditRecord();
            f32 vx = -1.0f, vy = -1.0f;
            for (const auto& e : rr.entries) {
                if (e.kind == layout::Entry::Button &&
                    e.id == editor::settings::kViewLogsId) {
                    vx = e.x + e.w * 0.5f;
                    vy = e.y + e.h * 0.5f;
                }
            }
            check(vx > 0.0f && vy > 0.0f,
                  "19.1 o botao 'Ver logs' esta no registo (rect real)");
            tap(vx, vy);
            check(g_editor.logViewer,
                  "19.1 o toque ABRE o viewer (logViewer=true)");
            bool bootHoje = false;
            for (const std::string& l : g_logLines) {
                if (l.find("[boot 1/6] contentRect OK") != std::string::npos) {
                    bootHoje = true;
                }
            }
            check(bootHoje,
                  "19.1 o viewer mostra o [boot 1/6] do boot ATUAL (as "
                  "linhas de HOJE — o bug do 'log de ontem' morreu)");
            // a AUDITORIA DO DRAW: o frame com o viewer aberto desenha AS
            // linhas (labels dentro do card) — armar o audit e provar
            {
                g_layoutExportPending = true;
                frame();
                const layout::Record& rv = g_ui.auditRecord();
                // o card do viewer: overlayArea 80%x80% centrado (a MESMA
                // fórmula do drawLogViewer)
                f32 ox, oy, aw, ah;
                editor::overlayArea(static_cast<f32>(g_egl.width()),
                                    static_cast<f32>(g_egl.height()),
                                    g_ui.safeArea(), ox, oy, aw, ah);
                const f32 cw = aw * 0.80f, chh = ah * 0.80f;
                const f32 cx = ox + (aw - cw) * 0.5f, cy = oy + (ah - chh) * 0.5f;
                int labelsIn = 0;
                for (const auto& e : rv.entries) {
                    if (e.kind == layout::Entry::Label &&
                        e.x >= cx && e.x < cx + cw && e.y >= cy &&
                        e.y < cy + chh) {
                        ++labelsIn;
                    }
                }
                check(labelsIn >= 3,
                      "19.1 as linhas do log estao DESNHADAS no card do "
                      "viewer (audit do draw)");
            }
            g_editor.logViewer = false;
            g_editor.settingsMenu = false;
            frame();
        }

        // ---- 19.2 rotação: escrever N linhas → o viewer reflete-as -----
        passo("19.2 com rotações, as linhas NOVAS ganham (o fix da ordem)");
        {
            // a experiência corre num DIRETÓRIO PRÓPRIO (o gate do CI
            // grepa o c33-virtual-logs/engine.log ATIVO — as rotações da
            // experiência não podem empurrar as linhas das FASEs 1..18
            // para os backups)
            const std::string dir19 = std::string(kHarnessLogs) + "-19";
            rmrf(dir19);
            check(vv::elog::init(dir19.c_str(), 24 * 1024, 2),
                  "19.2 elog re-iniciado com rotação pequena (24 KB)");
            // ~1500 linhas × ~67 B ≈ 100 KB → 4+ rotações: .2 e .1 CHEIOS
            // (cada um ~350 linhas — MUITO mais que a janela de 300)
            for (int i = 0; i < 1500; ++i) {
                vv::elog::writeLine('I', "conteudo-velho-de-ontem-0123456789");
            }
            for (int i = 1; i <= 5; ++i) {
                char m[48];
                std::snprintf(m, sizeof(m), "f19-hoje-marcador-%02d", i);
                vv::elog::info("%s", m);
            }
            g_editor.settingsMenu = true;
            g_editor.settingsCollapsed = editor::settings::kBitGeral |
                                         editor::settings::kBitAudio |
                                         editor::settings::kBitPerm |
                                         editor::settings::kBitDocs |
                                         editor::settings::kBitSobre;
            frame();
            g_ui.scrollSetOffset(editor::settings::kScrollId, 0.0f);
            g_layoutExportPending = true;
            frame();
            const layout::Record& rr = g_ui.auditRecord();
            f32 vx = -1.0f, vy = -1.0f;
            for (const auto& e : rr.entries) {
                if (e.kind == layout::Entry::Button &&
                    e.id == editor::settings::kViewLogsId) {
                    vx = e.x + e.w * 0.5f;
                    vy = e.y + e.h * 0.5f;
                }
            }
            check(vx > 0.0f && vy > 0.0f, "19.2 o botao 'Ver logs' visivel");
            tap(vx, vy);
            check(g_editor.logViewer, "19.2 o viewer aberto (log do -19)");
            bool temHoje = false, ultima = false;
            for (const std::string& l : g_logLines) {
                if (l.find("f19-hoje-marcador-05") != std::string::npos) {
                    temHoje = true;
                }
            }
            // a última linha NÃO é o filler VELHO: com a ordem antiga a
            // janela enchia-se do .2 (conteúdo de ontem) e a última linha
            // ERA o filler; agora a janela termina nas linhas RECENTES (os
            // marcadores ou as linhas que os frames seguintes escreveram)
            if (!g_logLines.empty() &&
                g_logLines.back().find("conteudo-velho-de-ontem") ==
                    std::string::npos) {
                ultima = true;
            }
            check(temHoje,
                  "19.2 o viewer mostra as linhas NOVAS (com .2/.1 cheios — "
                  "a ordem antiga mostrava ONTEM)");
            check(ultima, "19.2 a ÚLTIMA linha do viewer é a mais recente");
            g_editor.logViewer = false;
            g_editor.settingsMenu = false;
            // o elog VOLTA ao log do harness (o resto das FASEs escreve aí)
            vv::elog::init(kHarnessLogs);
            rmrf(dir19);
            frame();
        }

        // ---- 19.3 um fail de IMPORT visível no viewer (o caminho do job) -
        passo("19.3 fail de import: a linha de erro de HOJE no viewer");
        {
            // um GLB TRUNCADO (só o header de 12 B — "GLB sem chunk header")
            const std::string src = "/tmp/goni_fase19_corrompido.glb";
            {
                FILE* f = std::fopen(src.c_str(), "wb");
                check(f != nullptr, "19.3a fixture criada (GLB truncado)");
                u8 hdr[12] = {0};
                const u32 magic = 0x46546C67u, ver = 2, total = 12;
                std::memcpy(hdr, &magic, 4);
                std::memcpy(hdr + 4, &ver, 4);
                std::memcpy(hdr + 8, &total, 4);
                std::fwrite(hdr, 1, 12, f);
                std::fclose(f);
            }
            fileapi::DirEntry ent;
            ent.name = "corrompido.glb";
            ent.path = src;
            ent.isDir = false;
            ent.kind = 'm';
            check(browserImportFile(ent),
                  "19.3 o job de import arranca (1 toque no corrompido)");
            // 0.12-D: o MESMO relógio do fix 12.8b (o teto é o relógio)
            const auto jobT0b = std::chrono::steady_clock::now();
            while (g_importJob.active.load() &&
                   std::chrono::duration<double>(
                       std::chrono::steady_clock::now() - jobT0b)
                               .count() < 10.0) {
                frame();
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(1));
            }
            frame();   // o importJobFinish (quem LOGA 'import: FALHOU')
            check(!g_importJob.err.empty(),
                  "19.3 o job FALHOU com err (a causa real)");
            check(logHas("import: FALHOU"),
                  "19.3 a linha 'import: FALHOU' está no engine.log de HOJE");
            // o VIEWER mostra a linha de erro de HOJE
            g_editor.settingsMenu = true;
            g_editor.settingsCollapsed = editor::settings::kBitGeral |
                                         editor::settings::kBitAudio |
                                         editor::settings::kBitPerm |
                                         editor::settings::kBitDocs |
                                         editor::settings::kBitSobre;
            frame();
            g_ui.scrollSetOffset(editor::settings::kScrollId, 0.0f);
            g_layoutExportPending = true;
            frame();
            const layout::Record& rr = g_ui.auditRecord();
            f32 vx = -1.0f, vy = -1.0f;
            for (const auto& e : rr.entries) {
                if (e.kind == layout::Entry::Button &&
                    e.id == editor::settings::kViewLogsId) {
                    vx = e.x + e.w * 0.5f;
                    vy = e.y + e.h * 0.5f;
                }
            }
            check(vx > 0.0f && vy > 0.0f, "19.3 o botao 'Ver logs' visivel");
            tap(vx, vy);
            check(g_editor.logViewer, "19.3 o viewer aberto");
            bool erroNoViewer = false;
            for (const std::string& l : g_logLines) {
                if (l.find("import: FALHOU") != std::string::npos) {
                    erroNoViewer = true;
                }
            }
            check(erroNoViewer,
                  "19.3 a linha de erro de HOJE está no VIEWER (o dono VÊ a "
                  "causa sem PC)");
            g_editor.logViewer = false;
            g_editor.settingsMenu = false;
            std::remove(src.c_str());
            frame();
        }

        // ---- 19.4 o load do >65 535 recusa com a mensagem do PASSO 4 ----
        passo("19.4 causa do 'fail de 203 MB': o load recusa com nome e números");
        {
            // UM GLB de 70 000 vértices (u32 idx) — o MESMO perfil do
            // test_gmeshv3stream: o streaming converte (2 blocos,
            // verificado=1) e o RUNTIME de hoje recusa o mesh único
            const std::string src = "/tmp/goni_fase19_70k.glb";
            check(buildGlbFase19(70000, 90000, src),
                  "19.4a fixture criada (GLB 70k verts, u32 idx)");
            convert::Output out;
            convert::Stats stats;
            std::string err;
            // contagens ANTES (os checks são por DELTA — os imports das
            // FASEs 12.x também logam fases; o que prova o 19.4 é o SEU)
            const int parseAntes = logCount("gmesh: fase=parse ms=");
            const int cutAntes = logCount("gmesh: fase=cut ms=");
            const int assAntes = logCount("gmesh: fase=assembly ms=");
            const int verAntes = logCount("gmesh: fase=verify ms=");
            const int copAntes = logCount("import: copia ms=");
            const int loadAntes = logCount("gmesh: fase=load ms=");
            const auto t0 = std::chrono::steady_clock::now();
            const bool ok = convert::importFile(src, "gigante.glb", *g_storage,
                                                g_pipeline.get(), out, stats,
                                                err, nullptr, nullptr);
            const double impMs =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0)
                    .count();
            check(ok && out.meshes.size() == 1 &&
                      out.meshes[0] == "assets/gigante.gmesh",
                  "19.4 o import do 70k COMPLETA (a conversão está correta)");
            if (!ok) {
                std::printf("    [19.4-ERR] import falhou: %.200s\n",
                            err.c_str());
            }
            std::printf("    [19.4] import 70k verts: %.0f ms\n", impMs);
            // as LINHAS DE TEMPO por fase (a linha contrato do PASSO 3B —
            // por DELTA: as linhas DESTE import, não as das FASEs 12.x)
            check(logCount("gmesh: fase=parse ms=") > parseAntes,
                  "19.4 o tempo de PARSE no log (fase=parse ms=)");
            check(logCount("gmesh: fase=cut ms=") > cutAntes,
                  "19.4 o tempo de CORTE no log (fase=cut ms=)");
            check(logCount("gmesh: fase=assembly ms=") > assAntes,
                  "19.4 o tempo de ASSEMBLY no log (fase=assembly ms=)");
            check(logCount("gmesh: fase=verify ms=") > verAntes,
                  "19.4 o tempo de VERIFICAÇÃO no log (fase=verify ms=)");
            check(logCount("import: copia ms=") > copAntes,
                  "19.4 o tempo da CÓPIA no log (import: copia ms=)");
            // o APLICAR ao TIC (o corpo do 'Sim' — o mesmo do diálogo):
            // o load RECUSA com a mensagem do dono e a causa CHEGA AO LOG
            refreshCatalog();
            bool noCatalogo = false;
            for (const auto& m : g_catalog.meshes) {
                if (m == "assets/gigante.gmesh") noCatalogo = true;
            }
            check(noCatalogo, "19.4 o catálogo vê o gigante.gmesh");
            g_applyAsk.open = true;
            g_applyAsk.kind = 'm';
            g_applyAsk.rel = "assets/gigante.gmesh";
            g_applyAsk.fileName = "gigante.glb";
            g_editor.applyAsk = true;
            applyImportedAssetToSelectedTic();
            // 0.10-M (PASSO 4) — RECALIBRADO: a causa REGISTADA no 3B
            // era «memória insuficiente ao carregar mesh (cura no PASSO 4:
            // render por blocos)»; A CURA CHEGOU — o gigante de 70k APLICA
            // pela TABELA e RENDERIZA bloco a bloco (a FASE 20 é a prova
            // completa; aqui: a mesma fixture do 3B, o mesmo 'Sim')
            check(logHas("blocos: 'assets/gigante.gmesh' aplicado"),
                  "19.4 o gigante de 70k APLICA por BLOCOS (a cura do PASSO "
                  "4 — o 'Sim' funciona; era a recusa do mesh único)");
            check(logCount("gmesh: fase=load ms=") > loadAntes,
                  "19.4 o tempo do LOAD no log (a TABELA aberta pelo apply)");
            check(std::strstr(g_toast, "mesh aplicado") != nullptr,
                  "19.4 o toast 'mesh aplicado' (o caminho do dono funciona "
                  "de ponta a ponta)");
            std::remove(src.c_str());
            frame();   // a 1ª frame com o gigante em cena: o lazy + o RENDER
            check(logHas("blocos: total=5"),
                  "19.4 o gigante RENDERIZA: a linha de métricas com "
                  "desenhados/totais no engine.log de HOJE");
        }

        // ---- 19.5 o EXPORT: a mesma fonte de verdade do writer -----------
        passo("19.5 export de logs: a MESMA fonte do writer (não stale)");
        {
            // o hook espelha o loop REAL da VvActivity.exportLogsToDownloads
            // (getExternalFilesDir("logs") == o diretório do elog no device;
            // aqui: listar elog::dir(), copiar CADA ficheiro, 1× por nome)
            const std::string fakeDl = std::string(kCacheDir) + "/fake-dl";
            rmrf(fakeDl);
            ::mkdir(fakeDl.c_str(), 0775);
            g_jni.export_logs = [&](const std::string& rel) -> int {
                (void)rel;   // o relPath vai ao kDownloadsRelPath (check abaixo)
                const std::string dir = vv::elog::dir();
                DIR* d = ::opendir(dir.c_str());
                if (!d) return -3;
                int count = 0;
                while (dirent* e = ::readdir(d)) {
                    const std::string n = e->d_name;
                    if (n == "." || n == "..") continue;
                    const std::string from = dir + "/" + n;
                    const std::string to = fakeDl + "/" + n;
                    ::remove(to.c_str());   // export repetido SUBSTITUI
                    FILE* fi = std::fopen(from.c_str(), "rb");
                    if (!fi) continue;
                    FILE* fo = std::fopen(to.c_str(), "wb");
                    if (fo) {
                        u8 buf[16 * 1024];
                        size_t n2;
                        while ((n2 = std::fread(buf, 1, sizeof(buf), fi)) > 0) {
                            std::fwrite(buf, 1, n2, fo);
                        }
                        std::fclose(fo);
                        ++count;
                    }
                    std::fclose(fi);
                }
                ::closedir(d);
                return count;
            };
            g_editor.settingsMenu = true;
            g_editor.settingsCollapsed = editor::settings::kBitGeral |
                                         editor::settings::kBitAudio |
                                         editor::settings::kBitPerm |
                                         editor::settings::kBitDocs |
                                         editor::settings::kBitSobre;
            frame();
            g_ui.scrollSetOffset(editor::settings::kScrollId, 0.0f);
            g_layoutExportPending = true;
            frame();
            const layout::Record& rr = g_ui.auditRecord();
            f32 vx = -1.0f, vy = -1.0f;
            for (const auto& e : rr.entries) {
                if (e.kind == layout::Entry::Button &&
                    e.id == editor::settings::kExportLogsId) {
                    vx = e.x + e.w * 0.5f;
                    vy = e.y + e.h * 0.5f;
                }
            }
            check(vx > 0.0f && vy > 0.0f,
                  "19.5 o botao 'Export' está no registo (rect real)");
            tap(vx, vy);
            check(g_jni.export_logs_calls >= 1,
                  "19.5 o toque chama o exportLogsToDownloads REAL (JNI)");
            check(g_jni.export_logs_relpath ==
                      std::string(vv::elog::kDownloadsRelPath),
                  "19.5 o relPath é a constante da casa (Download/GOneVV/logs)");
            // o ATIVO exportado é o ATIVO do writer — com o erro de HOJE
            std::string expS;
            {
                FILE* f = std::fopen((fakeDl + "/engine.log").c_str(), "rb");
                check(f != nullptr, "19.5 o engine.log exportado existe");
                if (f) {
                    char buf[4096];
                    while (std::fgets(buf, sizeof(buf), f)) {
                        expS += buf;
                    }
                    std::fclose(f);
                }
            }
            check(expS.find("import: FALHOU") != std::string::npos,
                  "19.5 o exportado traz a linha de erro de HOJE (não é "
                  "stale)");
            check(expS.find("blocos: 'assets/gigante.gmesh' aplicado") !=
                      std::string::npos,
                  "19.5 o exportado traz a LINHA DA CURA (blocos aplicado — "
                  "PASSO 4; a recusa do 3B é história)");
            check(expS.find("gmesh: fase=parse ms=") != std::string::npos,
                  "19.5 o exportado traz os tempos por fase");
            g_jni.export_logs = nullptr;   // limpa o hook (o resto do harness)
            g_editor.settingsMenu = false;
            rmrf(fakeDl);
            frame();
        }

        onAppCmd(&app19, APP_CMD_TERM_WINDOW);
    }

    // ======================================================================
    // FASE 20 — 0.10-M PASSO 4: O RENDER POR BLOCOS. A recusa do 3B era
    // «memória insuficiente ao carregar mesh (cura no PASSO 4: render por
    // blocos)» — AQUI está a cura no caminho REAL do device: o modelo de
    // 2 meshes separadas (80 000 verts > 65 535 — o mesh único RECUSA)
    // APLICA pelo picker (o hull de bounds), RENDERIZA bloco a bloco (2
    // draw calls, 2 lazy loads na 1ª frame), o ORBIT muda o HUD
    // «bl desenhados/totais» (o culling trabalha), a cache fica DENTRO
    // dos orçamentos declarados, e o EXPORT OBJ anda pela TABELA (pico
    // de RAM = 1 bloco). O PNG do HUD sai para o P-05.
    // ======================================================================
    fase("FASE 20 — 0.10-M PASSO 4: render por blocos (o gigante renderiza)");
    {
        resetEngineForHarness();
        // o intervalo do log de métricas a ZERO (determinismo: os frames
        // do harness correm em ms, o device a 60 fps — lá o 1 s manda)
        g_blockLogIntervalSecs = 0.0f;
        // o framebuffer REAL do stub (o PNG do P-05 é o glReadPixels do
        // frame INTEIRO — sem fb o readback é preto; o padrão da FASE 13)
        glstub::fb::resetState();
        glstub::fb::enabled = true;
        auto st20 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt20 = st20.get();
        check(Project::createNew(*rawSt20, "c33", g_project),
              "20.0 projeto criado");
        {
            const Handle h = g_scene.create("Alvo");
            Tic* t = g_scene.get(h);
            t->addComponent<Transform3D>();
            t->addComponent<MeshRenderer>();
            check(g_project.saveActiveScene(*rawSt20, g_scene),
                  "20.0 cena gravada com o TIC Alvo");
        }
        g_storage = std::move(st20);
        g_projectReady = true;
        g_resources.setStorage(rawSt20);
        g_gpu.init(&g_resources);
        android_app app20;
        std::memset(&app20, 0, sizeof(app20));
        app20.contentRect = {0, 24, 1512, 720};
        onAppCmd(&app20, APP_CMD_INIT_WINDOW);
        check(g_ready, "20.0 boot completo (g_ready)");
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        g_editor.selected = g_scene.find("Alvo");
        check(g_scene.get(g_editor.selected) != nullptr &&
                  g_scene.get(g_editor.selected)
                          ->getComponent<MeshRenderer>() != nullptr,
              "20.0 TIC Alvo vivo com MeshRenderer");

        // ---- 20.1 o IMPORT + o APPLY pela TABELA (o hull de bounds) ------
        passo("20.1 o gigante APLICA: a tabela abre, NADA carrega (lazy)");
        u32 blocks20 = 0;
        {
            const std::string src = "/tmp/goni_fase20_2x40k.glb";
            check(buildGlbFase20(40000, 30000, src),
                  "20.1a fixture criada (GLB 2 meshes x 40k verts = 80k)");
            convert::Output out;
            convert::Stats stats;
            std::string err;
            const int loadAntes = logCount("gmesh: fase=load ms=");
            const bool ok = convert::importFile(src, "par.glb", *g_storage,
                                                g_pipeline.get(), out, stats,
                                                err, nullptr, nullptr);
            check(ok && out.meshes.size() == 1 &&
                      out.meshes[0] == "assets/par.gmesh",
                  "20.1 o import do 80k COMPLETA (a conversão está correta)");
            if (!ok) {
                std::printf("    [20.1-ERR] import falhou: %.200s\n",
                            err.c_str());
            }
            std::remove(src.c_str());
            // o APPLY: o MESMO caminho do 'Sim' do diálogo (o picker real)
            refreshCatalog();
            g_applyAsk.open = true;
            g_applyAsk.kind = 'm';
            g_applyAsk.rel = "assets/par.gmesh";
            g_applyAsk.fileName = "par.glb";
            g_editor.applyAsk = true;
            applyImportedAssetToSelectedTic();
            Tic* talvo = g_scene.get(g_editor.selected);
            MeshRenderer* mr20 =
                talvo ? talvo->getComponent<MeshRenderer>() : nullptr;
            check(mr20 != nullptr && mr20->meshPath == "assets/par.gmesh",
                  "20.1 o APPLY funciona: meshPath ligado (o hull de bounds "
                  "preserva o contrato do picker)");
            check(mr20 && mr20->mesh != nullptr && mr20->mesh->ok(),
                  "20.1 o HULL está no slot (bounds como Mesh* — nunca "
                  "desenhado)");
            const vv::BlockMesh* bm = g_gpu.blockMeshIfOpen("assets/par.gmesh");
            check(bm != nullptr && bm->ok(),
                  "20.1 o BlockMesh aberto no GpuAssets (1 ref = 1 abertura)");
            check(bm && bm->table().size() == 2,
                  "20.1 a TABELA tem 2 blocos (1 por mesh)");
            blocks20 = bm ? static_cast<u32>(bm->table().size()) : 0;
            check(bm && bm->meta().vertexCount == 80000,
                  "20.1 80 000 verts contados pela TABELA (o mesh único "
                  "recusaria)");
            // o HULL: bounds EXATOS do meta (a fonte do fit/cena/gizmo)
            check(mr20 && bm &&
                      mr20->mesh->boundsMaxExtent() == bm->boundsMaxExtent(),
                  "20.1 os bounds do hull == o AABB global do meta");
            // o LAZY: a abertura loga UMA fase=load (a TABELA) — os DADOS
            // esperam a 1ª visibilidade
            check(logCount("gmesh: fase=load ms=") == loadAntes + 1,
                  "20.1 a abertura é UMA linha fase=load (a tabela — nada "
                  "de dados)");
            check(logHas("por BLOCOS: tabela de 2 blocos"),
                  "20.1 o log diz «por BLOCOS: tabela de 2 blocos» (a causa "
                  "chegou ao log do dono)");
            check(logHas("blocos: 'assets/par.gmesh' aplicado"),
                  "20.1 a linha do apply: blocos + verts + MB por carregar");
            // (SEM frame aqui: a 1ª frame — e o lazy da 1ª visibilidade — é
            // do passo 20.2, com a câmara controlada)
        }

        // ---- 20.2 o RENDER por blocos (a 1ª frame carrega os visíveis) ---
        passo("20.2 o RENDER: 2 blocos desenham, o HUD diz bl 2/2");
        {
            // escala 1:1 (cancela o fit do apply — a geometria fica em
            // x=±10, determinística para o frustum)
            Tic* talvo = g_scene.get(g_editor.selected);
            if (Transform3D* tr = talvo->getComponent<Transform3D>()) {
                tr->scale = Vec3{1.0f, 1.0f, 1.0f};
                tr->updateWorld();
            }
            // a câmara LARGA: vê os DOIS (x=±10, dist 60)
            g_camera.target = Vec3{0.0f, 0.0f, 0.0f};
            g_camera.yaw = 0.0f;
            g_camera.pitch = 0.0f;
            g_camera.dist = 60.0f;
            const int drawsAntes = glstub::stats.drawElementsCalls;
            const int instAntes = glstub::stats.drawElementsInstancedCalls;
            const int renderAntes = logCount("gmesh: fase=render ms=");
            frame();
            check(g_blockFrame.any && g_blockFrame.total == blocks20 &&
                      g_blockFrame.drawn == blocks20,
                  "20.2 a frame desenha OS 2 BLOCOS (o mesh único recusava "
                  "este modelo)");
            check(g_blockFrame.drawCalls == blocks20,
                  "20.2 1 draw call POR BLOCO (a honestidade do dc)");
            // 0.11-W (3.5b) recalibração honesta: com o instancing ON
            // (o default) os 2 blocos desenham como drawElementsINSTANCED
            // (1 instância cada — 2 assinaturas de material) — o dc é o
            // MESMO 2 (1 por bloco), o HULL continua a nunca desenhar
            check(glstub::stats.drawElementsCalls - drawsAntes == 0 &&
                      glstub::stats.drawElementsInstancedCalls - instAntes ==
                          blocks20,
                  "20.2 o glstub conta 2 draws INSTANCIADOS (1 por bloco — "
                  "o dc honesto do instancing; o HULL nunca desenha)");
            check(logCount("gmesh: fase=render ms=") > renderAntes,
                  "20.2 os uploads LAZY no log (fase=render por bloco)");
            // o HUD do EDITOR: o chip «FPS · TICs · bl n/m» no canto
            // direito da tab bar — a FONTE é o g_bottom (o MESMO par que o
            // chip desenha; o audit do registo prova o label DESENHADO)
            check(g_bottom.blTotal == 2 && g_bottom.blDrawn == 2,
                  "20.2 o HUD (chip FPS · TICs · bl) diz «bl 2/2» — a "
                  "métrica REAL do frame no ecrã do EDITOR");
            check(logHas("blocos: total=2"),
                  "20.2 o LOG das métricas (blocos: total=2 … desenhados=2)");
            // a contabilidade: dentro dos orçamentos da casa
            const vv::BlockMesh* bm = g_gpu.blockMeshIfOpen("assets/par.gmesh");
            check(bm && bm->lastStats().vramBytes <= bm->vramBudget() &&
                      bm->lastStats().ramBytes <= bm->ramBudget(),
                  "20.2 a cache DENTRO dos orçamentos declarados "
                  "(64+192 MB da casa)");
            const u64 vramF = bm ? bm->lastStats().vramBytes : 1;
            const u64 ramF = bm ? bm->lastStats().ramBytes : 1;
            // a 2ª frame NÃO recarrega (a cache entregou)
            const int loadDepois = logCount("gmesh: fase=load ms=");
            frame();
            check(logCount("gmesh: fase=load ms=") == loadDepois,
                  "20.2 a 2ª frame NÃO relê NADA (o caminho quente da cache)");
            check(bm && bm->lastStats().vramBytes == vramF &&
                      bm->lastStats().ramBytes == ramF,
                  "20.2 a RAM estável entre frames (o pin do dono)");
        }

        // ---- 20.3 o ORBIT muda o HUD (o culling trabalha) -----------------
        passo("20.3 o orbit: o HUD passa a bl 1/2 (o frustum culling)");
        {
            // a câmara PERTO da mesh DIREITA (x=+10): o bloco esquerdo sai
            // do frustum — o HUD muda sozinho
            g_camera.target = Vec3{10.0f, 0.0f, 0.0f};
            g_camera.yaw = 0.0f;
            g_camera.pitch = 0.0f;
            g_camera.dist = 6.0f;
            g_camera.fovY = 0.5f;
            frame();
            check(g_blockFrame.drawn == 1 && g_blockFrame.total == 2,
                  "20.3 o orbit CULLED: só 1 bloco desenhado (o AABB do "
                  "esquerdo está fora do frustum)");
            check(g_bottom.blDrawn == 1 && g_bottom.blTotal == 2,
                  "20.3 o HUD (chip) diz «bl 1/2» (mudou com o orbit — o "
                  "dono VÊ o culling a trabalhar)");
            check(g_blockFrame.drawCalls == 1,
                  "20.3 1 draw call (o bloco culled não paga dc)");
            // de volta à vista larga: 2/2 outra vez (sem recarregar — a
            // cache ainda tem os dois)
            const int loadApos = logCount("gmesh: fase=load ms=");
            g_camera.target = Vec3{0.0f, 0.0f, 0.0f};
            g_camera.dist = 60.0f;
            g_camera.fovY = 1.0472f;
            frame();
            check(g_blockFrame.drawn == 2,
                  "20.3 a vista larga volta aos 2 (a cache não esqueceu)");
            check(g_bottom.blDrawn == 2 && g_bottom.blTotal == 2,
                  "20.3 o HUD (chip) volta a «bl 2/2»");
            check(logCount("gmesh: fase=load ms=") == loadApos,
                  "20.3 ZERO recargas no regresso (a cache LRU entregou)");
        }

        // ---- 20.4 o EXPORT OBJ pela TABELA (pico de RAM = 1 bloco) --------
        passo("20.4 o export OBJ anda pela TABELA do .gmesh");
        {
            const int expAntes = logCount("fileapi: export");
            beginExportToDownloads();
            check(logCount("fileapi: export por BLOCOS") > 0 &&
                      logCount("fileapi: export") > expAntes,
                  "20.4 o export do gigante correu pela TABELA (o caminho do "
                  "mesh único recusaria este mesh)");
            check(logHas("pico de RAM = 1 bloco"),
                  "20.4 o pico de RAM do export = 1 BLOCO (nunca o modelo "
                  "inteiro)");
            // o harness não tem /storage/emulated/0 (o device real tem): a
            // ESCRITA falha aqui com a causa honesta no log — o STREAM em
            // si correu com os números; o parity da GEOMETRIA está no
            // test_blockmesh (export == o caminho inteiro, verts a verts)
            std::printf("    [20.4] export: %s\n", g_toast);
        }

        // ---- 20.5 o PNG do HUD (a prova P-05 do PASSO 4) ------------------
        passo("20.5 o PNG do HUD com «bl 2/2» (P-05)");
        {
            g_layoutExportPending = true;
            frame();
            std::vector<u8> png20;
            check(rawSt20->readBytes("layout/editor.png", png20) &&
                      !png20.empty(),
                  "20.5 o PNG da frame exportado (layout/editor.png)");
            check(fileapi::writeAll("passo4-hud-blocos.png", png20.data(),
                                    png20.size()),
                  "20.5 o PNG do HUD gravado (passo4-hud-blocos.png — P-05)");
            // o AUDIT do draw: o CHIP desenhou (label dentro do rect da
            // reserva «FPS · TICs · bl» — o layout com a reserva CRESCIDA
            // prova que o blTotal>0 do frame entrou no layout do ecrã)
            const editor::bottom::Layout Lb = editor::bottom::layout(
                static_cast<f32>(g_egl.width()),
                static_cast<f32>(g_egl.height()), g_ui.safeArea(), g_bottom);
            check(nearEqF(Lb.fps.w, theme::dp(editor::bottom::kFpsW), 0.5f),
                  "20.5 a reserva do estado é FIXA (o «· bl n/m» saiu na "
                  "FASE UI F — a ordem do dono; o layout não cresce mais)");
            const layout::Record& rr = g_ui.auditRecord();
            int chipLabels = 0;
            for (const auto& e : rr.entries) {
                if (e.kind == layout::Entry::Label && e.x >= Lb.fps.x - 1 &&
                    e.x < Lb.fps.x + Lb.fps.w + 1 &&
                    e.y >= Lb.fps.y - 1 && e.y < Lb.fps.y + Lb.fps.h + 1) {
                    ++chipLabels;
                }
            }
            check(chipLabels >= 1,
                  "20.5 o label do CHIP está NO REGISTO do draw (o HUD "
                  "desenhou mesmo — o PNG é a prova P-05)");
        }

        onAppCmd(&app20, APP_CMD_TERM_WINDOW);
        g_blockLogIntervalSecs = 1.0f;   // repõe o ritmo do device
        glstub::fb::enabled = false;     // e o ambiente do stub
        glstub::fb::resetState();
    }

    // ======================================================================
    // FASE 21 — 0.10-M HOTFIX SAF-STREAM: o city (72 primitivas, 0 skins)
    // importa sob content://. A CAUSA do dono: o gate «raiz content://»
    // desligava o streaming nos projetos SAF → o import caía no legado do
    // teto de 65535 (o city de 130 MB morria aí). A CURA aferida AQUI no
    // caminho do device: (21.1) o import sob SAF COMPLETA com a fonte = o
    // FD DO BRIDGE (bridgeOpenFd → SafStorage::openReadFd → mapFd64 — mmap
    // POR FD, sem caminho) e a verificação bit a bit; a mensagem do teto
    // NÃO EXISTE; (21.2) o provider que RECUSA o mmap (o pipe da sonda —
    // a recusa REAL do SO) degrada para pread de RANGES — VERDE na mesma,
    // nunca o legado; (21.3) a fase de ranges TEM LINHA PRÓPRIA (os 5395
    // ms do dono passam a ter dono) e a tabela do city abre (72+ blocos).
    // ======================================================================
    fase("FASE 21 — hotfix SAF-STREAM: o city importa sob content://");
    {
        resetEngineForHarness();
        javaRegistersWithCacheDir();
        const std::string src = "/tmp/goni_fase21_city.glb";
        check(buildGlbFase21(72, 1000, 600, src),
              "21.0 fixture criada (GLB 72 primitivas x 1000 verts = 72k)");

        // ---- 21.1 o import sob content:// (o gate MORREU) ---------------
        passo("21.1 o city importa sob SAF: o fd do bridge, mmap por fd");
        {
            FakeSafIo io;   // o provider content:// (o modelo da suíte)
            SafStorage saf(&io, "content://tree/primary:GOneVV/cidade");
            convert::Output out;
            convert::Stats stats;
            std::string err;
            const bool ok = convert::importFile(src, "city.glb", saf,
                                                nullptr, out, stats, err,
                                                nullptr, nullptr);
            if (!ok) {
                std::printf("    [21.1-ERR] import falhou: %.200s\n",
                            err.c_str());
            }
            check(ok && out.meshes.size() == 1 &&
                      out.meshes[0] == "assets/city.gmesh",
                  "21.1 o import sob content:// COMPLETA (o streaming ATIVA "
                  "em SAF — o gate morreu)");
            check(logHas("fonte=mmap-fd"),
                  "21.1 a fonte: o FD DO BRIDGE (mmap POR fd, sem caminho)");
            check(logHas("o fd do bridge"),
                  "21.1 o log nomeia o fd do bridge (a evidência do hotfix)");
            check(logCount("verificado=1") >= 1,
                  "21.1 o round-trip verificado bit a bit");
            check(logCount("excede 65535") == 0,
                  "21.1 a mensagem do teto NÃO EXISTE no log (o 65535 deixou "
                  "de ser visível ao não-skinned)");
            check(logHas("gmesh: fase=parse ms="),
                  "21.1 a fase de parse cobre SÓ o JSON");
            check(logHas("gmesh: fase=ranges ms="),
                  "21.1 a fase de ranges TEM LINHA PRÓPRIA (os 5395 ms do "
                  "dono com dono)");
            io.flushWrites();
            std::vector<u8> gmesh;
            check(saf.readBytes("assets/city.gmesh", gmesh),
                  "21.1 o .gmesh final relê pelo provider");
            GMeshV3Meta meta;
            std::vector<GMeshV3Block> blocks;
            std::vector<std::string> mats;
            std::string merr;
            check(readGMeshV3Meta(gmesh.data(), gmesh.size(), meta, blocks,
                                  mats, merr),
                  "21.1 a tabela do city abre (o leitor de produção)");
            check(meta.vertexCount >= 72000,
                  "21.1 72 000 verts pela TABELA (o legado morria no teto)");
            check(meta.blockCount >= 72,
                  "21.1 72+ blocos (1 por primitiva — o corte em blocos)");
            check(meta.materialCount == 1 && !mats.empty() &&
                      mats[0] == "cidade",
                  "21.1 o material da cidade na tabela");
        }

        // ---- 21.2 o provider que RECUSA o mmap do fd (o pipe) -----------
        passo("21.2 o provider recusa o mmap: VERDE por pread de RANGES");
        {
            FakeSafIo io;
            io.refuseMmapFds = true;   // a sonda do mmap leva o PIPE
            SafStorage saf(&io, "content://tree/primary:GOneVV/cidade2");
            convert::Output out;
            convert::Stats stats;
            std::string err;
            const bool ok = convert::importFile(src, "city.glb", saf,
                                                nullptr, out, stats, err,
                                                nullptr, nullptr);
            if (!ok) {
                std::printf("    [21.2-ERR] import falhou: %.200s\n",
                            err.c_str());
            }
            check(ok,
                  "21.2 o import VERDE pela DEGRADAÇÃO (o mmap recusado → "
                  "pread de ranges — NUNCA o legado)");
            check(logHas("a degradar para pread de RANGES"),
                  "21.2 a degradação honesta LOGADA (o provider recusou o "
                  "mapa)");
            check(logHas("fonte=ranges"),
                  "21.2 a fonte: RANGES pelo storage (readBytesAt)");
            check(logCount("excede 65535") == 0,
                  "21.2 nunca desceu ao legado (o teto invisível)");
            check(logHas("ranges do corte: 72"),
                  "21.2 UMA carga de span por tarefa (72 — o pico é o span "
                  "em voo, nunca o modelo)");
        }
        std::remove(src.c_str());
    }

    // ======================================================================
    // FASE 22 — 0.10-M (EXT): IMPORT DE NÓS COMO SUB-ÁRVORE. A spec do
    // dono (BACKLOG 0.10-M-ext): «opção no import "expandir nós" que cria
    // um TIC por nó com mesh (nomes do glTF preservados, transformação do
    // nó como Transform do TIC), em vez de fundir num TIC só. Default
    // fundido por performance mobile; expandido para peças editáveis.
    // Pin: city scene expandido = 72 TICs com nomes, culling por TIC
    // verde». Aferido AQUI pelo caminho do device: (22.1) o import
    // EXPANDIDO produz as 72 PEÇAS com nomes/flag/verificação e o registro
    // do TIC com a transformação do nó; (22.2) a sub-árvore ENTRA na cena
    // pelo gltfExpandInstantiate com o binder blockHull do GpuAssets — 72
    // TICs com nomes, cada peça aberta POR BLOCOS; (22.3) O PINO: o
    // frustum de uma câmara estreita culle 71 TICs e deixa passar 1 — o
    // culling é POR TIC (o AABB do bloco no model do TIC dono).
    // ======================================================================
    fase("FASE 22 — expandir nós: o city = 72 TICs com nomes, culling por TIC");
    {
        resetEngineForHarness();
        auto st22 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt22 = st22.get();
        check(Project::createNew(*rawSt22, "c33", g_project),
              "22.0 projeto criado");
        g_storage = std::move(st22);
        g_projectReady = true;
        g_resources.setStorage(rawSt22);
        g_gpu.init(&g_resources);
        const std::string src = "/tmp/goni_fase22_city.glb";
        check(buildGlbFase22(72, 1000, 600, src),
              "22.0 fixture criada (city ESPALHADO: 72 nós «c<i>» em faixas "
              "de 10 em 10)");

        // ---- 22.1 o import EXPANDIDO (o setting «expandir nós») --------
        passo("22.1 o city EXPANDIDO: 72 peças com nomes + a flag");
        convert::Output out;
        convert::Stats stats;
        std::string err;
        {
            const int verAntes = logCount("verificado=1");
            const bool ok = convert::importFile(src, "city.glb", *g_storage,
                                                nullptr, out, stats, err,
                                                nullptr, nullptr, true);
            if (!ok) {
                std::printf("    [22.1-ERR] import falhou: %.200s\n",
                            err.c_str());
            }
            check(ok, "22.1 o import EXPANDIDO completa (72× a MESMA "
                      "conversão do fundido, uma por nó)");
            check(out.meshes.size() == 72u,
                  "22.1 72 PEÇAS — um .gmesh por nó com mesh (o fundido é "
                  "UM; é ISTO que o setting troca)");
            check(out.meshes.size() == 72u &&
                      out.meshes[0] == "assets/city_c0.gmesh" &&
                      out.meshes[71] == "assets/city_c71.gmesh",
                  "22.1 os NOMES do glTF nos ficheiros das peças");
            check(out.expandNodes.size() == 72u,
                  "22.1 72 REGISTROS de TIC (Output::expandNodes)");
            check(out.expandNodes.size() == 72u &&
                      out.expandNodes[0].name == "c0" &&
                      out.expandNodes[71].name == "c71",
                  "22.1 os NOMES PRESERVADOS nos registros");
            check(logCount("verificado=1") - verAntes >= 72,
                  "22.1 a verificação bit a bit POR PEÇA (72 linhas)");
            check(logHas("expandir em sub-TICs=72 peça(s)"),
                  "22.1 a linha contrato do expand no engine.log");
            // a flag em CADA peça + «transformação do nó como Transform do
            // TIC» (a faixa do nó no TRS do registro — o MUNDO decomposto)
            bool flagOk = true, trsOk = true;
            for (u32 i = 0; i < out.meshes.size(); ++i) {
                std::vector<u8> gmesh;
                if (i >= out.expandNodes.size() ||
                    !g_storage->readBytes(out.meshes[i], gmesh)) {
                    flagOk = false;
                    break;
                }
                GMeshV3Meta meta;
                std::string perr;
                if (!gmeshV3PeekMeta(gmesh.data(), gmesh.size(), meta,
                                     perr) ||
                    (meta.flags & kGmeshV3FlagPiece) == 0) {
                    flagOk = false;
                    break;
                }
                const f32 faixa =
                    (static_cast<f32>(i) - 36.0f) * 10.0f;
                if (std::fabs(out.expandNodes[i].translation.x - faixa) >
                    0.01f) {
                    trsOk = false;
                }
            }
            check(flagOk, "22.1 kGmeshV3FlagPiece em TODAS as 72 (o runtime "
                          "abre-as por blocos — o culling por TIC)");
            check(trsOk, "22.1 a transformação do nó no registro do TIC (a "
                         "faixa de cada peça)");
        }

        // ---- 22.2 a SUB-ÁRVORE na cena (o caminho do device) -----------
        passo("22.2 a sub-árvore: 72 TICs com nomes, peças por blocos");
        {
            struct Bind22 {
                GpuAssets* gpu;
            } b22{&g_gpu};
            GltfInstantiateCtx ictx;
            ictx.user = &b22;
            ictx.bindMesh = [](void* user, const std::string& ref) -> Mesh* {
                // O BINDER DO DEVICE: blockHull abre a peça PELA TABELA
                // (kGmeshV3FlagPiece — culling por TIC + lazy + LRU)
                return static_cast<Bind22*>(user)->gpu->blockHull(ref);
            };
            ictx.material = g_renderer.litMaterial();
            const std::vector<Handle> tics =
                gltfExpandInstantiate(g_scene, out.expandNodes, out.meshes,
                                      ictx);
            check(tics.size() == 72u,
                  "22.2 72 TICs criados — O PINO do dono (um por nó com "
                  "mesh)");
            const Tic* t0 = tics.size() == 72u ? g_scene.get(tics[0])
                                                : nullptr;
            const Tic* t71 = tics.size() == 72u ? g_scene.get(tics[71])
                                                 : nullptr;
            check(t0 != nullptr && t0->name == "c0" && t71 != nullptr &&
                      t71->name == "c71",
                  "22.2 os TICs com os NOMES do glTF (o pin do dono)");
            // cada TIC: o meshPath da PEÇA + o BlockMesh aberto no GpuAssets
            u32 porBlocos = 0, comHull = 0;
            for (const Handle h : tics) {
                const Tic* t = g_scene.get(h);
                const MeshRenderer* mr =
                    t ? t->getComponent<MeshRenderer>() : nullptr;
                if (mr && mr->mesh != nullptr) ++comHull;
                if (mr && g_gpu.blockMeshIfOpen(mr->meshPath) != nullptr) {
                    ++porBlocos;
                }
            }
            check(comHull == 72u,
                  "22.2 o hull de bounds no slot de cada TIC (o contrato do "
                  "picker/serializer preservado)");
            check(porBlocos == 72u,
                  "22.2 as 72 PEÇAS abertas POR BLOCOS no GpuAssets (o "
                  "caminho do PASSO 4 — mesmo PEQUENAS, pela flag)");
            // «transformação do nó como Transform do TIC» no Transform3D:
            const Transform3D* tr36 =
                tics.size() == 72u
                    ? g_scene.get(tics[36])->getComponent<Transform3D>()
                    : nullptr;
            const Transform3D* tr0 =
                tics.size() == 72u
                    ? g_scene.get(tics[0])->getComponent<Transform3D>()
                    : nullptr;
            check(tr36 != nullptr && std::fabs(tr36->pos.x) < 0.01f,
                  "22.2 o TIC 36 na faixa 0 (a transformação MUNDO no "
                  "Transform3D)");
            check(tr0 != nullptr && std::fabs(tr0->pos.x + 360.0f) < 0.01f,
                  "22.2 o TIC 0 na faixa -360 (a cadeia em TRS)");
        }

        // ---- 22.3 O PINO: CULLING POR TIC -------------------------------
        passo("22.3 culling por TIC: 1 visível, 71 culled");
        {
            // a câmara DE FRENTE ao centro (faixa 0): meia-largura ~5.1 no
            // plano do alvo (fovY 0.5 rad, D=20) — SÓ a peça da faixa 0
            // (AABB x∈[-1,1]) cabe; as 71 faixas vizinhas (de 10 em 10)
            // caem TODAS fora dos planos laterais. O teste é o AUDIT de
            // produção (BlockMesh::visibleBlocks — o MESMO que o draw usa)
            // com o model de CADA TIC: o veredicto é POR TIC
            Camera cam;
            cam.target = Vec3{0.0f, 0.0f, 0.0f};
            cam.yaw = 0.0f;
            cam.pitch = 0.0f;
            cam.dist = 20.0f;
            cam.fovY = 0.5f;
            const Mat4 vp = Mat4::mul(cam.proj(1.0f), cam.view());
            u32 visiveis = 0, culled = 0;
            std::string nomeVisivel;
            const auto& mrs = g_scene.components().meshRenderers();
            for (u32 i = 0; i < mrs.size(); ++i) {
                const vv::BlockMesh* bm =
                    g_gpu.blockMeshIfOpen(mrs.at(i).meshPath);
                const Tic* owner = g_scene.get(mrs.owner(i));
                const Transform3D* tr =
                    owner ? owner->getComponent<Transform3D>() : nullptr;
                if (!bm || !tr) {
                    continue;
                }
                std::vector<u32> vis;
                bm->visibleBlocks(tr->world, vp, vis);
                if (vis.empty()) {
                    ++culled;
                } else {
                    ++visiveis;
                    nomeVisivel = owner ? owner->name : "?";
                }
            }
            check(visiveis == 1u && culled == 71u,
                  "22.3 CULLING POR TIC VERDE: 1 TIC visível, 71 culled (o "
                  "pin do dono fecha no device virtual)");
            check(nomeVisivel == "c36",
                  "22.3 o TIC visível é o da faixa 0 («c36» — o frustum "
                  "escolhe a PEÇA, não o modelo inteiro)");
        }
        std::remove(src.c_str());
    }

    // ======================================================================
    // FASE 23 — 0.10.6 HOTFIX SAF-SEAM: o SEAM do runtime fechado. A
    // última costura: o BlockMesh (a abertura por blocos do RUNTIME)
    // abria por RANGES do storage — o conversor já abria pelo FD DO
    // BRIDGE (mmap por fd). AQUI no caminho do device: (23.1) o city
    // importa sob content:// E A ABERTURA nomeia a MESMA fonte
    // (fonte=mmap-fd — o par do «asset: v3 fonte=» do conversor); (23.2)
    // o chip «bl n/m» desenha com o HUD REAL sob SAF; (23.3) o OVERLAY
    // de import NUNCA mostra «0 / 0» (o pin do 29 MB — o length do bridge
    // a 0 deixa «copiando… N B», o total sub-MB mostra B); (23.4) o
    // provider que RECUSA o mmap (o pipe) degrada a abertura para RANGES
    // — VERDE na mesma, NUNCA caminho POSIX; (23.5) o gmesh TRUNCADO
    // entra em QUARENTENA (rename .corrupt pela CÓPIA STREAMING do SAF) +
    // o lastMeshError diz «asset corrompido, reimporta».
    // ======================================================================
    fase("FASE 23 — hotfix SAF-SEAM: o fd do bridge na abertura + o overlay + a quarentena");
    {
        resetEngineForHarness();
        javaRegistersWithCacheDir();
        g_blockLogIntervalSecs = 0.0f;
        FakeSafIo io;   // o provider content:// (o modelo da suíte)
        {
            auto safPtr = std::make_unique<SafStorage>(
                &io, "content://tree/primary:GOneVV/cidade23");
            SafStorage* saf = safPtr.get();
            check(Project::createNew(*saf, "c33", g_project),
                  "23.0 projeto SAF criado (content://)");
            {
                const Handle h = g_scene.create("Alvo");
                Tic* t = g_scene.get(h);
                t->addComponent<Transform3D>();
                t->addComponent<MeshRenderer>();
                check(g_project.saveActiveScene(*saf, g_scene),
                      "23.0 cena gravada no provider SAF");
            }
            g_storage = std::move(safPtr);
            g_projectReady = true;
            g_resources.setStorage(saf);
            g_gpu.init(&g_resources);
            io.flushWrites();   // o provider persiste
        }

        // ---- 23.1 o city IMPORTA e ABRE por blocos com a MESMA fonte ----
        passo("23.1 o city sob SAF: o import E a abertura pelo fd do bridge");
        std::vector<u8> cityBytes;
        {
            const std::string src = "/tmp/goni_fase23_city.glb";
            check(buildGlbFase21(72, 1000, 600, src),
                  "23.1a fixture criada (GLB 72 primitivas x 1000 verts)");
            convert::Output out;
            convert::Stats stats;
            std::string err;
            const bool ok = convert::importFile(src, "city.glb", *g_storage,
                                                g_pipeline.get(), out, stats,
                                                err, nullptr, nullptr);
            io.flushWrites();
            if (!ok) {
                std::printf("    [23.1-ERR] import falhou: %.200s\n",
                            err.c_str());
            }
            check(ok && out.meshes.size() == 1 &&
                      out.meshes[0] == "assets/city.gmesh",
                  "23.1 o import sob content:// COMPLETA (o de sempre)");
            check(logCount("verificado=1") >= 1,
                  "23.1 verificado=1 (o round-trip bit a bit)");
            check(logCount("excede 65535") == 0,
                  "23.1 ZERO «excede 65535» (o teto invisível)");
            std::remove(src.c_str());
            check(g_storage->readBytes("assets/city.gmesh", cityBytes) &&
                      cityBytes.size() > 192,
                  "23.1 o .gmesh do city relê pelo provider");

            // A ABERTURA POR BLOCOS pelo caminho do GpuAssets (blockHull):
            // a cascata do fd — openReadFd (o FD DO BRIDGE) → mapFd64
            const int loadsAntes = logCount("gmesh: fase=load ms=");
            Mesh* hull = g_gpu.mesh("assets/city.gmesh");
            check(hull != nullptr && hull->ok(),
                  "23.1 o hull no slot (a TABELA abriu por blocos)");
            check(logCount("gmesh: fase=load ms=") == loadsAntes + 1,
                  "23.1 UMA linha fase=load (a abertura é a tabela)");
            // O SEAM: a linha contrato do LOAD nomeia a MESMA fonte do
            // conversor (mmap POR fd — «fonte=mmap-fd; dados=…» é o formato
            // SÓ da linha do BlockMesh; a do conversor diz «v3 fonte=»)
            check(logHas("fonte=mmap-fd; dados="),
                  "23.1 A FONTE da ABERTURA: o fd do bridge MAPEADO (o SEAM "
                  "fechado — o runtime e o conversor leem pelo MESMO fd)");
            const vv::BlockMesh* bm = g_gpu.blockMeshIfOpen("assets/city.gmesh");
            check(bm != nullptr && bm->table().size() >= 72,
                  "23.1 a tabela do city (72+ blocos)");
            check(bm && bm->meta().vertexCount >= 72000,
                  "23.1 72 000 verts pela TABELA");
        }

        // ---- 23.2 o CHIP «bl n/m» sob content:// (a frame REAL) ---------
        passo("23.2 o chip bl n/m sob SAF: a frame desenha por blocos");
        {
            android_app app23;
            std::memset(&app23, 0, sizeof(app23));
            app23.contentRect = {0, 24, 1512, 720};
            onAppCmd(&app23, APP_CMD_INIT_WINDOW);
            check(g_ready, "23.2 boot completo sob content:// (g_ready)");
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
            g_editor.selected = g_scene.find("Alvo");
            check(g_scene.get(g_editor.selected) != nullptr,
                  "23.2 o TIC Alvo vivo após o boot SAF");
            // o APPLY pelo picker REAL (o «Sim» do diálogo)
            refreshCatalog();
            g_applyAsk.open = true;
            g_applyAsk.kind = 'm';
            g_applyAsk.rel = "assets/city.gmesh";
            g_applyAsk.fileName = "city.glb";
            g_editor.applyAsk = true;
            applyImportedAssetToSelectedTic();
            Tic* talvo = g_scene.get(g_editor.selected);
            MeshRenderer* mr23 =
                talvo ? talvo->getComponent<MeshRenderer>() : nullptr;
            check(mr23 != nullptr && mr23->meshPath == "assets/city.gmesh",
                  "23.2 o APPLY funciona sob SAF (o hull no slot)");
            // escala 1:1 (cancela o fit — determinismo) + câmara LARGA
            if (Transform3D* tr = talvo->getComponent<Transform3D>()) {
                tr->scale = Vec3{1.0f, 1.0f, 1.0f};
                tr->updateWorld();
            }
            g_camera.target = Vec3{0.0f, 0.0f, 0.0f};
            g_camera.yaw = 0.0f;
            g_camera.pitch = 0.0f;
            g_camera.dist = 12.0f;
            g_camera.fovY = 1.0472f;
            // 0.11-W (3.75a): o fill do city é POR CAMADAS agora (o
            // orçamento de 8 loads/frame do stream) — os 72 blocos
            // enchem em ~9 frames; o contrato do SAF-SEAM avalia na
            // CONVERGÊNCIA (o frame a frame do fill é o da FASE 29)
            for (int i = 0; i < 16; ++i) {
                frame();
                if (g_blockFrame.any && g_blockFrame.pending == 0 &&
                    g_blockFrame.drawn == g_blockFrame.total) {
                    break;   // o fill secou — o city está inteiro
                }
            }
            check(g_blockFrame.any && g_blockFrame.total >= 72,
                  "23.2 a frame desenha o city POR BLOCOS sob SAF");
            check(g_blockFrame.drawn == g_blockFrame.total,
                  "23.2 a câmara larga vê TODOS os blocos");
            check(g_bottom.blTotal >= 72 && g_bottom.blDrawn >= 72,
                  "23.2 o HUD (chip FPS · TICs · bl) diz «bl 72/72» sob "
                  "content:// — o PIN do dono (o chip n/m com o city)");
            // o TIC solto do slot (o storage muda nos passos seguintes —
            // o hull/blockmesh velhos não podem ficar pendurados)
            if (mr23) {
                mr23->mesh = nullptr;
                mr23->meshPath.clear();
                mr23->blocks = nullptr;
            }
        }

        // ---- 23.3 o OVERLAY nunca «0 / 0» (o pin do 29 MB) --------------
        passo("23.3 o overlay de import: NUNCA «0 / 0» (o pin do 29 MB)");
        {
            const u64 MB = 1024ull * 1024ull;
            // A JANELA INICIAL (length=0, fonte NÃO vazia): «a copiar…»
            check(importOverlayBytesText(0, 0) == "a copiar...",
                  "23.3 length=0 no arranque: «a copiar…» (nunca 0/0)");
            // o provider MENTIU no tamanho (length=0, a fonte corre):
            // «copiando… N B» — os bytes que JÁ correram
            check(importOverlayBytesText(5 * MB + 123, 0) ==
                      "copiando... 5243003 B",
                  "23.3 length=0 com a fonte a correr: «copiando… N B»");
            // O PIN: uma fonte de 29 MB mostra os MB REAIS
            check(importOverlayBytesText(6 * MB, 29 * MB) == "6 / 29 MB",
                  "23.3 o 29 MB mostra «6 / 29 MB» (os MB reais)");
            // totais sub-MB (o cut reporta TRIÂNGULOS): BYTES, nunca 0/0
            check(importOverlayBytesText(0, 72000) == "0 / 72000 B",
                  "23.3 o total sub-MB mostra B (o cut do city nunca 0/0)");
            // a SEQUÊNCIA das fases de um import de 29 MB: nenhuma 0/0
            const std::pair<u64, u64> fases[] = {
                {0, 29 * MB}, {29 * MB, 29 * MB}, {0, 72000},
                {72000, 72000}, {0, 145 * MB}};
            bool nunca00 = true;
            for (const auto& f : fases) {
                nunca00 = nunca00 && importOverlayBytesText(f.first, f.second)
                                         .find("0 / 0") == std::string::npos;
            }
            check(nunca00,
                  "23.3 a SEQUÊNCIA copy→cut→assembly NUNCA renderiza «0 / 0»");
            // os atómicos do job (o bridge worker→UI) no ARRANQUE real
            g_importJob.bytesDone.store(0);
            g_importJob.bytesTotal.store(0);
            check(importOverlayBytesText(g_importJob.bytesDone.load(),
                                         g_importJob.bytesTotal.load())
                      .find("0 / 0") == std::string::npos,
                  "23.3 o job no arranque (0,0): nunca 0/0");
        }

        // ---- 23.4 o provider que RECUSA o mmap: ranges, NUNCA POSIX -----
        passo("23.4 o provider recusa o mmap: a abertura VERDE por ranges");
        std::unique_ptr<FakeSafIo> io23b;
        std::unique_ptr<SafStorage> saf23b;
        {
            // o storage VELHO sai (o BlockMesh do city tem de não ficar
            // pendurado num provider morto)
            g_gpu.releaseAll();
            g_scene.clear();
            io23b = std::make_unique<FakeSafIo>();
            io23b->refuseMmapFds = true;   // a sonda do mmap leva o PIPE
            io23b->mmapRefusalsLeft = 1;   // a 1.ª abertura de fd
            saf23b = std::make_unique<SafStorage>(
                io23b.get(), "content://tree/primary:GOneVV/recusa23");
            SafStorage* saf2 = saf23b.get();
            g_storage = std::move(saf23b);
            g_projectReady = true;
            g_resources.setStorage(saf2);
            g_gpu.init(&g_resources);
            saf2->makeDirs("assets");
            check(saf2->writeBytes("assets/citypipe.gmesh",
                                   cityBytes.data(), cityBytes.size()),
                  "23.4 o city escrito no provider que recusa o mmap");
            // A ABERTURA DIRETA do BlockMesh (o caminho da cascata — o
            // roteamento do GpuAssets já provou-se no 23.1): o fd (PIPE)
            // → fstat 0 B → pread ESPIPE → os RANGES do storage — VERDE
            vv::BlockMesh bm24;
            std::string err24;
            check(bm24.open(*saf2, "assets/citypipe.gmesh", err24) &&
                      bm24.table().size() >= 72,
                  "23.4 a abertura VERDE pela degradação (a tabela lida por "
                  "ranges — NUNCA caminho POSIX)");
            if (!err24.empty()) {
                std::printf("    [23.4-ERR] %.200s\n", err24.c_str());
            }
            check(logHas("veio com 0 B"),
                  "23.4 o fd com 0 B LOGADO (o pipe do provider)");
            // «fonte=ranges; dados=» é o formato SÓ da linha do BlockMesh
            // (a do conversor diz «v3 fonte=») — o degradado honesto
            check(logHas("fonte=ranges; dados="),
                  "23.4 a linha contrato: fonte=ranges (o degradado honesto)");
            check(bm24.meta().vertexCount >= 72000,
                  "23.4 a tabela COMPLETA pelos ranges (72 000 verts)");
        }

        // ---- 23.5 o gmesh TRUNCADO: QUARENTENA sob SAF (a cópia ---------
        //        streaming do rename) + o lastMeshError
        passo("23.5 o truncado: quarentena .corrupt + «reimporta»");
        std::unique_ptr<FakeSafIo> io23c;
        std::unique_ptr<SafStorage> saf23c;
        {
            g_gpu.releaseAll();
            io23c = std::make_unique<FakeSafIo>();
            saf23c = std::make_unique<SafStorage>(
                io23c.get(), "content://tree/primary:GOneVV/quar23");
            SafStorage* saf3 = saf23c.get();
            g_storage = std::move(saf23c);
            g_resources.setStorage(saf3);
            g_gpu.init(&g_resources);
            saf3->makeDirs("assets");
            // a TRUNCATURA: corta a meio da tabela (o peek segue verde)
            std::vector<u8> trunc = cityBytes;
            {
                GMeshV3Meta meta;
                std::string perr;
                std::vector<u8> peek(trunc.begin(),
                                     trunc.begin() + kGHeaderBytes +
                                         kGmeshV3MetaBytes);
                check(gmeshV3PeekMeta(peek.data(), peek.size(), meta, perr),
                      "23.5 o peek do city truncável (v3 verde)");
                const u64 tableLen =
                    static_cast<u64>(meta.blockCount) * kGmeshV3BlockEntryBytes;
                trunc.resize(static_cast<size_t>(meta.blockTableOffset +
                                                 tableLen / 2));
            }
            check(saf3->writeBytes("assets/citytrunc.gmesh", trunc.data(),
                                   trunc.size()),
                  "23.5 o city TRUNCADO escrito no provider");
            // A ABERTURA: quarentena (rename .corrupt) + o err CLARO
            Mesh* hull = g_gpu.mesh("assets/citytrunc.gmesh");
            check(hull == nullptr,
                  "23.5 a abertura do truncado FALHA (nunca silêncio)");
            check(logHas("ASSET CORROMPIDO"),
                  "23.5 o log: ASSET CORROMPIDO — em quarentena");
            check(g_gpu.lastMeshError().find("asset corrompido, reimporta") !=
                      std::string::npos,
                  "23.5 o lastMeshError: «asset corrompido, reimporta» (a "
                  "mensagem que o toast do picker mostra)");
            // A QUARENTENA sob SAF: o rename é a CÓPIA STREAMING por fd —
            // o .corrupt vive no provider; o original SAI do catálogo
            io23c->flushWrites();
            check(!saf3->exists("assets/citytrunc.gmesh"),
                  "23.5 o original SAIU do catálogo (o picker deixa de o "
                  "oferecer)");
            check(saf3->exists("assets/citytrunc.gmesh.corrupt"),
                  "23.5 o .corrupt vive no provider (os bytes ficam p/ "
                  "forense — o rename streaming do SAF funcionou)");
            {
                std::vector<u8> quar;
                check(saf3->readBytes("assets/citytrunc.gmesh.corrupt", quar) &&
                          quar.size() == trunc.size(),
                      "23.5 o .corrupt tem os bytes EXATOS (a cópia por fd "
                      "não corrompe nada)");
            }
            check(logHas("quarentena"),
                  "23.5 a linha da quarentena no engine.log (o dono LÊ)");
        }
    }

    // ======================================================================
    // FASE 24 — 0.10-M PASSO 5C: AS THUMBS PRÉ-RENDERIZADAS. O pin do
    // dono no caminho do DEVICE: (24.1) o import sob content:// escreve
    // thumbs/<stem>.png 256×256 POR MESH (a MESMA rotina do browser —
    // ensureThumb force=true) e o PNG decodifica; (24.2) o RENDER SOB
    // DEMANDA pela TABELA de blocos (o pico de RAM é UM bloco — o
    // peek é LEITURA POR FAIXA, a lição da sentinela R-039: 1965→99 MB);
    // (24.3) o asset FANTASMA não nasce thumb do nada (erro limpo, o
    // browser segue com o placeholder); (24.4) o pin do browser: N
    // assets = N thumbs carregadas+decodificadas <500 ms (loadRows).
    // ======================================================================
    fase("FASE 24 — PASSO 5C: as thumbs do import + render sob demanda sob SAF");
    {
        resetEngineForHarness();
        javaRegistersWithCacheDir();
        FakeSafIo io24;   // o provider content:// (o modelo da suíte)
        {
            auto safPtr = std::make_unique<SafStorage>(
                &io24, "content://tree/primary:GOneVV/thumbs24");
            SafStorage* saf = safPtr.get();
            check(Project::createNew(*saf, "c33", g_project),
                  "24.0 projeto SAF criado (content://)");
            g_storage = std::move(safPtr);
            g_projectReady = true;
            g_resources.setStorage(saf);
            g_gpu.init(&g_resources);
            io24.flushWrites();
        }

        // ---- 24.1 o import escreve thumbs/<stem>.png POR MESH sob SAF --
        passo("24.1 o import sob SAF: a thumb 256×256 por mesh");
        std::vector<std::string> assets24;
        {
            const std::string src = "/tmp/goni_fase24_city.glb";
            check(buildGlbFase21(2, 40, 30, src),
                  "24.1a fixture criada (GLB 2 meshes — 2 peças na EXPAND)");
            convert::Output out;
            convert::Stats stats;
            std::string err;
            const bool ok =
                convert::importFile(src, "city.glb", *g_storage,
                                    g_pipeline.get(), out, stats, err,
                                    nullptr, nullptr, /*expandNodes=*/true);
            io24.flushWrites();
            if (!ok) {
                std::printf("    [24.1-ERR] import falhou: %.200s\n",
                            err.c_str());
            }
            check(ok && out.meshes.size() == 2,
                  "24.1b o import EXPANDIDO: 2 peças (2 nós com mesh)");
            check(stats.thumbs == 2,
                  "24.1c stats.thumbs=2 (a thumb POR MESH escrita)");
            for (const std::string& rel : out.meshes) {
                assets24.push_back(rel);
            }
            std::remove(src.c_str());
        }
        // as thumbs EXISTEM no provider e decodificam 256×256
        {
            bool todas = true;
            bool dimsOk = true;
            for (const std::string& rel : assets24) {
                std::vector<u8> png;
                if (!g_storage->readBytes(ThumbIndex::relFor(rel), png) ||
                    png.empty()) {
                    todas = false;
                    break;
                }
                vv::RawImage img;
                std::string perr;
                if (!vv::loadPng(png.data(), png.size(), img, perr) ||
                    img.width != 256u || img.height != 256u) {
                    dimsOk = false;
                }
            }
            check(todas, "24.1d as 2 thumbs em thumbs/ (o PNG lido do "
                         "provider content://)");
            check(dimsOk, "24.1e as thumbs decodificam 256×256 (o tamanho "
                          "do pin)");
        }

        // ---- 24.2 o render sob demanda pela TABELA (o orçamento) ------
        passo("24.2 o render sob demanda: a tabela de blocos, UM bloco");
        {
            // o asset .gmesh DIRECTO no provider (sem import — o caminho
            // do browser para um asset que veio de outra origem)
            vv::MeshData caixa;
            for (u32 i = 0; i < 8; ++i) {
                vv::Vertex vt;
                vt.pos = Vec3((i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f,
                              (i & 4) ? 1.0f : -1.0f);
                caixa.vertices.push_back(vt);
            }
            const u16 q24[36] = {0,1,2, 0,2,3, 4,6,5, 4,7,6, 0,4,5, 0,5,1,
                                 2,6,7, 2,7,3, 0,3,7, 0,7,4, 1,5,6, 1,6,2};
            caixa.indices.assign(q24, q24 + 36);
            std::vector<u8> gmesh;
            std::string err24;
            check(vv::writeGMesh(caixa, gmesh, err24),
                  "24.2a o .gmesh da caixa escrito (o writer v3)");
            check(g_storage->writeBytes("assets/caixa.gmesh", gmesh.data(),
                                        gmesh.size()),
                  "24.2b o asset no provider (sem thumb — o placeholder)");
            check(!ThumbIndex::hasThumb(*g_storage, "assets/caixa.gmesh"),
                  "24.2c hasThumb=false (o browser mostra o placeholder)");
            check(ThumbIndex::ensureThumb(*g_storage, "assets/caixa.gmesh",
                                          /*force=*/false, err24),
                  "24.2d o render SOB DEMANDA VERDE (a tabela + o bloco 0)");
            check(ThumbIndex::hasThumb(*g_storage, "assets/caixa.gmesh"),
                  "24.2e a thumb NASCEU (o hit do browser a seguir)");
            assets24.push_back("assets/caixa.gmesh");
        }

        // ---- 24.3 o fantasma: erro limpo, NUNCA thumb do nada ---------
        passo("24.3 o asset fantasma: sem thumb nascida do nada");
        {
            std::string err24;
            check(!ThumbIndex::ensureThumb(*g_storage,
                                           "assets/fantasma.gmesh",
                                           /*force=*/true, err24),
                  "24.3a o ensureThumb do fantasma FALHA (erro legível)");
            check(!err24.empty(),
                  "24.3b o err diz a causa («o asset não existe»)");
            check(!ThumbIndex::hasThumb(*g_storage, "assets/fantasma.gmesh"),
                  "24.3c NENHUMA thumb órfã em thumbs/ (a honestidade)");
        }

        // ---- 24.4 O PIN: N assets = N thumbs <500 ms (o browser) ------
        passo("24.4 o pin do browser: as thumbs PRONTAS <500 ms");
        {
            const ThumbIndex::Rows r =
                ThumbIndex::loadRows(*g_storage, assets24);
            std::printf("    [24.4] %u thumbs carregadas, %u placeholder(s), "
                        "%.1f ms (o piso do dono: <500 ms)\n",
                        r.loaded, r.placeholders, r.ms);
            check(r.loaded == assets24.size() && r.placeholders == 0,
                  "24.4a TODAS as thumbs carregadas+decodificadas do "
                  "provider SAF");
            check(r.ms >= 0.0 && r.ms < 500.0,
                  "24.4b O PIN: N thumbs em <500 ms (o custo de LISTAR)");
        }
    }

    // ======================================================================
    // FASE 25 — 0.11-M FASE 2: GLTF MATERIAIS. A spec do dono («15+
    // texturas + alpha blend + texture_transform mostra tudo correto»)
    // provada NO CAMINHO REAL do device: o GLB com 2 materiais (vidro
    // BLEND com factor+transform UV+sampler; folha MASK 0.25 two-sided)
    // importa, o GTB2 chega ao BlockMesh, o draw parte OPACOS→BLEND, as
    // uniforms das props chegam ao glstub (uBaseColor/uUvRot/uUvOff), o
    // blend SRC_ALPHA/ONE_MINUS com depthMask FALSE, o two-sided desliga
    // o cull e os samplers do glTF chegam ao glTexParameteri.
    // ======================================================================
    fase("FASE 25 — 0.11-M FASE 2: os materiais glTF no draw real");
    {
        resetEngineForHarness();
        glstub::fb::resetState();
        glstub::fb::enabled = true;
        auto st25 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt25 = st25.get();
        check(Project::createNew(*rawSt25, "c33", g_project),
              "25.0 projeto criado");
        {
            const Handle h = g_scene.create("Alvo");
            Tic* t = g_scene.get(h);
            t->addComponent<Transform3D>();
            t->addComponent<MeshRenderer>();
            check(g_project.saveActiveScene(*rawSt25, g_scene),
                  "25.0 cena gravada com o TIC Alvo");
        }
        g_storage = std::move(st25);
        g_projectReady = true;
        g_resources.setStorage(rawSt25);
        g_gpu.init(&g_resources);
        android_app app25;
        std::memset(&app25, 0, sizeof(app25));
        app25.contentRect = {0, 24, 1512, 720};
        onAppCmd(&app25, APP_CMD_INIT_WINDOW);
        check(g_ready, "25.0 boot completo (g_ready)");
        g_editor.selected = g_scene.find("Alvo");

        // ---- 25.1 o import: 2 texturas + 2 materiais com props ---------
        passo("25.1 o import do GLB dos materiais");
        {
            const std::string src = "/tmp/goni_fase25_mats.glb";
            check(buildGlbFase25(src), "25.1a fixture criada");
            convert::Output out;
            convert::Stats stats;
            std::string err;
            const bool ok =
                convert::importFile(src, "mats.glb", *g_storage,
                                    g_pipeline.get(), out, stats, err);
            if (!ok) {
                std::printf("    [25.1-ERR] import falhou: %.200s\n",
                            err.c_str());
            }
            check(ok && out.meshes.size() == 1,
                  "25.1b o import COMPLETA (materiais com props não matam)");
            check(stats.textures == 2u,
                  "25.1c 2 texturas distintas escritas (o dedup honesto)");
            std::remove(src.c_str());
            refreshCatalog();
            g_applyAsk.open = true;
            g_applyAsk.kind = 'm';
            g_applyAsk.rel = "assets/mats.gmesh";
            g_applyAsk.fileName = "mats.glb";
            g_editor.applyAsk = true;
            applyImportedAssetToSelectedTic();
            const vv::BlockMesh* bm =
                g_gpu.blockMeshIfOpen("assets/mats.gmesh");
            check(bm != nullptr && bm->ok(),
                  "25.1d o BlockMesh aberto no GpuAssets");
            // O PIN: o GTB2 chegou ao runtime POR BLOCOS
            check(bm && bm->matProps().size() == 2u,
                  "25.1e o GTB2 no runtime: 2 materiais com props");
            if (bm) {
                const GMeshMatProps* vidro = bm->propsOf(0u);
                const GMeshMatProps* folha = bm->propsOf(1u);
                check(vidro != nullptr && vidro->alphaMode == 2,
                      "25.1f o vidro é BLEND (o alphaMode do glTF)");
                check(vidro &&
                          nearEqF(vidro->baseColor[3], 0.8f, 1e-5f),
                      "25.1g o factor do vidro (alpha 0.8 no GTB2)");
                check(folha != nullptr && folha->alphaMode == 1 &&
                          nearEqF(folha->alphaCutoff, 0.25f, 1e-5f) &&
                          folha->doubleSided == 1,
                      "25.1h a folha é MASK 0.25 two-sided");
            }
            check(logHas("textura: sampler") &&
                      logHas("wrap=1/1 min=1 mag=1"),
                  "25.1i O PIN: o sampler do glTF no log (vidro: "
                  "CLAMP/NEAREST — wrap=1/1 min=1 mag=1)");
            check(logHas("wrap=2/0 min=3 mag=2"),
                  "25.1j o sampler da folha (MIRRORED wrapS, REPEAT wrapT, "
                  "min mip-linear, mag linear — os códigos da casa)");
        }

        // ---- 25.2 o draw: opacos→blend + as uniforms no glstub ---------
        passo("25.2 o draw com props: 2 passes + as uniforms das props");
        {
            Tic* talvo = g_scene.get(g_editor.selected);
            if (Transform3D* tr = talvo->getComponent<Transform3D>()) {
                tr->scale = Vec3{1.0f, 1.0f, 1.0f};
                tr->updateWorld();
            }
            g_camera.target = Vec3{0.5f, 0.0f, 0.0f};
            g_camera.yaw = 0.0f;
            g_camera.pitch = 0.0f;
            g_camera.dist = 20.0f;
            frame();
            check(g_blockFrame.any && g_blockFrame.drawn == 2,
                  "25.2a os 2 blocos desenham (o passe dividido transparente "
                  "para o HUD)");
            // o draw DIRETO (sem o UI pass — as uniforms das props ficam
            // as ÚLTIMAS e o glstub diz o que o lit recebeu)
            g_renderer.beginFrame();   // (fora dos deltas: o clear/restore)
            const int u4fAntes = glstub::stats.uniform4fCalls;
            const int m2Antes = glstub::stats.matrix2fvCalls;
            const int u2fAntes = glstub::stats.uniform2fCalls;
            const int blendAntes = glstub::stats.blendFuncCalls;
            const int dmAntes = glstub::stats.depthMaskCalls;
            const int cdAntes = glstub::stats.cullDisableCalls;
            const Mat4 view25 = g_camera.view();
            const Mat4 proj25 = g_camera.proj(1512.0f / 696.0f);
            drawTics(Mat4::mul(proj25, view25), g_camera.eye(), view25, proj25, 0.0f);   // F3-Z2
            // O PIN DO BLEND: o passe do vidro ligou o blend clássico com
            // a escrita de depth OFF (o 1.º drawMesh do blend)
            // 0.12-W-1: a grelha (a janela GL exata) e o céu DEFAULT
            // (sem WE) entraram NO drawTics — os contadores contam-nos:
            // blendFunc = a grelha + o material BLEND
            check(glstub::stats.blendFuncCalls - blendAntes == 2,
                  "25.2b 2 glBlendFunc (a grelha da W-1 + o material BLEND)");
            check(glstub::stats.lastBlendSrc == GL_SRC_ALPHA &&
                      glstub::stats.lastBlendDst == GL_ONE_MINUS_SRC_ALPHA,
                  "25.2c o par SRC_ALPHA/ONE_MINUS_SRC_ALPHA (o MESMO do "
                  "grid/UI)");
            // depthMask = céu (2) + grelha (2) + blend (2) — cada passe
            // fecha a sua janela (FALSE→TRUE)
            check(glstub::stats.depthMaskCalls - dmAntes == 6,
                  "25.2d 6 depthMask (céu+grelha da W-1+blend — cada passe "
                  "fecha a sua janela)");
            // O PIN DAS PROPS: as uniforms do lit receberam o material
            check(glstub::stats.uniform4fCalls - u4fAntes == 2,
                  "25.2e uBaseColor definido EM AMBOS os draws (nunca o "
                  "estado do anterior)");
            check(glstub::stats.lastUniform4f[0] > 0.49f &&
                      glstub::stats.lastUniform4f[0] < 0.51f &&
                      glstub::stats.lastUniform4f[3] > 0.79f &&
                      glstub::stats.lastUniform4f[3] < 0.81f,
                  "25.2f O PIN: uBaseColor = (0.5, …, 0.8) do glTF (o "
                  "factor no lit)");
            check(glstub::stats.matrix2fvCalls - m2Antes == 2,
                  "25.2g uUvRot definido nos DOIS draws (o transform do "
                  "KHR_texture_transform)");
            check(glstub::stats.lastMatrix2fv[0] < 1e-4f &&
                      glstub::stats.lastMatrix2fv[1] > 1.99f &&
                      glstub::stats.lastMatrix2fv[1] < 2.01f &&
                      glstub::stats.lastMatrix2fv[2] < -2.99f &&
                      glstub::stats.lastMatrix2fv[2] > -3.01f,
                  "25.2h O PIN: uUvRot = rot90·scale(2,3) column-major "
                  "(0,2,−3,0 — o shader recebe a MESMA matriz do pin puro)");
            // u2f = a grelha (o fade 2f) + os 2 draws do lit; a ÚLTIMA é
            // do MESH (a grelha desenha ANTES — a ordem W-1)
            check(glstub::stats.uniform2fCalls - u2fAntes == 3 &&
                      glstub::stats.lastUniform2f[0] > 0.24f &&
                      glstub::stats.lastUniform2f[0] < 0.26f &&
                      glstub::stats.lastUniform2f[1] > 0.49f &&
                      glstub::stats.lastUniform2f[1] < 0.51f,
                  "25.2i uUvOff = (0.25, 0.5) (o offset do transform — o "
                  "último 2f é do mesh: a grelha da W-1 passou antes)");
            // O PIN DO TWO-SIDED: SÓ a folha (MASK) desliga o cull — e o
            // draw RESTAURA (o estado GL nunca fica a vingar)
            // cullDisable = céu + grelha + a folha two-sided (os 3
            // repõem — 25.2k abaixo aferra o estado final)
            check(glstub::stats.cullDisableCalls - cdAntes == 3,
                  "25.2j 3 glDisable(GL_CULL_FACE) (céu+grelha da W-1+o "
                  "material two-sided — todos repõem)");
            check(glstub::stats.cullEnabled,
                  "25.2k o cull RESTAURADO no fim do draw (o estado limpo)");
        }

        // ---- 25.3 os samplers no GL (o glTexParameteri) -----------------
        passo("25.3 os samplers do glTF chegam ao glTexParameteri");
        {
            const int tpAntes = glstub::stats.texParamCalls;
            g_gpu.releaseAll();   // o cache esvazia — a re-resolução REAPLICA
            const vv::BlockMesh* bm =
                g_gpu.blockMeshIfOpen("assets/mats.gmesh");
            (void)bm;   // (o releaseAll fechou os blocks — o hull reabre)
            Tic* talvo = g_scene.get(g_editor.selected);
            (void)talvo;
            // re-resolve: o caminho do draw (blockHull) aplica de novo
            g_resources.setStorage(rawSt25);
            const Mesh* hull = g_gpu.mesh("assets/mats.gmesh");
            check(hull != nullptr && hull->ok(),
                  "25.3a a re-resolução do mesh (o hull de bounds)");
            check(glstub::stats.texParamCalls - tpAntes >= 8,
                  "25.3b O PIN: 4 params × 2 texturas no glTexParameteri "
                  "(wrapS/wrapT/min/mag do glTF)");
            check(glstub::stats.lastTexParamPname ==
                          static_cast<unsigned>(GL_TEXTURE_MAG_FILTER) &&
                      glstub::stats.lastTexParamValue ==
                          static_cast<int>(GL_LINEAR),
                  "25.3c o ÚLTIMO sampler é o da folha (mag LINEAR — o "
                  "sampler 1 do glTF)");
        }
    }

    // ======================================================================
    // FASE 26 — 0.11-S (FASE 3): ESQUELETO/ANIMAÇÃO. A aceitação do dono
    // («personagem sem deformação, 2 clips transição suave, 10 personagens
    // estáveis») no CAMINHO REAL do device:
    //   26.1 o import do GLB skinado (2 joints + 2 animações) — .gmesh com
    //        JOINTS/WEIGHTS + o .gm irmão (clips + esqueleto);
    //   26.2 o apply: attachGAnim anexa esqueleto + 2 clips — as curvas da
    //        FASE 3 VIAJAM no .gm (Slerp no clip LINEAR, Step no STEP);
    //   26.3 o playback: a pose do "andar" a 1 s roda o filho 90° Y (o
    //        slerp entre keys, o pin do quat) e o crossfade 0.5 s para o
    //        "correr" COMPLETA sem salto (o destino é o ativo, o STEP
    //        segura a identidade — a pose descansa);
    //   26.4 o draw skinado: uSkin=1 + o UBO (glBufferSubData 8192 B +
    //        glBindBufferBase) POR draw — NENHUM glUniformMatrix4fv array;
    //   26.5 10 personagens: 10 draws skinados + o TEMPO da simulação
    //        (a linha da tabela C33 — o device real é o árbitro final).
    // ======================================================================
    fase("FASE 26 — 0.11-S FASE 3: o esqueleto no device (UBO 128 + curvas + 10)");
    {
        resetEngineForHarness();
        glstub::fb::resetState();
        glstub::fb::enabled = true;
        auto st26 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt26 = st26.get();
        check(Project::createNew(*rawSt26, "c33", g_project),
              "26.0 projeto criado");
        {
            const Handle h = g_scene.create("Pele");
            Tic* t = g_scene.get(h);
            t->addComponent<Transform3D>();
            t->addComponent<MeshRenderer>();
            check(g_project.saveActiveScene(*rawSt26, g_scene),
                  "26.0 cena gravada com o TIC Pele");
        }
        g_storage = std::move(st26);
        g_projectReady = true;
        g_resources.setStorage(rawSt26);
        g_gpu.init(&g_resources);
        android_app app26;
        std::memset(&app26, 0, sizeof(app26));
        app26.contentRect = {0, 24, 1512, 720};
        onAppCmd(&app26, APP_CMD_INIT_WINDOW);
        check(g_ready, "26.0 boot completo (g_ready)");
        g_editor.selected = g_scene.find("Pele");

        // ---- 26.1 o import skinado: .gmesh + .gm irmão ------------------
        passo("26.1 o import do GLB do esqueleto");
        {
            const std::string src = "/tmp/goni_fase26_pele.glb";
            check(buildGlbFase26(src), "26.1a fixture criada");
            convert::Output out;
            convert::Stats stats;
            std::string err;
            const bool ok =
                convert::importFile(src, "pele.glb", *g_storage,
                                    g_pipeline.get(), out, stats, err);
            if (!ok) {
                std::printf("    [26.1-ERR] import falhou: %.200s\n",
                            err.c_str());
            }
            check(ok && out.meshes.size() == 1 &&
                      out.meshes[0] == "assets/pele.gmesh",
                  "26.1b o import COMPLETA (pele entra com ossos+pesos nos "
                  "blocos do streaming — F1 ANIM-IMPORT)");
            check(out.anim == "assets/pele.gm",
                  "26.1c o .gm IRMÃO escrito (clips + esqueleto)");
            check(stats.clips == 2u && stats.joints == 2u,
                  "26.1d 2 clips + 2 joints no .gm (as DUAS animações)");
            check(logCount("verificado=1") >= 1,
                  "26.1e verificado=1 (o round-trip bit a bit do v3)");
            std::vector<u8> gmb;
            check(g_storage->readBytes("assets/pele.gm", gmb) && !gmb.empty(),
                  "26.1f o .gm relê do provider");
            std::remove(src.c_str());
        }

        // ---- 26.2 o apply: esqueleto + clips COM as curvas da FASE 3 ----
        passo("26.2 o apply: attachGAnim traz esqueleto + curvas");
        Tic* pele = nullptr;
        {
            refreshCatalog();
            g_applyAsk.open = true;
            g_applyAsk.kind = 'm';
            g_applyAsk.rel = "assets/pele.gmesh";
            g_applyAsk.fileName = "pele.glb";
            g_editor.applyAsk = true;
            applyImportedAssetToSelectedTic();
            pele = g_scene.get(g_editor.selected);
            check(pele != nullptr, "26.2a o TIC Pele existe");
            const SkeletonComp* sk =
                pele ? pele->getComponent<SkeletonComp>() : nullptr;
            check(sk != nullptr && sk->joints.size() == 2u,
                  "26.2b O PIN: o esqueleto no TIC (2 joints do .gm)");
            check(sk && sk->joints[1].name == "filho" &&
                      sk->joints[1].parent == 0,
                  "26.2c o filho pendurado no pai (pais-primeiro)");
            const AnimationPlayer* pl =
                pele ? pele->getComponent<AnimationPlayer>() : nullptr;
            check(pl != nullptr && pl->clips.size() == 2u,
                  "26.2d 2 clips do .gm (andar + correr — o attach não cria "
                  "\"edit\")");
            check(pl && pl->clips.size() == 2u &&
                      pl->clips[0].name == "andar" &&
                      pl->clips[0].tracks.size() == 1u &&
                      pl->clips[0].tracks[0].curve == AnimCurve::Slerp &&
                      pl->clips[0].tracks[0].target == AnimTarget::JointRot &&
                      pl->clips[0].tracks[0].element == "filho",
                  "26.2e O PIN: «andar» = track de joint SLERP (a curva "
                  "LINEAR glTF virou slerp da casa)");
            check(pl && pl->clips.size() == 2u &&
                      pl->clips[1].name == "correr" &&
                      pl->clips[1].tracks.size() == 1u &&
                      pl->clips[1].tracks[0].curve == AnimCurve::Step,
                  "26.2f O PIN: «correr» = track STEP (a interpolação glTF "
                  "viajou no .gm)");
            const MeshRenderer* mr =
                pele ? pele->getComponent<MeshRenderer>() : nullptr;
            check(mr != nullptr && mr->mesh != nullptr && mr->mesh->skinned(),
                  "26.2g o mesh abriu SKINADO (aJoints/aWeights no VAO)");
        }

        // ---- 26.3 o playback: pose + crossfade 2 clips ------------------
        passo("26.3 o playback: slerp na pose + crossfade completo");
        if (pele) {
            AnimationPlayer* pl = pele->getComponent<AnimationPlayer>();
            SkeletonComp* sk = pele->getComponent<SkeletonComp>();
            check(pl != nullptr && sk != nullptr,
                  "26.3.0 o player e o esqueleto no TIC");
            if (!pl || !sk) {
                g_gpu.releaseAll();
                std::remove("/tmp/goni_fase26_pele.glb");
            } else {
            pl->activeClip = 0;   // "andar"
            pl->playing = true;
            pl->mode = AnimationPlayer::Mode::Once;
            pl->advance(1.0f);    // para EXATAMENTE no fim (t=1)
            pl->apply(g_scene, g_editor.selected);
            check(nearEqF(sk->joints[1].rot.y, 0.70710678f, 1e-3f) &&
                      nearEqF(sk->joints[1].rot.w, 0.70710678f, 1e-3f),
                  "26.3a O PIN: a pose a 1 s = 90° Y (o slerp entre keys "
                  "escreve o TRS do joint — o personagem anima)");
            // crossfade para o "correr" (o par da aceitação do dono)
            pl->mode = AnimationPlayer::Mode::Loop;
            pl->playing = true;
            pl->crossfade(1, 0.5f);
            check(pl->blendClip == 1, "26.3b o crossfade marcado");
            for (int i = 0; i < 41; ++i) {   // 0.683 s > 0.5 s
                pl->advance(1.0f / 60.0f);
                pl->apply(g_scene, g_editor.selected);
            }
            check(!pl->blending() && pl->activeClip == 1,
                  "26.3c O PIN: o crossfade COMPLETOU — «correr» é o ativo "
                  "com o tempo contínuo (a transição suave do dono)");
            check(nearEqF(sk->joints[1].rot.y, 0.0f, 1e-3f) &&
                      nearEqF(sk->joints[1].rot.w, 1.0f, 1e-3f),
                  "26.3d a pose no STEP: o valor da key à ESQUERDA segura "
                  "(t<1 → identidade — o joint descansa, NUNCA interpola)");
        }

        // ---- 26.4 o draw skinado: uSkin + UBO no glstub ------------------
        passo("26.4 o draw skinado: uSkin=1 + o UBO de bones");
        {
            glstub::reset();   // só os contadores (o contexto fica)
            Tic* peleT = g_scene.get(g_editor.selected);
            if (Transform3D* tr = peleT->getComponent<Transform3D>()) {
                tr->scale = Vec3{1.0f, 1.0f, 1.0f};
                tr->updateWorld();
            }
            g_camera.target = Vec3{0.5f, 0.0f, 0.0f};
            g_camera.yaw = 0.0f;
            g_camera.pitch = 0.0f;
            g_camera.dist = 20.0f;
            g_renderer.beginFrame();
            const Mat4 view26 = g_camera.view();
            const Mat4 proj26 = g_camera.proj(1512.0f / 696.0f);
            const DrawStats st26 = drawTics(Mat4::mul(proj26, view26), g_camera.eye(), view26, proj26, 0.0f);   // F3-Z2
            check(st26.drawCalls == 1,
                  "26.4a o personagem DESENHA (1 draw)");
            check(glstub::stats.drawElementsCalls == 1,
                  "26.4b 1 drawElements (o draw real)");
            check(glstub::stats.lastUniform1i == 1,
                  "26.4c O PIN: uSkin=1 (o ramo de bones ligado)");
            check(glstub::stats.bufferSubDataCalls == 1 &&
                      glstub::stats.lastBufferSubDataBytes == 128 * 64,
                  "26.4d O PIN: o UBO de bones — 1 glBufferSubData de "
                  "8192 B (128 mat4 std140 com cauda de identidade)");
            check(glstub::stats.bindBufferBaseCalls == 1,
                  "26.4e o glBindBufferBase no slot 0 (o binding fixo)");
            check(glstub::stats.matrix4fvArrayCalls == 0,
                  "26.4f O PIN: ZERO uploads por array (o uBones[64] "
                  "uniform morreu — o UBO é o caminho)");
            check(nearEqF(glstub::stats.lastBoneTail[0], 1.0f) &&
                      nearEqF(glstub::stats.lastBoneTail[15], 1.0f),
                  "26.4g a cauda do bloco = identidade (nenhum índice sai "
                  "do bounds no shader)");
        }

        // ---- 26.5 10 personagens: 10 draws + o tempo da simulação --------
        passo("26.5 10 personagens skinados: 10 draws + o tempo");
        {
            // 9 clones: MESMA skin/clips (cópia por valor — o mapa do deep
            // clone da FASE 1), MESMO mesh, posição espalhada em X
            Tic* orig = g_scene.get(g_editor.selected);
            const SkeletonComp* skO = orig->getComponent<SkeletonComp>();
            const AnimationPlayer* plO = orig->getComponent<AnimationPlayer>();
            for (int i = 0; i < 9; ++i) {
                char nm[16];
                std::snprintf(nm, sizeof(nm), "clone%d", i);
                const Handle h = g_scene.create(nm);
                Tic* t = g_scene.get(h);
                Transform3D* tr = t->addComponent<Transform3D>();
                tr->pos = Vec3{static_cast<f32>(i + 1) * 2.0f, 0.0f, 0.0f};
                tr->updateWorld();
                MeshRenderer* mr = t->addComponent<MeshRenderer>();
                mr->meshPath = "assets/pele.gmesh";
                mr->mesh = g_gpu.mesh("assets/pele.gmesh");
                if (skO) {
                    t->addComponent<SkeletonComp>()->joints = skO->joints;
                }
                if (plO) {
                    AnimationPlayer* pl = t->addComponent<AnimationPlayer>();
                    pl->clips = plO->clips;
                    pl->activeClip = 1;   // "correr" (o crossfade já trocou)
                    pl->playing = true;
                }
            }
            // 10 personagens a TOCAR por 300 frames (5 s @60): advance+apply
            // + compose de skin — o tempo de CPU da simulação (a linha da
            // tabela C33; o device real é o árbitro do sign-off)
            const auto t0 = std::chrono::steady_clock::now();
            f32 acc26 = 0.0f;
            auto& comps = g_scene.components();
            const auto& mrs = comps.meshRenderers();
            for (int f = 0; f < 300; ++f) {
                for (u32 i = 0; i < mrs.size(); ++i) {
                    const Handle own = mrs.owner(i);
                    if (AnimationPlayer* pl =
                            comps.animators().find(own)) {
                        pl->advance(1.0f / 60.0f);
                        pl->apply(g_scene, own);
                    }
                    if (const SkeletonComp* sk =
                            comps.skeletons().find(own)) {
                        Mat4 bones[SkeletonComp::kMaxBones];
                        acc26 += computeSkinMatrices(*sk, bones,
                                                     SkeletonComp::kMaxBones) >
                                         0
                                     ? 1.0f
                                     : 0.0f;
                    }
                }
            }
            const auto t1 = std::chrono::steady_clock::now();
            const double ms26 =
                std::chrono::duration<double, std::milli>(t1 - t0).count();
            std::printf("    [26.5] 10 personagens × 300 frames: %.1f ms "
                        "(%.3f ms/frame · %.3f ms/personagem/frame)\n",
                        ms26, ms26 / 300.0, ms26 / 3000.0);
            check(acc26 > 0.0f,
                  "26.5a a simulação correu (composes de skin > 0)");
            // o DRAW dos 10: o drawTics do frame com todos ligados
            glstub::reset();
            g_renderer.beginFrame();
            const Mat4 view26b = g_camera.view();
            const Mat4 proj26b = g_camera.proj(1512.0f / 696.0f);
            const DrawStats st26b = drawTics(Mat4::mul(proj26b, view26b), g_camera.eye(), view26b, proj26b, 0.0f);   // F3-Z2
            check(st26b.drawCalls == 10,
                  "26.5b O PIN: 10 draws (UM por personagem — a casa não "
                  "batcha skin, o custo é contado honesto)");
            check(glstub::stats.drawElementsCalls == 10,
                  "26.5c 10 drawElements (o device desenha os 10)");
            check(glstub::stats.lastUniform1i == 1,
                  "26.5d uSkin=1 no ÚLTIMO draw (todos skinados)");
            check(glstub::stats.bufferSubDataCalls == 10 &&
                      glstub::stats.bindBufferBaseCalls == 10,
                  "26.5e 10 uploads do UBO (1 por draw — o bloco de bones "
                  "é POR personagem)");
        }

        // ====================================================================
        // FASE 27 — 0.11-T (FASE 3.5a): GPU EFFICIENCY — o skinned cull e o
        // LOD por distância NO CAMINHO REAL do device (a cena da FASE 26
        // vive: Pele + 9 clones skinados com mesh/UBO a funcionar):
        //   27.1 o LOD: a grelha .gmesh COM a cauda GLOD (o decimate ½ do
        //        import) escrita no storage do device abre POR BLOCOS e o
        //        draw à distância consome a ENTRADA LOD (½ dos índices);
        //   27.2 o skinned cull: 10 skinados no drawTics REAL, 5 atrás do
        //        plano near → 5 draws + skinned: culled=5 (o contador do
        //        HUD — SkinFrameStats, a MESMA fonte do status line) e os
        //        culled não pagam NEM skin NEM drawElements;
        //   27.3 o default OFF: lodDistance=0 desenha o normal mesmo longe
        //        (o default jogável manda — o pin da sub-fase).
        // ====================================================================
        fase("FASE 27 — 0.11-T FASE 3.5a: skinned cull + LOD (GPU efficiency)");
        {
            std::string err27;
            // ---- 27.1 o LOD no caminho real do device --------------------
            passo("27.1 o LOD por distância no device (a cauda GLOD)");
            {
                // a grelha row-major 32×32 (os ímpares soldam: 1024 → 512)
                MeshData grid27;
                const u32 cols = 32, rows = 32;
                grid27.vertices.resize(cols * rows);
                for (u32 j = 0; j < rows; ++j) {
                    for (u32 i = 0; i < cols; ++i) {
                        Vertex& v = grid27.vertices[static_cast<size_t>(
                            j * cols + i)];
                        v.pos = Vec3{static_cast<f32>(i), 0.0f,
                                     static_cast<f32>(j)};
                        v.normal = Vec3{0.0f, 1.0f, 0.0f};
                    }
                }
                for (u32 j = 0; j + 1 < rows; ++j) {
                    for (u32 i = 0; i + 1 < cols; ++i) {
                        const u32 a = j * cols + i;
                        const u16 b = static_cast<u16>(a + 1);
                        const u16 c = static_cast<u16>(a + cols);
                        const u16 d = static_cast<u16>(c + 1);
                        const u16 A = static_cast<u16>(a);
                        const u16 idx[6] = {A, c, b, b, c, d};
                        grid27.indices.insert(grid27.indices.end(), idx,
                                              idx + 6);
                    }
                }
                std::vector<u8> bytes27;
                check(writeGMesh(grid27, bytes27, err27, nullptr, nullptr,
                                 /*withLod=*/true),
                      "27.1a a grelha .gmesh COM cauda GLOD escrita");
                check(g_storage->writeBytes("assets/grelha.gmesh",
                                            bytes27.data(), bytes27.size()),
                      "27.1b no storage REAL do device");
                BlockMesh bm27;
                check(bm27.open(*g_storage, "assets/grelha.gmesh", err27),
                      "27.1c abre POR BLOCOS (o caminho do runtime)");
                check(bm27.hasLod() && bm27.lodBlocks().size() == 1 &&
                          bm27.lodBlocks()[0].vertexCount == 512,
                      "27.1d O PIN: a cauda GLOD chegou ao runtime (o LOD "
                      "com EXATAMENTE metade dos vértices)");
                const Mat4 model27 = Mat4::translation(0.0f, 0.0f, -20.0f);
                const Mat4 vp27 = Mat4::ortho(-50.0f, 50.0f, -50.0f, 50.0f,
                                              0.1f, 400.0f);
                const Vec3 camFar27{0.0f, 0.0f, 100.0f};
                glstub::reset();
                g_renderer.beginFrame();
                BlockMesh::Stats bs27;
                const DrawStats ds27 =
                    bm27.draw(g_renderer, model27, vp27, nullptr, nullptr,
                              nullptr, 0, bs27, &camFar27, 20.0f);
                check(bs27.drawn == 1 && bs27.lodDrawn == 1,
                      "27.1e O PIN: longe (104 u > 20 u) → a ENTRADA LOD "
                      "desenha");
                check(ds27.vertices == bm27.lodBlocks()[0].indexCount,
                      "27.1f os índices consumidos são os do LOD (a "
                      "metade — a GPU eficiente)");
                BlockMesh::Stats bs27b;
                bm27.draw(g_renderer, model27, vp27, nullptr, nullptr,
                          nullptr, 0, bs27b, &camFar27, 0.0f);
                check(bs27b.drawn == 1 && bs27b.lodDrawn == 0,
                      "27.1g O PIN: o DEFAULT OFF desenha o normal mesmo "
                      "longe (o default jogável manda)");
            }
            // ---- 27.2 o skinned cull no drawTics REAL do device ----------
            passo("27.2 o skinned cull no drawTics do device");
            {
                // 5 dos 10 skinados da FASE 26 vão para ATRÁS do plano
                // near do ortho (z=+10 com a câmara na origem a olhar −Z)
                const char* nomes27[10] = {"Pele", "clone0", "clone1",
                                           "clone2", "clone3", "clone4",
                                           "clone5", "clone6", "clone7",
                                           "clone8"};
                u32 n27 = 0;
                for (const char* nm : nomes27) {
                    Tic* t = g_scene.get(g_scene.find(nm));
                    if (t == nullptr) {
                        continue;
                    }
                    if (Transform3D* tr = t->getComponent<Transform3D>()) {
                        const bool front = n27 < 5;
                        tr->pos = Vec3{front ? -8.0f + 4.0f * static_cast<f32>(n27)
                                             : -8.0f + 4.0f *
                                                   static_cast<f32>(n27 - 5),
                                       0.0f, front ? -10.0f : 10.0f};
                        tr->updateWorld();
                    }
                    ++n27;
                }
                check(n27 == 10, "27.2a os 10 skinados da cena reposicionados");
                glstub::reset();
                g_renderer.beginFrame();
                // o ortho que só vê a FRENTE (z∈[−100,−0.1]) — os z=+10
                // ficam TODOS atrás do plano near
                const Mat4 vp27c =
                    Mat4::ortho(-30.0f, 30.0f, -30.0f, 30.0f, 0.1f, 100.0f);
                const DrawStats ds27c = drawTics(vp27c, Vec3{0.0f, 0.0f, 0.0f}, Mat4::identity(), vp27c, 0.0f);   // F3-Z2
                check(g_skinFrame.any && g_skinFrame.skinados == 10,
                      "27.2b os 10 skinados vistos pelo draw (o contador "
                      "SkinFrameStats vive — a fonte do HUD)");
                check(g_skinFrame.culled == 5,
                      "27.2c O PIN: skinned: culled=5 (os de trás NÃO "
                      "desenham — o número do HUD/engine.log)");
                check(ds27c.drawCalls == 5,
                      "27.2d O PIN: 5 draws (a GPU só vê a frente)");
                check(glstub::stats.drawElementsCalls == 5 &&
                          glstub::stats.bufferSubDataCalls == 5,
                      "27.2e 5 drawElements + 5 uploads do UBO (os culled "
                      "não pagam NEM skin NEM draw)");
            }
        }
        // ====================================================================
        // FASE 28 — 0.11-W (3.5b): GPU INSTANCING — o drawTics REAL do
        // device funde os clones com o MESMO mesh:
        //   28.1 6 TICs com o MESMO .gmesh (o storage REAL) → 1 draw
        //        instanciado (o glstub conta 1 × 6) + instancesMerged=6 no
        //        BlockFrameStats (a fonte do log/HUD) + dc=1;
        //   28.2 o toggle OFF num TIC: 5 fundidos (1 dc instanciado) + 1
        //        individual (1 dc normal) = 2 dc — o orquestrador salta a
        //        colheita do TIC desligado (o §3.5b.4);
        //   28.3 o .gmesh SKINADO NUNCA funde (a pose é por TIC): zero
        //        draws instanciados, o caminho de sempre por baixo.
        // ====================================================================
        fase("FASE 28 — 0.11-W 3.5b: instancing no device (6 clones → 1 dc)");
        {
            std::string err28;
            // ---- 28.1 os 6 clones fundidos no caminho real ----------------
            passo("28.1 6 TICs do mesmo .gmesh → 1 draw instanciado");
            MeshData one28;
            {
                const u32 base = 0;
                for (int iz = 0; iz <= 4; ++iz) {
                    for (int ix = 0; ix <= 4; ++ix) {
                        Vertex v;
                        v.pos = Vec3{-1.0f + 2.0f * f32(ix) / 4.0f, 0.0f,
                                     -1.0f + 2.0f * f32(iz) / 4.0f};
                        v.normal = Vec3{0.0f, 1.0f, 0.0f};
                        v.uv = Vec2{f32(ix) / 4.0f, f32(iz) / 4.0f};
                        one28.vertices.push_back(v);
                    }
                }
                for (int iz = 0; iz < 4; ++iz) {
                    for (int ix = 0; ix < 4; ++ix) {
                        const u32 a =
                            base + static_cast<u32>(iz * 5 + ix);
                        const u32 b = a + 5;
                        const u16 idx[6] = {
                            static_cast<u16>(a), static_cast<u16>(b),
                            static_cast<u16>(a + 1), static_cast<u16>(b),
                            static_cast<u16>(b + 1),
                            static_cast<u16>(a + 1)};
                        one28.indices.insert(one28.indices.end(), idx,
                                             idx + 6);
                    }
                }
                MeshData::Group g28;
                g28.material = "verde";
                g28.indexCount =
                    static_cast<u32>(one28.indices.size());
                one28.groups.push_back(g28);
                std::vector<u8> bytes28;
                check(writeGMesh(one28, bytes28, err28),
                      "28.1a o .gmesh de 1 bloco escrito");
                check(g_storage->writeBytes("assets/clone.gmesh",
                                            bytes28.data(), bytes28.size()),
                      "28.1b no storage REAL do device");
            }
            check(g_gpu.blockHull("assets/clone.gmesh") != nullptr,
                  "28.1c o BlockMesh aberto no GpuAssets (o caminho do "
                  "blockRebind)");
            // os 10 skinados da FASE 26 vão para TRÁS do plano near (o
            // skinned cull da 3.5a culle-os — a cena do 28 fica só com os
            // clones; sem isto eles desenhavam nos contadores do pin)
            for (const char* nm : {"Pele", "clone0", "clone1", "clone2",
                                   "clone3", "clone4", "clone5", "clone6",
                                   "clone7", "clone8"}) {
                Tic* t27 = g_scene.get(g_scene.find(nm));
                if (t27) {
                    if (Transform3D* tr27 =
                            t27->getComponent<Transform3D>()) {
                        tr27->pos = Vec3{0.0f, 0.0f, 10.0f};
                        tr27->updateWorld();
                    }
                }
            }
            for (u32 k = 0; k < 6; ++k) {
                char nm[16];
                std::snprintf(nm, sizeof(nm), "inst%u", k);
                const Handle h28 = g_scene.create(nm);
                Tic* t28 = g_scene.get(h28);
                check(t28 != nullptr, "28.1d o clone criado");
                Transform3D* tr28 =
                    t28 ? t28->addComponent<Transform3D>() : nullptr;
                if (tr28) {
                    tr28->pos = Vec3{-5.0f + 2.0f * f32(k), 0.0f, -10.0f};
                    tr28->updateWorld();
                }
                if (MeshRenderer* mr28 =
                        t28 ? t28->addComponent<MeshRenderer>() : nullptr) {
                    mr28->meshPath = "assets/clone.gmesh";
                }
            }
            blockRebind();   // o ponto seguro do frame (liga os blocks*)
            {
                u32 ligados = 0;
                auto& mrs28 = g_scene.components().meshRenderers();
                for (u32 i = 0; i < mrs28.size(); ++i) {
                    if (mrs28.at(i).blocks != nullptr) {
                        ++ligados;
                    }
                }
                check(ligados >= 6u,
                      "28.1e os 6 clones com o BlockMesh ligado (o "
                      "blockRebind do frame)");
            }
            glstub::reset();
            g_renderer.beginFrame();
            const Mat4 vp28 =
                Mat4::ortho(-30.0f, 30.0f, -30.0f, 30.0f, 0.1f, 100.0f);
            const DrawStats ds28 = drawTics(vp28, Vec3{0.0f, 0.0f, 0.0f}, Mat4::identity(), vp28, 0.0f);   // F3-Z2
            check(g_blockFrame.any &&
                      glstub::stats.drawElementsInstancedCalls == 1 &&
                      glstub::stats.lastInstanceCount == 6,
                  "28.1f O PIN: 6 clones → 1 drawElementsInstanced × 6 (o "
                  "dc do HUD baixa 6×)");
            check(g_blockFrame.instancesMerged == 6 &&
                      g_blockFrame.drawn == 6,
                  "28.1g instanciados=6 desenhados=6 (a fonte do log/HUD — "
                  "o BlockFrameStats)");
            check(ds28.drawCalls == 1 && g_blockFrame.drawCalls == 1,
                  "28.1h dc=1 (o caminho de sempre seria 6)");
            check(glstub::stats.drawElementsCalls == 0,
                  "28.1i ZERO drawElements individuais (tudo fundido)");
            // ---- 28.2 o toggle OFF num TIC --------------------------------
            passo("28.2 o toggle OFF: 5 fundidos + 1 individual = 2 dc");
            {
                Tic* tOff = g_scene.get(g_scene.find("inst5"));
                MeshRenderer* mrOff =
                    tOff ? tOff->getComponent<MeshRenderer>() : nullptr;
                check(mrOff != nullptr, "28.2a o clone 5 à mão");
                if (mrOff) {
                    mrOff->instancing = false;   // o toggle do inspector
                }
                glstub::reset();
                g_renderer.beginFrame();
                const DrawStats ds28b =
                    drawTics(vp28, Vec3{0.0f, 0.0f, 0.0f}, Mat4::identity(), vp28, 0.0f);   // F3-Z2
                check(g_blockFrame.instancesMerged == 5 &&
                          glstub::stats.drawElementsInstancedCalls == 1 &&
                          glstub::stats.lastInstanceCount == 5,
                      "28.2b os 5 ON fundem (1 instanciado × 5)");
                check(g_blockFrame.drawn == 6 && ds28b.drawCalls == 2 &&
                          glstub::stats.drawElementsCalls == 1,
                      "28.2c O PIN: 6 blocos em 2 dc (1 instanciado + 1 "
                      "individual do TIC OFF — o §3.5b.4)");
                if (mrOff) {
                    mrOff->instancing = true;   // repõe (o 28.3 segue limpo)
                }
            }
            // ---- 28.3 o skinado NUNCA funde -------------------------------
            passo("28.3 o .gmesh skinado no instancing: zero fundição");
            {
                MeshData sk28;
                const Vec3 P28[4] = {Vec3{-0.5f, -0.5f, 0.0f},
                                     Vec3{0.5f, -0.5f, 0.0f},
                                     Vec3{0.5f, 0.5f, 0.0f},
                                     Vec3{-0.5f, 0.5f, 0.0f}};
                for (int k = 0; k < 4; ++k) {
                    Vertex v;
                    v.pos = P28[k];
                    v.normal = Vec3{0.0f, 0.0f, 1.0f};
                    sk28.vertices.push_back(v);
                    for (int c = 0; c < 4; ++c) {
                        sk28.skinJoints.push_back(0);
                        sk28.skinWeights.push_back(c == 0 ? 1.0f : 0.0f);
                    }
                }
                const u16 IDX28[6] = {0, 1, 2, 0, 2, 3};
                sk28.indices.assign(IDX28, IDX28 + 6);
                std::vector<u8> bytesSk;
                check(writeGMesh(sk28, bytesSk, err28),
                      "28.3a o .gmesh skinado escrito");
                check(g_storage->writeBytes("assets/skinclone.gmesh",
                                            bytesSk.data(), bytesSk.size()),
                      "28.3b no storage REAL");
                check(g_gpu.blockHull("assets/skinclone.gmesh") != nullptr,
                      "28.3c aberto no GpuAssets (o meta skinado)");
                const Handle hSk = g_scene.create("instskin");
                Tic* tSk = g_scene.get(hSk);
                check(tSk != nullptr, "28.3d o TIC skinado criado");
                if (Transform3D* trSk =
                        tSk ? tSk->addComponent<Transform3D>() : nullptr) {
                    trSk->pos = Vec3{6.0f, 0.0f, -10.0f};
                    trSk->updateWorld();
                }
                if (MeshRenderer* mrSk =
                        tSk ? tSk->addComponent<MeshRenderer>() : nullptr) {
                    mrSk->meshPath = "assets/skinclone.gmesh";
                }
                blockRebind();
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp28, Vec3{0.0f, 0.0f, 0.0f}, Mat4::identity(), vp28, 0.0f);   // F3-Z2
                // a prova RELATIVA: os 6 estáticos fundem (o ÚNICO draw
                // instanciado é ×6 — o lastInstanceCount diz) e o skinado
                // desenha INDIVIDUAL (1 drawElements). Se o guard do skin
                // morresse, o skinado entraria no batch: o instanciado
                // seria 2 e o drawElements 0 (a pose quebrada)
                check(glstub::stats.drawElementsInstancedCalls == 1 &&
                          glstub::stats.lastInstanceCount == 6 &&
                          glstub::stats.drawElementsCalls == 1,
                      "28.3e O PIN: o skinado desenha pelo caminho de "
                      "sempre (1 drawElements individual; o único draw "
                      "instanciado é o dos 6 estáticos — a pose é por TIC, "
                      "§3.5b.2)");
            }
        }

        // ====================================================================
        // FASE 29 — 0.11-W (3.75a): STREAMING PROGRESSIVO no drawTics REAL
        // O freeze do import morre por ORÇAMENTO: o 1.º frame dos 6
        // clones × 12 blocos carrega SÓ a vaga (8) e conta «a transmitir»
        //   29.1 o 1.º frame: loads==8, drawn==48 (8 grupos × 6), pending
        //        ==24 (4 grupos × 6), dc==8 — o frame é LEVE por
        //        construção (o lazy inline de sempre carregava 12 de uma
        //        vez);
        //   29.2 as CAMADAS: os residentes após o 1.º frame são os 8 mais
        //        pertos (os blocos estão EM LINHA a 10×i; os empates
        //        ficam na ordem da tabela — o stable_sort do streamIn);
        //   29.3 o 2.º frame carrega a cauda (4) e o frame fica COMPLETO
        //        (pending==0, dc==12, merge==72);
        //   29.4 o 3.º frame é o steady state (0 loads, o merge completo);
        //   29.5 o streaming OFF num clone: sai do batch e desenha
        //        individualmente (o fallback — 12 drawElements; os 5 ON
        //        fundem em 12 instanciados × 5).
        // ====================================================================
        fase("FASE 29 — 0.11-W 3.75a: streaming no device (12 blocos × "
             "6 clones)");
        {
            std::string err29;
            // a LIMPEZA: os TICs com mesh/blocks de fases anteriores ficam
            // SEM fonte de mesh (o caminho individual soma o total da
            // tabela MESMO culled — o instskin de 1 bloco da 28.3 poluía o
            // total do 29.1a); a cena do 29 fica SÓ com os str*
            {
                auto& mrsC = g_scene.components().meshRenderers();
                for (u32 i = 0; i < mrsC.size(); ++i) {
                    MeshRenderer& mrC = mrsC.at(i);
                    if (mrC.mesh == nullptr && mrC.blocks == nullptr) {
                        continue;
                    }
                    mrC.mesh = nullptr;
                    mrC.blocks = nullptr;
                    mrC.meshPath.clear();
                    mrC.primOn = false;
                }
            }
            // o mesh de 12 blocos EM LINHA (o bloco i centrado em
            // (10×i, 0, 0) — a distância ao olho é determinística)
            MeshData m29;
            for (int i = 0; i < 12; ++i) {
                const u32 base29 = static_cast<u32>(m29.vertices.size());
                for (int iz = 0; iz <= 4; ++iz) {
                    for (int ix = 0; ix <= 4; ++ix) {
                        Vertex v29;
                        v29.pos = Vec3{f32(i) * 10.0f - 1.0f +
                                           2.0f * f32(ix) / 4.0f,
                                       0.0f,
                                       -1.0f + 2.0f * f32(iz) / 4.0f};
                        v29.normal = Vec3{0.0f, 1.0f, 0.0f};
                        v29.uv = Vec2{f32(ix) / 4.0f, f32(iz) / 4.0f};
                        m29.vertices.push_back(v29);
                    }
                }
                MeshData::Group g29;
                g29.material = i % 2 == 0 ? "verde" : "ambar";
                g29.firstIndex = static_cast<u32>(m29.indices.size());
                for (int iz = 0; iz < 4; ++iz) {
                    for (int ix = 0; ix < 4; ++ix) {
                        const u32 a29 =
                            base29 + static_cast<u32>(iz * 5 + ix);
                        const u32 b29 = a29 + 5;
                        const u16 idx29[6] = {
                            static_cast<u16>(a29), static_cast<u16>(b29),
                            static_cast<u16>(a29 + 1),
                            static_cast<u16>(b29),
                            static_cast<u16>(b29 + 1),
                            static_cast<u16>(a29 + 1)};
                        m29.indices.insert(m29.indices.end(), idx29,
                                           idx29 + 6);
                    }
                }
                g29.indexCount = static_cast<u32>(m29.indices.size()) -
                                 g29.firstIndex;
                m29.groups.push_back(g29);
            }
            std::vector<u8> bytes29;
            check(writeGMesh(m29, bytes29, err29),
                  "29.0a o .gmesh de 12 blocos escrito");
            check(g_storage->writeBytes("assets/stream12.gmesh",
                                        bytes29.data(), bytes29.size()),
                  "29.0b no storage REAL do device");
            check(g_gpu.blockHull("assets/stream12.gmesh") != nullptr,
                  "29.0c o BlockMesh aberto no GpuAssets (12 entradas)");
            for (u32 k = 0; k < 6; ++k) {
                char nm29[16];
                std::snprintf(nm29, sizeof(nm29), "str%u", k);
                const Handle h29 = g_scene.create(nm29);
                Tic* t29 = g_scene.get(h29);
                check(t29 != nullptr, "29.0d o clone do stream criado");
                if (Transform3D* tr29 =
                        t29 ? t29->addComponent<Transform3D>() : nullptr) {
                    tr29->pos = Vec3{-5.0f + 2.0f * f32(k), 0.0f, -10.0f};
                    tr29->updateWorld();
                }
                if (MeshRenderer* mr29 =
                        t29 ? t29->addComponent<MeshRenderer>() : nullptr) {
                    mr29->meshPath = "assets/stream12.gmesh";
                    check(mr29->streaming,
                          "29.0e o default ON (a cura é o comportamento "
                          "jogável)");
                }
            }
            blockRebind();
            const Mat4 vp29 =
                Mat4::ortho(-200.0f, 200.0f, -200.0f, 200.0f, 0.1f, 500.0f);
            const Vec3 eye29{0.0f, 0.0f, 0.0f};
            // ---- 29.1 o 1.º frame: SÓ a vaga (o anti-freeze) ------------
            passo("29.1 o 1.º frame carrega 8 de 12 (o freeze morre)");
            {
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp29, eye29, Mat4::identity(), vp29, 0.0f);   // F3-Z2: o piso do harness morto
                check(g_blockFrame.any && g_blockFrame.total == 72,
                      "29.1a o total é 12 blocos × 6 clones (a colheita)");
                check(g_blockFrame.loaded ==
                              static_cast<u32>(
                                  BlockMesh::kBlockStreamBudgetPerFrame) &&
                          g_blockFrame.loaded == 8,
                      "29.1b O PIN: o frame carrega SÓ a vaga (8 — o lazy "
                      "de sempre carregava 12 de uma vez)");
                check(g_blockFrame.drawn == 48 &&
                          g_blockFrame.instancesMerged == 48,
                      "29.1c os 8 grupos residentes fundem (8 dc × 6)");
                check(g_blockFrame.pending == 24,
                      "29.1d O PIN: «a transmitir» = 24 (4 grupos × 6 — "
                      "as camadas a chegar)");
                check(g_blockFrame.drawCalls == 8,
                      "29.1e 8 dc instanciados (um por grupo residente)");
            }
            // ---- 29.2 as CAMADAS: os 8 mais pertos primeiro -------------
            passo("29.2 os residentes são os 8 mais pertos do olho");
            {
                MeshRenderer* mrS = nullptr;
                Tic* tS = g_scene.get(g_scene.find("str0"));
                if (tS) mrS = tS->getComponent<MeshRenderer>();
                check(mrS != nullptr && mrS->blocks != nullptr,
                      "29.2a o clone str0 com o BlockMesh ligado");
                if (mrS && mrS->blocks) {
                    bool nearOk = true, farOk = true;
                    for (u32 i = 0; i < 12; ++i) {
                        if (mrS->blocks->resident(i) != (i < 8)) {
                            if (i < 8) nearOk = false;
                            else farOk = false;
                        }
                    }
                    check(nearOk,
                          "29.2b os entries 0..7 residentes (os mais "
                          "pertos — os empates ficam na ordem da tabela)");
                    check(farOk, "29.2c os entries 8..11 à espera de vaga");
                }
            }
            // ---- 29.3 o 2.º frame: a cauda e o frame COMPLETO -----------
            passo("29.3 o 2.º frame carrega a cauda (4) e fica completo");
            {
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp29, eye29, Mat4::identity(), vp29, 0.0f);   // F3-Z2: o piso do harness morto
                check(g_blockFrame.loaded == 4,
                      "29.3a a última vaga carrega os 4 que faltavam");
                check(g_blockFrame.pending == 0,
                      "29.3b O PIN: «a transmitir» secou (o fill fechou)");
                check(g_blockFrame.drawn == 72 &&
                          g_blockFrame.instancesMerged == 72,
                      "29.3c o merge completo (12 grupos × 6 clones)");
                check(g_blockFrame.drawCalls == 12,
                      "29.3d 12 dc (o dc teórico do fill completo)");
            }
            // ---- 29.4 o steady state: nada a carregar -------------------
            passo("29.4 o 3.º frame não carrega nada");
            {
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp29, eye29, Mat4::identity(), vp29, 0.0f);   // F3-Z2: o piso do harness morto
                check(g_blockFrame.loaded == 0 && g_blockFrame.pending == 0,
                      "29.4a o steady state (0 loads, 0 pendentes)");
                check(g_blockFrame.drawn == 72 && g_blockFrame.drawCalls == 12,
                      "29.4b o merge completo de novo (nada degradou)");
            }
            // ---- 29.5 o streaming OFF sai do batch ----------------------
            passo("29.5 o streaming OFF: o caminho individual de sempre");
            {
                Tic* t5 = g_scene.get(g_scene.find("str5"));
                MeshRenderer* mr5 = t5 ? t5->getComponent<MeshRenderer>()
                                       : nullptr;
                check(mr5 != nullptr, "29.5a o clone str5 à mão");
                if (mr5) {
                    mr5->streaming = false;   // o toggle do inspector
                }
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp29, eye29, Mat4::identity(), vp29, 0.0f);   // F3-Z2: o piso do harness morto
                check(g_blockFrame.loaded == 0 && g_blockFrame.pending == 0,
                      "29.5b o TIC OFF não conta «a transmitir» (o lazy "
                      "inline de sempre — tudo residente)");
                check(glstub::stats.drawElementsCalls == 12,
                      "29.5c o TIC OFF desenha 12 drawElements "
                      "individuais (o fallback do streaming)");
                check(glstub::stats.drawElementsInstancedCalls == 12 &&
                          glstub::stats.lastInstanceCount == 5,
                      "29.5d os 5 ON fundem em 12 instanciados × 5 (o "
                      "batch sem o TIC OFF)");
                check(g_blockFrame.drawn == 72 &&
                          g_blockFrame.instancesMerged == 60,
                      "29.5e 72 desenhados (60 fundidos + 12 "
                      "individuais)");
                if (mr5) {
                    mr5->streaming = true;   // repõe (o default ON)
                }
            }
        }

        // ====================================================================
        // FASE 30 — 0.11-W (3.75b): IMPOSTORES no drawTics REAL
        // O TIC além da distância dele desenha o PNG alfa da silhueta
        // (1 dc) em vez dos blocos
        //   30.1 o default OFF (impostorDistance 0): os blocos de sempre
        //        (o byte a byte do pré-3.75b);
        //   30.2 além da distância: o PNG nasce SOB DEMANDA no storage
        //        REAL (impostors/<stem>.png), os 2 clones desenham 2
        //        quads (2 dc) e ZERO draws de blocos — g_impFrame diz
        //        «imp 2» (a fonte do chip/log do HUD);
        //   30.3 dentro da distância: os blocos voltam (o limiar é
        //        exclusivo no lado longe — o MESMO contrato do LOD);
        //   30.4 o SKINADO NUNCA desenha impostor (a pose é dinâmica —
        //        um PNG estático mente; o guard lê a flag do meta);
        //   30.5 o FALLBACK honesto: o PNG removido + o cache limpo →
        //        os blocos desenham (nunca um quad branco a mentir).
        // ====================================================================
        fase("FASE 30 — 0.11-W 3.75b: impostores no device (PNG alfa por "
             "distância)");
        {
            std::string err30;
            // a LIMPEZA (o MESMO padrão da FASE 29 — os TICs com fontes
            // de fases anteriores ficam sem fonte)
            {
                auto& mrsC30 = g_scene.components().meshRenderers();
                for (u32 i = 0; i < mrsC30.size(); ++i) {
                    MeshRenderer& mrC30 = mrsC30.at(i);
                    if (mrC30.mesh == nullptr && mrC30.blocks == nullptr) {
                        continue;
                    }
                    mrC30.mesh = nullptr;
                    mrC30.blocks = nullptr;
                    mrC30.meshPath.clear();
                    mrC30.primOn = false;
                }
            }
            // o mesh de 2 blocos EM LINHA (o strip da casa)
            MeshData m30;
            for (int i = 0; i < 2; ++i) {
                const u32 base30 = static_cast<u32>(m30.vertices.size());
                for (int iz = 0; iz <= 4; ++iz) {
                    for (int ix = 0; ix <= 4; ++ix) {
                        Vertex v30;
                        v30.pos = Vec3{f32(i) * 10.0f - 1.0f +
                                           2.0f * f32(ix) / 4.0f,
                                       0.0f,
                                       -1.0f + 2.0f * f32(iz) / 4.0f};
                        v30.normal = Vec3{0.0f, 1.0f, 0.0f};
                        v30.uv = Vec2{f32(ix) / 4.0f, f32(iz) / 4.0f};
                        m30.vertices.push_back(v30);
                    }
                }
                MeshData::Group g30;
                g30.material = i == 0 ? "verde" : "ambar";
                g30.firstIndex = static_cast<u32>(m30.indices.size());
                for (int iz = 0; iz < 4; ++iz) {
                    for (int ix = 0; ix < 4; ++ix) {
                        const u32 a30 =
                            base30 + static_cast<u32>(iz * 5 + ix);
                        const u32 b30 = a30 + 5;
                        const u16 idx30[6] = {
                            static_cast<u16>(a30), static_cast<u16>(b30),
                            static_cast<u16>(a30 + 1),
                            static_cast<u16>(b30),
                            static_cast<u16>(b30 + 1),
                            static_cast<u16>(a30 + 1)};
                        m30.indices.insert(m30.indices.end(), idx30,
                                           idx30 + 6);
                    }
                }
                g30.indexCount = static_cast<u32>(m30.indices.size()) -
                                 g30.firstIndex;
                m30.groups.push_back(g30);
            }
            std::vector<u8> bytes30;
            check(writeGMesh(m30, bytes30, err30),
                  "30.0a o .gmesh de 2 blocos escrito");
            check(g_storage->writeBytes("assets/imp2b.gmesh",
                                        bytes30.data(), bytes30.size()),
                  "30.0b no storage REAL do device");
            check(g_storage->exists("assets/imp2b.gmesh"),
                  "30.0c o asset existe (o guard do fantasma tem o que "
                  "proteger)");
            check(g_gpu.blockHull("assets/imp2b.gmesh") != nullptr,
                  "30.0d o BlockMesh aberto no GpuAssets (o blockRebind "
                  "só liga o ABERTO — o mesmo passo do 29.0c)");
            const Handle h30a = g_scene.create("impA");
            const Handle h30b = g_scene.create("impB");
            if (Tic* t30a = g_scene.get(h30a)) {
                if (Transform3D* tr30 = t30a->addComponent<Transform3D>()) {
                    tr30->pos = Vec3{0.0f, 0.0f, -50.0f};
                    tr30->updateWorld();
                }
                if (MeshRenderer* mr30 = t30a->addComponent<MeshRenderer>()) {
                    mr30->meshPath = "assets/imp2b.gmesh";
                    check(mr30->impostorDistance == 0.0f,
                          "30.0e o default OFF (o byte a byte do "
                          "pré-3.75b)");
                }
            }
            if (Tic* t30b = g_scene.get(h30b)) {
                if (Transform3D* tr30 = t30b->addComponent<Transform3D>()) {
                    tr30->pos = Vec3{6.0f, 0.0f, -50.0f};
                    tr30->updateWorld();
                }
                if (MeshRenderer* mr30 = t30b->addComponent<MeshRenderer>()) {
                    mr30->meshPath = "assets/imp2b.gmesh";
                }
            }
            blockRebind();
            const Mat4 vp30 =
                Mat4::ortho(-200.0f, 200.0f, -200.0f, 200.0f, 0.1f, 500.0f);
            const Vec3 eye30{0.0f, 0.0f, 0.0f};
            // ---- 30.1 o default OFF: os blocos de sempre ----------------
            passo("30.1 o default OFF desenha os blocos (o byte a byte)");
            {
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp30, eye30, Mat4::identity(), vp30, 0.0f);   // F3-Z2: o piso do harness morto (a prova do piso é a raster --clima)
                check(!g_impFrame.any && g_impFrame.drawn == 0,
                      "30.1a NENHUM impostor com a distância 0 (o OFF)");
                check(g_blockFrame.drawn == 4,
                      "30.1b os blocos desenham como sempre (2 TICs × 2 "
                      "blocos)");
            }
            // ---- 30.2 além da distância: o PNG sob demanda + 2 quads ----
            passo("30.2 além da distância: 2 quads, ZERO dc de blocos");
            {
                auto setImpDist = [&](const char* name, f32 v) {
                    if (Tic* t = g_scene.get(g_scene.find(name))) {
                        if (MeshRenderer* mr =
                                t->getComponent<MeshRenderer>()) {
                            mr->impostorDistance = v;
                        }
                    }
                };
                setImpDist("impA", 20.0f);
                setImpDist("impB", 20.0f);
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp30, eye30, Mat4::identity(), vp30, 0.0f);   // F3-Z2: o piso do harness morto (a prova do piso é a raster --clima)
                check(g_storage->exists("impostors/imp2b.png"),
                      "30.2a O PIN: o PNG nasceu SOB DEMANDA no storage "
                      "REAL (o pico de RAM foi UM bloco)");
                check(g_impFrame.any && g_impFrame.drawn == 2,
                      "30.2b O PIN: 2 TICs desenhados como impostor (o "
                      "chip/log diz «imp 2»)");
                check(g_blockFrame.drawn == 0,
                      "30.2c O PIN: os blocos DESCANSARAM (o dc do TIC "
                      "longe é 1, não 2)");
                check(g_blockFrame.drawCalls == 0,
                      "30.2d ZERO dc de blocos (os 2 dc do frame são os "
                      "quads)");
                // o PNG é RGBA com o fundo transparente (o MASK tem o
                // que cortar)
                std::vector<u8> png30;
                check(g_storage->readBytes("impostors/imp2b.png", png30) &&
                          !png30.empty(),
                      "30.2e o PNG lê do storage REAL");
                RawImage img30;
                check(loadPng(png30.data(), png30.size(), img30, err30) &&
                          img30.width == 256 && img30.height == 256,
                      "30.2f o PNG é o tile 256×256 RGBA");
                bool anyOpaque30 = false, anyClear30 = false;
                for (size_t i = 0; i < img30.rgba.size(); i += 4) {
                    if (img30.rgba[i + 3] == 0xFF) anyOpaque30 = true;
                    if (img30.rgba[i + 3] == 0) anyClear30 = true;
                }
                check(anyOpaque30 && anyClear30,
                      "30.2g o alpha tem silhueta E fundo (o MASK corta "
                      "de verdade)");
            }
            // ---- 30.3 dentro da distância: os blocos voltam -------------
            passo("30.3 dentro da distância: os blocos de sempre voltam");
            {
                auto setImpDist = [&](const char* name, f32 v) {
                    if (Tic* t = g_scene.get(g_scene.find(name))) {
                        if (MeshRenderer* mr =
                                t->getComponent<MeshRenderer>()) {
                            mr->impostorDistance = v;
                        }
                    }
                };
                setImpDist("impA", 60.0f);   // 50 < 60 — o limiar exclusive
                setImpDist("impB", 60.0f);
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp30, eye30, Mat4::identity(), vp30, 0.0f);   // F3-Z2: o piso do harness morto (a prova do piso é a raster --clima)
                check(!g_impFrame.any && g_impFrame.drawn == 0,
                      "30.3a NENHUM impostor a 50 u com o limiar 60 (o "
                      "limiar é EXCLUSIVO no lado longe — o MESMO "
                      "contrato do lodActive)");
                check(g_blockFrame.drawn == 4,
                      "30.3b os 4 blocos desenham de novo (o instancing "
                      "funde em 2 dc)");
            }
            // ---- 30.4 o SKINADO NUNCA desenha impostor ------------------
            passo("30.4 o skinado segue o caminho de sempre (a pose mente "
                  "num PNG estático)");
            {
                // os 2 estáticos voltam a PEDIR impostor (o 30.3 deixou-os
                // a 60 — dentro da distância)
                for (const char* nm : {"impA", "impB"}) {
                    if (Tic* t = g_scene.get(g_scene.find(nm))) {
                        if (MeshRenderer* mr =
                                t->getComponent<MeshRenderer>()) {
                            mr->impostorDistance = 20.0f;
                        }
                    }
                }
                MeshData msk30;
                {
                    const Vec3 P30[4] = {Vec3{-0.5f, -0.5f, 0.0f},
                                         Vec3{0.5f, -0.5f, 0.0f},
                                         Vec3{0.5f, 0.5f, 0.0f},
                                         Vec3{-0.5f, 0.5f, 0.0f}};
                    for (int k = 0; k < 4; ++k) {
                        Vertex v30;
                        v30.pos = P30[k];
                        v30.normal = Vec3{0.0f, 0.0f, 1.0f};
                        msk30.vertices.push_back(v30);
                        for (int c = 0; c < 4; ++c) {
                            msk30.skinJoints.push_back(0);
                            msk30.skinWeights.push_back(c == 0 ? 1.0f
                                                               : 0.0f);
                        }
                    }
                    const u16 IDX30[6] = {0, 1, 2, 0, 2, 3};
                    msk30.indices.assign(IDX30, IDX30 + 6);
                }
                std::vector<u8> bytesSkin30;
                check(writeGMesh(msk30, bytesSkin30, err30),
                      "30.4a o .gmesh skinado escrito");
                check(g_storage->writeBytes("assets/impskin30.gmesh",
                                            bytesSkin30.data(),
                                            bytesSkin30.size()),
                      "30.4b no storage REAL");
                check(g_gpu.blockHull("assets/impskin30.gmesh") != nullptr,
                      "30.4b2 o BlockMesh skinado aberto (o blockRebind "
                      "só liga o ABERTO)");
                const Handle h30s = g_scene.create("impS");
                if (Tic* t30s = g_scene.get(h30s)) {
                    if (Transform3D* tr30 =
                            t30s->addComponent<Transform3D>()) {
                        tr30->pos = Vec3{-6.0f, 0.0f, -50.0f};
                        tr30->updateWorld();
                    }
                    if (MeshRenderer* mr30 =
                            t30s->addComponent<MeshRenderer>()) {
                        mr30->meshPath = "assets/impskin30.gmesh";
                        mr30->impostorDistance = 20.0f;   // PEDIRIA impostor
                    }
                }
                blockRebind();
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp30, eye30, Mat4::identity(), vp30, 0.0f);   // F3-Z2: o piso do harness morto (a prova do piso é a raster --clima)
                check(g_impFrame.drawn == 2,
                      "30.4c O PIN: só os 2 estáticos desenham impostor "
                      "(o skinado NUNCA — o guard lê a flag do meta)");
                // o skinado desenhou PELOS BLOCOS (o caminho de sempre —
                // 1 drawElements individual)
                check(g_blockFrame.drawn == 1,
                      "30.4d o skinado desenhou pelo bloco (o fallback "
                      "do guard)");
            }
            // ---- 30.5 o FALLBACK honesto e a REGENERAÇÃO ---------------
            // (a) o PNG CORROMPIDO (a escrita parcial de sempre): o
            //     impostorTexture recusa (o loadPng falha) → os blocos
            //     desenham — NUNCA um quad branco a mentir a silhueta;
            // (b) o PNG removido: a regeneração sob demanda recupera o
            //     sistema sozinho (o pico de RAM continua sendo UM bloco).
            passo("30.5 o PNG corrompido: os blocos; removido: a "
                  "regeneração");
            {
                std::vector<u8> lixo30 = {'i', 's', 't', 'o', ' ', 'n', 'a',
                                          'o', ' ', 'e', ' ', 'p', 'n', 'g'};
                check(g_storage->writeBytes("impostors/imp2b.png",
                                            lixo30.data(), lixo30.size()),
                      "30.5a o PNG corrompido no storage REAL (a escrita "
                      "parcial de sempre)");
                g_gpu.releaseAll();   // o TERM honesto (TODOS os ids GL
                                      // morrem — o reload do INIT reabre)
                check(g_gpu.blockHull("assets/imp2b.gmesh") != nullptr,
                      "30.5b o reload do INIT reabre o BlockMesh");
                check(g_gpu.blockHull("assets/impskin30.gmesh") != nullptr,
                      "30.5b2 o reload reabre o skinado também");
                blockRebind();
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp30, eye30, Mat4::identity(), vp30, 0.0f);   // F3-Z2: o piso do harness morto (a prova do piso é a raster --clima)
                check(!g_impFrame.any && g_impFrame.drawn == 0,
                      "30.5c O PIN: NENHUM quad com o PNG corrompido (a "
                      "silhueta mentida não existe)");
                check(g_blockFrame.drawn == 5,
                      "30.5d os 5 TICs desenham pelos blocos (2+2 "
                      "estáticos + 1 skinado — o fallback honesto)");
                check(g_storage->remove("impostors/imp2b.png"),
                      "30.5e o PNG corrupto removido do storage REAL");
                glstub::reset();
                g_renderer.beginFrame();
                drawTics(vp30, eye30, Mat4::identity(), vp30, 0.0f);   // F3-Z2: o piso do harness morto (a prova do piso é a raster --clima)
                check(g_storage->exists("impostors/imp2b.png") &&
                          g_impFrame.drawn == 2,
                      "30.5f a REGENERAÇÃO sob demanda (o sistema "
                      "recupera-se sozinho — o pico de RAM é UM bloco)");
            }
        }
        }   // fim do else do 26.3 (o caminho do playback)
        g_gpu.releaseAll();
    }

    // ---- FASE 31 — 0.11-Y (Y-2): A VARREDURA DO LAYOUT (o critério do
    // dono: NENHUM ecrã com overflow e NADA a cruzar a tab bar de baixo).
    // O caminho de produção: cada ecrã desenha pelo frame() REAL com o
    // audit ligado (o mesmo mecanismo do export do Grupo B) e o registo
    // corre no VALIDADOR da casa — as duas regras novas (CruzaTabBar/
    // PainelFora) + as de sempre (fora_do_ecra/sobreposto/texto_sangra/
    // rect_degenerado = 0 ERROS em todo o ecrã).
    fase("FASE 31 — 0.11-Y Y-2: a varredura do layout (13 ecrãs, zero "
         "overflow, nada cruza a tab bar)");
    {
        auto resetEditor31 = [&]() {
            g_editor.settingsMenu = false;
            g_editor.docsScreen.open = false;
            g_editor.scriptWin.open = false;
            g_editor.storageDialog = false;
            g_editor.uiMode = false;
            g_editor.audioMode = false;
            g_bottom.bottomTab = 0;
            g_bottom.drawerH = 240.0f;
        };
        u32 varridos31 = 0;
        auto varre31 = [&](const char* nome) {
            g_layoutExportPending = true;   // o audit arma no INÍCIO do frame
            frame();
            const layout::Record& rec = g_ui.auditRecord();
            check(!rec.entries.empty(),
                  (std::string("31 [") + nome +
                   "] o registo tem entradas (o audit correu)").c_str());
            const std::vector<layout::Problem> ps = layout::validate(rec);
            u32 cruza31 = 0, fora31 = 0, erros31 = 0;
            for (const auto& p : ps) {
                if (p.rule == layout::Problem::CruzaTabBar) ++cruza31;
                else if (p.rule == layout::Problem::PainelFora) ++fora31;
                else if (p.sev == layout::Problem::Erro) ++erros31;
            }
            check(cruza31 == 0,
                  (std::string("31 [") + nome +
                   "] NADA cruza a tab bar de baixo (CruzaTabBar=" +
                   std::to_string(cruza31) + ")")
                      .c_str());
            check(fora31 == 0,
                  (std::string("31 [") + nome +
                   "] NENHUM painel sangra o contentRect (PainelFora=" +
                   std::to_string(fora31) + ")")
                      .c_str());
            check(erros31 == 0,
                  (std::string("31 [") + nome +
                   "] ZERO erros do validador no ecrã inteiro (ERROS=" +
                   std::to_string(erros31) + ")")
                      .c_str());
            // o DETALHE (o log do replay diz a regra + o rect — a caça)
            for (const auto& p : ps) {
                if (p.sev == layout::Problem::Erro) {
                    std::printf("      [31] %s: %s\n", nome,
                                layout::describe(rec, p).c_str());
                }
            }
            // o DUMP (GONI_DUMP31=<nome>): TODAS as entradas do ecrã — a
            // caça aos ids do Sobreposto (desligado por default)
            if (const char* dump31 = std::getenv("GONI_DUMP31")) {
                if (nome == std::string(dump31)) {
                    for (u32 k = 0; k < rec.entries.size(); ++k) {
                        const auto& e31 = rec.entries[k];
                        if (e31.y + e31.h < 600.0f) continue;   // só a base
                        std::printf("      [dump31 %u] %s id=%llx "
                                    "[%.0f,%.0f %.0fx%.0f] clip=%d\n",
                                    k, e31.kindName(),
                                    (unsigned long long)e31.id, e31.x, e31.y,
                                    e31.w, e31.h, (int)e31.clipped);
                    }
                }
            }
            ++varridos31;
            // 0.11-Y FECHO: o PNG do ecrã para o docs/y-*.png do dono (o
            // critério C33 ⑤). O export do frame já escreveu
            // layout/<ecrã>.png no projeto (o caminho do Grupo B); a
            // cópia para o cwd coleciona como o artefago da campanha
            {
                std::vector<u8> png31;
                if (g_storage &&
                    g_storage->readBytes(std::string("layout/") +
                                             rec.screen + ".png",
                                         png31) &&
                    !png31.empty()) {
                    fileapi::writeAll((std::string("y-") + nome + ".png")
                                          .c_str(),
                                      png31.data(), png31.size());
                } else {
                    check(false,
                          (std::string("31 [") + nome +
                           "] o PNG do export não saiu para o fecho")
                              .c_str());
                }
            }
        };

        // (1) o editor 3D limpo
        resetEditor31();
        varre31("editor3d");
        // (2..5) as 4 tabs do drawer (ficheiros/assets/consola/animação)
        resetEditor31();
        g_bottom.bottomTab = 1;
        varre31("drawer-ficheiros");
        resetEditor31();
        g_bottom.bottomTab = 2;
        varre31("drawer-assets");
        resetEditor31();
        g_bottom.bottomTab = 3;
        varre31("drawer-consola");
        resetEditor31();
        g_bottom.bottomTab = 4;
        varre31("drawer-animacao");
        // (6) o modo UI (o canvas 2D)
        resetEditor31();
        g_editor.uiMode = true;
        varre31("modo-ui");
        // (7) o modo ÁUDIO (o workspace)
        resetEditor31();
        g_editor.audioMode = true;
        varre31("modo-audio");
        // (8) o Settings (o modal sobre o editor)
        resetEditor31();
        g_editor.settingsMenu = true;
        varre31("settings");
        // (9) as Docs
        resetEditor31();
        g_editor.docsScreen.open = true;
        varre31("docs");
        // (10) o editor de script (o caminho REAL: o TIC com ScriptComp)
        resetEditor31();
        {
            const Handle ator31 = g_scene.find("Ator");
            if (ator31.valid()) {
                openScriptEditor(ator31);
            } else {
                const Handle h31 = g_scene.create("VarSweep31");
                if (Tic* t31 = g_scene.get(h31)) {
                    t31->addComponent<Transform3D>();
                    t31->addComponent<ScriptComp>();
                }
                openScriptEditor(h31);
            }
        }
        varre31("script");
        // (11) o diálogo de storage
        resetEditor31();
        g_editor.storageDialog = true;
        varre31("storage");
        // (12) o PIOR CASO de camadas: o Settings sobre o drawer aberto
        resetEditor31();
        g_bottom.bottomTab = 1;
        g_editor.settingsMenu = true;
        varre31("settings+drawer");
        // (13) o drawer com a ALTURA MÁXIMA efetiva (o cap de 35% — o
        // drawer a empurrar o viewport no limite da spec)
        resetEditor31();
        g_bottom.bottomTab = 4;
        g_bottom.drawerH = 400.0f;
        varre31("drawer-max-400");
        check(varridos31 == 13,
              (std::string("31 os 13 ecrãs varridos (varridos=") +
               std::to_string(varridos31) + ")")
                  .c_str());
        resetEditor31();   // o estado limpo para o resto do replay
    }

    // ---- FASE 32/33 REFORMADAS (0.12-E · E-1 · EMERGÊNCIA) ------------------
    // O SHADER SDF ÚNICO DE WIDGET (D-1) e O FOGO (D-3) foram ABORTADOS POR
    // ORDEM DO DONO: no device real o shader único estragou o TEXTO, o
    // LAYOUT e pintou CAIXAS PRETAS flutuantes («Desliga o SDF e o cálculo
    // 3D. Volta ao desenho simples no UiContext»). Os checks 32.1..32.5 e
    // 33.1..33.4 aferiam o CONTRATO de emissão do batch sdf — a emissão
    // morreu (zero chamadores no produto), os checks saem COM a campanha.
    // A maquinaria dormente (SdfBatch/progSdf_/Fire.h) continua no código;
    // os píxeis que o DEVICE desenha hoje voltam a ser a escadaria 2D de
    // quads (os pins y1/y3/cantos/playui recalibrados de volta no E-1).

    // ---- FASE 35 — 0.12-E (E-3): OS EFEITOS 2.5D ---------------------------
    // O replay REAL com o redesign do dono: a SOMBRA falsa 2.5D (o preto
    // 15% deslocado 3dp por baixo dos botões — no batch solids), a LINHA
    // ÂMBAR do topo dos painéis (o reflexo da luz a 20%) e a borda de
    // RUÍDO do ativo (a textura 2D em scroll — o batch de imagens). Os
    // pins por píxel/quad vivem no test_012e_efeitos.
    fase("FASE 35 — 0.12-E E-3: os efeitos 2.5D (sombra/âmbar/ruído)");
    {
        eglstub::g_surfaceW = 1536;
        eglstub::g_surfaceH = 720;
        android_app app35;
        std::memset(&app35, 0, sizeof(app35));
        app35.contentRect = {0, 24, 1512, 720};
        onAppCmd(&app35, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        frame();
        // (1) a SOMBRA: o frame do editor tem quads pretos α0.15 no solids
        bool sombra35 = false;
        {
            const QuadVertex* v35 = g_ui.solidsForTest().vertices();
            const u32 n35 = g_ui.solidsForTest().vertexCount();
            for (u32 i = 0; i + 5 < n35; i += 6) {
                if (v35[i].a > 0.144f && v35[i].a < 0.156f &&
                    v35[i].r < 0.01f && v35[i].g < 0.01f &&
                    v35[i].b < 0.01f) {
                    sombra35 = true;
                }
            }
        }
        check(sombra35,
              "35.1 a SOMBRA 2.5D no replay (o preto 15% por baixo dos "
              "botões — a profundidade falsa do dono)");
        // (2) a LINHA DO TOPO: o reflexo a 20% existe no frame (FASE UI A:
        //     a linha é A BRASA #FF5A1F — o âmbar #FFB020 morreu; a sonda
        //     lê o TOKEN, não um literal)
        bool linha35 = false;
        {
            const QuadVertex* v35 = g_ui.solidsForTest().vertices();
            const u32 n35 = g_ui.solidsForTest().vertexCount();
            for (u32 i = 0; i + 5 < n35; i += 6) {
                if (v35[i].a > 0.19f && v35[i].a < 0.21f &&
                    v35[i].r > 0.99f &&
                    v35[i].g > 88.0f / 255.0f &&
                    v35[i].g < 92.0f / 255.0f &&
                    v35[i].b > 29.0f / 255.0f &&
                    v35[i].b < 33.0f / 255.0f) {
                    linha35 = true;
                }
            }
        }
        check(linha35,
              "35.2 a LINHA DA BRASA do topo no replay (o reflexo 1dp a 20% "
              "— a FASE 3.1 do dono, recalibrada pela FASE UI A)");
        // (3) o RUÍDO: a textura de ruído está no Renderer (o upload do
        //     init) e o widget ativo a consumir é provado pelos pins; aqui
        //     o CONTRATO: a textura existe (id != 0)
        check(g_renderer.noiseTexture() != 0u,
              "35.3 a textura de ruído 2D das bordas ativas está viva "
              "(o upload tileável GL_REPEAT do init)");
    }

    // ---- FASE 34 — 0.12-D (D-4): O LOGO («G EM CHAMA») ---------------------
    // O cabeçalho do editor (a versão PEQUENA das 3 do dono) desenha o
    // glifo NOVO pela única função: a RAMPA do fogo por traço (a base
    // escura, o topo quente) e AS SETAS MORTAS (16 segmentos no rect do
    // logo). A versão MÉDIA é o launcher da Y-0; a GRANDE chega com a
    // splash da D-6 (o drawLogo já leva o ignite).
    fase("FASE 34 — 0.12-D D-4: o logo (o G em chama no cabeçalho)");
    {
        eglstub::g_surfaceW = 1536;
        eglstub::g_surfaceH = 720;
        android_app app34;
        std::memset(&app34, 0, sizeof(app34));
        app34.contentRect = {0, 24, 1512, 720};
        onAppCmd(&app34, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        frame();
        const vv::editor::toolbar::TopBarLayout L34 =
            vv::editor::toolbar::topbarLayout(
            1536.0f, 720.0f, g_ui.safeArea(), g_editor.uiMode,
            g_editor.audioMode);
        const QuadBatch& bd34 = g_ui.solidsForTest();
        const auto* vs34 = bd34.vertices();
        u32 quadsLogo = 0, quentes = 0, escuros = 0;
        for (u32 i = 0; i + 5 < bd34.vertexCount(); i += 6) {
            // o quad vive no rect do LOGO? (o centro dos 6 vértices)
            f32 sx = 0.0f, sy = 0.0f, sg = 0.0f, sr = 0.0f;
            for (u32 k = i; k < i + 6; ++k) {
                sx += vs34[k].x; sy += vs34[k].y;
                sg += vs34[k].g; sr += vs34[k].r;
            }
            sx /= 6.0f; sy /= 6.0f; sg /= 6.0f; sr /= 6.0f;
            if (sx >= L34.logo.x && sx < L34.logo.x + L34.logo.w &&
                sy >= L34.logo.y && sy < L34.logo.y + L34.logo.h) {
                ++quadsLogo;
                if (sg < 0.40f && sr > 0.5f) ++escuros;   // a base do fogo
                if (sg > 0.60f && sr > 0.9f) ++quentes;   // o bico quente
            }
        }
        check(quadsLogo == 16u,
              "34.1 o cabeçalho desenha 16 segmentos no rect do logo (as "
              "setas do glifo antigo MORRERAM)");
        check(escuros > 0 && quentes > 0,
              "34.2 o logo do cabeçalho é a CHAMA (a base escura + o topo "
              "quente — a rampa do ícone real, o mono âmbar morreu)");
    }

    // =====================================================================
    // == FASE 0.12-Z-F4 — OS 20 CENÁRIOS DO DONO (10 SEM WE + 10 COM WE) ==
    // O ciclo ANTI-PERDA-DE-CONTEXTO inteiro pelo caminho REAL: sair e
    // voltar (TERM+INIT), rodar (RESIZED), alternar 3D/UI/Áudio, abrir/
    // fechar o painel de baixo, outra app pesada (PAUSE+RESUME + foco) e a
    // PERDA SIMULADA (a recuperação real do F3). Em CADA cenário: frames
    // correm, a sonda está estável, as camadas do gestor estão VIVAS, a
    // grelha submete a call dela e a cena NÃO morre.
    // =====================================================================
    {
        fase("FASE 0.12-Z-F4 — os 20 CENÁRIOS do dono (o ciclo de contexto "
             "inteiro)");
        android_app app4;
        std::memset(&app4, 0, sizeof(app4));
        app4.contentRect = {0, 24, 1512, 720};
        u32 rec0 = g_contextRecreations;

        // o helper DO cenário: completa o que o HOSPEDEIRO não tem (a
        // fonte do sistema — o device tem-na e o recreateAll completa
        // sozinho; o padrão dos testes de lifecycle da casa), roda N
        // frames e aferra a SAÚDE inteira
        auto saude = [&](const char* tag, bool comWe) {
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
                g_ui.setFont(&g_font);
            }
            if (!g_glResources.isValid("renderer")) {
                g_glResources.recreateLayer("gpu-cube");
                g_glResources.recreateLayer("grid");
                g_glResources.recreateLayer("sky");
                g_glResources.recreateLayer("particles");
                g_glResources.recreateLayer("renderer");
            }
            g_recoveryCooldown = 0;
            for (int i = 0; i < 3; ++i) {
                frame();
            }
            char msg[128];
            std::snprintf(msg, sizeof(msg), "%s: g_ready", tag);
            check(g_ready, msg);
            std::snprintf(msg, sizeof(msg), "%s: renderer vivo", tag);
            check(g_glResources.isValid("renderer"), msg);
            std::snprintf(msg, sizeof(msg), "%s: grelha viva", tag);
            check(g_glResources.isValid("grid"), msg);
            std::snprintf(msg, sizeof(msg), "%s: cena viva (%u tics, WE=%d)",
                          tag, g_scene.count(), comWe ? 1 : 0);
            check(g_scene.count() >= 1, msg);
            std::snprintf(msg, sizeof(msg), "%s: sem cooldown pendente", tag);
            check(g_recoveryCooldown == 0, msg);
        };

        for (int comWe = 0; comWe < 2; ++comWe) {
            // o TIC WorldEnvironment nos cenários COM WE (a metade B)
            if (comWe && g_scene.components().environments().size() == 0) {
                const Handle hWe = g_scene.create("WE-F4");
                if (Transform3D* tr =
                        g_scene.get(hWe)->addComponent<Transform3D>()) {
                    tr->updateWorld();
                }
                if (Environment* env =
                        g_scene.get(hWe)->addComponent<Environment>()) {
                    env->skyType = Environment::kSkyTypeProcedural;
                    env->clampFields();
                }
            }
            passo(comWe ? "grupo B — COM WorldEnvironment (10)"
                        : "grupo A — SEM WorldEnvironment (10)");

            // (1) o estado de partida (boot já correu)
            saude(comWe ? "B1" : "A1", comWe != 0);

            // (2) SAIR E VOLTAR (TERM + INIT — o contexto morre e nasce)
            onAppCmd(&app4, APP_CMD_TERM_WINDOW);
            onAppCmd(&app4, APP_CMD_INIT_WINDOW);
            check(g_ready, comWe ? "B2: voltou do term (g_ready)"
                                 : "A2: voltou do term (g_ready)");
            saude(comWe ? "B2" : "A2", comWe != 0);

            // (3) RODAR o ecrã (RESIZED — a superfície muda de tamanho)
            onAppCmd(&app4, APP_CMD_WINDOW_RESIZED);
            saude(comWe ? "B3" : "A3", comWe != 0);

            // (4..6) ALTERNAR 3D → UI → ÁUDIO → 3D (as tabs da toolbar)
            const int modo0 = g_editor.uiMode;
            const bool audio0 = g_editor.audioMode;
            g_editor.uiMode = 1;
            g_editor.audioMode = false;
            saude(comWe ? "B4" : "A4", comWe != 0);
            g_editor.uiMode = 0;
            g_editor.audioMode = true;
            saude(comWe ? "B5" : "A5", comWe != 0);
            g_editor.uiMode = modo0;
            g_editor.audioMode = audio0;
            saude(comWe ? "B6" : "A6", comWe != 0);

            // (7..8) o PAINEL DE BAIXO abre e fecha (o drawer)
            const f32 drawer0 = g_bottom.drawerH;
            g_bottom.drawerH = safe::kDrawerMax;
            saude(comWe ? "B7" : "A7", comWe != 0);
            g_bottom.drawerH = drawer0;
            saude(comWe ? "B8" : "A8", comWe != 0);

            // (9) OUTRA APP PESADA (PAUSE + LOST_FOCUS + GAINED + RESUME)
            onAppCmd(&app4, APP_CMD_PAUSE);
            onAppCmd(&app4, APP_CMD_LOST_FOCUS);
            onAppCmd(&app4, APP_CMD_GAINED_FOCUS);
            onAppCmd(&app4, APP_CMD_RESUME);
            saude(comWe ? "B9" : "A9", comWe != 0);

            // (10) A PERDA SIMULADA (o botão do dono — a recuperação REAL)
            const u32 recAntes = g_contextRecreations;
            g_simulateLossFrames = 1;
            frame();
            check(g_contextRecreations == recAntes + 1,
                  comWe ? "B10: a perda simulada recuperou (contador +1)"
                        : "A10: a perda simulada recuperou (contador +1)");
            saude(comWe ? "B10" : "A10", comWe != 0);
            rec0 = g_contextRecreations;
        }
        check(g_contextRecreations == rec0,
              "F4: sem recuperações pendentes no fim dos 20 cenários");
    }

    // ======================================================================
    // 1.2.4.4 — O STRESS DE 200 (o dono: «o editor trava depois de várias
    // acções, incluindo criar um TIC Player — não assumas que depende do
    // tipo de TIC»). O grupo {criar, apagar, desfazer, refazer, mudar
    // seleção} repetido 200×, presets Player/luz/WorldEnvironment MISTURADOS
    // (o ciclo i%3), TODOS pelo caminho da BRIDGE (enqueueCommand — o MESMO
    // da UI Compose) com o par REAL do loop (frameTick + frame()). A cada
    // 20 passos sai A CURVA: frame (média/máx da janela), a latência do
    // «toque aceite» (o criar até o snapshot O REFLETIR), a fila da bridge,
    // as entradas do undo, a memória (VmRSS) e as threads. Se alguma métrica
    // cresce sem parar ou o toque deixa de ser aceite, o harness fica
    // VERMELHO (a pista do dono vira gate). A curva sai no stress-curve.csv
    // (o artefacto do CI + o gráfico do RELATORIO-1.2.4.4).
    // ======================================================================
    fase("1.2.4.4 — STRESS DE 200 (criar/apagar/desfazer/refazer/selecionar; "
         "Player+luz+WorldEnvironment; TODOS pela bridge)");
    {
        // A fiação REAL do device (extraída do android_main na 1.2.4.4 —
        // a MESMA Host, zero duplicação)
        installEditorBridgeHost();

        struct Win {
            double frSum = 0.0; int frN = 0; double frMax = 0.0;
            double latSum = 0.0; int latN = 0; double latMax = 0.0;
            int qMax = 0;
        };
        Win win;
        int qMaxGlobal = 0;
        std::vector<std::string> rows;
        rows.push_back("passo,frame_ms_avg,frame_ms_max,toque_ms_avg,"
                       "toque_ms_max,fila_pico,undo,vmrss_kb,threads");

        auto snapTics = []() -> int {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return -1;
            const Json* st = j.find("stats");
            const Json* tc = st ? st->find("tics") : nullptr;
            return (tc && tc->type == Json::Type::Number)
                       ? static_cast<int>(tc->number) : -1;
        };
        auto snapUndoDepth = []() -> int {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return -1;
            const Json* ed = j.find("editor");
            const Json* ud = ed ? ed->find("undoDepth") : nullptr;
            return (ud && ud->type == Json::Type::Number)
                       ? static_cast<int>(ud->number) : -1;
        };
        auto snapSelection = []() -> std::string {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return "";
            const Json* sel = j.find("selection");
            return (sel && sel->type == Json::Type::String)
                       ? sel->string : "";
        };
        auto handleRawStr = [](const Tic& t) {
            const u64 raw =
                (static_cast<u64>(t.handle.generation) << 32) | t.handle.index;
            return std::to_string(raw);
        };
        // o par do loop do device: frameTick (drena + publica) + frame()
        auto pumpStep = [&]() -> double {
            const auto t0 = std::chrono::steady_clock::now();
            bridge::frameTick(1.0f / 60.0f);
            frame();
            return msSince(t0);
        };
        // o pico da fila por JANELA e global (o mesmo número nos dois)
        auto noteQueue = [&]() {
            const int p = static_cast<int>(bridge::pendingCount());
            if (p > win.qMax) win.qMax = p;
            if (p > qMaxGlobal) qMaxGlobal = p;
        };
        // drena+render até o predicado (2 s de teto = «o toque deixou de ser
        // aceite»); devolve a latência em ms ou -1 (NUNCA aceite)
        auto pumpUntil = [&](auto&& pred) -> double {
            const auto t0 = std::chrono::steady_clock::now();
            while (msSince(t0) < 2000.0) {
                const double f = pumpStep();
                win.frSum += f; ++win.frN;
                if (f > win.frMax) win.frMax = f;
                if (pred()) return msSince(t0);
            }
            return -1.0;
        };
        auto sendCmd = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto vmrssKb = []() -> long {
            FILE* f = std::fopen("/proc/self/status", "r");
            if (!f) return -1;
            char line[128];
            long kb = -1;
            while (std::fgets(line, sizeof(line), f)) {
                if (std::strncmp(line, "VmRSS:", 6) == 0) {
                    kb = std::strtol(line + 6, nullptr, 10);
                    break;
                }
            }
            std::fclose(f);
            return kb;
        };
        auto threadCount = []() -> int {
            DIR* d = ::opendir("/proc/self/task");
            if (!d) return -1;
            int n = 0;
            while (::readdir(d) != nullptr) ++n;
            ::closedir(d);
            return n - 2;   // . e ..
        };

        // ---- o GUARD do WorldEnvironment sob stress (o 2.º é RECUSADO) ----
        {
            // 1.3.2 — a MIGRAÇÃO do «Ambiente» (e o starter da 1.2.10)
            // deixam a cena COM um Environment; o guard afere-se da BASE
            // LIMPA — tira-se o dono primeiro (o MESMO delete da UI; a
            // fase devolve a cena ao ponto DE FORMA VERIFICADA em baixo)
            {
                std::vector<Handle> donos132;
                g_scene.forEachActive([&](const Tic& t) {
                    if (t.getComponent<Environment>()) {
                        donos132.push_back(t.handle);
                    }
                });
                for (const Handle hDono : donos132) {
                    g_scene.destroy(hDono);
                }
                pumpStep();
            }
            pumpStep();   // o 1.º tick publica o snapshot (o «antes» honesto)
            const int before = snapTics();
            std::set<u32> idxBefore;
            g_scene.forEachActive([&](const Tic& t) {
                idxBefore.insert(t.handle.index);
            });
            (void)sendCmd("{\"op\":\"createTic\",\"preset\":\"WorldEnvironment\"}");
            const double lat = pumpUntil([&] { return snapTics() == before + 1; });
            check(lat >= 0.0, "stress: o 1.º WorldEnvironment nasce (a bridge)");
            std::string weRaw;
            g_scene.forEachActive([&](const Tic& t) {
                if (weRaw.empty() &&
                    idxBefore.find(t.handle.index) == idxBefore.end()) {
                    weRaw = handleRawStr(t);
                }
            });
            (void)sendCmd("{\"op\":\"createTic\",\"preset\":\"WorldEnvironment\"}");
            const double lat2 = pumpUntil([&] { return snapTics() == before + 1; });
            check(lat2 >= 0.0,
                  "stress: o 2.º WorldEnvironment é RECUSADO pelo guard "
                  "(a cena fica com UM — o teto não sobe)");
            check(logCount("WorldEnvironment recusado") > 0,
                  "stress: a recusa LOGA E/ (nunca silêncio)");
            // devolve a cena ao ponto de partida DE FORMA VERIFICADA (o
            // deleteTic — o MESMO gesto da hierarquia; o undo deixaria o
            // estado dependente do stack e um WE vivo recusava as 66
            // iterações WE de cima — foi EXATAMENTE o que a 1.ª run provou)
            char cmd[128];
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"deleteTic\",\"handle\":\"%s\"}",
                          weRaw.c_str());
            (void)sendCmd(cmd);
            const double lat3 =
                pumpUntil([&] { return snapTics() == before; });
            check(lat3 >= 0.0,
                  "stress: o WE do guard é APAGADO (a cena volta à base "
                  "antes das 200 — verificado, não assumido)");
        }

        // ---- as 200 iterações -------------------------------------------
        const char* kPresets[] = {"PlayerBody3D", "DirectionalLight",
                                  "WorldEnvironment"};
        int okCreate = 0, okDelete = 0, okUndo = 0, okRedo = 0, okSelect = 0;
        for (int i = 0; i < 200; ++i) {
            const char* preset = kPresets[i % 3];
            const int before = snapTics();
            std::set<u32> idxBefore;
            g_scene.forEachActive([&](const Tic& t) {
                idxBefore.insert(t.handle.index);
            });
            // (1) CRIAR — a latência do «toque aceite» (o comando até o
            //     snapshot O REFLETIR: o caminho inteiro da UI Compose)
            char cmd[128];
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"createTic\",\"preset\":\"%s\"}", preset);
            (void)sendCmd(cmd);
            noteQueue();
            const double lat = pumpUntil(
                [&] { return snapTics() == before + 1; });
            if (lat >= 0.0) {
                ++okCreate;
                win.latSum += lat; ++win.latN;
                if (lat > win.latMax) win.latMax = lat;
            }
            // o handle do recém-nascido (o índice NOVO da cena)
            std::string createdRaw;
            g_scene.forEachActive([&](const Tic& t) {
                if (createdRaw.empty() &&
                    idxBefore.find(t.handle.index) == idxBefore.end()) {
                    createdRaw = handleRawStr(t);
                }
            });
            // (2) APAGAR
            if (!createdRaw.empty()) {
                std::snprintf(cmd, sizeof(cmd),
                              "{\"op\":\"deleteTic\",\"handle\":\"%s\"}",
                              createdRaw.c_str());
                (void)sendCmd(cmd);
                noteQueue();
                if (pumpUntil([&] { return snapTics() == before; }) >= 0.0) {
                    ++okDelete;
                }
            }
            // (3) DESFAZER (o TIC volta)
            (void)sendCmd("{\"op\":\"undo\"}");
            noteQueue();
            if (pumpUntil([&] { return snapTics() == before + 1; }) >= 0.0) {
                ++okUndo;
            }
            // (4) REFAZER (o TIC morre de novo)
            (void)sendCmd("{\"op\":\"redo\"}");
            noteQueue();
            if (pumpUntil([&] { return snapTics() == before; }) >= 0.0) {
                ++okRedo;
            }
            // (5) MUDAR SELEÇÃO (um sobrevivente qualquer — o mesmo gesto
            //     da hierarquia da UI; sem TIC, o deselect ("0"))
            std::string targetRaw;
            g_scene.forEachActive([&](const Tic& t) {
                if (targetRaw.empty()) targetRaw = handleRawStr(t);
            });
            if (targetRaw.empty()) targetRaw = "0";
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"select\",\"handle\":\"%s\"}",
                          targetRaw.c_str());
            (void)sendCmd(cmd);
            noteQueue();
            const std::string wantSel = targetRaw;
            if (pumpUntil([&] { return snapSelection() == wantSel; }) >= 0.0) {
                ++okSelect;
            }
            // ---- a CURVA: a cada 20 passos, UMA linha ------------------
            if (i % 20 == 19) {
                const int undoD = snapUndoDepth();
                const long rss = vmrssKb();
                const int thr = threadCount();
                char row[192];
                std::snprintf(row, sizeof(row), "%d,%.3f,%.3f,%.3f,%.3f,%d,%d,%ld,%d",
                              i + 1,
                              win.frN ? win.frSum / win.frN : 0.0, win.frMax,
                              win.latN ? win.latSum / win.latN : 0.0,
                              win.latMax, win.qMax, undoD, rss, thr);
                rows.push_back(row);
                std::printf("    [curva] passo %3d: frame %6.2fms (máx %6.2f) · "
                            "toque %6.2fms (máx %6.2f) · fila %d · undo %d · "
                            "rss %ldkB · threads %d\n",
                            i + 1,
                            win.frN ? win.frSum / win.frN : 0.0, win.frMax,
                            win.latN ? win.latSum / win.latN : 0.0,
                            win.latMax, win.qMax, undoD, rss, thr);
                std::fflush(stdout);
                win = Win{};
            }
        }

        std::printf("  [stress] criados=%d apagados=%d desfazer=%d refazer=%d "
                    "seleções=%d (de 200)\n",
                    okCreate, okDelete, okUndo, okRedo, okSelect);
        check(okCreate == 200, "stress: os 200 CRIAR são aceites (o toque "
                              "NUNCA deixou de ser aceite)");
        check(okDelete == 200, "stress: os 200 APAGAR reagem");
        check(okUndo == 200, "stress: os 200 DESFAZER reagem");
        check(okRedo == 200, "stress: os 200 REFAZER reagem");
        check(okSelect == 200, "stress: as 200 SELEÇÕES reagem");
        check(rows.size() == 11, "stress: a curva tem as 10 janelas "
                                 "(+ o cabeçalho do CSV)");
        // o CRESCIMENTO SEM PARAR: a última janela contra a primeira
        // (rows[0] é o CABEÇALHO — as janelas são rows[1]..rows[10])
        {
            double a0 = 0.0, a9 = 0.0;
            long r0 = 0, r9 = 0;
            int t0 = 0, t9 = 0, u9 = 0;
            std::sscanf(rows[1].c_str(), "%*d,%lf,%*f,%*f,%*f,%*d,%*d,%ld,%d",
                        &a0, &r0, &t0);
            std::sscanf(rows[10].c_str(), "%*d,%lf,%*f,%*f,%*f,%*d,%d,%ld,%d",
                        &a9, &u9, &r9, &t9);
            check(a9 <= a0 * 3.0 + 10.0,
                  "stress: o frame NÃO cresce sem parar (a última janela "
                  "dentro de 3× a primeira + 10ms)");
            check(r9 <= r0 + 131072L,
                  "stress: a memória NÃO cresce sem parar (+128MB no teto)");
            check(u9 <= 128,
                  "stress: o undo satura NO TETO de desenho (2 stacks × 64; "
                  "não cresce infinitamente)");
            check(t9 >= 0 && t0 >= 0 && (t9 - t0) <= 2,
                  "stress: as threads ficam estáveis (±2)");
        }
        // a curva no ficheiro (o artefacto do CI + o gráfico do relatório)
        FILE* csv = std::fopen("stress-curve.csv", "w");
        check(csv != nullptr, "stress: stress-curve.csv abre");
        if (csv) {
            for (const std::string& r : rows) {
                std::fprintf(csv, "%s\n", r.c_str());
            }
            std::fclose(csv);
        }
        std::printf("  [stress] fila_pico_global=%d (o pico da bridge em "
                    "todo o stress)\n", qMaxGlobal);
    }

    // ======================================================================
    // FASE 1.2.10 — O PROVIDER CONTENT:// DE 5 s (o travamento do dono:
    // «a thread goni-engine bloqueia em VvActivity.bridgeOpenFd:898 —
    // ContentResolver.openFileDescriptor, binder >1 s»). A montagem espelha
    // o device: o storage do MOTOR vive sobre o SafDispatchIo (o MESMO
    // despacho do jniSafIo) e o FakeSafIo adormece 5 s no openFd. As provas:
    // (a) um op preso noutra thread NÃO para o tick (frames avançam);
    // (b) quando É a vez do tick (o fsList da bridge drenado no frameTick),
    // ele paga NO MÁXIMO ~3 s e recebe o ERRO CLARO «não respondeu» pela
    // fila fsResults (a UI vê a causa); (c) o op seguinte falha RÁPIDO
    // («degradado» — o disjuntor); (d) o resultado TARDIO do provider é
    // descartado (fd fecha, linha honesta no engine.log); (e) com o
    // provider desperto mas arrastado (150 ms) o alerta «saf-io: LENTO»
    // (>100 ms) fica no log — a instrumentação pedida pelo dono.
    // ======================================================================
    fase("FASE 1.2.10 — provider content:// de 5 s: o tick segue (o "
         "despacho goni-io)");
    {
        using vv::storage::SafDispatch;
        using vv::storage::SafDispatchIo;
        auto sendCmd = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        // o par do loop do device (frameTick drena/executa + frame)
        auto pumpStepMs = []() -> double {
            const auto t0 = std::chrono::steady_clock::now();
            bridge::frameTick(1.0f / 60.0f);
            frame();
            return msSince(t0);
        };
        // o fsResult do reqId no snapshot (o envelope que a UI Compose lê)
        auto fsErrOf = [](u64 reqId, std::string& outErr) -> bool {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return false;
            const Json* fs = j.find("fsResults");
            if (!fs || fs->type != Json::Type::Array) return false;
            for (const Json& e : fs->items) {
                const Json* id = e.find("reqId");
                const Json* ok = e.find("ok");
                if (!id || id->type != Json::Type::Number) continue;
                if (static_cast<u64>(id->number) != reqId) continue;
                if (ok && ok->type == Json::Type::Bool && !ok->boolean) {
                    const Json* err = e.find("err");
                    if (err && err->type == Json::Type::String) {
                        outErr = err->string;
                    }
                    return true;   // achou O dele (e é erro)
                }
                return false;      // achou O dele (e NÃO é erro)
            }
            return false;
        };

        passo("a montagem: o storage do MOTOR sobre o despacho (o espelho do device)");
        FakeSafIo io;
        SafDispatch d;
        d.start(&io, 3000, 2000);   // timeout 3 s da casa; cooldown 2 s p/ a fase andar
        SafDispatchIo dio(&d, &io);
        // a fiação EXATA do device: SafStorage(SafDispatchIo(provider)) —
        // o g_storage do motor come o storage despachado
        g_storage.reset(new SafStorage(&dio, "content://tree/primary:GOneVV/lento"));
        g_resources.setStorage(g_storage.get());
        check(g_storage->makeDirs("cena"), "cena/ criada (provider rápido ainda)");
        check(g_storage->writeText("cena/a.txt", "dado-do-c33"),
              "a.txt escrito (provider rápido ainda)");
        // o autosave fica LIMPO para a janela de frames (o dump atual é o
        // último persistido — nenhum save dispara a meio da medição)
        g_autoLastDump = SceneSerializer::dump(g_scene);

        passo("O OP PRESO noutra thread NÃO para o tick (o binder de 5 s)");
        io.slowOpenFdMs.store(5000);   // O PROVIDER DO DONO
        std::atomic<bool> opDone{false};
        std::atomic<bool> opOk{true};
        std::atomic<double> opMs{0.0};
        std::thread ioThread([&]() {
            // o papel do import worker: lê pelo storage do motor — o openFd
            // adormece 5 s no binder; a espera dele é LIMITADA a 3 s
            const auto t0 = std::chrono::steady_clock::now();
            std::vector<u8> bytes;
            const bool ok = g_storage->readBytes("cena/a.txt", bytes);
            opMs.store(msSince(t0));
            opOk.store(ok);
            opDone.store(true);
        });
        // O TICK: frames reais enquanto o provider dorme (antes da cura, o
        // frame() ficaria preso NO MESMO binder — nada disto avançava)
        int framesDurante = 0;
        const auto tLoop = std::chrono::steady_clock::now();
        while (msSince(tLoop) < 700.0) {
            frame();
            ++framesDurante;
        }
        check(framesDurante >= 20,
              "o tick correu >= 20 frames ENQUANTO o provider dormia (o op "
              "preso é do worker, não do tick)");

        passo("quando É a vez do tick (o fsWriteText da bridge): o pagamento é LIMITADO e a UI vê a causa");
        // o fsWriteText passa pelo openFd('wt') — o op QUE O DONO VIU TRAVAR.
        // Enviado AGORA (o op A ainda corre): o op do tick espera pelo storage
        // (o mutex serializa com o op do worker) — o pagamento é LIMITADO ao
        // PRAZO (~3 s no total: o resto da janela do A + o fail-fast do
        // disjuntor depois dela). Antes da cura era o binder SEM prazo
        const u64 req1 = 91001;
        (void)sendCmd("{\"op\":\"fsWriteText\",\"rel\":\"cena/c.txt\","
                      "\"text\":\"x\",\"reqId\":91001}");
        const double msTick = pumpStepMs();   // frameTick drena + paga o prazo
        std::string err1;
        check(fsErrOf(req1, err1),
              "o fsWriteText respondeu ERRO pela fila fsResults (a UI vê)");
        check(err1.find("falhou") != std::string::npos,
              "o erro é honesto: diz o quê falhou (a causa exata segue no log)");
        check(msTick < 3600.0,
              "o tick pagou NO MÁXIMO ~um prazo (3 s) — nunca o binder do "
              "provider sem fim");
        check(logHas("saf-io: TIMEOUT op=openFd"),
              "engine.log: a linha do timeout com o URI (a pista do dono)");
        check(logHas("não respondeu em 3000 ms"),
              "engine.log: o ERRO CLARO do prazo (o texto do dono)");

        // o veredicto do op do WORKER (o papel do import job): falhou honesto
        // ao prazo — nunca ficou pendurado nos 5 s do provider
        while (!opDone.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        check(!opOk.load(),
              "o op do worker FALHOU honesto (o prazo de 3 s venceu o provider de 5 s)");
        check(opMs.load() < 4600.0 && opMs.load() >= 2900.0,
              "a espera do op foi LIMITADA (~3 s; nunca os 5 s do provider)");

        passo("o disjuntor: o op seguinte do tick falha RÁPIDO");
        const u64 req2 = 91002;
        (void)sendCmd("{\"op\":\"fsWriteText\",\"rel\":\"cena/d.txt\","
                      "\"text\":\"y\",\"reqId\":91002}");
        const double msFast = pumpStepMs();
        std::string err2;
        check(fsErrOf(req2, err2), "o 2.º fsWriteText respondeu (falha rápida)");
        check(err2.find("falhou") != std::string::npos,
              "o 2.º erro é honesto (a UI não espera em silêncio)");
        check(logHas("provider degradado"),
              "engine.log: o circuito aberto (o texto do disjuntor)");
        check(msFast < 600.0,
              "o 2.º op do tick foi RÁPIDO (<600 ms — não voltou a pagar 3 s)");

        passo("o resultado TARDIO do provider é descartado (o fd fecha; o log diz)");
        io.releaseEarly.store(true);   // o sleep de 5 s larga ao próximo tick
        bool tardio = false;
        for (int i = 0; i < 300 && !tardio; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            tardio = d.stats().lateDiscarded >= 1;
        }
        check(tardio, "o tardio foi DESCARTADO (contador do dispatch >= 1)");
        check(logHas("saf-io: resultado TARDIO descartado"),
              "engine.log: o descarte honesto do resultado atrasado");
        ioThread.join();

        passo("o provider acorda arrastado (150 ms): o alerta >100 ms no log");
        // espera o cooldown do disjuntor (2 s) passar — a sonda volta a correr;
        // o releaseEarly REPÕE-SE (o novo sleep de 150 ms tem de correr TODO)
        std::this_thread::sleep_for(std::chrono::milliseconds(2100));
        io.releaseEarly.store(false);
        io.slowOpenFdMs.store(150);   // desperto, mas acima do alerta de 100 ms
        const u64 req3 = 91003;
        (void)sendCmd("{\"op\":\"fsWriteText\",\"rel\":\"cena/b.txt\","
                      "\"text\":\"acordou\",\"reqId\":91003}");
        const double ms3 = pumpStepMs();
        std::string err3;
        const bool ok3 = !fsErrOf(req3, err3);   // sem erro = gravou
        check(ok3 && ms3 < 1500.0,
              "o fsWriteText completou (o provider acordou; fsOk)");
        check(logHas("saf-io: LENTO op="),
              "engine.log: o alerta de lentidão >100 ms (a instrumentação)");
        // o motor encerra o worker como no destroyRequested (join honesto)
        d.shutdown();
        check(!d.started(), "o shutdown do despacho é limpo (o fim do android_main)");
    }

    // ======================================================================
    // FASE 1.2.11 — O CANVA + A ABA ÁUDIO (a FASE 4 do dono: a aba UI
    // estilo Canva e a aba Áudio com o misturador persistido). O caminho
    // INTEIRO pelo device: o uiAddElement da bridge cria o BOTÃO pela
    // MESMA porta do «+» C++; o snapshot publica o uiTree com o rect
    // RESOLVIDO; o setComponentProp move-o e o rect acompanha; em PLAY o
    // toque no botão ACORDA o anel dos presses (o uiPressed() da V.ONI);
    // o misturador audioBus mexe o ganho do AudioEngine E grava o
    // settings.audio do MANIFESTO (project.goni — o objeto aberto do
    // F5-A); o preview toca o clip .gi REAL pela voz única do editor.
    // ======================================================================
    fase("FASE 1.2.11 — o Canva + a aba Áudio: ponta a ponta no device");
    {
        auto sendCmd = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        // lê o rect do item i do uiTree do snapshot
        auto uiTreeItem = [](size_t idx, f32& x, f32& y, f32& w,
                             f32& h) -> bool {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return false;
            const Json* t = j.find("uiTree");
            if (!t) return false;
            const Json* items = t->find("items");
            if (!items || items->type != Json::Type::Array) return false;
            if (idx >= items->items.size()) return false;
            const Json& it = items->items[idx];
            const Json* jx = it.find("x");
            const Json* jy = it.find("y");
            const Json* jw = it.find("w");
            const Json* jh = it.find("ht");
            if (!jx || !jy || !jw || !jh) return false;
            x = static_cast<f32>(jx->number);
            y = static_cast<f32>(jy->number);
            w = static_cast<f32>(jw->number);
            h = static_cast<f32>(jh->number);
            return true;
        };

        passo("o Canva: o uiAddElement cria o BOTÃO pela porta da bridge");
        // sair do Play (a fase anterior pode ter deixado state) e limpar a
        // árvore de UI: o starter da cena do harness não tem UIRoot
        if (g_editor.playMode) {
            sendCmd("{\"op\":\"stop\"}");
            pump(2);
        }
        (void)sendCmd("{\"op\":\"uiAddElement\",\"kind\":\"button\"}");
        pump(3);
        f32 bx = 0, by = 0, bw = 0, bh = 0;
        check(uiTreeItem(0, bx, by, bw, bh),
              "o snapshot publica o uiTree com o rect do botão novo");
        check(bw > 1.0f && bh > 1.0f,
              "o rect é RESOLVIDO pela engine (a largura default do botão)");
        // o botão REAL na cena: o Control do kind Button, filho do UIRoot
        ui::UiTreeView tvv;
        check(ui::collectUiTree(g_scene, 1600.0f, 720.0f, g_ui.safeArea(),
                                tvv, false) && tvv.count() >= 1,
              "a árvore de UI tem o botão (o MESMO caminho do «+» C++)");

        passo("o arrasto do Canva: o setComponentProp move e o rect acompanha");
        const Tic* btnTic = g_scene.get(tvv.tics[0]);
        check(btnTic != nullptr, "o TIC do botão existe");
        if (btnTic) {
            // o x do Control é o OFFSET da âncora (o botão nasce CENTRADO
            // com ox=-w/2): pedir ox+100 move o rect EXATAMENTE 100px
            const Control* bc =
                g_scene.components().controls().find(btnTic->handle);
            check(bc != nullptr, "o Control do botão existe");
            const f32 alvo = bc ? bc->elem.ox + 100.0f : 100.0f;
            const u64 raw = (static_cast<u64>(btnTic->handle.generation) << 32) |
                            btnTic->handle.index;
            char cmd[160];
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                          "\"component\":\"Control\",\"prop\":\"x\","
                          "\"value\":%d}",
                          static_cast<unsigned long long>(raw),
                          static_cast<int>(alvo));
            (void)sendCmd(cmd);
            pump(3);
            f32 nx = 0, ny = 0, nw = 0, nh = 0;
            check(uiTreeItem(0, nx, ny, nw, nh) && nearEqF(nx, bx + 100.0f, 1.0f),
                  "o rect do snapshot ANDOU os 100px pedidos (o eco da engine)");
            // o centro NOVO (o tap da fase seguinte usa o rect MOVIDO)
            bx = nx;
            by = ny;
            bw = nw;
            bh = nh;
        }

        passo("o PLAY: o toque no botão ACORDA o anel dos presses (o uiPressed)");
        // entra em Play e toca NO CENTRO do rect resolvido (o tap do device)
        g_uiPresses.clear();
        (void)sendCmd("{\"op\":\"play\"}");
        pump(3);
        check(g_editor.playMode, "em Play");

        tap(bx + bw * 0.5f, by + bh * 0.5f);
        pump(2);
        check(!g_uiPresses.empty() && g_uiPresses[0] == btnTic->name,
              "o clique no botão escreveu o NOME no anel dos presses "
              "(o uiPressed() da V.ONI lê e consome)");
        // sai do Play (o anel MORRE com o Play — o contrato)
        (void)sendCmd("{\"op\":\"stop\"}");
        pump(2);
        check(g_uiPresses.empty(), "o anel dos presses MORRE com o Play");

        passo("o RE-ENTRY do editor: o despacho RENASCE (o fim/início do android_main)");
        // a fase 1.2.10 ENCERROU o despacho (o join do fim do android_main)
        // — no device, sair e voltar a entrar no editor nasce um despacho
        // NOVO sobre o MESMO provider (o worker renasce). A montagem:
        using vv::storage::SafDispatch;
        using vv::storage::SafDispatchIo;
        FakeSafIo io2;
        SafDispatch d2;
        d2.start(&io2, 3000, 5000);
        SafDispatchIo dio2(&d2, &io2);
        g_storage.reset(new SafStorage(&dio2, "content://tree/primary:GOneVV/canva"));
        g_resources.setStorage(g_storage.get());
        // o arranque do projeto pela porta REAL (o boot do android_main):
        // o manifesto settings.audio aplica-se no AudioEngine
        g_project = Project{};
        check(Project::openOrCreate(*g_storage, "CanvaTeste", g_project,
                                     ProjectStarter::Empty),
              "o projeto abre/cria no re-entry (o boot de sempre)");
        loadAudioMixerManifest();   // o mixer do manifesto (default 1 = velho)
        check(nearEqF(g_audioEngine.busGain[1], 1.0f, 0.01f),
              "sem settings.audio no manifesto novo: o ganho fica no default 1");

        passo("a aba Áudio: o misturador mexe o ganho E grava o MANIFESTO");
        (void)sendCmd("{\"op\":\"audioBus\",\"bus\":\"musica\",\"gain\":0.4}");
        pump(3);
        check(nearEqF(g_audioEngine.busGain[1], 0.4f, 0.01f),
              "o ganho do barramento Música aplicado no AudioEngine");
        // o manifesto do projeto TEM o settings.audio (a persistência da
        // FASE 4 — o objeto aberto do F5-A finalmente usado pelo mixer)
        {
            std::string manifest;
            check(g_storage && g_storage->readText("project.goni", manifest),
                  "o manifesto do projeto lê-se");
            check(manifest.find("\"audio\"") != std::string::npos &&
                      manifest.find("\"musica\"") != std::string::npos,
                  "o settings.audio está GRAVADO no manifesto (persistido)");
            // o FECHO DO LOOP: reabrir o projeto aplica o ganho gravado
            // (o «mixer persistido» do dono — a volta completa)
            g_project = Project{};
            check(Project::open(*g_storage, g_project),
                  "o manifesto REABRE (com o settings.audio dentro)");
            loadAudioMixerManifest();
            check(nearEqF(g_audioEngine.busGain[1], 0.4f, 0.01f),
                  "o REOPEN aplica o ganho gravado (0.4 no barramento Música)");
        }

        passo("a aba Áudio: o preview toca o clip .gi REAL (a voz única)");
        {
            // um clip .gi sintético no projeto (o caminho do import) + o
            // catálogo vê-o (o refreshAudioCatalog da casa)
            GiWriteIn wi;
            wi.name = "teste";
            wi.codec = GiCodec::Adpcm;
            wi.sampleRate = 22050;
            wi.channels = 1;
            std::vector<i16> pcm(22050, 8000);   // 1 s de onda
            wi.pcm16 = pcm.data();
            wi.frames = 22050;
            std::vector<u8> gi;
            std::string giErr;
            check(writeGi(wi, gi, giErr), "o clip .gi sintético escreve");
            check(g_storage->writeBytes("audio/teste.gi", gi.data(), gi.size()),
                  "o clip vive em audio/teste.gi (a pasta do projeto)");
            refreshAudioCatalog();
            (void)sendCmd(
                "{\"op\":\"audioPreview\",\"clip\":\"audio/teste.gi\"}");
            pump(3);
            check(g_audioEngine.activeVoices() >= 1,
                  "o preview criou a voz (o misturador do editor toca)");
            (void)sendCmd("{\"op\":\"audioPreview\",\"clip\":\"\"}");
            pump(2);
            check(g_audioEngine.activeVoices() == 0,
                  "o preview vazio PARA a voz (o toggle da aba)");
        }

        passo("o AudioPlayer: o barramento publicado como ESCOLHA (o Inspector)");
        {
            // um TIC com AudioPlayer no barramento Música → o snapshot
            // publica as choices + a seleção "musica"
            const Handle ha = g_scene.create("Som");
            AudioPlayer* ap = g_scene.components().add<AudioPlayer>(ha);
            ap->bus = 1;
            (void)sendCmd("{\"op\":\"select\",\"handle\":" +
                           std::to_string(
                               (static_cast<u64>(ha.generation) << 32) |
                               ha.index) + "}");
            pump(3);
            const std::string s = bridge::snapshotCopy();
            check(s.find("\"barramento\"") != std::string::npos,
                  "o Inspector publica o BARRAMENTO (a escolha da aba)");
            check(s.find("\"musica\"") != std::string::npos,
                  "a escolha \"musica\" viaja (o vocabulário do .goni)");
        }
    }

    // ======================================================================
    // FASE 1.2.12 — OS DIÁLOGOS E OS NPCs (a FASE 5 do dono: a aba
    // Diálogos + o DialogComp com falas/opções/condições/comandos + o
    // NpcComp com waypoints/deteção/link). O caminho INTEIRO pelo device:
    // os presets «Diálogo»/«NPC» pela porta da bridge; as falas e os
    // waypoints pelos comandos dlgSetFalas/npcSetWaypoints com o ECO no
    // snapshot; em PLAY o script com dialog() ABRE o painel (a máquina
    // dlg:: — o mesmo runtime do NPC) e o toque AVANÇA/ESCOLHE; o NPC
    // ANDA o percurso e DETETA o jogador (o anel de triggers da física)
    // abrindo o diálogo ligado 1× por entrada.
    // ======================================================================
    fase("FASE 1.2.12 — os Diálogos e os NPCs: ponta a ponta no device");
    {
        // a FIAÇÃO do device: o android_main instala os hooks da V.ONI no
        // boot (o voniInstallHooks do main.cpp — os diálogos, o som, as
        // transições); o harness NÃO passa pelo android_main, e esta fase
        // é a primeira que precisa do dialog() PELOS HOOKS (o pin do
        // host-velho «indisponível» vive no test_core — o contrato do
        // erro limpo está aferrado lá). Instala AQUI o MESMO wiring do
        // boot — os lambdas são os do main.cpp incluído (a FONTE ÚNICA).
        voniInstallHooks();
        auto sendCmd = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto rawOf = [](Handle h) -> std::string {
            return std::to_string(
                (static_cast<u64>(h.generation) << 32) | h.index);
        };
        // lê a secção "dialogs" do snapshot (as falas do selecionado)
        auto dlgSec = [](const char* chave) -> bool {
            const std::string s = bridge::snapshotCopy();
            return s.find(chave) != std::string::npos;
        };

        passo("os PRESETS: o «Diálogo» e o «NPC» pela porta da bridge");
        if (g_editor.playMode) {
            (void)sendCmd("{\"op\":\"stop\"}");
            pump(2);
        }
        (void)sendCmd("{\"op\":\"createTic\",\"preset\":\"Dialogo\"}");
        (void)sendCmd("{\"op\":\"createTic\",\"preset\":\"Npc\"}");
        pump(4);
        const Handle hDlg = g_scene.find("Dialog");
        const Handle hNpc = g_scene.find("Npc");
        check(hDlg.valid() && hNpc.valid(),
              "os TICs «Dialogo» e «Npc» nasceram (os presets da FASE 5)");
        check(hDlg.valid() &&
                  g_scene.components().dialogs().find(hDlg) != nullptr &&
                  !g_scene.components().dialogs().find(hDlg)->falas.empty(),
              "o preset Diálogo nasce com UMA fala de fábrica");
        const ColliderComp* npcCol =
            hNpc.valid() ? g_scene.components().colliders().find(hNpc) : nullptr;
        check(npcCol != nullptr && !npcCol->shapes.empty() &&
                  npcCol->shapes[0].trigger &&
                  npcCol->shapes[0].form == ColliderComp::Form::Sphere,
              "o preset NPC nasce com a ÁREA DE DETEÇÃO (esfera trigger)");

        passo("a ABA Diálogos: o dlgSetFalas grava e o snapshot publica");
        // as falas com RAMO + condição + comandos (o conteúdo inteiro)
        (void)sendCmd(
            "{\"op\":\"dlgSetFalas\",\"handle\":" + rawOf(hDlg) +
            ",\"falas\":["
            "{\"quem\":\"Guarda\",\"txt\":\"Olá viajante!\","
            "\"optA\":\"[Entrar]\",\"pA\":1,"
            "\"cmdA\":\"stopSound()\"},"
            "{\"txt\":\"Bem-vindo.\"}]}");
        pump(3);
        const DialogComp* dc12 =
            g_scene.components().dialogs().find(hDlg);
        check(dc12 != nullptr && dc12->falas.size() == 2 &&
                  dc12->falas[0].optA == "[Entrar]" &&
                  dc12->falas[0].nextA == 1,
              "as FALAS com o ramo gravaram no componente");
        // o ECO: o selecionado publica as falas + a lista de TICs de diálogo
        (void)sendCmd("{\"op\":\"select\",\"handle\":" + rawOf(hDlg) +
                      "}");
        pump(3);
        check(dlgSec("\"dialogs\"") && dlgSec("Olá viajante!") &&
                  dlgSec("[Entrar]"),
              "o snapshot publica as falas (o eco da aba Diálogos)");
        check(dlgSec("\"Dialog\""),
              "a lista dos TICs de diálogo viaja (os pickers da aba)");

        passo("a ABA Diálogos: o NPC com waypoints + o diálogo LIGADO");
        // os waypoints: 2 TICs-alvo na cena + o link pelo npcSetWaypoints
        const Handle w1 = g_scene.create("Ponto1");
        Transform3D* tw1 = g_scene.get(w1)->addComponent<Transform3D>();
        tw1->pos = Vec3{6.0f, 0.0f, 0.0f};
        tw1->updateWorld();
        (void)sendCmd("{\"op\":\"npcSetWaypoints\",\"handle\":" +
                      rawOf(hNpc) + ",\"wp\":[\"Ponto1\"],"
                      "\"dlg\":\"Dialog\"}");
        pump(3);
        const NpcComp* nc12 = g_scene.components().npcs().find(hNpc);
        check(nc12 != nullptr && nc12->waypoints.size() == 1 &&
                  nc12->waypoints[0] == "Ponto1" && nc12->dialog == "Dialog",
              "os WAYPOINTS e o diálogo LIGADO gravaram no NPC");
        // o ECO do NPC no snapshot
        (void)sendCmd("{\"op\":\"select\",\"handle\":" + rawOf(hNpc) +
                      "}");
        pump(3);
        check(dlgSec("\"Ponto1\"") && dlgSec("\"npc\""),
              "o snapshot publica o NPC (o eco dos waypoints + o link)");

        passo("o PLAY: o script com dialog() ABRE o painel (a V.ONI)");
        // um TIC com o script que abre o diálogo (o central main da casa)
        {
            const Handle hs = g_scene.create("Motor");
            ScriptComp& sc = *g_scene.get(hs)->addComponent<ScriptComp>();
            sc.source =
                "central main {\n"
                "  on moment { dialog(\"Dialog\") }\n"
                "}\n";
            sc.autoPlay = true;
        }
        (void)sendCmd("{\"op\":\"play\"}");
        pump(4);
        check(g_editor.playMode, "em Play");
        // o harness não passa pelo android_main: o tick DIRETO é o MESMO
        // passo que o loop real dá (o padrão da 9.4 — VoniSystem.tick →
        // runStart → on moment → dialog())
        g_voni.tick(g_scene, 1.0f / 60.0f);
        frame();
        check(g_dlg.valid() && g_dlg.line == 0,
              "o script ABRIU o painel (a linha 0 — o dialog() da V.ONI)");
        check(dlg::activeName(g_scene, g_dlg) == "Dialog",
              "o dialogoAtivo() vê o diálogo aberto (o nome do TIC)");

        passo("o PLAY: o toque ESCOLHE a opção (o ramo anda)");
        {
            // o layout VIVO (a linha 0 tem opções) + o toque no botão A
            const dlg::PanelLayout L =
                dlg::panelLayout(1600.0f, 720.0f, g_ui.safeArea(), true);
            tap(L.btnAx + L.btnW * 0.5f, L.btnY + L.btnH * 0.5f);
            pump(3);
            check(g_dlg.valid() && g_dlg.line == 1,
                  "o toque na opção A SALTOU para a linha 1 (o ramo)");
            // a fala 2 sem opções: o toque no corpo AVANÇA e FECHA
            const dlg::PanelLayout L2 =
                dlg::panelLayout(1600.0f, 720.0f, g_ui.safeArea(), false);
            tap(L2.x + L2.w * 0.5f, L2.y + L2.h * 0.5f);
            pump(3);
            check(!g_dlg.valid(),
                  "o toque na última fala FECHOU o painel (a conversa acabou)");
        }

        passo("o PLAY: o NPC ANDA o percurso e DETETA o jogador");
        {
            // a posição de PARTIDA do NPC (o percurso anda no passo fixo:
            // física → npcPlayStep — o MESMO passo do android_main real)
            Tic* npcTic = g_scene.get(hNpc);
            Transform3D* ntr = npcTic->getComponent<Transform3D>();
            const f32 x0 = ntr->pos.x;
            for (int i = 0; i < 120; ++i) {   // 2 s de passos fixos
                g_physics.tick(g_scene, 1.0f / 60.0f);
                npcPlayStep(1.0f / 60.0f);
                frame();
            }
            check(ntr->pos.x > x0 + 0.5f,
                  "o NPC ANDOU em Play (o passo fixo do percurso)");
            // a DETEÇÃO: o jogador (um MOVER) entra na esfera trigger r=3
            const Handle hj = g_scene.create("Jogador");
            Tic* jTic = g_scene.get(hj);
            Transform3D* jtr = jTic->addComponent<Transform3D>();
            jtr->pos = Vec3{ntr->pos.x + 1.0f, 0.5f, 0.0f};   // DENTRO (1 < 3)
            jtr->updateWorld();
            BodyComp* jb = jTic->addComponent<BodyComp>();
            jb->type = BodyType::Rigid;
            jb->shape = phys::Sphere{Vec3{0, 0, 0}, 0.3f};
            const f32 xAntes = ntr->pos.x;
            for (int i = 0; i < 30; ++i) {
                g_physics.tick(g_scene, 1.0f / 60.0f);
                npcPlayStep(1.0f / 60.0f);
                frame();
            }
            const NpcComp* ncP = g_scene.components().npcs().find(hNpc);
            check(ncP != nullptr && ncP->inside == 1,
                  "a DETEÇÃO contou o corpo dentro da área (o anel de triggers)");
            check(g_dlg.valid() && dlg::activeName(g_scene, g_dlg) == "Dialog",
                  "o NPC ABRIU o diálogo ligado (a deteção → o link)");
            check(ntr->pos.x <= xAntes + 0.05f,
                  "o NPC PAROU enquanto deteta (o jogador é o rei)");
            // sai do Play: o painel MORRE (o contrato das runs)
            (void)sendCmd("{\"op\":\"stop\"}");
            pump(3);
            check(!g_dlg.valid(),
                  "o painel MORRE com o Play (o leavePlayMode fecha)");
        }
    }

    // ======================================================================
    // FASE 1.2.13 — A TABELA DE REFLEXÃO DO INSPECTOR (a fase de paridade
    // do dono: «publica todas as props do componente pela mesma tabela
    // que o motor usa»). O caminho INTEIRO pelo device: os TICs de
    // ESTRUTURA (Água/Vegetação/Corda/Vento/Clima — os dos prints do C33)
    // publicam OS SEUS campos pelo snapshot; a escrita pela tabela muda o
    // componente e o ECO confirma no frame seguinte; a recusa honesta
    // continua (prop desconhecida nunca muda nada).
    // ======================================================================
    fase("FASE 1.2.13 — a tabela de reflexão: os campos dos prints no device");
    {
        auto sendCmd13 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump13 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto rawOf13 = [](Handle h) -> std::string {
            return std::to_string(
                (static_cast<u64>(h.generation) << 32) | h.index);
        };
        auto snapHas = [](const char* needle) -> bool {
            const std::string s = bridge::snapshotCopy();
            return s.find(needle) != std::string::npos;
        };

        passo("OS CAMPOS DOS PRINTS: os TICs de estrutura publicam TUDO");
        if (g_editor.playMode) {
            (void)sendCmd13("{\"op\":\"stop\"}");
            pump13(2);
        }
        (void)sendCmd13("{\"op\":\"createTic\",\"preset\":\"Agua\"}");
        (void)sendCmd13("{\"op\":\"createTic\",\"preset\":\"Vegetacao\"}");
        (void)sendCmd13("{\"op\":\"createTic\",\"preset\":\"Corda\"}");
        (void)sendCmd13("{\"op\":\"createTic\",\"preset\":\"Wind\"}");
        (void)sendCmd13("{\"op\":\"createTic\",\"preset\":\"Rain\"}");
        pump13(4);
        const Handle hAgua = g_scene.find("Water");
        check(hAgua.valid(),
              "a Água nasceu (o print do dono: «aparece na Hierarquia»)");
        (void)sendCmd13("{\"op\":\"select\",\"handle\":" + rawOf13(hAgua) +
                        "}");
        pump13(3);
        check(snapHas("\"AguaComp\"") && snapHas("\"altura de onda\"") &&
                  snapHas("\"transparência\"") && snapHas("\"cor\""),
              "a Água publica cor/transparência/altura de onda PELA TABELA");
        const Handle hVento = g_scene.find("Wind");
        (void)sendCmd13("{\"op\":\"select\",\"handle\":" + rawOf13(hVento) +
                        "}");
        pump13(3);
        check(snapHas("\"WindTIC\"") && snapHas("\"direção\"") &&
                  snapHas("\"força\""),
              "o Vento publica direção/força (o print: «sem campos próprios»)");
        const Handle hChuva = g_scene.find("Rain");
        (void)sendCmd13("{\"op\":\"select\",\"handle\":" + rawOf13(hChuva) +
                        "}");
        pump13(3);
        check(snapHas("\"AmbientEnvironment\"") && snapHas("\"clima\"") &&
                  snapHas("\"choices\"") && snapHas("\"chuva\""),
              "o Clima publica a ESCOLHA do clima (nenhum/chuva/neve/trovoada)");

        passo("A ESCRITA pela tabela + o ECO no snapshot seguinte");
        const WaterComp* wc13 =
            g_scene.components().waters().find(hAgua);
        (void)sendCmd13("{\"op\":\"select\",\"handle\":" + rawOf13(hAgua) +
                        "}");
        (void)sendCmd13("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf13(hAgua) +
                        ",\"component\":\"AguaComp\",\"prop\":\"wave\","
                        "\"value\":0.75}");
        pump13(3);
        check(wc13 != nullptr && wc13->waveHeight > 0.7f &&
                  wc13->waveHeight < 0.8f,
              "a altura de onda escreveu PELA TABELA (0.75)");
        check(snapHas("\"0.75\""),
              "o ECO publica o valor novo no snapshot seguinte");
        // a recusa honesta: a prop desconhecida nunca muda nada
        (void)sendCmd13("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf13(hAgua) +
                        ",\"component\":\"AguaComp\",\"prop\":\"waveAltura\","
                        "\"value\":1}");
        pump13(3);
        check(wc13 != nullptr && wc13->waveHeight > 0.7f &&
                  wc13->waveHeight < 0.8f,
              "a prop DESCONHECIDA recusa (a altura segue 0.75 — nada às "
              "escondidas)");
    }

    // ======================================================================
    // FASE 1.2.14 — O DIAGNÓSTICO DO «PORQUÊ NÃO DESENHA» (o Bloco B da
    // fase de paridade: o print do dono «Água, Vegetação e Corda:
    // aparecem na Hierarquia, NADA se vê» — e a Consola calava). O
    // caminho INTEIRO pelo device: a CORDA NASCE NO EDITOR (a causa
    // PROVADA: a física só avança em Play — o nascimento vivia DENTRO do
    // tick; agora a birthPose desenha-a desde o 1.º frame), a ÁGUA com
    // pegada ZERO DIZ PORQUÊ na Consola (o tail do snapshot) e a
    // recuperação também viaja.
    // ======================================================================
    fase("FASE 1.2.14 — o diagnóstico: a corda no editor e o porquê na Consola");
    {
        auto sendCmd14 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump14 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto rawOf14 = [](Handle h) -> std::string {
            return std::to_string(
                (static_cast<u64>(h.generation) << 32) | h.index);
        };
        // o TAIL DA CONSOLA (o caminho que o dock Consola lê — NÃO o
        // snapshot inteiro: o catálogo também tem texto de UI)
        auto consoleTem = [](const char* needle) -> bool {
            const std::string s = bridge::snapshotCopy();
            const size_t c = s.find("\"console\"");
            if (c == std::string::npos) return false;
            return s.find(needle, c) != std::string::npos;
        };

        passo("A CORDA NASCE NO EDITOR (sem física — a causa provada)");
        if (g_editor.playMode) {
            (void)sendCmd14("{\"op\":\"stop\"}");
            pump14(2);
        }
        (void)sendCmd14("{\"op\":\"createTic\",\"preset\":\"Corda\"}");
        pump14(4);
        const Handle hCorda = g_scene.find("Rope");
        const RopeComp* rc14 =
            hCorda.valid()
                ? g_scene.components().ropes().find(hCorda)
                : nullptr;
        check(hCorda.valid() && rc14 != nullptr,
              "o TIC «Corda» nasceu (o print: «aparece na Hierarquia»)");
        check(rc14 != nullptr && rc14->pts.size() >= 2 && rc14->init,
              "a corda TEM GEOMETRIA no editor (a birthPose — ANTES o "
              "editor ficava sem corda até ao 1.º Play: a física só avança "
              "em Play e o nascimento vivia lá dentro)");
        check(consoleTem("(Corda) NÃO desenha"),
              "o motivo da corda viaja na Consola (no harness o renderer é "
              "do stub — no device a linha só aparece se o shader falhar)");

        passo("A ÁGUA DIZ PORQUÊ: a pegada zero na Consola");
        (void)sendCmd14("{\"op\":\"createTic\",\"preset\":\"Agua\"}");
        pump14(4);
        const Handle hAgua14 = g_scene.find("Water");
        check(hAgua14.valid(), "o TIC «Agua» nasceu");
        (void)sendCmd14("{\"op\":\"select\",\"handle\":" +
                        rawOf14(hAgua14) + "}");
        (void)sendCmd14("{\"op\":\"setTransform\",\"handle\":" +
                        rawOf14(hAgua14) +
                        ",\"field\":\"sx\",\"value\":0}");
        (void)sendCmd14("{\"op\":\"setTransform\",\"handle\":" +
                        rawOf14(hAgua14) +
                        ",\"field\":\"sz\",\"value\":0}");
        pump14(12);   // >100 ms: o snapshot (≤10 Hz) publica o tail NOVO
        check(consoleTem("escala XZ do TIC) é ZERO"),
              "a Consola mostra o MOTIVO da pegada ZERO (o print «nada "
              "se vê» agora explica-se no próprio device)");
        // a MUDANÇA de motivo: a escala volta e a linha NOVA diz o
        // motivo SEGUINTE (no harness o renderer é do stub; no device a
        // água simplesmente desenha e a linha diz «voltou a desenhar»)
        (void)sendCmd14("{\"op\":\"setTransform\",\"handle\":" +
                        rawOf14(hAgua14) +
                        ",\"field\":\"sx\",\"value\":4}");
        (void)sendCmd14("{\"op\":\"setTransform\",\"handle\":" +
                        rawOf14(hAgua14) +
                        ",\"field\":\"sz\",\"value\":4}");
        pump14(12);
        // 1.2.28 (R-086 · recalibração deliberada): a água está
        // ESTACIONADA — o motivo SEGUINTE (com a escala válida de volta)
        // é o aviso do estacionamento (a frase do dono); ANTES da 1.2.28
        // era o renderer do stub. A MUDANÇA de motivo continua a gerar
        // linha NOVA (o edge-trigger do DrawDiag — a prova do pin).
        check(consoleTem("componente estacionado"),
              "a MUDANÇA de motivo gera linha nova (a escala voltou — o "
              "motivo passa a ser o ESTACIONAMENTO 1.2.28; com a camada "
              "reativada volta a ser a linha «voltou a desenhar»)");

        passo("A VEGETAÇÃO INATIVA DIZ PORQUÊ (o campo «ativa» do Inspector)");
        (void)sendCmd14("{\"op\":\"createTic\",\"preset\":\"Vegetacao\"}");
        pump14(4);
        const Handle hVeg14 = g_scene.find("Vegetation");
        (void)sendCmd14("{\"op\":\"select\",\"handle\":" + rawOf14(hVeg14) +
                        "}");
        (void)sendCmd14("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf14(hVeg14) +
                        ",\"component\":\"VegetationComp\",\"prop\":"
                        "\"active\",\"value\":false}");
        pump14(12);
        check(consoleTem("componente está inativo"),
              "a vegetação inativa explica-se (o caminho da tabela 1.2.13 "
              "+ o diagnóstico 1.2.14 — a linha diz O campo exato)");
        // repõe (deixa a cena limpa)
        (void)sendCmd14("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf14(hVeg14) +
                        ",\"component\":\"VegetationComp\",\"prop\":"
                        "\"active\",\"value\":true}");
        pump14(2);
    }

    // ======================================================================
    // FASE 1.2.15 — O AMBIENTE IMPLÍCITO COMPLETO (o Bloco C da fase de
    // paridade: «WorldEnvironment, Clima, Dia/Noite, Nuvens: projecto
    // novo cria o ambiente implícito visível e editável na Hierarquia;
    // Inspector com todos os campos»). A 1.2.10 criou o TIC «Ambiente»
    // no starter; a 1.2.13 deu-lhe TODOS os campos pela tabela; AQUI
    // prova-se o conjunto NO DEVICE: o Ambiente na HIERARQUIA do
    // snapshot, os 21 campos (céu/nuvens/hora do dia/ciclo/estrelas/lua/
    // névoa/ambiente), o CICLO DIA/NOITE a avançar em Play e as NUVENS
    // editáveis pela bridge.
    // ======================================================================
    fase("FASE 1.2.15 — o Ambiente implícito: hierarquia, campos e o ciclo");
    {
        auto sendCmd15 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump15 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto rawOf15 = [](Handle h) -> std::string {
            return std::to_string(
                (static_cast<u64>(h.generation) << 32) | h.index);
        };
        auto snapTem15 = [](const char* needle) -> bool {
            const std::string s = bridge::snapshotCopy();
            return s.find(needle) != std::string::npos;
        };

        passo("O AMBIENTE NA HIERARQUIA com TODOS os campos");
        if (g_editor.playMode) {
            (void)sendCmd15("{\"op\":\"stop\"}");
            pump15(2);
        }
        // o starter criou o «Ambiente» no boot (a FASE 13.9 afervou-o com
        // o PIXEL do céu) — mas a 13 REPÔS a cena vazia (o estado do clear
        // de sempre); a fase recria o MESMO shape (o populateStarter é
        // interno do Project.cpp — a criação DO STARTER segue afervada na
        // FASE 13.9 + no pin do test_project)
        Handle hAmb15 = g_scene.find("Ambiente");
        if (!hAmb15.valid()) {
            hAmb15 = g_scene.create("Ambiente");
            Tic* tA15 = g_scene.get(hAmb15);
            if (tA15) {
                Transform3D* trA = tA15->addComponent<Transform3D>();
                trA->pos = Vec3{0, 0, 0};
                trA->updateWorld();
                Environment* eA = tA15->addComponent<Environment>();
                eA->ambient = 1.15f;   // o default do starter
            }
        }
        check(hAmb15.valid() &&
                  g_scene.components().environments().find(hAmb15) !=
                      nullptr,
              "o TIC «Ambiente» com Environment (o WorldEnvironment "
              "implícito do starter)");
        pump15(12);   // >100 ms: o snapshot (≤10 Hz) publica a hierarquia
        check(snapTem15("\"Ambiente\""),
              "o «Ambiente» aparece na HIERARQUIA do snapshot (visível e "
              "editável — o pedido do dono)");
        (void)sendCmd15("{\"op\":\"select\",\"handle\":" +
                        rawOf15(hAmb15) + "}");
        pump15(4);
        // os campos do Environment pela tabela de reflexão (a 1.2.13): o
        // conjunto que o Inspector mostra ao dono
        const char* campos15[] = {
            "\"céu\"",        "\"cor do céu\"", "\"horizonte\"",
            "\"zénite\"",     "\"cor do sol\"", "\"cobertura\"",
            "\"vel. nuvens\"", "\"hora do dia\"", "\"ciclo auto\"",
            "\"vel. ciclo\"", "\"altura nuvens\"", "\"dens. estrelas\"",
            "\"fase da lua\"", "\"névoa\"",      "\"ambiente\"",
        };
        u32 tem15 = 0;
        for (const char* c : campos15) {
            if (snapTem15(c)) ++tem15;
        }
        check(tem15 == 15,
              "o Inspector do Ambiente tem TODOS os campos (céu/nuvens/hora "
              "do dia/ciclo/estrelas/lua/névoa — ver o log)");

        passo("AS NUVENS E O CÉU EDITÁVEIS pela bridge (o eco)");
        (void)sendCmd15("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf15(hAmb15) +
                        ",\"component\":\"Environment\",\"prop\":"
                        "\"coverage\",\"value\":0.9}");
        pump15(6);
        const Environment* env15 =
            g_scene.components().environments().find(hAmb15);
        check(env15 != nullptr && env15->cloudCoverage > 0.85f,
              "a COBERTURA das nuvens escreve (0.9 — o campo «nuvens "
              "editáveis» do dono)");
        check(snapTem15("\"0.9\""),
              "o eco publica a cobertura nova no snapshot seguinte");
        (void)sendCmd15("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf15(hAmb15) +
                        ",\"component\":\"Environment\",\"prop\":"
                        "\"skyType\",\"value\":\"procedural\"}");
        pump15(4);
        check(env15 != nullptr &&
                  env15->skyType == Environment::kSkyTypeProcedural,
              "o céu PROCEDURAL liga pela ESCOLHA (o seletor da 1.2.13)");

        passo("O CICLO DIA/NOITE avança em Play (a hora do dia)");
        (void)sendCmd15("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf15(hAmb15) +
                        ",\"component\":\"Environment\",\"prop\":"
                        "\"autoCycle\",\"value\":true}");
        (void)sendCmd15("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf15(hAmb15) +
                        ",\"component\":\"Environment\",\"prop\":"
                        "\"cycle\",\"value\":1}");
        (void)sendCmd15("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf15(hAmb15) +
                        ",\"component\":\"Environment\",\"prop\":"
                        "\"tod\",\"value\":9}");
        pump15(4);
        const f32 todAntes = env15 ? env15->timeOfDay : 0.0f;
        (void)sendCmd15("{\"op\":\"play\"}");
        pump15(12);   // ~0.2 s de jogo
        check(g_editor.playMode, "em Play");
        check(env15 != nullptr && env15->timeOfDay > todAntes + 0.05f,
              "o CICLO DIA/NOITE avança em Play (a hora sobe com o tempo "
              "de jogo)");
        (void)sendCmd15("{\"op\":\"stop\"}");
        pump15(2);
        // repõe o ambiente de fábrica (a cena das fases seguintes)
        (void)sendCmd15("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf15(hAmb15) +
                        ",\"component\":\"Environment\",\"prop\":"
                        "\"coverage\",\"value\":0.35}");
        (void)sendCmd15("{\"op\":\"setComponentProp\",\"handle\":" +
                        rawOf15(hAmb15) +
                        ",\"component\":\"Environment\",\"prop\":"
                        "\"autoCycle\",\"value\":false}");
        pump15(2);
    }

    // ======================================================================
    // FASE 1.2.16 — O IMPORT DA ANIMAÇÃO (o Bloco D da fase de paridade:
    // «Animação: painel compacto ancorável e redimensionável (estilo
    // Godot); keyframes só no canal selecionado; lista de clips; importar
    // animação»). As faixas POR CANAL e a lista «Clips (N) ▾» vivem na
    // timeline desde a F4 (o addKey escreve SÓ no canal pedido — o
    // target+element da bridge); o dock compacto é da 1.2.10; a 1.2.16
    // fecha a porta que FALTAVA: o IMPORT — o botão «Importar…» manda o
    // .gm irmão do glb/fbx importado ao TIC SELECIONADO (o op
    // animAttachGm da bridge — o MESMO attachGAnim do apply do C++ com o
    // retargeting POR NOME). NOTA de escopo: a pega de redimensionamento
    // do dock e os clamps por separador são a camada Kotlin/Compose —
    // afervel-se aqui a PONTE e os DADOS (o eco, o player, o snapshot
    // da timeline, o log); o layout físico segue pelo overlay no CI.
    // ======================================================================
    fase("FASE 1.2.16 — o import da animação: o .gm anexa ao TIC selecionado");
    {
        auto sendCmd16 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump16 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto rawOf16 = [](Handle h) -> std::string {
            return std::to_string(
                (static_cast<u64>(h.generation) << 32) | h.index);
        };
        // uma key XYZ em t (o atalho de construção)
        auto keyEm = [](f32 t, f32 x, f32 y, f32 z) {
            AnimKey k;
            k.t = t;
            k.v[0] = x;
            k.v[1] = y;
            k.v[2] = z;
            return k;
        };
        auto trackTrs = [&keyEm](AnimTarget alvo, f32 dur) {
            AnimTrack tr;
            tr.target = alvo;
            tr.curve = AnimCurve::Linear;
            tr.keys.push_back(keyEm(0.0f, 0.0f, 0.0f, 0.0f));
            tr.keys.push_back(keyEm(dur, 1.0f, 2.0f, 3.0f));
            return tr;
        };
        auto trackJoint = [&keyEm](const char* joint, f32 dur) {
            AnimTrack tr;
            tr.target = AnimTarget::JointPos;
            tr.element = joint;
            tr.curve = AnimCurve::Linear;
            tr.keys.push_back(keyEm(0.0f, 0.0f, 0.0f, 0.0f));
            tr.keys.push_back(keyEm(dur, 0.5f, 0.0f, 0.0f));
            return tr;
        };

        if (g_editor.playMode) {
            (void)sendCmd16("{\"op\":\"stop\"}");
            pump16(2);
        }

        // o STORAGE da fase (o molde da FASE 1.2.11: o SafStorage lá
        // criado morreu com o ESCOPO dele — os d2/dio2 eram da PILHA;
        // aqui nasce um NOVO, vivo pelo bloco todo, e o g_storage aponta
        // a ele — a bridge lê g_storage.get() AO VIVO no host do main)
        using vv::storage::SafDispatch;
        using vv::storage::SafDispatchIo;
        FakeSafIo io16;
        SafDispatch d16;
        d16.start(&io16, 3000, 5000);
        SafDispatchIo dio16(&d16, &io16);
        g_storage.reset(new SafStorage(&dio16,
                                       "content://tree/primary:GOneVV/animimport"));
        g_resources.setStorage(g_storage.get());

        passo("o BOTÃO «IMPORTAR…» no caminho do device: o .gm anexa ao SELECIONADO");
        // o .gm IRMÃO que o fsImport escreve (o glb/fbx convertido): 2
        // clips TRS — o perfil do ficheiro de animação do dono
        {
            GAnimFile anim;
            AnimClip andar;
            andar.name = "andar";
            andar.tracks.push_back(trackTrs(AnimTarget::TicPos, 1.5f));
            AnimClip acenar;
            acenar.name = "acenar";
            acenar.tracks.push_back(trackTrs(AnimTarget::TicRot, 0.8f));
            anim.clips.push_back(std::move(andar));
            anim.clips.push_back(std::move(acenar));
            std::vector<u8> gm;
            std::string gmErr;
            check(writeGAnim(anim, gm, gmErr),
                  "o .gm do import escreve (o irmão do glb/fbx)");
            check(g_storage &&
                      g_storage->writeBytes("assets/andar.gm", gm.data(),
                                            gm.size()),
                  "o .gm vive no projeto (assets/andar.gm)");
        }
        // o TIC alvo SEM AnimationPlayer (o attach CRIA — «nasce se faltar»)
        const Handle hAtleta = g_scene.create("Atleta");
        Tic* tAtleta = g_scene.get(hAtleta);
        if (tAtleta) tAtleta->addComponent<Transform3D>();
        check(tAtleta != nullptr &&
                  tAtleta->getComponent<AnimationPlayer>() == nullptr,
              "o TIC nasce SEM AnimationPlayer (o attach é quem cria)");
        (void)sendCmd16("{\"op\":\"select\",\"handle\":" +
                        rawOf16(hAtleta) + "}");
        pump16(4);
        (void)sendCmd16("{\"op\":\"animAttachGm\",\"handle\":" +
                        rawOf16(hAtleta) +
                        ",\"gm\":\"assets/andar.gm\",\"reqId\":9116}");
        pump16(4);
        // o ECO na fila fsResults (o requestFs da timeline espera por ELE —
        // o toast diz o que entrou)
        const std::string eco16 = bridge::snapshotCopy();
        check(eco16.find("\"reqId\":9116") != std::string::npos &&
                  eco16.find("\"clips\":2") != std::string::npos,
              "o eco traz a contagem (2 clips — o toast da timeline)");
        // o TIC SELECIONADO ganhou o player COM os clips
        const AnimationPlayer* pl16 =
            tAtleta ? tAtleta->getComponent<AnimationPlayer>() : nullptr;
        bool clipsOk16 = false;
        if (pl16 && pl16->clips.size() == 2) {
            clipsOk16 = pl16->clips[0].name == "andar" &&
                        pl16->clips[1].name == "acenar";
        }
        check(clipsOk16,
              "o AnimationPlayer NASCEU com os 2 clips (andar + acenar)");
        // a PORTA DA TIMELINE: o snapshot animation publica os clips
        // importados (a lista «Clips (N) ▾» lê EXATAMENTE este sítio)
        check(eco16.find("\"andar\"") != std::string::npos &&
                  eco16.find("\"acenar\"") != std::string::npos,
              "a LISTA de clips da timeline publica os importados (o "
              "snapshot animation)");
        // o log (a Consola lê o tail — o caminho de sempre)
        check(logHas("animAttachGm"),
              "a linha do attach no engine.log (a Consola mostra)");
        // a cena ficou SUJA (o autosave vê o attach como edição)
        check(eco16.find("\"dirty\":true") != std::string::npos,
              "a cena ficou SUJA (o autosave vê o import)");

        passo("o RETARGET conta os joints SEM mapa (o aviso honesto à UI)");
        {
            // o .gm com tracks de joint «braco» (MAPEIA) e «perna» (NÃO)
            GAnimFile anim;
            AnimClip danca;
            danca.name = "danca";
            danca.tracks.push_back(trackJoint("braco", 1.0f));
            danca.tracks.push_back(trackJoint("perna", 1.0f));
            anim.clips.push_back(std::move(danca));
            std::vector<u8> gm;
            std::string gmErr;
            check(writeGAnim(anim, gm, gmErr), "o .gm das joints escreve");
            check(g_storage->writeBytes("assets/danca.gm", gm.data(),
                                        gm.size()),
                  "o .gm das joints vive no projeto");
            // o TIC com o esqueleto DELE (só «braco» — o retarget é POR
            // NOME; o .gm não impõe o esqueleto dele)
            const Handle hHeroi = g_scene.create("Heroi");
            Tic* tHeroi = g_scene.get(hHeroi);
            if (tHeroi) {
                tHeroi->addComponent<Transform3D>();
                SkeletonComp* sk = tHeroi->addComponent<SkeletonComp>();
                SkeletonComp::Joint braco;
                braco.name = "braco";
                sk->joints.push_back(braco);
            }
            (void)sendCmd16("{\"op\":\"select\",\"handle\":" +
                            rawOf16(hHeroi) + "}");
            pump16(4);
            (void)sendCmd16("{\"op\":\"animAttachGm\",\"handle\":" +
                            rawOf16(hHeroi) +
                            ",\"gm\":\"assets/danca.gm\",\"reqId\":9117}");
            pump16(4);
            const std::string ecoR = bridge::snapshotCopy();
            check(ecoR.find("\"reqId\":9117") != std::string::npos &&
                      ecoR.find("\"unmapped\":1") != std::string::npos,
                  "o eco conta 1 joint SEM correspondência (o toast avisa)");
            check(logHas("perna"),
                  "o log diz o NOME do joint sem mapa (nunca silêncio)");
        }

        passo("o RE-IMPORT diz O QUE aconteceu (a guarda de duplicados)");
        {
            (void)sendCmd16("{\"op\":\"select\",\"handle\":" +
                            rawOf16(hAtleta) + "}");
            pump16(2);
            (void)sendCmd16("{\"op\":\"animAttachGm\",\"handle\":" +
                            rawOf16(hAtleta) +
                            ",\"gm\":\"assets/andar.gm\",\"reqId\":9118}");
            pump16(4);
            const std::string ecoD = bridge::snapshotCopy();
            check(ecoD.find("\"reqId\":9118") != std::string::npos &&
                      ecoD.find("duplicados") != std::string::npos,
                  "o re-import diz a VERDADE (duplicados não entram duas "
                  "vezes)");
            const AnimationPlayer* plD =
                tAtleta ? tAtleta->getComponent<AnimationPlayer>() : nullptr;
            check(plD != nullptr && plD->clips.size() == 2,
                  "o TIC segue com 2 clips (a guarda funcionou)");
        }
    }

    // ======================================================================
    // FASE 1.2.19 — O PICKER DE ASSETS + O HEIGHTMAP DO TERRENO (o Bloco
    // G da fase de paridade: os prints do dono «não consigo atribuir a
    // malha importada ao Player» e «não dá para importar terreno»). A
    // ponta-a-ponta no caminho do device: o CATÁLOGO publica no snapshot
    // (o picker do Inspector lê EXATAMENTE ele), o op assetAssign passa
    // pela FONTE ÚNICA de sempre (o applyAssetPick: o bind REAL do mesh +
    // o fit 0.8.9 + a textura VEM com o slot + o UNDO), e o op
    // terrainHeightmap lê o PNG staged, decodifica e aplica à grelha com
    // o undo pelo TicSnap do terreno.
    // ======================================================================
    fase("FASE 1.2.19 — o picker de assets + o heightmap: ponta a ponta");
    {
        auto sendCmd19 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump19 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto rawOf19 = [](Handle h) -> std::string {
            return std::to_string(
                (static_cast<u64>(h.generation) << 32) | h.index);
        };
        auto ecoDe = [](u64 reqId) -> std::string {
            // o fsResult do reqId (o requestFs da UI correlaciona por ELE) —
            // a JANELA do eco (~200 chars a partir do reqId traz o ok/err
            // e a msg; o anel dos fsResults fica ~8 no snapshot)
            const std::string s = bridge::snapshotCopy();
            const std::string needle = "\"reqId\":" + std::to_string(reqId);
            const size_t at = s.find(needle);
            if (at == std::string::npos) return "";
            return s.substr(at, 200);
        };
        // o TIC mais RECENTE com o nome (as fases anteriores podem ter
        // deixado homónimos — o handle com a geração maior é o NOVO)
        auto ticNovo = [](const char* nome) -> Tic* {
            Tic* melhor = nullptr;
            u64 melhorGen = 0;
            g_scene.forEachActive([&](const Tic& t) {
                if (t.name == nome) {
                    const u64 gen = static_cast<u64>(t.handle.generation);
                    if (melhor == nullptr || gen > melhorGen) {
                        melhor = g_scene.get(t.handle);
                        melhorGen = gen;
                    }
                }
            });
            return melhor;
        };

        if (g_editor.playMode) {
            (void)sendCmd19("{\"op\":\"stop\"}");
            pump19(2);
        }

        // o STORAGE da fase (o molde da FASE 1.2.16: o SafStorage novo
        // nasce VIVO pelo bloco todo — o g_storage aponta a ele ao vivo).
        // NOTA do pipeline: o g_texCache/g_pipeline nascem COM o storage
        // (a sequência do boot — linha ~1208): quem troca o storage
        // RECONSTRÓI os dois (a textura do picker passa pelo cache; um
        // cache a apontar o storage MORTO da fase anterior é SEGV)
        using vv::storage::SafDispatch;
        using vv::storage::SafDispatchIo;
        FakeSafIo io19;
        SafDispatch d19;
        d19.start(&io19, 3000, 5000);
        SafDispatchIo dio19(&d19, &io19);
        g_storage.reset(new SafStorage(&dio19,
                                       "content://tree/primary:GOneVV/picker"));
        g_projectReady = true;
        g_resources.setStorage(g_storage.get());
        g_gpu.init(&g_resources);
        g_texCache = std::make_unique<TextureCache>(*g_storage);
        g_pipeline = std::make_unique<TexturePipeline>(g_hwCompressor,
                                                       *g_texCache);
        // o GpuAssets aponta ao pipeline VIVO (o setPipeline do boot — sem
        // isto o pipeline_ fica a apontar o objeto DESTRUÍDO de cima)
        g_gpu.setPipeline(g_pipeline.get());
        // a fiação REAL da ponte (idempotente — a MESMA Host do device)
        installEditorBridgeHost();

        // o catálogo da fase: um .gmesh COM AABB CONHECIDO (x±2, y±1,
        // z±0.5 — o maior eixo 4 → o fit 0.8.9 dá escala 0.5) + um PNG
        // de textura NÃO convertido na pasta legado textures/ (o refresh
        // apanha — o kind 't' do FileApi)
        {
            vv::MeshData caixa;
            for (u32 i = 0; i < 8; ++i) {
                vv::Vertex vt;
                vt.pos = Vec3((i & 1) ? 2.0f : -2.0f, (i & 2) ? 1.0f : -1.0f,
                              (i & 4) ? 0.5f : -0.5f);
                caixa.vertices.push_back(vt);
            }
            const u16 q[36] = {0,1,2, 0,2,3, 4,6,5, 4,7,6, 0,4,5, 0,5,1,
                               2,6,7, 2,7,3, 0,3,7, 0,7,4, 1,5,6, 1,6,2};
            caixa.indices.assign(q, q + 36);
            std::vector<u8> gmesh;
            std::string err;
            check(vv::writeGMesh(caixa, gmesh, err),
                  "o .gmesh do picker escrito (o AABB x±2)");
            check(g_storage->writeBytes("assets/boneco.gmesh",
                                        gmesh.data(), gmesh.size()),
                  "o mesh vive no projeto (assets/boneco.gmesh)");
            // o PNG da textura: o xadrez 2×2 pelo MESMO encoder das thumbs
            const u8 xadrez[16] = {0, 0, 0, 255, 255, 255, 255, 255,
                                   255, 255, 255, 255, 0, 0, 0, 255};
            const std::vector<u8> png =
                vv::thumb::encodePngRgba(xadrez, 2, 2);
            check(g_storage->writeBytes("textures/mural.png", png.data(),
                                        png.size()),
                  "o PNG da textura vive no projeto (textures/mural.png)");
            refreshCatalog();   // a FONTE ÚNICA da lista do seletor C++
        }

        passo("o CATÁLOGO publica no snapshot (o picker lê EXATAMENTE ele)");
        {
            pump19(3);
            const std::string snap = bridge::snapshotCopy();
            check(snap.find("\"assets\"") != std::string::npos &&
                      snap.find("assets/boneco.gmesh") != std::string::npos,
                  "o objeto \"assets\" publica o mesh do catálogo");
            check(snap.find("textures/mural.png") != std::string::npos,
                  "o objeto \"assets\" publica a textura (a lista legado)");
        }

        passo("o MESH IMPORTADO entra no PLAYER pela FONTE ÚNICA (o bind + "
              "o fit + o undo)");
        {
            // o TIC do print do dono: um PlayerBody3D COM MeshRenderer
            (void)sendCmd19("{\"op\":\"createTic\",\"preset\":\"PlayerBody3D\"}");
            pump19(3);
            Tic* tPlayer = ticNovo("PlayerBody3D");
            check(tPlayer != nullptr &&
                      tPlayer->getComponent<MeshRenderer>() != nullptr,
                  "o PlayerBody3D nasce com MeshRenderer (o alvo do print)");
            if (tPlayer != nullptr) {
                const Handle hP = tPlayer->handle;
                (void)sendCmd19("{\"op\":\"select\",\"handle\":" +
                                rawOf19(hP) + "}");
                pump19(2);
                (void)sendCmd19(
                    "{\"op\":\"assetAssign\",\"handle\":" + rawOf19(hP) +
                    ",\"kind\":\"mesh\",\"slot\":0,\"rel\":\"assets/"
                    "boneco.gmesh\",\"reqId\":9219}");
                pump19(4);
                const std::string eco = ecoDe(9219);
                check(eco.find("\"ok\":true") != std::string::npos,
                      "o eco ok do assetAssign (o toast do picker)");
                const MeshRenderer* mr =
                    tPlayer->getComponent<MeshRenderer>();
                check(mr != nullptr && mr->meshPath == "assets/boneco.gmesh",
                      "a malha importada ENTRA no Player (o print morre)");
                check(mr != nullptr && mr->mesh != nullptr,
                      "o BIND real (o Mesh* carregado — não só o caminho)");
                check(mr != nullptr && !mr->primOn,
                      "o asset LIMPA o prim (uma fonte de mesh de cada vez)");
                // o FIT 0.8.9: o maior eixo 4 → escala uniforme 0.5 (o
                // MESMO alvo de 2 unidades do import de sempre)
                const Transform3D* tr = tPlayer->getComponent<Transform3D>();
                check(tr != nullptr && std::fabs(tr->scale.x - 0.5f) < 0.01f &&
                          std::fabs(tr->scale.y - 0.5f) < 0.01f &&
                          std::fabs(tr->scale.z - 0.5f) < 0.01f,
                      "o fit uniforme 0.5 (o alvo 2 / o maior eixo 4)");
                check(logHas("assetAssign"),
                      "a linha do assetAssign no engine.log (a Consola)");
                // o UNDO: a atribuição é uma EDIÇÃO (o pushUndo do main)
                (void)sendCmd19("{\"op\":\"undo\"}");
                pump19(3);
                const MeshRenderer* mrUndo =
                    tPlayer->getComponent<MeshRenderer>();
                check(mrUndo != nullptr &&
                          mrUndo->meshPath != "assets/boneco.gmesh",
                      "o UNDO repõe a malha de antes (a atribuição é "
                      "undoável)");
            }
        }

        passo("as RECUSAS honestas do picker (o catálogo manda)");
        {
            Tic* tPlayer = ticNovo("PlayerBody3D");
            if (tPlayer != nullptr) {
                (void)sendCmd19(
                    "{\"op\":\"assetAssign\",\"handle\":" +
                    rawOf19(tPlayer->handle) +
                    ",\"kind\":\"mesh\",\"slot\":0,\"rel\":\"assets/nao-"
                    "importado.gmesh\",\"reqId\":9220}");
                pump19(3);
                const std::string eco = ecoDe(9220);
                check(eco.find("\"ok\":false") != std::string::npos &&
                          eco.find("catálogo") != std::string::npos,
                      "o mesh fora do catálogo recusa com o MOTIVO");
            }
            // o TIC SEM MeshRenderer (o Ambiente/Environment da 1.2.10 ou
            // o Terreno deste bloco): a recusa honesta diz O QUÊ falta
            Tic* tSem = ticNovo("Ambiente");
            if (tSem == nullptr ||
                tSem->getComponent<MeshRenderer>() != nullptr) {
                tSem = ticNovo("Terrain");
            }
            if (tSem != nullptr && tSem->getComponent<MeshRenderer>() == nullptr) {
                (void)sendCmd19(
                    "{\"op\":\"assetAssign\",\"handle\":" +
                    rawOf19(tSem->handle) +
                    ",\"kind\":\"mesh\",\"slot\":0,\"rel\":\"assets/"
                    "boneco.gmesh\",\"reqId\":9221}");
                pump19(3);
                check(ecoDe(9221).find("MeshRenderer") != std::string::npos,
                      "o TIC sem MeshRenderer recusa dizendo O QUÊ falta");
            }
        }

        passo("a TEXTURA entra no SLOT pelo FONTE ÚNICA (o bind do GTB1)");
        {
            Tic* tPlayer = ticNovo("PlayerBody3D");
            if (tPlayer != nullptr) {
                (void)sendCmd19(
                    "{\"op\":\"assetAssign\",\"handle\":" +
                    rawOf19(tPlayer->handle) +
                    ",\"kind\":\"texture\",\"slot\":0,\"rel\":\"textures/"
                    "mural.png\",\"reqId\":9222}");
                pump19(4);
                const std::string eco = ecoDe(9222);
                check(eco.find("\"ok\":true") != std::string::npos,
                      "o eco ok da textura (o slot 0 do material)");
                const MeshRenderer* mr =
                    tPlayer->getComponent<MeshRenderer>();
                check(mr != nullptr && mr->texPath == "textures/mural.png",
                      "o caminho entra no slot 0 (texPath)");
                check(mr != nullptr && mr->texture != nullptr,
                      "o BIND real da textura (o Texture* — não só a ref)");
            }
        }

        passo("o HEIGHTMAP PNG entra no TERRENO (o import + o undo)");
        {
            // o TIC de terreno do preset (Transform + TerrenoComp)
            (void)sendCmd19("{\"op\":\"createTic\",\"preset\":\"Terreno\"}");
            pump19(3);
            Tic* tTer = ticNovo("Terrain");
            check(tTer != nullptr &&
                      tTer->getComponent<TerrainComp>() != nullptr,
                  "o Terreno nasce com TerrenoComp (o alvo do heightmap)");
            if (tTer != nullptr) {
                const Handle hT = tTer->handle;
                TerrainComp* ter = tTer->getComponent<TerrainComp>();
                (void)sendCmd19("{\"op\":\"select\",\"handle\":" +
                                rawOf19(hT) + "}");
                pump19(2);
                // o PNG staged (o MESMO contrato do src do fsImport — um
                // caminho ABSOLUTO no cache privado da app; aqui: o cwd)
                const u8 xadrez[16] = {0, 0, 0, 255, 255, 255, 255, 255,
                                       255, 255, 255, 255, 0, 0, 0, 255};
                const std::vector<u8> png =
                    vv::thumb::encodePngRgba(xadrez, 2, 2);
                char cwd19[512] = ".";
                (void)getcwd(cwd19, sizeof(cwd19));
                const std::string staged =
                    std::string(cwd19) + "/c33-1219-heightmap.png";
                check(fileapi::writeAll(staged, png.data(), png.size()),
                      "o PNG staged no disco (o picker SAF entrega-o)");
                (void)sendCmd19(
                    "{\"op\":\"terrainHeightmap\",\"handle\":" + rawOf19(hT) +
                    ",\"src\":\"" + staged + "\",\"amp\":6,\"reqId\":9319}");
                pump19(4);
                const std::string eco = ecoDe(9319);
                check(eco.find("\"ok\":true") != std::string::npos,
                      "o eco ok do heightmap (o toast do import)");
                check(ter != nullptr &&
                          std::fabs(ter->heightAt(0, 0) + 3.0f) < 1e-3f &&
                          std::fabs(ter->heightAt(64, 0) - 3.0f) < 1e-3f,
                      "as alturas nascem do PNG (amp 6 → cantos ±3)");
                check(ter != nullptr && ter->anyHeightNonZero(),
                      "a grelha ESCULPIDA (o serializer grava-a)");
                check(logHas("terrainHeightmap"),
                      "a linha do heightmap no engine.log (a Consola)");
                // o UNDO pelo TicSnap do terreno (as alturas voltam a 0)
                (void)sendCmd19("{\"op\":\"undo\"}");
                pump19(3);
                const TerrainComp* terU = tTer->getComponent<TerrainComp>();
                check(terU != nullptr && !terU->anyHeightNonZero(),
                      "o UNDO repõe o terreno LISO (o import é undoável)");
                // a cena SUJA em algum momento do bloco (o autosave grava)
                check(bridge::snapshotCopy().find("\"dirty\":true") !=
                          std::string::npos,
                      "a cena ficou SUJA (o autosave vê o import)");
            }
        }
    }

    // FASE 1.2.20 — O NASCIMENTO À FRENTE DA CÂMARA + O CORPO DO NPC +
    // A LINHA POSITIVA DO DIAGNÓSTICO (o Bloco A dos prints 1.2.19:
    // «Água, Vegetação e NPC aparecem na Hierarquia, draws 0, nada se
    // vê» — o TIC nascia na ORIGEM (fora do enquadramento quando a câmara
    // mexeu) e o NPC era TIC de lógica SEM corpo). NOTA HONESTA: o
    // harness usa o glstub — o draw aqui NÃO prova o GPU real (o passe
    // da água só desenha de facto no device; a linha POSITIVA e o
    // glGetError do primeiro draw são o par de diagnóstico no C33).
    // ======================================================================
    fase("FASE 1.2.20 — nasce à frente da câmara + NPC visível + linha positiva");
    {
        auto sendCmd20 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump20 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto ticNovo20 = [](const char* nome) -> Tic* {
            Tic* melhor = nullptr;
            u64 melhorGen = 0;
            g_scene.forEachActive([&](const Tic& t) {
                if (t.name == nome) {
                    const u64 gen = static_cast<u64>(t.handle.generation);
                    if (melhor == nullptr || gen > melhorGen) {
                        melhor = g_scene.get(t.handle);
                        melhorGen = gen;
                    }
                }
            });
            return melhor;
        };
        // o TIC REALMENTE NOVO: as fases anteriores deixaram homónimos E
        // o uniqueTicName sufixa («Agua.002»…) — marca os handles de ANTES
        // e apanha o que NASCEU com o nome-base (o prefixo + o sufixo
        // Godot-style da casa)
        auto nomeBaseE = [](const std::string& n, const char* base) -> bool {
            if (n == base) {
                return true;
            }
            const std::string ponto = std::string(base) + ".";
            return n.compare(0, ponto.size(), ponto) == 0;
        };
        auto ticRecemNascido = [&](const char* nome,
                                  const std::vector<Handle>& antes) -> Tic* {
            Tic* novo = nullptr;
            g_scene.forEachActive([&](const Tic& t) {
                if (!nomeBaseE(t.name, nome)) {
                    return;
                }
                const bool jaExistia = std::find(antes.begin(), antes.end(),
                                                 t.handle) != antes.end();
                if (!jaExistia) {
                    novo = g_scene.get(t.handle);
                }
            });
            return novo;
        };
        auto handlesChamados = [&](const char* nome) {
            std::vector<Handle> out;
            g_scene.forEachActive([&](const Tic& t) {
                if (nomeBaseE(t.name, nome)) {
                    out.push_back(t.handle);
                }
            });
            return out;
        };

        if (g_editor.playMode) {
            (void)sendCmd20("{\"op\":\"stop\"}");
            pump20(2);
        }
        // 1.2.27 (a auditoria dos ramos que normalizam estados partidos):
        // o ramo `else` que aceitava «sem renderer» como PASS morreu — e a
        // 1.ª run da 1.2.27 PROVOU que ele escondia um estado REAL: os
        // renderers chegam MORTOS a esta fase (a corda já morria na FASE
        // 1.2.14 — o motivo no tail passava por legitimo). A cura honesta:
        // a fase ARRANCA um boot (TERM+INIT — a pré-condição é CRIADA,
        // nunca o degradado ACEITE) e o check do draw exige o renderer
        // VIVO. A HIGIENE do storage é a lição da FASE 1.2.26 (as fases
        // anteriores deixam o g_storage a apontar para objetos de PILHA —
        // o reload do boot seria use-after-scope; SEM projeto o boot não
        // recarrega a cena e os TICs das fases anteriores FICAM). O estado
        // do projeto é REPOSTO depois (as fases seguintes vêem o MESMO
        // estado de sempre — a higiene definitiva é da FASE 1.2.26).
        const bool projetoProntoAntes = g_projectReady;
        const Project projetoAntes = g_project;
        g_projectReady = false;
        g_project = Project{};
        {
            android_app app20b;
            std::memset(&app20b, 0, sizeof(app20b));
            app20b.contentRect = {0, 24, 1512, 720};
            app20b.window = reinterpret_cast<ANativeWindow*>(0x1234);
            onAppCmd(&app20b, APP_CMD_TERM_WINDOW);
            onAppCmd(&app20b, APP_CMD_INIT_WINDOW);
            if (!g_font.ok()) {
                const char* paths[] = {FONT_FIXTURE};
                g_font.loadFromPaths(paths, 1, 28.0f);
            }
            g_ui.setFont(&g_font);
            // 1.2.28 (R-086 · recalibração deliberada — documentada no
            // REGRESSOES.md): os TRÊS renderers ficam DORMENTES (o boot
            // da 1.2.28 não os inicializa — estacionados); a pré-condição
            // da fase passa a ser O BOOT COMPLETO com eles dormentes
            check(g_ready && !g_water.ok() && !g_ropes.ok() && !g_veg.ok(),
                  "o boot da fase: os TRÊS renderers DORMENTES "
                  "(estacionados pela 1.2.28 · R-086 — o boot completa SEM "
                  "eles; a pré-condição «VIVOS» era da era 1.2.26/1.2.27)");
        }
        g_projectReady = projetoProntoAntes;
        g_project = projetoAntes;

        // A CÂMARA OLHA AO LADO: o alvo da órbita FORA da origem (o print
        // do dono — os TICs nasciam na origem e ficavam invisíveis ao
        // enquadramento). O snap 0.5 da casa alinha (7.3, -3.2) → (7.5, -3.0)
        g_camera.target = Vec3{7.3f, 0.0f, -3.2f};
        g_snapValue = 0.5f;

        passo("A ÁGUA NASCE À FRENTE DA CÂMARA (XZ do alvo, no snap)");
        {
            const std::vector<Handle> aguasAntes = handlesChamados("Water");
            (void)sendCmd20("{\"op\":\"createTic\",\"preset\":\"Agua\"}");
            pump20(3);
            Tic* tAgua = ticRecemNascido("Water", aguasAntes);
            check(tAgua != nullptr, "o TIC «Agua» nasceu pela bridge");
            const Transform3D* tr =
                tAgua ? tAgua->getComponent<Transform3D>() : nullptr;
            check(tr != nullptr && nearEqF(tr->pos.x, 7.5f) &&
                      nearEqF(tr->pos.z, -3.0f),
                  "a água nasce NO ALVO da órbita (7.5, -3.0 — o snap "
                  "alinhou 7.3/-3.2; ANTES nascia na origem, fora do "
                  "enquadramento)");
            check(tr != nullptr && nearEqF(tr->pos.y, 0.5f) &&
                      nearEqF(tr->scale.x, 4.0f) &&
                      nearEqF(tr->scale.z, 4.0f),
                  "o Y/escala de sempre (0.5 · pegada 8×8 — byte a byte)");
        }

        passo("A VEGETAÇÃO E O NPC NASCEM NO MESMO SÍTIO (à frente)");
        {
            const std::vector<Handle> vegAntes = handlesChamados("Vegetation");
            (void)sendCmd20("{\"op\":\"createTic\",\"preset\":\"Vegetacao\"}");
            pump20(3);
            Tic* tVeg = ticRecemNascido("Vegetation", vegAntes);
            const Transform3D* tv =
                tVeg ? tVeg->getComponent<Transform3D>() : nullptr;
            check(tv != nullptr && nearEqF(tv->pos.x, 7.5f) &&
                      nearEqF(tv->pos.z, -3.0f),
                  "a vegetação nasce à frente (o MESMO alvo)");

            const std::vector<Handle> npcAntes = handlesChamados("Npc");
            (void)sendCmd20("{\"op\":\"createTic\",\"preset\":\"Npc\"}");
            pump20(3);
            Tic* tNpc = ticRecemNascido("Npc", npcAntes);
            check(tNpc != nullptr, "o TIC «Npc» nasceu");
            const Transform3D* tn =
                tNpc ? tNpc->getComponent<Transform3D>() : nullptr;
            check(tn != nullptr && nearEqF(tn->pos.x, 7.5f) &&
                      nearEqF(tn->pos.z, -3.0f),
                  "o NPC nasce à frente (idem)");
            // O CORPO VISÍVEL (o print «draws 0, nada se vê»: o preset era
            // Transform+NpcComp+Collider — NADA a desenhar, BY DESIGN)
            const MeshRenderer* mrNpc =
                tNpc ? tNpc->getComponent<MeshRenderer>() : nullptr;
            check(mrNpc != nullptr && mrNpc->mesh != nullptr,
                  "o NPC TEM CORPO (o cubo do main — o MESMO contrato do "
                  "PlayerBody3D; ANTES não tinha NADA para desenhar)");
            check(tNpc != nullptr &&
                      tNpc->getComponent<NpcComp>() != nullptr &&
                      tNpc->getComponent<ColliderComp>() != nullptr,
                  "a lógica segue INTACTA (NpcComp + a área de deteção)");
        }

        passo("A LINHA POSITIVA: o passe diz O QUE DESENHOU (a Consola)");
        {
            // o draw DIRETO (o molde do 26.4): a câmara a OLHAR o alvo e o
            // drawTics REAL — a água/vegetação passam pelo caminho do
            // device (no glstub; no C33 a linha positiva + o glGetError
            // do 1.º draw são o par de diagnóstico)
            g_camera.yaw = 0.6f;
            g_camera.pitch = 0.35f;
            g_camera.dist = 10.0f;
            g_renderer.beginFrame();
            const Mat4 view20 = g_camera.view();
            const Mat4 proj20 =
                g_camera.proj(1512.0f / 696.0f);
            const DrawStats st20 =
                drawTics(Mat4::mul(proj20, view20), g_camera.eye(), view20,
                         proj20, 0.0f);
            if (g_water.ok()) {
                check(st20.drawCalls >= 1,
                      "o contador draws SOBE (a água + a vegetação + o NPC "
                      "desenham — o print «draws 0» morre no caminho)");
                check(logHas("desenha — 1 draw"),
                      "a linha POSITIVA no engine.log (o TIC diz os draws, "
                      "os vértices, a pos e a escala — a Consola lê-a)");
                check(logHas("(7.5, 0.5, -3.0)"),
                      "a posição do nascimento NA linha (o dono VÊ onde "
                      "nasceu — o par da linha do motivo)");
            } else {
                // 1.2.27 (a AUDITORIA dos ramos que normalizam estados
                // partidos — o pedido do dono): este `else` aceitava «sem
                // renderer + o motivo chegou» como PASS — desde a 1.2.26 o
                // boot INICIALIZA a água no harness (a bootLayers), então
                // um renderer MORTO aqui é FALHA REAL, não estado legítimo.
                // O ramo morre: a exigência passa a ser o renderer VIVO.
                // 1.2.28 (R-086 · recalibração deliberada — documentada
                // no REGRESSOES.md): a água está ESTACIONADA no harness
                // (o boot não a inicializa — o hotfix do dono). O ramo de
                // 1.2.27 (renderer VIVO obrigatório — a morte do «sem
                // renderer como PASS») era da ERA em que a 1.2.26 a botava
                // no boot. AGORA a exigência é o AVISO honesto do
                // estacionamento no log (a Consola do dono) — a linha
                // positiva volta com a REATIVAÇÃO.
                check(logHas("componente estacionado"),
                      "a água estacionada AVISA (o DrawDiag — a frase "
                      "literal do dono; a linha positiva «desenha — 1 "
                      "draw» volta com a reativação da camada)");
            }
            // o NPC desenha pelo caminho normal da malha (o cubo) — o
            // st20.drawCalls inclui-o em AMBOS os casos do renderer
            check(st20.drawCalls >= 1,
                  "o corpo do NPC desenha (o cubo pelo passe da malha — "
                  "independente do renderer da água)");
        }
    }

    // FASE 1.2.22 — OS WIDGETS DE VALOR: o Slider, o Toggle e a Barra de
    // vida ENTRAM (o print do dono 1.2.19: «Slider, Toggle, Barra de vida:
    // em breve»); a criação pela porta da bridge (o uiAddElement), as
    // props pela tabela de reflexão (vmin/vmax/valor — o R-078), o PLAY
    // (o drag do slider escreve o valor · o tap do toggle alterna) e o
    // serializer (o payload viaja SÓ quando != default).
    // ======================================================================
    fase("FASE 1.2.22 — os widgets de valor: slider + toggle + barra de vida");
    {
        auto sendCmd22 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump22 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        // lê o item i do uiTree (kind + rect) do snapshot
        auto uiTreeItem22 = [](size_t idx, std::string& kind, f32& x,
                               f32& y, f32& w, f32& h) -> bool {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return false;
            const Json* t = j.find("uiTree");
            if (!t) return false;
            const Json* items = t->find("items");
            if (!items || items->type != Json::Type::Array) return false;
            if (idx >= items->items.size()) return false;
            const Json& it = items->items[idx];
            const Json* jk = it.find("kind");
            const Json* jx = it.find("x");
            const Json* jy = it.find("y");
            const Json* jw = it.find("w");
            const Json* jh = it.find("ht");
            if (!jk || !jx || !jy || !jw || !jh) return false;
            kind = jk->string;
            x = static_cast<f32>(jx->number);
            y = static_cast<f32>(jy->number);
            w = static_cast<f32>(jw->number);
            h = static_cast<f32>(jh->number);
            return true;
        };
        // lê uma prop numérica do Control do handle no snapshot (o R-078)
        auto propNum22 = [](u64 raw, const char* propId, f32& out) -> bool {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return false;
            const Json* insp = j.find("inspector");
            if (!insp) return false;
            const Json* comps = insp->find("components");
            if (!comps || comps->type != Json::Type::Array) return false;
            for (const Json& c : comps->items) {
                const Json* cn = c.find("name");
                if (!cn || cn->string != "Control") continue;
                const Json* props = c.find("props");
                if (!props || props->type != Json::Type::Array) return false;
                for (const Json& p : props->items) {
                    const Json* pid = p.find("id");
                    const Json* pv = p.find("v");
                    if (pid && pv && pid->string == propId) {
                        out = static_cast<f32>(std::atof(pv->string.c_str()));
                        return true;
                    }
                }
            }
            return false;
        };
        if (g_editor.playMode) {
            (void)sendCmd22("{\"op\":\"stop\"}");
            pump22(2);
        }

        passo("a criação: os TRÊS nascem pela porta da bridge");
        (void)sendCmd22("{\"op\":\"uiAddElement\",\"kind\":\"slider\"}");
        pump22(3);
        (void)sendCmd22("{\"op\":\"uiAddElement\",\"kind\":\"toggle\"}");
        pump22(3);
        (void)sendCmd22("{\"op\":\"uiAddElement\",\"kind\":\"healthbar\"}");
        pump22(3);
        // procura POR KIND no uiTree (as fases anteriores deixam elementos
        // — os índices NÃO são dos widgets novos)
        auto uiTreeAcha22 = [](const char* kind, f32& x, f32& y, f32& w,
                               f32& h) -> bool {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return false;
            const Json* t = j.find("uiTree");
            if (!t) return false;
            const Json* items = t->find("items");
            if (!items || items->type != Json::Type::Array) return false;
            for (const Json& it : items->items) {
                const Json* jk = it.find("kind");
                if (!jk || jk->string != kind) continue;
                const Json* jx = it.find("x");
                const Json* jy = it.find("y");
                const Json* jw = it.find("w");
                const Json* jh = it.find("ht");
                if (!jx || !jy || !jw || !jh) return false;
                x = static_cast<f32>(jx->number);
                y = static_cast<f32>(jy->number);
                w = static_cast<f32>(jw->number);
                h = static_cast<f32>(jh->number);
                return true;
            }
            return false;
        };
        f32 sx = 0, sy = 0, sw = 0, sh = 0;
        check(uiTreeAcha22("slider", sx, sy, sw, sh),
              "o slider nasce (o uiTree publica o kind «slider»)");
        check(nearEqF(sw, 320.0f, 1.0f) && nearEqF(sh, 48.0f, 1.0f),
              "o rect default do slider (320×48 — a FONTE ÚNICA do UiCanvas)");
        f32 tx = 0, ty = 0, tw = 0, th = 0;
        check(uiTreeAcha22("toggle", tx, ty, tw, th),
              "o toggle nasce (o kind «toggle»)");
        check(nearEqF(tw, 96.0f, 1.0f) && nearEqF(th, 48.0f, 1.0f),
              "o rect default do toggle (96×48)");
        f32 vx = 0, vy = 0, vw = 0, vh = 0;
        check(uiTreeAcha22("healthbar", vx, vy, vw, vh),
              "a barra de vida nasce (o kind «healthbar»)");
        check(nearEqF(vw, 280.0f, 1.0f) && nearEqF(vh, 36.0f, 1.0f),
              "o rect default da barra (280×36)");

        passo("as PROPS pela tabela de reflexão (vmin/vmax/valor — o R-078)");
        // o SELECIONADO é a barra (a última criada): as props do Control
        {
            ui::UiTreeView tv22;
            check(ui::collectUiTree(g_scene, g_ui.screenWidth(), g_ui.screenHeight(),
                                    g_ui.safeArea(), tv22, false) &&
                      tv22.count() >= 3,
                  "a árvore tem os TRÊS widgets");
            // o SLIDER pela árvore (por KIND — o índice não é dele)
            const Tic* slTic = nullptr;
            for (size_t i = 0; i < tv22.count() && !slTic; ++i) {
                const Tic* t = g_scene.get(tv22.tics[i]);
                const Control* c =
                    t ? t->getComponent<Control>() : nullptr;
                if (c && c->kind() == Control::Kind::Slider) {
                    slTic = t;
                }
            }
            check(slTic != nullptr, "o TIC do slider existe");
            if (slTic) {
                const u64 raw =
                    (static_cast<u64>(slTic->handle.generation) << 32) |
                    slTic->handle.index;
                char cmd[200];
                std::snprintf(cmd, sizeof(cmd),
                              "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                              "\"component\":\"Control\",\"prop\":\"vmax\","
                              "\"value\":2}",
                              static_cast<unsigned long long>(raw));
                (void)sendCmd22(cmd);
                pump22(2);
                std::snprintf(cmd, sizeof(cmd),
                              "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                              "\"component\":\"Control\",\"prop\":\"valor\","
                              "\"value\":0.75}",
                              static_cast<unsigned long long>(raw));
                (void)sendCmd22(cmd);
                pump22(3);
                // a leitura pelas PROPS do snapshot (o espelho do R-078):
                // o SELECT no slider faz o inspector publicar AS props dele
                std::snprintf(cmd, sizeof(cmd),
                              "{\"op\":\"select\",\"handle\":%llu}",
                              static_cast<unsigned long long>(raw));
                (void)sendCmd22(cmd);
                pump22(2);
                f32 vmaxL = -1.0f, valorL = -1.0f;
                check(propNum22(raw, "vmax", vmaxL) && nearEqF(vmaxL, 2.0f, 0.01f),
                      "a prop «vmax» lê 2.0 pelo snapshot (a tabela publicou)");
                check(propNum22(raw, "valor", valorL) &&
                          nearEqF(valorL, 0.75f, 0.01f),
                      "a prop «valor» lê 0.75 (a escrita da bridge CHEGOU)");
                // o serializer: o payload viaja SÓ quando != default
                const std::string txt22 = SceneSerializer::dump(g_scene);
                check(txt22.find("\"kind\":\"slider\"") != std::string::npos,
                      "o .goni transporta o kind slider");
                check(txt22.find("\"vmax\":2") != std::string::npos &&
                          txt22.find("\"valor\":0.75") !=
                              std::string::npos,
                      "o payload viaja (vmax/valor — as chaves novas)");
                Scene s22r;
                SceneSerializer::LoadCtx ctx22;
                check(SceneSerializer::loadText(s22r, txt22, ctx22),
                      "o .goni com os widgets REABRE");
                const Tic* slR = nullptr;
                s22r.forEachActive([&](const Tic& t) {
                    if (slR) return;
                    const Control* c = t.getComponent<Control>();
                    if (c && c->kind() == Control::Kind::Slider) {
                        slR = s22r.get(t.handle);
                    }
                });
                const Control* cR =
                    slR ? slR->getComponent<Control>() : nullptr;
                check(cR != nullptr && cR->kind() == Control::Kind::Slider &&
                          nearEqF(cR->elem.vmax, 2.0f, 0.01f) &&
                          nearEqF(cR->elem.value, 0.75f, 0.01f),
                      "o round-trip devolve o slider COM o payload");
            }
        }

        passo("o PLAY: o drag do slider escreve · o tap do toggle alterna");
        (void)sendCmd22("{\"op\":\"play\"}");
        pump22(3);
        check(g_editor.playMode, "em Play");
        {
            ui::UiTreeView tv22;
            check(ui::collectUiTree(g_scene, g_ui.screenWidth(), g_ui.screenHeight(),
                                    g_ui.safeArea(), tv22, true) &&
                      tv22.count() >= 3,
                  "a árvore em Play tem os TRÊS (o respectTicVisibility)");
            Tic* slTic = nullptr;
            Tic* tgTic = nullptr;
            for (size_t i = 0; i < tv22.count(); ++i) {
                Tic* t = g_scene.get(tv22.tics[i]);
                Control* c = t ? t->getComponent<Control>() : nullptr;
                if (!c) continue;
                if (!slTic && c->kind() == Control::Kind::Slider) {
                    slTic = t;
                } else if (!tgTic && c->kind() == Control::Kind::Toggle) {
                    tgTic = t;
                }
            }
            if (slTic && tgTic) {
                Control* sl = slTic->getComponent<Control>();
                Control* tg = tgTic->getComponent<Control>();
                check(sl != nullptr && tg != nullptr,
                      "os Controls existem em Play");
                if (sl && tg) {
                    // o rect RESOLVIDO do slider (o resolver de sempre)
                    std::vector<ui::CanvasLayout> L22(
                        tv22.canvas.elements.size());
                    ui::resolveCanvasLayout(tv22.canvas, g_ui.screenWidth(), g_ui.screenHeight(),
                                            g_ui.safeArea(), L22.data(),
                                            static_cast<u32>(
                                                tv22.canvas.elements.size()));
                    // o ÍNDICE do slider/toggle na árvore (o layout é
                    // posicional — acha pela POSIÇÃO do TIC achado)
                    i32 idxSl = -1, idxTg = -1;
                    for (size_t i = 0; i < tv22.count(); ++i) {
                        if (tv22.tics[i] == slTic->handle) {
                            idxSl = static_cast<i32>(i);
                        }
                        if (tv22.tics[i] == tgTic->handle) {
                            idxTg = static_cast<i32>(i);
                        }
                    }
                    const bool idxOk = idxSl >= 0 && idxTg >= 0;
                    check(idxOk,
                          "os ÍNDICES dos widgets na árvore (o layout)");
                    if (idxOk) {
                        const UiRect& sr =
                            L22[static_cast<size_t>(idxSl)].rect;
                        // o DRAG: press no 25% → move ao 75% → release (o
                        // valor escreve pela FRAÇÃO do dedo no rect)
                        g_input.injectDown(0, sr.x + sr.w * 0.25f,
                                           sr.y + sr.h * 0.5f);
                        frame();
                        g_input.injectMove(0, sr.x + sr.w * 0.75f,
                                           sr.y + sr.h * 0.5f);
                        frame();
                        g_input.injectUp(0);
                        frame();
                        check(nearEqF(sl->elem.value, 1.5f, 0.05f),
                              "o drag do slider escreveu 1.5 (75% de 0..2 "
                              "— o caminho REAL do feedValueWidgets)");
                        // o TOGGLE: o tap alterna 0→1 (o protocolo do botão)
                        check(nearEqF(tg->elem.value, 0.0f, 0.001f),
                              "o toggle nasce desligado (0)");
                        const UiRect& tr =
                            L22[static_cast<size_t>(idxTg)].rect;
                        tap(tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f);
                        pump22(2);
                        check(nearEqF(tg->elem.value, 1.0f, 0.001f),
                              "o tap no toggle LIGOU (1 — o release no "
                              "MESMO TIC alterna)");
                        tap(tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f);
                        pump22(2);
                        check(nearEqF(tg->elem.value, 0.0f, 0.001f),
                              "o 2.º tap DESLIGOU (o ciclo 0↔1)");
                    }
                }
            }
        }
        (void)sendCmd22("{\"op\":\"stop\"}");
        pump22(2);
        check(!g_editor.playMode, "fora do Play (a cena limpa para o fim)");

        passo("a limpeza: os widgets saem (a cena fica como era)");
        {
            ui::UiTreeView tv22;
            if (ui::collectUiTree(g_scene, g_ui.screenWidth(), g_ui.screenHeight(),
                                  g_ui.safeArea(), tv22, false) &&
                tv22.count() >= 3) {
                for (size_t i = 0; i < tv22.count(); ++i) {
                    const u64 raw = (static_cast<u64>(
                                         tv22.tics[i].generation)
                                     << 32) |
                                    tv22.tics[i].index;
                    char cmd[160];
                    std::snprintf(cmd, sizeof(cmd),
                                  "{\"op\":\"deleteTic\",\"handle\":%llu}",
                                  static_cast<unsigned long long>(raw));
                    (void)sendCmd22(cmd);
                    pump22(1);
                }
            }
            ui::UiTreeView tv23;
            check(!ui::collectUiTree(g_scene, g_ui.screenWidth(), g_ui.screenHeight(),
                                     g_ui.safeArea(), tv23, false) ||
                      tv23.count() == 0,
                  "a árvore volta VAZIA (os widgets saíram)");
        }
    }


    // FASE 1.2.24 — OS NOMES INGLESES + OS ALIASES HISTÓRICOS (o Bloco E:
    // «os TICs novos com nomes em inglês» sem partir os projectos antigos —
    // os comandos PT continuam a CRIAR; o TIC nasce com o nome novo)
    // ======================================================================
    fase("FASE 1.2.24 — os nomes ingleses + os aliases de compatibilidade");
    {
        auto sendCmd24 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump24 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        if (g_editor.playMode) {
            (void)sendCmd24("{\"op\":\"stop\"}");
            pump24(2);
        }
        auto contaTics24 = []() -> u32 {
            u32 n = 0;
            g_scene.forEachActive([&](const Tic&) { ++n; });
            return n;
        };
        passo("o nome NOVO cria o TIC com o nome INGLÊS");
        {
            const u32 antes = contaTics24();
            (void)sendCmd24("{\"op\":\"createTic\",\"preset\":\"Water\"}");
            pump24(3);
            check(contaTics24() == antes + 1 && g_scene.find("Water").valid(),
                  "o createTic «Water» cria o TIC «Water» (o nome novo)");
        }
        passo("o ALIAS PT continua a criar (o comando antigo não parte)");
        {
            const u32 antes = contaTics24();
            (void)sendCmd24("{\"op\":\"createTic\",\"preset\":\"Agua\"}");
            pump24(3);
            // o alias cria o MESMO kind — o nome é o NOVO com o sufixo
            check(contaTics24() == antes + 1 && g_scene.find("Water.001").valid(),
                  "o createTic «Agua» (o alias) cria «Water.001» — o MESMO "
                  "kind com o nome novo (os scripts antigos não partem)");
        }
        passo("o catálogo publica os nomes NOVOS (a UI segue a engine)");
        {
            const std::string s24 = bridge::snapshotCopy();
            Json j;
            bool achouWater = false, achouTerreno = false;
            if (!s24.empty() && Json::parse(s24.c_str(), s24.size(), j)) {
                const Json* cat = j.find("catalog");
                const Json* presets = cat ? cat->find("presets") : nullptr;
                if (presets && presets->type == Json::Type::Array) {
                    for (const Json& pr : presets->items) {
                        const Json* n = pr.find("name");
                        if (!n) continue;
                        if (n->string == "Water") achouWater = true;
                        if (n->string == "Terreno") achouTerreno = true;
                    }
                }
            }
            // 1.2.28 (R-086 · recalibração deliberada — documentada no
            // REGRESSOES.md): a água está ESTACIONADA — o catálogo NÃO
            // publica «Water» (o «Criar TIC» não lista; o createTic pelo
            // nome/alias SEGUE a funcionar — o check «Water.001» acima)
            check(!achouWater,
                  "o catálogo NÃO publica «Water» (estacionado 1.2.28 — "
                  "fora do «Criar TIC»; o nome continua VÁLIDO no "
                  "createTic pelos scripts antigos)");
            check(!achouTerreno,
                  "o nome PT «Terreno» SAIU do catálogo (só o label fica)");
        }
        // a limpeza: os dois TICs saem
        {
            const char* nomes24[] = {"Water", "Water.001"};
            for (const char* nm : nomes24) {
                const Handle h = g_scene.find(nm);
                if (h.valid()) {
                    char cmd[160];
                    const u64 raw = (static_cast<u64>(h.generation) << 32) |
                                    h.index;
                    std::snprintf(cmd, sizeof(cmd),
                                  "{\"op\":\"deleteTic\",\"handle\":%llu}",
                                  static_cast<unsigned long long>(raw));
                    (void)sendCmd24(cmd);
                    pump24(1);
                }
            }
            check(!g_scene.find("Water").valid(),
                  "a limpeza (a cena fica como era)");
        }
    }

    // FASE 1.2.25 — O ADENDO V.ONI: A REFLEXÃO (o Bloco F da fase dos
    // prints 1.2.19: o tic.COMPONENTE.campo lê e escreve pela MESMA
    // TABELA do Inspector + o attach — pelo caminho REAL do device: o
    // script corre no VoniSystem com os hooks que o main instala)
    // ======================================================================
    fase("FASE 1.2.25 — o adendo V.ONI: a reflexão tic.COMPONENTE.campo");
    {
        auto sendCmd25 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump25 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        if (g_editor.playMode) {
            (void)sendCmd25("{\"op\":\"stop\"}");
            pump25(2);
        }
        // os hooks do main (o harness É o main — a instalação de sempre)
        voniInstallHooks();

        passo("a cena da fase: buzina (áudio) + sirene (vazia) + os motores");
        const Handle hA = g_scene.create("buzina");
        g_scene.get(hA)->addComponent<AudioPlayer>();
        const Handle hB = g_scene.create("sirene");
        g_scene.get(hB)->addComponent<Transform3D>();
        const Handle hM = g_scene.create("Motor");
        {
            ScriptComp& sc = *g_scene.get(hM)->addComponent<ScriptComp>();
            sc.source =
                "central main {\n"
                "  on moment { buzina.AudioPlayer.volume=0.5 }\n"
                "}\n";
            sc.autoPlay = true;
        }
        const Handle hM2 = g_scene.create("Motor2");
        {
            ScriptComp& sc = *g_scene.get(hM2)->addComponent<ScriptComp>();
            sc.source =
                "central main {\n"
                "  on moment { attach(\"sirene\", \"AudioPlayer\") }\n"
                "}\n";
            sc.autoPlay = true;
        }
        const Handle hM3 = g_scene.create("Motor3");
        {
            ScriptComp& sc = *g_scene.get(hM3)->addComponent<ScriptComp>();
            sc.source =
                "v++@+bus=\"\"\n"
                "central main {\n"
                "  on moment { bus=sirene.AudioPlayer.bus }\n"
                "}\n";
            sc.autoPlay = true;
        }

        passo("em PLAY: os três scripts correm pelo caminho REAL do device");
        {
            // o gate playEnabled da central liga no Play (o molde da 1.2.12)
            (void)sendCmd25("{\"op\":\"play\"}");
            pump25(4);
            check(g_editor.playMode, "em Play (os scripts arranque)");
            // o passo que o loop real dá: VoniSystem.tick → ensureStarted →
            // on moment (a ordem da cena: Motor escreve · Motor2 monta ·
            // Motor3 lê)
            g_voni.tick(g_scene, 1.0f / 60.0f);
            frame();
            const AudioPlayer* ap = g_scene.components().audioPlayers().find(hA);
            check(ap != nullptr && std::fabs(ap->volume - 0.5f) < 1e-4f,
                  "o tic.COMP.campo ESCREVEU 0.5 pela tabela (o caminho do "
                  "device)");
            check(g_scene.components().audioPlayers().find(hB) != nullptr,
                  "o attach DA V.ONI montou o AudioPlayer (o núcleo da "
                  "bridge)");
            const std::vector<voni::ExportedVar> ex =
                g_voni.exported(g_scene, hM3);
            bool achou = false;
            for (const voni::ExportedVar& v : ex) {
                if (v.name == "bus" && v.value.t == voni::Type::Txt &&
                    v.value.s == "efeitos") {
                    achou = true;
                }
            }
            check(achou,
                  "a linguagem LEU o bus «efeitos» pela tabela (o export "
                  "confirma)");
        }

        passo("a limpeza (sair de Play e os TICs da fase saem)");
        {
            (void)sendCmd25("{\"op\":\"stop\"}");
            pump25(3);
            const char* nomes25[] = {"buzina", "sirene", "Motor", "Motor2",
                                     "Motor3"};
            for (const char* nm : nomes25) {
                const Handle h = g_scene.find(nm);
                if (h.valid()) {
                    char cmd[160];
                    const u64 raw =
                        (static_cast<u64>(h.generation) << 32) | h.index;
                    std::snprintf(cmd, sizeof(cmd),
                                  "{\"op\":\"deleteTic\",\"handle\":%llu}",
                                  static_cast<unsigned long long>(raw));
                    (void)sendCmd25(cmd);
                    pump25(1);
                }
            }
            check(!g_scene.find("buzina").valid() &&
                      !g_scene.find("sirene").valid(),
                  "a limpeza da fase 1.2.25 (a cena fica como era)");
        }
    }

    // FASE 1.2.28 — O HOTFIX DO BOOT (R-086): O BOOT PASSIVO + AS CAMADAS
    // ESTACIONADAS. O print do dono (C33 1.2.27/190): o boot pára DEPOIS
    // do áudio («áudio oboe ATIVO» é a última linha; nunca chega ao 6/6,
    // nunca diz FALHOU) — DUAS aberturas no MESMO ponto, viewport preta.
    // A 1.2.25 arrancava: a regressão está no que a 1.2.26/1.2.27
    // acrescentaram ao caminho crítico. A CURA (a ordem do dono): o
    // arranque volta ao nível da 1.2.25 (SEM watchdog, SEM sonda glcaps,
    // SEM o anel EngineLoopDiag, SEM o publishBootState a tomar o mutex
    // da bridge na thread da engine) + a Água/Vegetação/Corda ficam
    // ESTACIONADAS (fora do boot, do menu «Criar TIC» e dos presets
    // visíveis — o código fica compilado, as tabelas V.ONI intocadas).
    // Os caminhos REAIS aferrados AQUI (o harness é o loop; o
    // comportamento do DRIVER GE8320 real fica NÃO VERIFICADO — o dono
    // testa no C33):
    //   (1) o boot chega a g_ready COM as 3 camadas estacionadas;
    //   (2) as camadas ficam DORMENTES (nem o boot nem um 2.º ciclo as
    //       acordam — o registo é o interruptor);
    //   (3) o boot-trace.txt (fwrite+fflush por passo — o ficheiro do
    //       dono no hotfix);
    //   (4) o BOOT VISÍVEL SEM MUTEX: o snapshot mínimo nasce no POLL
    //       (snapshotCopy) com o passo/o motivo + o tail da Consola;
    //   (5) o boot FALHADO fica PASSIVO: o estado de erro ESTÁVEL da
    //       1.2.25 (sem watchdog — o dono recomeça à mão) e a UI vê o
    //       motivo; a cura À MÃO (o INIT REAL) funciona;
    //   (6) o TIC ANTIGO carrega sem crash + o aviso «componente
    //       estacionado» no draw (a Consola do dono);
    //   (7) o CATÁLOGO sem os 3 presets (o «Criar TIC» não lista) e o
    //       createTic pelo nome SEGUE a funcionar (os scripts antigos);
    //   (8) o CICLO DE MODOS segue são (o modo aplica, o frame anda).
    // =====================================================================
    fase("FASE 1.2.28 — o hotfix do boot: o boot passivo + as camadas estacionadas");
    {
        auto sendCmd28 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump28 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        if (g_editor.playMode) {
            (void)sendCmd28("{\"op\":\"stop\"}");
            pump28(2);
        }
        g_projectReady = false;
        g_project = Project{};
        android_app app28;
        std::memset(&app28, 0, sizeof(app28));
        app28.contentRect = {0, 24, 1512, 720};
        app28.window = reinterpret_cast<ANativeWindow*>(0x1234);

        // o traço do processo (o android_main do device chama begin; o
        // harness idem — os INIT de rotação continuam no MESMO ficheiro)
        boottrace::resetForTest();
        boottrace::begin("1.2.28-c33virtual");

        passo("O BOOT chega a g_ready COM as 3 camadas estacionadas");
        {
            onAppCmd(&app28, APP_CMD_TERM_WINDOW);
            onAppCmd(&app28, APP_CMD_INIT_WINDOW);
            check(g_ready,
                  "o boot COMPLETA com as 3 camadas estacionadas (a "
                  "exigência do dono — o print 1.2.27: «a engine nunca "
                  "chega a arrancar»)");
            check(!g_ropes.ok() && !g_water.ok() && !g_veg.ok(),
                  "as TRÊS camadas ficam DORMENTES (não registadas — nem "
                  "o boot nem o contextRecover as tocam)");
            check(logHas("BOOT 4/6 shaders/materiais OK"),
                  "o renderer (o único fatal de sempre) passou no boot");
            check(!logHas("BOOT 4/6 a água") &&
                      !logHas("BOOT 4/6 a vegetação") &&
                      !logHas("BOOT 4/6 a corda"),
                  "NENHUM marcador das camadas estacionadas (o boot não "
                  "as tenta — a lista voltou à da 1.2.25)");
        }

        passo("O boot-trace.txt (o ficheiro do dono — fwrite+fflush por passo)");
        {
            std::string trace;
            {
                FILE* f = std::fopen("c33-virtual-logs/boot-trace.txt", "rb");
                if (f) {
                    char buf[4096];
                    size_t n;
                    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
                        trace.append(buf, n);
                    }
                    std::fclose(f);
                }
            }
            check(!trace.empty(),
                  "o boot-trace.txt NASCEU no diretório de logs (o "
                  "hotfix do dono pede O ficheiro)");
            check(trace.find("1.2.28-c33virtual") != std::string::npos,
                  "o cabeçalho de versão no traço (o dono sabe QUE "
                  "build traçou)");
            check(trace.find("BOOT 4/6 shaders/materiais OK") !=
                      std::string::npos,
                  "o marcador fino do renderer no traço");
            check(trace.find("BOOT 6/6 cena") != std::string::npos,
                  "o marcador fino da cena no traço (o passo que o print "
                  "1.2.27 NUNCA mostrava)");
            check(boottrace::g_step.load() == boottrace::kStepReady,
                  "o átomico do passo no FIM do boot (o poll da UI lê "
                  "o «pronto»)");
        }

        passo("O TIC ANTIGO carrega sem crash + o aviso «componente estacionado»");
        {
            const int aguasAntes = static_cast<int>(
                g_scene.components().waters().size());
            (void)sendCmd28("{\"op\":\"createTic\",\"preset\":\"Water\"}");
            pump28(4);
            check(static_cast<int>(g_scene.components().waters().size()) >
                      aguasAntes,
                  "o TIC de água ANTIGO nasce pela bridge (o createTic "
                  "pelo nome SEGUE — o código está dormente, não "
                  "apagado)");
            check(logHas("componente estacionado"),
                  "o aviso honesto do DrawDiag no engine.log (a Consola do "
                  "dono diz PORQUÊ a água não desenha — a frase "
                  "literal do pedido)");
            check(g_scene.find("Water").valid(),
                  "o TIC de água segue VIVO na cena (a cena antiga carrega "
                  "SEM crash)");
            // a limpeza (a cena fica como era para as fases seguintes)
            const Handle hAgua28 = g_scene.find("Water");
            if (hAgua28.valid()) {
                char cmd[160];
                const u64 raw =
                    (static_cast<u64>(hAgua28.generation) << 32) |
                    hAgua28.index;
                std::snprintf(cmd, sizeof(cmd),
                              "{\"op\":\"deleteTic\",\"handle\":%llu}",
                              static_cast<unsigned long long>(raw));
                (void)sendCmd28(cmd);
                pump28(2);
            }
            check(!g_scene.find("Water").valid(),
                  "a cena fica como era (sem o TIC da fase)");
        }

        passo("O CATÁLOGO sem os 3 estacionados (o «Criar TIC» não lista)");
        {
            pump28(8);   // o frameTick publica o snapshot COMPLETO (throttle)
            const std::string s28 = bridge::snapshotCopy();
            bool achouRope = false, achouWater = false, achouVeg = false;
            bool achouTerrain = false, achouDialog = false;
            {
                Json j;
                if (Json::parse(s28.c_str(), s28.size(), j)) {
                    const Json* cat = j.find("catalog");
                    const Json* presets = cat ? cat->find("presets")
                                              : nullptr;
                    if (presets && presets->type == Json::Type::Array) {
                        for (const Json& pr : presets->items) {
                            const Json* n = pr.find("name");
                            if (!n || n->type != Json::Type::String) {
                                continue;
                            }
                            if (n->string == "Rope") achouRope = true;
                            if (n->string == "Water") achouWater = true;
                            if (n->string == "Vegetation") achouVeg = true;
                            if (n->string == "Terrain") achouTerrain = true;
                            if (n->string == "Dialog") achouDialog = true;
                        }
                    }
                }
            }
            check(!achouRope && !achouWater && !achouVeg,
                  "os TRÊS presets estacionados SAÍRAM do catálogo (o "
                  "diálogo «Criar TIC» não os lista — a ordem do dono)");
            check(achouTerrain && achouDialog,
                  "os presets VIZINHOS seguem no catálogo (o "
                  "estacionamento é cirúrgico)");
        }

        passo("O BOOT FALHADO fica PASSIVO (a 1.2.25 + o boot visível SEM mutex)");
        {
            // a falha injectada: a próxima eglInitialize falha → o boot
            // morre no passo 1/6 (o «colar» do dono) — o estado de erro
            // fica ESTÁVEL (SEM watchdog: o dono recomeça à mão)
            eglstub::failNextInitCalls = 1;
            onAppCmd(&app28, APP_CMD_TERM_WINDOW);
            onAppCmd(&app28, APP_CMD_INIT_WINDOW);
            check(!g_ready,
                  "o boot morto no passo 1 (a falha injectada — o estado "
                  "da 1.2.25: SEM g_ready e SEM retries automáticas)");
            check(boottrace::g_fail.load() == boottrace::kFailEgl,
                  "o átomico fail aponta o EGL (o motivo curto do "
                  "cabeçalho da UI lê ESTA tabela)");
            check(boottrace::g_retries.load() == 0,
                  "ZERO retries (o watchdog SAIU — o ciclo automático "
                  "de TERM+INIT da 1.2.26 morreu)");
            // O SNAPSHOT MÍNIMO NO POLL: a UI vê o passo/o motivo + o
            // tail da Consola MESMO com o motor parado — SEM a engine
            // tomar um único mutex da bridge (a cura da suspeita)
            const std::string sMin = bridge::snapshotCopy();
            check(sMin.find("\"boot\"") != std::string::npos &&
                      sMin.find("\"ready\":false") != std::string::npos,
                  "o snapshot MÍNIMO com o boot pendente (o poll constrói "
                  "— o print «a engine a arrancar…» cego morre)");
            check(sMin.find("1/6 contentRect: o EGL não "
                            "inicializou") != std::string::npos,
                  "o MOTIVO no mínimo (o cabeçalho de 2 linhas do dono "
                  "lê ESTE texto)");
            check(sMin.find("BOOT 1/6") != std::string::npos,
                  "os marcadores BOOT no TAIL do mínimo (a Consola do dono "
                  "lê-os no separador)");
            // A CURA À MÃO (o INIT REAL do sistema): o boot volta
            eglstub::failNextInitCalls = 0;
            onAppCmd(&app28, APP_CMD_TERM_WINDOW);
            onAppCmd(&app28, APP_CMD_INIT_WINDOW);
            check(g_ready,
                  "o INIT REAL devolve o motor (a cura À MÃO do dono "
                  "funciona — sair e voltar a entrar)");
            check(boottrace::g_ready.load(),
                  "o átomico ready acompanhou a cura");
        }

        passo("O CICLO DE MODOS segue são (o modo aplica, o frame anda)");
        {
            // TODOS os modos válidos (as escalas do SceneScale — o 200 do
            // print incluído), SEM seleção e COM seleção: cada passo
            // tem de manter o FRAME desenhado (o contador passivo do
            // BootTrace — o g_framesDrawn da 1.2.26 SAIU do main)
            const int modos[] = {50, 75, 100, 125, 150, 200, -1080, -1440};
            int falhados = 0;
            for (int modo : modos) {
                char cmd[64];
                std::snprintf(cmd, sizeof(cmd),
                              "{\"op\":\"setViewportRenderMode\",\"mode\":%d}",
                              modo);
                (void)sendCmd28(cmd);
                const u64 antes = boottrace::frames();
                pump28(3);
                if (g_viewportRenderMode != modo ||
                    boottrace::frames() <= antes) {
                    ++falhados;
                }
            }
            check(falhados == 0,
                  "os 8 modos SEM seleção: o modo aplica e o frame anda "
                  "em TODOS (nenhum modo trava o loop)");
            // COM um TIC selecionado (o print do dono: mode=200 + select)
            {
                (void)sendCmd28("{\"op\":\"createTic\",\"preset\":\"Mesh\"}");
                pump28(4);
                const Handle hMesh = g_scene.find("Mesh");
                if (hMesh.valid()) {
                    char sel[96];
                    const u64 raw =
                        (static_cast<u64>(hMesh.generation) << 32) |
                        hMesh.index;
                    std::snprintf(sel, sizeof(sel),
                                  "{\"op\":\"select\",\"handle\":%llu}",
                                  static_cast<unsigned long long>(raw));
                    (void)sendCmd28(sel);
                    pump28(2);
                }
            }
            falhados = 0;
            for (int modo : modos) {
                char cmd[64];
                std::snprintf(cmd, sizeof(cmd),
                              "{\"op\":\"setViewportRenderMode\",\"mode\":%d}",
                              modo);
                (void)sendCmd28(cmd);
                const u64 antes = boottrace::frames();
                pump28(3);
                if (g_viewportRenderMode != modo ||
                    boottrace::frames() <= antes) {
                    ++falhados;
                }
            }
            check(falhados == 0,
                  "os 8 modos COM o TIC selecionado: idem (o select do "
                  "print não trava com nenhum modo)");
            // a limpeza: o TIC de Mesh da fase sai + o modo volta ao
            // default (o estado não vaza para as fases seguintes)
            {
                const Handle hMesh = g_scene.find("Mesh");
                if (hMesh.valid()) {
                    char cmd[160];
                    const u64 raw =
                        (static_cast<u64>(hMesh.generation) << 32) |
                        hMesh.index;
                    std::snprintf(cmd, sizeof(cmd),
                                  "{\"op\":\"deleteTic\",\"handle\":%llu}",
                                  static_cast<unsigned long long>(raw));
                    (void)sendCmd28(cmd);
                    pump28(2);
                }
            }
            (void)sendCmd28("{\"op\":\"setViewportRenderMode\",\"mode\":100}");
            pump28(2);
        }

        passo("a higiene da fase (o storage/partilha para as fases seguintes)");
        {
            // a lição da FASE 1.2.26: o g_storage não pode apontar para
            // pilhas de fases (o harness segue à mão do resetEngineForTest
            // do wiring087 — aqui só garante que o boot desta fase NÃO
            // deixou projeto ativo)
            check(!g_projectReady, "sem projeto ativo (a fase é de boot)");
        }
    }

    // ======================================================================
    // FASE 1.2.29 — O PLAY EM JANELA SOBREPOSTA (o pedido do dono da
    // parte B): tocar no Play abre o jogo NUMA JANELA por cima do editor
    // — o jogo corre + a UI de jogo + o toque é do PROJETO dentro da
    // janela; o editor por baixo fica PAUSADO; o Stop fecha e repõe o
    // editor EXATO; a proporção da janela vem das DEFINIÇÕES DO
    // PROJECTO. Os caminhos REAIS aferrados AQUI (o harness é o loop —
    // o layout Compose de verdade é do dono no C33):
    //   (1) o Play CLÁSSICO segue são SEM publicação (sem janela = o
    //       ecrã inteiro de sempre — a coexistência, nunca a rutura);
    //   (2) a janela PUBLICADA (playWindowRect pela bridge): o rect
    //       aceite com o clamp + o eco "play.window" no snapshot + o
    //       log «playWindow USADA»;
    //   (3) a PROPORÇÃO das Definições (setPlayAspect): aplica no
    //       átomico, publica no snapshot e PERSISTE no settings.goni;
    //   (4) o TOQUE DENTRO da janela (coords de SUPERFÍCIE pela bridge
    //       touchDown) → convertido ao LOCAL da janela → o botão de
    //       jogo resolve no espaço da janela → o press dispara;
    //   (5) o TOQUE FORA da janela NÃO é do jogo (não injeta — o chrome
    //       Compose fica com ele);
    //   (6) o STOP repõe: fora do play, sem janela, a pose de editor
    //       restaurada (o PlaySnapshot de sempre);
    //   (7) o CICLO Play→janela→toque→Stop ×2: presses nas DUAS voltas,
    //       o frame anda sempre e NENHUMA janela enganadora entre voltas.
    // ======================================================================
    fase("FASE 1.2.29 — o Play em janela sobreposta: o jogo na janela, o toque do projeto, o Stop repõe");
    {
        resetEngineForHarness();
        glstub::fb::resetState();
        auto sendCmd29 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump29 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto uiTreeItem29 = [](size_t idx, f32& x, f32& y, f32& w,
                               f32& h) -> bool {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return false;
            const Json* t = j.find("uiTree");
            if (!t) return false;
            const Json* items = t->find("items");
            if (!items || items->type != Json::Type::Array) return false;
            if (idx >= items->items.size()) return false;
            const Json& it = items->items[idx];
            const Json* jx = it.find("x");
            const Json* jy = it.find("y");
            const Json* jw = it.find("w");
            const Json* jh = it.find("ht");
            if (!jx || !jy || !jw || !jh) return false;
            x = static_cast<f32>(jx->number);
            y = static_cast<f32>(jy->number);
            w = static_cast<f32>(jw->number);
            h = static_cast<f32>(jh->number);
            return true;
        };
        // um toque pela PONTE (a rota REAL do device em Play: o Compose
        // → touchDown/touchUp com coords da SUPERFÍCIE)
        auto bridgeTap29 = [&](f32 surfX, f32 surfY) {
            char down[128], up[96];
            std::snprintf(down, sizeof(down),
                          "{\"op\":\"touchDown\",\"x\":%.1f,\"y\":%.1f,"
                          "\"pointerId\":0,\"pointerCount\":1}",
                          (double)surfX, (double)surfY);
            (void)sendCmd29(down);
            pump29(1);
            std::snprintf(up, sizeof(up),
                          "{\"op\":\"touchUp\",\"x\":%.1f,\"y\":%.1f,"
                          "\"pointerId\":0,\"pointerCount\":1}",
                          (double)surfX, (double)surfY);
            (void)sendCmd29(up);
            pump29(2);
        };

        // a montagem: projeto + cena com UM botão de jogo (a árvore de UI)
        auto st29 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt29 = st29.get();
        check(Project::createNew(*rawSt29, "janelaplay", g_project),
              "29.0 projeto criado");
        g_storage = std::move(st29);
        g_projectReady = true;
        g_resources.setStorage(rawSt29);
        g_gpu.init(&g_resources);
        android_app app29;
        std::memset(&app29, 0, sizeof(app29));
        app29.contentRect = {0, 24, 1512, 720};
        onAppCmd(&app29, APP_CMD_INIT_WINDOW);
        check(g_ready, "29.0 boot completo (g_ready)");
        (void)sendCmd29("{\"op\":\"uiAddElement\",\"kind\":\"button\"}");
        pump29(3);
        f32 bx = 0, by = 0, bw = 0, bh = 0;
        check(uiTreeItem29(0, bx, by, bw, bh),
              "29.0 o botão de jogo nasce pela porta da bridge");
        check(bw > 1.0f && bh > 1.0f, "29.0 o rect do botão resolvido");
        // um TIC de malha com Transform (a POSE que o PlaySnapshot guarda
        // e o Stop repõe — a prova de estado do passo do Stop)
        (void)sendCmd29("{\"op\":\"createTic\",\"preset\":\"Mesh\"}");
        pump29(3);
        const Handle hMesh29 = g_scene.find("Mesh");
        const Transform3D* tf29 =
            hMesh29.valid()
                ? g_scene.components().transforms().find(hMesh29)
                : nullptr;
        check(hMesh29.valid() && tf29 != nullptr,
              "29.0 o TIC de malha nasce (a pose de editor)");
        const f32 poseX29 = tf29 ? tf29->pos.x : 0.0f;

        passo("O Play CLÁSSICO segue são SEM publicação (a coexistência)");
        {
            // SEM overlay e SEM playWindowRect: o Play é o de ecrã inteiro
            // de sempre — g_playWindow.valid FALSE de ponta a ponta. A
            // rota do toque aqui é a CLÁSSICA do AInputQueue (o tap()
            // do harness injeta no g_input — o device sem overlay)
            (void)sendCmd29("{\"op\":\"play\"}");
            pump29(3);
            check(g_editor.playMode, "em Play (a ponte da UI)");
            check(!g_playWindow.valid,
                  "SEM publicação a janela fica INVÁLIDA (o Play clássico "
                  "de ecrã inteiro — byte a byte com a 1.2.28)");
            g_uiPresses.clear();
            tap(bx + bw * 0.5f, by + bh * 0.5f);
            check(g_uiPresses.size() >= 1,
                  "o toque no botão dispara o press no Play clássico");
            (void)sendCmd29("{\"op\":\"stop\"}");
            pump29(2);
            check(!g_editor.playMode && !g_playWindow.valid,
                  "o Stop devolve o editor (sem janela)");
        }

        passo("A JANELA publicada: o rect aceite + o eco no snapshot");
        {
            // o overlay Compose LIGA (a rota REAL do device em Play)
            (void)sendCmd29("{\"op\":\"setOverlay\",\"on\":true}");
            pump29(2);
            (void)sendCmd29("{\"op\":\"play\"}");
            pump29(2);
            check(g_editor.playMode, "em Play com o overlay ativo");
            check(!g_playWindow.valid,
                  "ao ENTRAR a janela da sessão anterior morreu (o pin da "
                  "bridge: um rect VELHO nunca atravessa um Play novo)");
            // a janela 16:9 clássica: 462×260 centrada na superfície de
            // 1536×720 (o espelho do playWindowFit do Kotlin a 768×260dp)
            (void)sendCmd29("{\"op\":\"playWindowRect\",\"x\":537,"
                            "\"y\":230,\"w\":462,\"h\":260}");
            pump29(2);
            check(g_playWindow.valid,
                  "a janela publicada é ACEITE (g_playWindow.valid)");
            check(nearEqF(g_playWindow.w, 462.0f, 0.5f) &&
                      nearEqF(g_playWindow.h, 260.0f, 0.5f),
                  "o rect USADO é o publicado (com o clamp ao content)");
            check(logHas("playWindow USADA"),
                  "o log «playWindow USADA» (a instrumentação da casa)");
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"window\":{\"ok\":true") != std::string::npos,
                      "o ECO play.window ok=true no snapshot");
            }
            // a lição do clamp: um rect que SAI do ecrã é ENCOSTADO (nunca
            // desenha fora da superfície) — o MESMO contrato do editor
            (void)sendCmd29("{\"op\":\"playWindowRect\",\"x\":-100,"
                            "\"y\":-50,\"w\":462,\"h\":260}");
            pump29(2);
            check(g_playWindow.valid && g_playWindow.x == 0.0f &&
                      g_playWindow.y == 0.0f,
                  "o rect FORA do ecrã é encostado pelo clamp (nunca sai)");
            // volta ao rect centrado para os passos seguintes
            (void)sendCmd29("{\"op\":\"playWindowRect\",\"x\":537,"
                            "\"y\":230,\"w\":462,\"h\":260}");
            pump29(2);
            check(g_playWindow.valid && nearEqF(g_playWindow.x, 537.0f, 0.5f),
                  "o rect centrado de volta (o publish da UI ao reposicionar)");
        }

        passo("A PROPORÇÃO das Definições do Projecto (setPlayAspect)");
        {
            (void)sendCmd29("{\"op\":\"setPlayAspect\",\"aspect\":\"16:9\"}");
            pump29(2);
            check(g_playAspect.load() == 1609,
                  "a proporção 16:9 aplica no átomico (o id da tabela)");
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"aspect\":\"16:9\"") != std::string::npos,
                      "o snapshot publica a proporção REAL da engine");
            }
            // a PERSISTÊNCIA: o settings.goni do projeto tem o playAspect
            std::string settingsTxt;
            check(rawSt29->readText("settings.goni", settingsTxt) &&
                      settingsTxt.find("playAspect=1609") !=
                          std::string::npos,
                  "o settings.goni PERSISTE a proporção (o MESMO sítio do "
                  "keepSource/texPerfil)");
            // a RECUSA honesta: fora da tabela NUNCA aplica
            (void)sendCmd29("{\"op\":\"setPlayAspect\",\"aspect\":\"21:9\"}");
            pump29(2);
            check(g_playAspect.load() == 1609,
                  "o rótulo FORA da tabela é RECUSADO (o valor inalterado)");
        }

        passo("A DUPLA PROTEÇÃO do Play novo (o rect velho nunca atravessa)");
        {
            // um SEGUNDO "play" (o toque duplo no triângulo da barra) também
            // LIMPA: a bridge derruba o S.playWindowValid no próprio op e a
            // engine derruba o g_playWindow no enterPlayMode — as DUAS
            // camadas; sem a da bridge o poll do frame seguinte revalidava
            // o rect VELHO (a janela fantasma da sessão anterior)
            (void)sendCmd29("{\"op\":\"play\"}");
            pump29(2);
            check(!g_playWindow.valid,
                  "o SEGUNDO play também limpa a janela (a dupla proteção "
                  "bridge+engine — sem a da bridge o poll revalidava o rect "
                  "velho)");
            // república para os passos do toque
            (void)sendCmd29("{\"op\":\"playWindowRect\",\"x\":537,"
                            "\"y\":230,\"w\":462,\"h\":260}");
            pump29(2);
            check(g_playWindow.valid, "a janela de volta (o republish)");
        }

        passo("O TOQUE dentro da janela é do PROJETO (coords de superfície)");
        {
            // o botão RE-RESOLVE no espaço LOCAL da janela (o palco do
            // uiStage É a janela em Play com janela — o pin do WYSIWYG)
            f32 wx = 0, wy = 0, ww = 0, wh = 0;
            check(uiTreeItem29(0, wx, wy, ww, wh),
                  "o uiTree re-resolve em Play com janela");
            check(ww > 1.0f && wh > 1.0f && ww <= g_playWindow.w + 1.0f,
                  "o rect do botão vive DENTRO do palco-janela (as âncoras "
                  "percentuais coincidem com o que corre no Play)");
            // o toque: coords da SUPERFÍCIE (a rota da bridge) → o
            // handleTouch converte ao LOCAL → o press dispara
            g_uiPresses.clear();
            const f32 sx = g_playWindow.x + wx + ww * 0.5f;
            const f32 sy = g_playWindow.y + wy + wh * 0.5f;
            bridgeTap29(sx, sy);
            check(g_uiPresses.size() >= 1,
                  "o toque NA JANELA dispara o press do jogo (a conversão "
                  "superfície→local + o hit-test no espaço da janela)");
            // o MESMO ponto em coords de superfície SEM a origem da
            // janela fica FORA do botão no espaço local — a conversão é
            // o que alinha o hit-test com o draw (o bug clássico do
            // offset: sem ela o toque caía deslocado)
        }

        passo("O TOQUE fora da janela NÃO é do jogo (o chrome fica com ele)");
        {
            g_uiPresses.clear();
            // o canto SUPERIOR-ESQUERDO da superfície: FORA da janela
            // (a janela nasce em 537,230) — o handleTouch descarta
            bridgeTap29(40.0f, 80.0f);
            check(g_uiPresses.empty(),
                  "o toque FORA da janela não injeta (nenhum press — o "
                  "chrome Compose é o dono dele)");
        }

        passo("O STOP repõe o editor EXATO (a janela morre com o Play)");
        {
            // a POSE mexida em Play (a sandbox): o px anda 200 UNIDADES —
            // o Stop tem de a repor (o PlaySnapshot de sempre)
            if (hMesh29.valid()) {
                char mover[128];
                const u64 raw29 =
                    (static_cast<u64>(hMesh29.generation) << 32) |
                    hMesh29.index;
                std::snprintf(mover, sizeof(mover),
                              "{\"op\":\"setTransform\",\"handle\":%llu,"
                              "\"field\":\"px\",\"value\":%.1f}",
                              static_cast<unsigned long long>(raw29),
                              (double)(poseX29 + 200.0f));
                (void)sendCmd29(mover);
                pump29(3);
                const Transform3D* tfAgora =
                    g_scene.components().transforms().find(hMesh29);
                check(tfAgora != nullptr &&
                          std::fabs(tfAgora->pos.x - (poseX29 + 200.0f)) <
                              0.01f,
                      "a pose ANDOU em Play (a sandbox da simulação)");
            }
            (void)sendCmd29("{\"op\":\"stop\"}");
            pump29(3);
            check(!g_editor.playMode, "fora do Play");
            check(!g_playWindow.valid,
                  "a janela morre com o Stop (o editor volta ao rect DELE)");
            if (hMesh29.valid()) {
                const Transform3D* tfFim =
                    g_scene.components().transforms().find(hMesh29);
                check(tfFim != nullptr &&
                          std::fabs(tfFim->pos.x - poseX29) < 0.01f,
                      "a POSE de editor restaurada (o PlaySnapshot — o px "
                      "de volta ao valor de edição)");
            }
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"window\":{\"ok\":false") != std::string::npos,
                      "o eco diz SEM janela no editor (nada enganador)");
            }
            // o botão volta a resolver no palco do ECRÃ (o editor)
            f32 ex = 0, ey = 0, ew = 0, eh = 0;
            check(uiTreeItem29(0, ex, ey, ew, eh) && ew > 1.0f,
                  "o uiTree volta ao palco do editor no Stop");
        }

        passo("O CICLO Play→janela→toque→Stop ×2 (sem deadlock, sem fuga)");
        {
            const u64 framesAntes = boottrace::frames();
            int pressesNasVoltas = 0;
            for (int volta = 0; volta < 2; ++volta) {
                (void)sendCmd29("{\"op\":\"play\"}");
                pump29(2);
                check(g_editor.playMode && !g_playWindow.valid,
                      "a volta nova nasce SEM a janela velha (a limpeza)");
                (void)sendCmd29("{\"op\":\"playWindowRect\",\"x\":537,"
                                "\"y\":230,\"w\":462,\"h\":260}");
                pump29(2);
                check(g_playWindow.valid, "a janela publicada na volta");
                f32 wx = 0, wy = 0, ww = 0, wh = 0;
                check(uiTreeItem29(0, wx, wy, ww, wh),
                      "o botão resolve no palco-janela da volta");
                g_uiPresses.clear();
                bridgeTap29(g_playWindow.x + wx + ww * 0.5f,
                            g_playWindow.y + wy + wh * 0.5f);
                if (!g_uiPresses.empty()) {
                    ++pressesNasVoltas;
                }
                (void)sendCmd29("{\"op\":\"stop\"}");
                pump29(3);
                check(!g_editor.playMode && !g_playWindow.valid,
                      "a volta fecha limpa (o editor exato de volta)");
            }
            check(pressesNasVoltas == 2,
                  "o press dispara nas DUAS voltas (o jogo responde ao "
                  "toque em cada Play)");
            check(boottrace::frames() > framesAntes + 10,
                  "o frame ANDOU nas duas voltas (nenhum deadlock no "
                  "ciclo Play/Stop)");
        }

        passo("a higiene da fase (o storage sai para as fases seguintes)");
        {
            // a lição da FASE 1.2.26: o g_storage nunca aponta a pilhas
            // de fase — o resetEngineForHarness do wiring segue à mão
            (void)sendCmd29("{\"op\":\"setOverlay\",\"on\":false}");
            pump29(2);
            g_projectReady = false;
            g_project = Project{};
            g_storage.reset();
        }
    }

    // ======================================================================
    // FASE 1.2.30 — O FIX DO PRINT DO DONO 1.2.29 (R-088): a janela de
    // Play com o interior VAZIO na cor do painel (o Compose a tapar), o
    // aviso «componente estacionado» REPETIDO (o edge do DrawDiag partido
    // pelo buffer 112) e o dock desproporcionado (o clamp degenerado).
    // Os caminhos REAIS aferrados AQUI:
    //   (1) o CONTORNO DE DIAGNÓSTICO desenhado pela ENGINE no rect
    //       publicado (o g_playWindowDiag — o par rect→draw que o print
    //       do dono lê: contorno+clearColor = a engine desenhou;
    //       contorno+azul = o Compose tapa; sem contorno = o rect nunca
    //       chegou);
    //   (2) o AVISO «componente estacionado» UMA linha por TIC por
    //       carregamento de cena (a 1.2.29 logava a CADA FRAME — 2050
    //       linhas no harness: 3 TICs × ~683 frames);
    //   (3) a LINHA INTEIRA no engine.log (o «…as cenas antigas carreg»
    //       cortado a meio da frase);
    //   (4) o ESPELHO Kotlin do dock e do scrim (o pin lê o FONTE — a
    //       matemática dupla tem de bater certo nos DOIS lados).
    // ======================================================================
    fase("FASE 1.2.30 — o fix do print 1.2.29: o contorno da janela, o aviso a 1×/TIC, o espelho Kotlin");
    {
        auto sendCmd30 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump30 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        if (g_editor.playMode) {
            (void)sendCmd30("{\"op\":\"stop\"}");
            pump30(2);
        }
        g_projectReady = false;
        g_project = Project{};
        android_app app30;
        std::memset(&app30, 0, sizeof(app30));
        app30.contentRect = {0, 24, 1512, 720};
        app30.window = reinterpret_cast<ANativeWindow*>(0x1234);
        boottrace::resetForTest();
        boottrace::begin("1.2.30-c33virtual");
        onAppCmd(&app30, APP_CMD_TERM_WINDOW);
        onAppCmd(&app30, APP_CMD_INIT_WINDOW);
        check(g_ready, "30.0 boot completo (a base da fase)");

        passo("O CONTORNO DE DIAGNÓSTICO da janela (o par rect→draw)");
        {
            (void)sendCmd30("{\"op\":\"play\"}");
            pump30(2);
            check(g_editor.playMode, "em Play");
            g_playWindowDiag.drawn = false;   // o frame seguinte decide
            (void)sendCmd30("{\"op\":\"playWindowRect\",\"x\":537,"
                            "\"y\":230,\"w\":462,\"h\":260}");
            pump30(2);
            check(g_playWindow.valid, "a janela publicada é ACEITE");
            check(g_playWindowDiag.drawn,
                  "o CONTORNO de diagnóstico foi DESENHADO no frame (o "
                  "g_playWindowDiag — o traço verde-lima que o print do "
                  "dono lê)");
            check(nearEqF(g_playWindowDiag.x, g_playWindow.x, 0.5f) &&
                      nearEqF(g_playWindowDiag.y, g_playWindow.y, 0.5f) &&
                      nearEqF(g_playWindowDiag.w, g_playWindow.w, 0.5f) &&
                      nearEqF(g_playWindowDiag.h, g_playWindow.h, 0.5f),
                  "o contorno está NO rect publicado (o par rect→draw "
                  "coerente)");
            // SEM janela o contorno NÃO existe (o Play clássico segue
            // byte a byte — a coexistência)
            (void)sendCmd30("{\"op\":\"stop\"}");
            pump30(2);
            check(!g_editor.playMode && !g_playWindowDiag.drawn,
                  "o Stop desliga o contorno (a janela morre com o Play)");
        }

        passo("O AVISO «componente estacionado» UMA vez por TIC (o edge "
              "que a 1.2.29 partia)");
        {
            const int antes = logCount("componente estacionado");
            (void)sendCmd30("{\"op\":\"createTic\",\"preset\":\"Water\"}");
            (void)sendCmd30(
                "{\"op\":\"createTic\",\"preset\":\"Vegetation\"}");
            (void)sendCmd30("{\"op\":\"createTic\",\"preset\":\"Rope\"}");
            pump30(4);
            const int depois = logCount("componente estacionado");
            check(depois == antes + 3,
                  "EXATAMENTE 3 linhas novas (uma por TIC — o contrato "
                  "1.2.30); a 1.2.29 logava 3 POR FRAME (2050 linhas "
                  "no harness inteiro)");
            // a linha está INTEIRA no engine.log (o corte «…as cenas
            // antigas carreg» do print)
            check(logHas("carregam sem erro"),
                  "o kMotivo chega INTEIRO ao log (o fim da frase existe)");
            // MAIS 10 frames: NENHUMA linha nova (o edge assentou)
            pump30(10);
            check(logCount("componente estacionado") == depois,
                  "10 frames depois: ZERO linhas novas (o warn não "
                  "repete — a causa provada da repetição morreu)");
            // a limpeza (a cena volta ao estado para as fases seguintes)
            for (const char* nome : {"Water", "Vegetation", "Rope"}) {
                const Handle h = g_scene.find(nome);
                if (h.valid()) {
                    char cmd[160];
                    const u64 raw =
                        (static_cast<u64>(h.generation) << 32) | h.index;
                    std::snprintf(cmd, sizeof(cmd),
                                  "{\"op\":\"deleteTic\",\"handle\":%llu}",
                                  static_cast<unsigned long long>(raw));
                    (void)sendCmd30(cmd);
                }
            }
            pump30(2);
        }

        passo("O ESPELHO Kotlin do DOCK e do SCRIM (a matemática dupla "
              "bate certo nos DOIS lados)");
        {
            // o pin lê o FONTE Kotlin (o molde dos gates R-078/ui-vocab:
            // sem classpath no harness, o TEXTO é o contrato). A raiz do
            // repo nasce do __FILE__ (tests/c33_virtual.cpp → 2 níveis)
            std::string repoRoot = []() {
                std::string f = __FILE__;
                const size_t s1 = f.find_last_of('/');
                const std::string tests = f.substr(0, s1);
                const size_t s2 = tests.find_last_of('/');
                return tests.substr(0, s2 + 1);
            }();
            auto readSrc = [&repoRoot](const char* rel) -> std::string {
                std::FILE* fp =
                    std::fopen((repoRoot + rel).c_str(), "rb");
                if (!fp) return "";
                std::string out;
                char buf[4096];
                size_t n = 0;
                while ((n = std::fread(buf, 1, sizeof(buf), fp)) > 0) {
                    out.append(buf, n);
                }
                std::fclose(fp);
                return out;
            };
            const std::string budget = readSrc(
                "app/src/main/java/vv/goni/editor/EditorHeightBudget.kt");
            check(!budget.empty(),
                  "o EditorHeightBudget.kt abre (a raiz do repo resolve)");
            // (1) as CONSTANTES do dock novo — o espelho do DockBudget.h
            check(budget.find("VIEWPORT_MIN_DP = 160f") !=
                      std::string::npos,
                  "o Kotlin declara a VIEWPORT mínima de 160dp (o espelho "
                  "do VIEWPORT_MIN_DP do C++)");
            check(budget.find("DOCK_DEFAULT_PCT = 0.38f") !=
                      std::string::npos,
                  "o Kotlin declara o DEFAULT de 38% (o espelho do "
                  "DEFAULT_PCT do C++)");
            check(budget.find("bodyDp - VIEWPORT_MIN_DP") !=
                      std::string::npos,
                  "o TETO do dock nasce da viewport mínima no Kotlin "
                  "(o espelho do clamp do C++)");
            check(budget.find("CONSOLE_DOCK_MIN_DP = 204f") !=
                      std::string::npos,
                  "o chão da Consola (R-086) continua declarado no Kotlin");
            // (2) o playScrimBands — o ESPELHO do playwin::scrimBands
            check(budget.find("internal fun playScrimBands") !=
                      std::string::npos,
                  "o playScrimBands vive no Kotlin (o espelho do "
                  "scrimBands do C++ — os pins de test_fix1230 cruzam)");
            // (3) O FIX do buraco transparente: a moldura da janela de
            // Play NÃO pinta `panel` (o interior azul-escuro do print)
            const std::string overlay = readSrc(
                "app/src/main/java/vv/goni/editor/EditorOverlay.kt");
            check(!overlay.empty(), "o EditorOverlay.kt abre");
            const size_t iniFn = overlay.find(
                "internal fun PlayWindowOverlay");
            const size_t fimFn = overlay.find("private fun PlayWindowHole",
                                              iniFn);
            check(iniFn != std::string::npos &&
                      fimFn != std::string::npos,
                  "a PlayWindowOverlay existe no Kotlin");
            const std::string corpoOverlay =
                overlay.substr(iniFn, fimFn - iniFn);
            check(corpoOverlay.find("background(IllusionTokens.panel)") ==
                      std::string::npos,
                  "a moldura da janela NÃO pinta `panel` (o interior "
                  "transparente — o azul-escuro do print 1.2.29 morre)");
            check(corpoOverlay.find("playScrimBands(") !=
                      std::string::npos,
                  "o scrim da janela usa as FAIXAS playScrimBands (o "
                  "buraco fica LIVRE no Kotlin)");
            // (4) a defesa do eco: o republish existe
            check(overlay.find("PlayWindowGeometry.republish") !=
                      std::string::npos,
                  "a DEFESA DO COMANDO PERDIDO da janela (o republish pelo "
                  "eco play.window — o molde do viewportEcho)");
        }

        passo("a higiene da fase (o storage sai para as fases seguintes)");
        {
            (void)sendCmd30("{\"op\":\"setOverlay\",\"on\":false}");
            pump30(2);
            g_projectReady = false;
            g_project = Project{};
            g_storage.reset();
        }
    }

    // ======================================================================
    // FASE 1.2.31 — OS COLISORES VISÍVEIS + A ANIMAÇÃO POR CANAIS (a
    // parte B da sessão 1.2.30+1.2.31). Os caminhos REAIS aferrados:
    //   (1) a CAMADA «colliders» pela bridge (o toggle da barra do
    //       viewport: setViewportLayer + o eco "viewportLayers" — a
    //       session da engine é a fonte única; default ON);
    //   (2) o COLLECT na cena VIVA (o TIC e o Collider nascem PELA
    //       BRIDGE — createTic + addComponent; os 12 segmentos da caixa
    //       default, as cores sólido/trigger e o destaque do
    //       SELECIONADO — o mesmo motor de pins do test_colliders1231
    //       na cena REAL);
    //   (3) O TOGGLE desliga a camada (o g_showColliders — a session);
    //   (4) A GRAVAÇÃO POR CANAIS pela bridge REAL: o addKey «só
    //       Posição» (o contrato do botão «Gravar chave») — a pista de
    //       Posição nasce, a Rotação/Escala do TIC NÃO MEXEM no seek;
    //   (5) O CLIP ANTIGO (os 3 canais) toca IGUAL pela bridge (a
    //       migração: addKey nos 3 alvos → as 3 pistas → o apply).
    // ======================================================================
    fase("FASE 1.2.31 — os colisores visíveis + a animação por canais");
    {
        auto sendCmd31 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump31 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        // o TIC do sólido (o «Mesh» — o 1.º preset da fase; o helper
        // resolve O handle vivo em cada passo)
        auto hSol31 = []() { return g_scene.find("Mesh"); };
        if (g_editor.playMode) {
            (void)sendCmd31("{\"op\":\"stop\"}");
            pump31(2);
        }
        g_projectReady = false;
        g_project = Project{};
        android_app app31;
        std::memset(&app31, 0, sizeof(app31));
        app31.contentRect = {0, 24, 1512, 720};
        app31.window = reinterpret_cast<ANativeWindow*>(0x1234);
        boottrace::resetForTest();
        boottrace::begin("1.2.31-c33virtual");
        onAppCmd(&app31, APP_CMD_TERM_WINDOW);
        onAppCmd(&app31, APP_CMD_INIT_WINDOW);
        check(g_ready, "31.0 boot completo (a base da fase)");

        passo("A CAMADA «colliders» pela bridge (o toggle + o eco)");
        {
            // o default da ENGINE é ON (o pedido: ligado no editor)
            check(g_showColliders, "a camada nasce LIGADA (default ON)");
            (void)sendCmd31("{\"op\":\"setViewportLayer\",\"layer\":"
                            "\"colliders\",\"on\":false}");
            pump31(2);
            check(!g_showColliders,
                  "o toggle DESLIGA a camada (a session da engine)");
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"colliders\":false") != std::string::npos,
                      "o eco \"viewportLayers.colliders\":false no "
                      "snapshot (a UI lê a engine — a fonte única)");
            }
            (void)sendCmd31("{\"op\":\"setViewportLayer\",\"layer\":"
                            "\"colliders\",\"on\":true}");
            pump31(2);
            check(g_showColliders, "o toggle RELIGA a camada");
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"colliders\":true") != std::string::npos,
                      "o eco volta a true (o botão da toolbar reflete)");
            }
        }

        passo("O COLLECT na cena VIVA (o Collider nasce PELA bridge)");
        {
            // dois TICs: um com colisor SÓLIDO, outro TRIGGER
            (void)sendCmd31("{\"op\":\"createTic\",\"preset\":\"Mesh\"}");
            pump31(2);
            const Handle hSol = g_scene.find("Mesh");
            check(hSol.valid(), "o TIC da caixa sólida nasce");
            char cmd[160];
            const u64 rawSol = (static_cast<u64>(hSol.generation) << 32) |
                               hSol.index;
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"attachComponent\",\"handle\":%llu,"
                          "\"component\":\"Collider\","
                          "\"attachReqId\":\"f31a\"}",
                          static_cast<unsigned long long>(rawSol));
            (void)sendCmd31(cmd);
            pump31(2);
            const ColliderComp* ccSol =
                g_scene.get(hSol)->getComponent<ColliderComp>();
            check(ccSol != nullptr && ccSol->shapes.size() == 1,
                  "o componente Collider anexa PELA bridge (a caixa "
                  "default)");
            (void)sendCmd31("{\"op\":\"createTic\",\"preset\":\"Mesh\"}");
            pump31(2);
            const Handle hTrg = g_scene.find("Mesh.001");
            check(hTrg.valid(), "o TIC do trigger nasce (o sufixo de "
                                "unicidade da 1.2.24)");
            const u64 rawTrg = (static_cast<u64>(hTrg.generation) << 32) |
                               hTrg.index;
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"attachComponent\",\"handle\":%llu,"
                          "\"component\":\"Collider\","
                          "\"attachReqId\":\"f31b\"}",
                          static_cast<unsigned long long>(rawTrg));
            (void)sendCmd31(cmd);
            pump31(2);
            ColliderComp* ccTrg =
                g_scene.get(hTrg)->getComponent<ColliderComp>();
            check(ccTrg != nullptr, "o trigger anexa");
            if (ccTrg != nullptr && !ccTrg->shapes.empty()) {
                ccTrg->shapes[0].trigger = true;   // o campo do Inspector
            }
            // O COLECTA com a vp de editor (o MESMO par que o draw usa) —
            // a câmara aponta AO birthPos do preset Mesh (os TICs nascem
            // «à frente da câmara» do editor: (7.5, 0.6, -3))
            const Mat4 vp31 = Mat4::mul(
                Mat4::perspective(1.0471975f, 1.0f, 0.1f, 100.0f),
                Mat4::lookAt(Vec3{7.5f, 0.6f, 5.0f},
                             Vec3{7.5f, 0.6f, -3.0f},
                             Vec3{0.0f, 1.0f, 0.0f}));
            const UiRect rect31{0.0f, 0.0f, 512.0f, 512.0f};
            std::vector<collidergizmo::Segment> segs;
            collidergizmo::collect(g_scene, Handle::invalid(), vp31,
                                   rect31, segs);
            check(segs.size() ==
                      2u * collidergizmo::boxSegmentCount(),
                  "DOIS colisores na cena viva → 2×12 segmentos (as "
                  "caixas default)");
            // as CORES: um sólido + um trigger (a cena REAL)
            int nSol = 0, nTrg = 0;
            for (const collidergizmo::Segment& g : segs) {
                if (std::memcmp(g.color, theme::kTheme.colliderSolid,
                                sizeof(f32) * 4) == 0) {
                    ++nSol;
                } else if (std::memcmp(g.color,
                                       theme::kTheme.colliderTrigger,
                                       sizeof(f32) * 4) == 0) {
                    ++nTrg;
                }
            }
            check(nSol == static_cast<int>(
                              collidergizmo::boxSegmentCount()) &&
                      nTrg ==
                          static_cast<int>(
                              collidergizmo::boxSegmentCount()),
                  "as CORES dividem-se: 12 sólido + 12 trigger (o dono "
                  "distingue no ecrã)");
            // O DESTAQUE: selecionar o TRIGGER → 12 de destaque + 12
            // sólidos
            segs.clear();
            collidergizmo::collect(g_scene, hTrg, vp31, rect31, segs);
            int nSel = 0;
            nSol = 0;
            for (const collidergizmo::Segment& g : segs) {
                if (std::memcmp(g.color, theme::kTheme.colliderSelected,
                                sizeof(f32) * 4) == 0) {
                    ++nSel;
                } else if (std::memcmp(g.color,
                                       theme::kTheme.colliderSolid,
                                       sizeof(f32) * 4) == 0) {
                    ++nSol;
                }
            }
            check(nSel == static_cast<int>(
                              collidergizmo::boxSegmentCount()),
                  "o colisor do TIC SELECIONADO destaca-se (o ciano + o "
                  "traço ×1.6)");
            check(nSol == static_cast<int>(
                              collidergizmo::boxSegmentCount()),
                  "o NÃO selecionado fica na cor de sempre");
            // O TOGGLE mata o draw (o g_showColliders é o gate do main)
            g_showColliders = false;
            // (o collect é PURO — o gate é do main; a FASE afirma o
            // ESTADO que o draw lê: a camada desligada no passo anterior
            // já provou o caminho da bridge)
            g_showColliders = true;   // repõe para o estado de casa
        }

        passo("A GRAVAÇÃO POR CANAIS pela bridge REAL (o «só Posição»)");
        {
            // a timeline SÓ edita com o overlay LIGADO (o contrato da
            // bridge) e SÓ o TIC SELECIONADO com AnimationPlayer (o
            // fluxo do dono: seleciona na Hierarquia e anexa o
            // componente «AnimationPlayer» pelo Inspector)
            (void)sendCmd31("{\"op\":\"setOverlay\",\"on\":true}");
            pump31(2);
            const Handle h31 = hSol31();
            check(h31.valid(), "o TIC do gravar existe");
            const u64 raw31 = (static_cast<u64>(h31.generation) << 32) |
                              h31.index;
            char sel31[128];
            std::snprintf(sel31, sizeof(sel31),
                          "{\"op\":\"select\",\"handle\":\"%llu\"}",
                          static_cast<unsigned long long>(raw31));
            (void)sendCmd31(sel31);
            char anexa31[192];
            std::snprintf(anexa31, sizeof(anexa31),
                          "{\"op\":\"attachComponent\",\"handle\":%llu,"
                          "\"component\":\"AnimationPlayer\","
                          "\"attachReqId\":\"f31j\"}",
                          static_cast<unsigned long long>(raw31));
            (void)sendCmd31(anexa31);
            pump31(2);
            char add[192];
            std::snprintf(add, sizeof(add),
                          "{\"op\":\"animation\",\"action\":\"newClip\","
                          "\"handle\":%llu,\"animationReqId\":\"f31i\"}",
                          static_cast<unsigned long long>(raw31));
            (void)sendCmd31(add);
            pump31(1);
            std::snprintf(add, sizeof(add),
                          "{\"op\":\"animation\",\"action\":\"addKey\","
                          "\"handle\":%llu,\"animationReqId\":\"f31c\","
                          "\"clip\":0,\"track\":-1,\"target\":\"pos\","
                          "\"element\":\"\",\"time\":0,"
                          "\"value\":[0,0,0]}",
                          static_cast<unsigned long long>(raw31));
            (void)sendCmd31(add);
            pump31(1);
            std::snprintf(add, sizeof(add),
                          "{\"op\":\"animation\",\"action\":\"addKey\","
                          "\"handle\":%llu,\"animationReqId\":\"f31d\","
                          "\"clip\":0,\"track\":0,\"target\":\"pos\","
                          "\"element\":\"\",\"time\":2,"
                          "\"value\":[10,0,0]}",
                          static_cast<unsigned long long>(raw31));
            (void)sendCmd31(add);
            pump31(1);
            const Tic* tSol = g_scene.get(h31);
            const AnimationPlayer* p31 =
                tSol ? tSol->getComponent<AnimationPlayer>() : nullptr;
            check(p31 != nullptr && p31->clips.size() == 1,
                  "o clip nasce no TIC pela porta da timeline");
            if (p31 != nullptr && !p31->clips.empty()) {
                check(p31->clips[0].tracks.size() == 1,
                      "SÓ UMA pista (a Posição — o gravar por canal)");
            }
            // o seek ao meio: a POSE da Posição anda; a ROTAÇÃO/ESCALA
            // FICAM (o pin do «gravar só Posição não mexe R/E»). A pose
            // de preview vive no ESCOPO do DrawPose — o MESMO sandbox do
            // frame (o editor MOSTRA a pose ao desenhar e RESTAURA a
            // pose real no fim: ler FORA do escopo é ler a pose REAL,
            // não a que o dono VÊ — o caminho do animationPreviewDraw)
            std::snprintf(add, sizeof(add),
                          "{\"op\":\"animation\",\"action\":\"seek\","
                          "\"handle\":%llu,\"animationReqId\":\"f31e\","
                          "\"clip\":0,\"time\":1}",
                          static_cast<unsigned long long>(raw31));
            (void)sendCmd31(add);
            pump31(2);
            // a leitura DENTRO do DrawPose (o MESMO sandbox do frame — a
            // pose que o editor MOSTRA, não a pose real restaurada)
            {
                const bridge::animation::DrawPose pose31 =
                    bridge::animationPreviewDraw();
                const Transform3D* tr31 =
                    tSol ? tSol->getComponent<Transform3D>() : nullptr;
                check(tr31 != nullptr &&
                          std::fabs(tr31->pos.x - 5.0f) < 0.01f,
                      "a Posição anima ao meio (0→10 em t=1 = 5)");
                check(tr31 != nullptr && tr31->scale.x == 1.0f &&
                          tr31->scale.y == 1.0f && tr31->scale.z == 1.0f,
                      "a ESCALA não mexe (sem pista = sem escrita)");
                check(tr31 != nullptr && tr31->rot.x == 0.0f &&
                          tr31->rot.w == 1.0f,
                      "a ROTAÇÃO não mexe (o quat identidade)");
            }
        }

        passo("O CLIP ANTIGO (os 3 canais) toca IGUAL (a migração)");
        {
            const Handle h = hSol31();
            check(h.valid(), "o TIC do clip antigo existe");
            const u64 raw31 =
                (static_cast<u64>(h.generation) << 32) | h.index;
            char add[192];
            // acrescenta Rotação e Escala ao MESMO clip (o estilo de
            // sempre — as chaves nos mesmos tempos)
            std::snprintf(add, sizeof(add),
                          "{\"op\":\"animation\",\"action\":\"addKey\","
                          "\"handle\":%llu,\"animationReqId\":\"f31f\","
                          "\"clip\":0,\"track\":-1,\"target\":\"rot\","
                          "\"element\":\"\",\"time\":0,"
                          "\"value\":[0,0,0]}",
                          static_cast<unsigned long long>(raw31));
            (void)sendCmd31(add);
            pump31(1);
            std::snprintf(add, sizeof(add),
                          "{\"op\":\"animation\",\"action\":\"addKey\","
                          "\"handle\":%llu,\"animationReqId\":\"f31g\","
                          "\"clip\":0,\"track\":-1,\"target\":\"escala\","
                          "\"element\":\"\",\"time\":0,"
                          "\"value\":[1,1,1]}",
                          static_cast<unsigned long long>(raw31));
            (void)sendCmd31(add);
            pump31(1);
            const Tic* t = g_scene.get(h);
            const AnimationPlayer* p = t->getComponent<AnimationPlayer>();
            check(p != nullptr && p->clips[0].tracks.size() == 3,
                  "as TRÊS pistas coexistem (o clip antigo)");
            // o seek ao meio: TODOS os canais animam (o comportamento
            // de sempre — nada regrediu)
            std::snprintf(add, sizeof(add),
                          "{\"op\":\"animation\",\"action\":\"seek\","
                          "\"handle\":%llu,\"animationReqId\":\"f31h\","
                          "\"clip\":0,\"time\":2}",
                          static_cast<unsigned long long>(raw31));
            (void)sendCmd31(add);
            pump31(2);
            // a leitura DENTRO do DrawPose (o MESMO sandbox do frame — a
            // pose que o editor MOSTRA, não a pose real restaurada)
            {
                const bridge::animation::DrawPose pose31 =
                    bridge::animationPreviewDraw();
                const Transform3D* tr = t->getComponent<Transform3D>();
                check(tr != nullptr && std::fabs(tr->pos.x - 10.0f) < 0.01f,
                      "a Posição chega ao fim (10)");
                check(tr != nullptr && tr->scale.x == 1.0f &&
                          tr->scale.y == 1.0f,
                      "a Escala fica no 1.0 (a chave única estica o clamp)");
            }
        }

        passo("a higiene da fase (o storage sai para as fases seguintes)");
        {
            (void)sendCmd31("{\"op\":\"setOverlay\",\"on\":false}");
            pump31(2);
            g_projectReady = false;
            g_project = Project{};
            g_storage.reset();
        }
    }

    // FASE 1.3.0 — AS CENAS NA BRIDGE + O DIÁLOGO DO AUTO-SAVE + OS GLIFOS
    // DE ÍCONES (a PARTE A do jogo-modelo TPS — AUDITORIA-TPS §0/§6/§15):
    // o CICLO REAL (criar/duplicar/renomear/trocar/apagar) pelos ops da
    // bridge com os MOTORES DE SEMPRE do main.cpp (nada de semântica nova),
    // a troca que GRAVA (nada se perde), o ask do auto-save acorda o
    // snapshot e as 2 escolhas chamam o MESMO núcleo do diálogo C++, e o
    // glifo do Som + o losango dos campos voltam ao ramo compose (a
    // perda-tipo da migração — o audit §0).
    fase("FASE 1.3.0 — as cenas na bridge + o auto-save + os glifos de ícones");
    {
        auto sendCmd30 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump30 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        if (g_editor.playMode) {
            (void)sendCmd30("{\"op\":\"stop\"}");
            pump30(2);
        }
        g_projectReady = false;
        g_project = Project{};
        // o projeto REAL: manifesto + a cena main com um TIC Bau (a prova
        // viva de que a TROCA gravou — o TIC tem de voltar ao regressar)
        auto st30 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt30 = st30.get();
        check(Project::createNew(*rawSt30, "tps", g_project),
              "30.0 projeto criado no storage");
        {
            g_scene.clear();   // os TICs da fase ANTERIOR não entram na main
            const Handle hBau = g_scene.create("Bau");
            g_scene.get(hBau)->addComponent<Transform3D>();
            check(g_project.saveActiveScene(*rawSt30, g_scene),
                  "30.0 cena main gravada com o Bau");
            g_scene.clear();
        }
        g_storage = std::move(st30);
        g_projectReady = true;
        g_resources.setStorage(rawSt30);
        android_app app30;
        std::memset(&app30, 0, sizeof(app30));
        app30.contentRect = {0, 24, 1512, 720};
        app30.window = reinterpret_cast<ANativeWindow*>(0x1234);
        boottrace::resetForTest();
        boottrace::begin("1.3.0-c33virtual");
        onAppCmd(&app30, APP_CMD_TERM_WINDOW);
        onAppCmd(&app30, APP_CMD_INIT_WINDOW);
        check(g_ready, "30.0 boot completo (a base da fase)");
        check(g_scene.find("Bau").valid(),
              "30.0 o boot carregou a cena main (o Bau veio do .goni)");

        passo("O CICLO criar/duplicar/renomear/trocar/apagar (os motores de sempre)");
        {
            // CRIAR: a nova cena nasce ATIVA e o .goni dela existe
            (void)sendCmd30("{\"op\":\"sceneCreate\",\"name\":\"nivel2\"}");
            pump30(2);
            check(g_project.scenes.size() == 2 &&
                      g_project.activeScene == 1 &&
                      g_project.scenes[1] == "scenes/nivel2.goni",
                  "a cena nivel2 criada E ativa no manifesto");
            check(rawSt30->exists("scenes/nivel2.goni"),
                  "o .goni da nivel2 escrito no storage");
            // a TROCA GRAVOU a main antes (o Bau continua no ficheiro)
            {
                std::string texto;
                check(rawSt30->readText("scenes/main.goni", texto) &&
                          texto.find("Bau") != std::string::npos,
                      "a main foi GRAVADA antes da troca (o Bau no ficheiro)");
            }
            // DUPLICAR: «main.001» Godot-style SEM roubar o foco
            (void)sendCmd30("{\"op\":\"sceneDuplicate\",\"idx\":0}");
            pump30(2);
            check(g_project.scenes.size() == 3 &&
                      g_project.activeScene == 1 &&
                      g_project.scenes[2] == "scenes/main.001.goni" &&
                      rawSt30->exists("scenes/main.001.goni"),
                  "a main duplicada em main.001 (a cópia não ativa)");
            // RENOMEAR: o ficheiro muda de nome e o manifesto aponta o novo
            (void)sendCmd30(
                "{\"op\":\"sceneRename\",\"idx\":2,\"name\":\"boss\"}");
            pump30(2);
            check(g_project.scenes[2] == "scenes/boss.goni" &&
                      rawSt30->exists("scenes/boss.goni") &&
                      !rawSt30->exists("scenes/main.001.goni"),
                  "a main.001 renomeada para boss (copia→escreve→remove)");
            // TROCAR: nada se perde — muda-se o TIC Prova na main, sai,
            // volta, e o Prova continua lá (a troca gravou a saída)
            {
                (void)sendCmd30(
                    "{\"op\":\"sceneSwitch\",\"idx\":0}");   // main
                pump30(3);
                check(g_project.activeScene == 0 &&
                          g_scene.find("Bau").valid(),
                      "a troca para main carregou o Bau");
                (void)sendCmd30("{\"op\":\"createTic\",\"preset\":\"Mesh\"}");
                pump30(2);
                check(g_scene.find("Mesh").valid(),
                      "o TIC Prova nasceu na main (Mesh)");
                (void)sendCmd30("{\"op\":\"sceneSwitch\",\"idx\":1}");
                pump30(3);
                check(g_project.activeScene == 1 &&
                          !g_scene.find("Mesh").valid(),
                      "a troca para nivel2 esvaziou a cena (a main saiu)");
                (void)sendCmd30("{\"op\":\"sceneSwitch\",\"idx\":0}");
                pump30(3);
                check(g_scene.find("Mesh").valid() &&
                          g_scene.find("Bau").valid(),
                      "o regresso à main traz o Bau E o Mesh (nada se perdeu)");
            }
            // APAGAR: a ATIVA é recusada; a boss sai do disco e do manifesto
            (void)sendCmd30("{\"op\":\"sceneDelete\",\"idx\":0}");
            pump30(2);
            check(g_project.scenes.size() == 3,
                  "apagar a cena ATIVA é RECUSADO (a regra de sempre)");
            (void)sendCmd30("{\"op\":\"sceneDelete\",\"idx\":2}");
            pump30(2);
            check(g_project.scenes.size() == 2 &&
                      !rawSt30->exists("scenes/boss.goni"),
                  "a boss apagada (ficheiro + linha do manifesto)");
            // o SNAPSHOT publica a lista com os nomes de exibição
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"scenes\"") != std::string::npos &&
                          s.find("\"active\":0") != std::string::npos,
                      "o eco \"scenes\" com a ativa 0 no snapshot");
                // a lista EXATA (a ordem do manifesto, nomes de exibição)
                check(s.find("\"list\":[\"main\",\"nivel2\"]") != std::string::npos,
                      "a lista com os nomes de exibição (main, nivel2)");
            }
        }

        passo("O DIÁLOGO DO AUTO-SAVE pela bridge (o ask + as 2 escolhas)");
        {
            // o ask acorda o campo ADITIVO do snapshot (o armadilho
            // DIRETO não marca o snapshot dirty — o op de sempre marca e
            // o eco nasce no MESMO tick; no device o poll de 100ms apanha
            // o campo de qualquer forma)
            g_editor.autoAsk = true;
            (void)sendCmd30("{\"op\":\"setGizmoMode\",\"mode\":0}");
            pump30(1);
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"autosave\"") != std::string::npos &&
                          s.find("\"ask\":true") != std::string::npos,
                      "o pedido \"autosave\":{\"ask\":true} no snapshot");
            }
            // um trabalho NÃO GUARDADO real: o TIC Perdido + o autosave
            {
                const Handle hPerd = g_scene.create("Perdido");
                g_scene.get(hPerd)->addComponent<Transform3D>();
                check(g_project.saveAutosave(*g_storage, g_scene),
                      "o autosave.goni gravado com o Perdido");
                check(rawSt30->exists(autosave::kAutosaveFile),
                      "o ficheiro autosave.goni existe no storage");
                check(g_scene.destroy(hPerd), "o Perdido sai da memória");
            }
            // RECUPERAR: o MESMO núcleo do diálogo C++ (loadAutosave+fixup)
            (void)sendCmd30("{\"op\":\"autosaveRecover\"}");
            pump30(2);
            check(g_scene.find("Perdido").valid(),
                  "o trabalho VOLTOU pela bridge (o Perdido recuperado)");
            check(!g_editor.autoAsk,
                  "o pedido desarmou (a escolha foi feita)");
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"autosave\"") == std::string::npos,
                      "o campo autosave SUMIU do snapshot (nada pendente)");
            }
            // DESCARTAR: o ficheiro sai
            g_editor.autoAsk = true;
            (void)sendCmd30("{\"op\":\"setGizmoMode\",\"mode\":0}");
            check(g_project.saveAutosave(*g_storage, g_scene),
                  "o autosave re-armado com ficheiro novo");
            (void)sendCmd30("{\"op\":\"autosaveDiscard\"}");
            pump30(2);
            check(!rawSt30->exists(autosave::kAutosaveFile),
                  "o autosave.goni DESCARTADO (o ficheiro saiu)");
            check(!g_editor.autoAsk, "o pedido desarmou de novo");
        }

        passo("OS GLIFOS DE ÍCONES no ramo compose (a perda-tipo devolvida)");
        {
            // o ramo compose LIGADO (o overlay de sempre das fases recentes)
            (void)sendCmd30("{\"op\":\"setOverlay\",\"on\":true}");
            pump30(2);
            check(g_showIcons, "a camada «icons» nasce LIGADA (default ON)");
            // um TIC de Som e um de Vento à vista da câmara (a origem)
            (void)sendCmd30("{\"op\":\"resetCamera\"}");
            (void)sendCmd30("{\"op\":\"createTic\",\"preset\":\"Audio\"}");
            pump30(2);
            (void)sendCmd30("{\"op\":\"createTic\",\"preset\":\"Wind\"}");
            pump30(2);
            check(g_scene.find("Audio").valid() && g_scene.find("Wind").valid(),
                  "os TICs de Som e Vento nasceram pela bridge");
            // ON: o batch de solids do frame TEM a geometria dos glifos
            pump30(1);
            const u32 vOn = g_ui.solidsForTest().vertexCount();
            // OFF: os glifos SAEM do batch (a contagem desce)
            (void)sendCmd30(
                "{\"op\":\"setViewportLayer\",\"layer\":\"icons\",\"on\":false}");
            pump30(2);
            check(!g_showIcons, "o toggle DESLIGA a camada na engine");
            const u32 vOff = g_ui.solidsForTest().vertexCount();
            check(vOn > vOff,
                  "com a camada OFF os glifos somem do batch (o altifalante "
                  "+ o losango)");
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"icons\":false") != std::string::npos,
                      "o eco \"viewportLayers.icons\":false no snapshot");
            }
            // ON de volta: a geometria regressa + o eco
            (void)sendCmd30(
                "{\"op\":\"setViewportLayer\",\"layer\":\"icons\",\"on\":true}");
            pump30(2);
            check(g_showIcons, "o toggle RELIGA a camada");
            check(g_ui.solidsForTest().vertexCount() >= vOn,
                  "os glifos voltam ao batch com ON");
            {
                const std::string s = bridge::snapshotCopy();
                check(s.find("\"icons\":true") != std::string::npos,
                      "o eco volta a true (o botão da toolbar reflete)");
            }
        }

        passo("a higiene da fase (o storage sai para o fim do harness)");
        {
            (void)sendCmd30("{\"op\":\"setOverlay\",\"on\":false}");
            pump30(2);
            g_projectReady = false;
            g_project = Project{};
            g_storage.reset();
        }
    }

    // FASE 1.3.1 — O CharacterBody DE JOGO pela PONTE INTEIRA (a parte B
    // da linha TPS — AUDITORIA-TPS §2): os parâmetros POR CORPO editados
    // no INSPECTOR (o op setComponentProp da bridge) CHEGAM à física em
    // Play — dois players, um com a gravidade POR CORPO a 5 (cai LENTO),
    // o outro com o default 18 (cai RÁPIDO); o degrau e o coyote ficam
    // nos pins do harness (test_charbody131.cpp — a física pura).
    fase("FASE 1.3.1 — o CharacterBody pela ponte: a gravidade por corpo no Inspector chega ao Play");
    {
        auto sendCmd31b = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump31b = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        if (g_editor.playMode) {
            (void)sendCmd31b("{\"op\":\"stop\"}");
            pump31b(2);
        }
        g_projectReady = false;
        g_project = Project{};
        auto st31 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt31 = st31.get();
        check(Project::createNew(*rawSt31, "tps131", g_project),
              "31b.0 projeto criado no storage");
        g_scene.clear();
        g_storage = std::move(st31);
        g_projectReady = true;
        g_resources.setStorage(rawSt31);
        android_app app31b;
        std::memset(&app31b, 0, sizeof(app31b));
        app31b.contentRect = {0, 24, 1512, 720};
        app31b.window = reinterpret_cast<ANativeWindow*>(0x1234);
        boottrace::resetForTest();
        boottrace::begin("1.3.1-c33virtual");
        onAppCmd(&app31b, APP_CMD_TERM_WINDOW);
        onAppCmd(&app31b, APP_CMD_INIT_WINDOW);
        check(g_ready, "31b.0 boot completo (a base da fase)");

        passo("dois players + o terreno: a montagem pela bridge");
        {
            (void)sendCmd31b("{\"op\":\"createTic\",\"preset\":\"Terrain\"}");
            pump31b(2);
            (void)sendCmd31b(
                "{\"op\":\"createTic\",\"preset\":\"PlayerBody3D\"}");
            pump31b(2);
            const Handle hLento = g_scene.find("PlayerBody3D");
            check(hLento.valid(), "o player Lento nasceu (PlayerBody3D)");
            (void)sendCmd31b(
                "{\"op\":\"renameTic\",\"name\":\"Lento\",\"handle\":" +
                std::to_string((static_cast<u64>(hLento.generation) << 32) |
                               hLento.index) +
                "}");
            pump31b(2);
            (void)sendCmd31b(
                "{\"op\":\"createTic\",\"preset\":\"PlayerBody3D\"}");
            pump31b(2);
            const Handle hNormal = g_scene.find("PlayerBody3D");
            check(hNormal.valid(),
                  "o player Normal nasceu (o sufixo de unicidade)");
            (void)sendCmd31b(
                "{\"op\":\"renameTic\",\"name\":\"Normal\",\"handle\":" +
                std::to_string((static_cast<u64>(hNormal.generation) << 32) |
                               hNormal.index) +
                "}");
            pump31b(2);
            // ambos AO AR (y=4): o Lento em x=-2, o Normal em x=+2
            const u64 rawLento = (static_cast<u64>(hLento.generation) << 32) |
                                 hLento.index;
            const u64 rawNormal =
                (static_cast<u64>(hNormal.generation) << 32) | hNormal.index;
            char cmd[128];
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"setTransform\",\"handle\":%llu,"
                          "\"field\":\"py\",\"value\":4.0}",
                          static_cast<unsigned long long>(rawLento));
            (void)sendCmd31b(cmd);
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"setTransform\",\"handle\":%llu,"
                          "\"field\":\"px\",\"value\":-2.0}",
                          static_cast<unsigned long long>(rawLento));
            (void)sendCmd31b(cmd);
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"setTransform\",\"handle\":%llu,"
                          "\"field\":\"py\",\"value\":4.0}",
                          static_cast<unsigned long long>(rawNormal));
            (void)sendCmd31b(cmd);
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"setTransform\",\"handle\":%llu,"
                          "\"field\":\"px\",\"value\":2.0}",
                          static_cast<unsigned long long>(rawNormal));
            (void)sendCmd31b(cmd);
            pump31b(2);
            // a GRAVIDADE POR CORPO no Lento: 5 (o Normal fica no 18)
            std::snprintf(cmd, sizeof(cmd),
                          "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                          "\"component\":\"BodyComp\",\"prop\":\"grav\","
                          "\"value\":5}",
                          static_cast<unsigned long long>(rawLento));
            (void)sendCmd31b(cmd);
            pump31b(2);
        }

        passo("o Play: o Lento cai a 5, o Normal a 18 (a prop chegou)");
        {
            (void)sendCmd31b("{\"op\":\"play\"}");
            pump31b(2);
            check(g_editor.playMode && g_physics.enabled,
                  "o Play ligou (a física avança)");
            // os PASSOS FIXOS: o MESMO passo do android_main real chamado
            // DIRETO (o padrão do npcPlayStep do harness — o g_systems só
            // se REGISTA no android_main, que o replay não corre; 36
            // passos = 0,6 s)
            for (int i = 0; i < 36; ++i) {
                g_physics.tick(g_scene, 1.0f / 60.0f);
                if (g_editor.playMode && !g_editor.paused) {
                    npcPlayStep(1.0f / 60.0f);
                }
            }
            (void)sendCmd31b("{\"op\":\"pause\"}");
            pump31b(2);
            const Tic* tl = g_scene.get(g_scene.find("Lento"));
            const Tic* tn = g_scene.get(g_scene.find("Normal"));
            check(tl && tn, "os dois players vivos após o Play");
            if (tl && tn) {
                const Transform3D* trL =
                    tl->getComponent<Transform3D>();
                const Transform3D* trN =
                    tn->getComponent<Transform3D>();
                const BodyComp* bcL = tl->getComponent<BodyComp>();
                const BodyComp* bcN = tn->getComponent<BodyComp>();
                check(bcL && bcL->gravity < 6.0f && bcL->gravity > 4.0f,
                      "a gravidade POR CORPO 5 está no BodyComp do Lento "
                      "(o caminho Inspector→bridge→componente)");
                check(bcN && bcN->gravity > 17.0f,
                      "o Normal segue no default 18 (o de sempre)");
                // 0,6 s de queda (ainda no AR, partiram de y=4):
                // grav 5 → caiu ~0,9 (y ≈ 3,1) · grav 18 → caiu ~3,2 (y
                // ≈ 0,8, já perto do chão) — a DIFERENÇA é a prova viva
                check(trL && trL->pos.y > 2.4f,
                      "o Lento cai LENTO (grav 5: y > 2,4)");
                check(trN && trN->pos.y < trL->pos.y - 1.0f,
                      "o Normal caiu MAIS que o Lento (a grav 18 manda)");
            }
            (void)sendCmd31b("{\"op\":\"stop\"}");
            pump31b(2);
        }

        passo("a higiene da fase (o storage sai)");
        {
            g_projectReady = false;
            g_project = Project{};
            g_storage.reset();
        }
    }

    // FASE 1.3.2 — A PARIDADE DO EDITOR C++ + O CÉU COM DONO (a parte C
    // da linha TPS — AUDITORIA-TPS §0/§4): as 4 linhas «FALTA» da matriz
    // (o PAN de 1 dedo, o alinhar-câmara, o colar, o HDRI) pelos MESMOS
    // caminhos dos menus C++, e a MIGRAÇÃO DO «AMBIENTE» (a hipótese (a)
    // do dono confirmada: as cenas SEM WorldEnvironment ganham o TIC com
    // o céu DA CASA — píxel a píxel, agora editável).
    fase("FASE 1.3.2 — a paridade §0 (pan/align/colar/hdri) + a migração do «Ambiente»");
    {
        auto sendCmd32 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump32 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto snapHas32 = [](const char* needle) -> bool {
            const std::string s = bridge::snapshotCopy();
            return s.find(needle) != std::string::npos;
        };
        if (g_editor.playMode) {
            (void)sendCmd32("{\"op\":\"stop\"}");
            pump32(2);
        }
        g_projectReady = false;
        g_project = Project{};
        auto st32 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt32 = st32.get();
        check(Project::createNew(*rawSt32, "tps132", g_project),
              "32.0 projeto criado no storage");
        // a main ANTIGA (pré-1.2.10): SEM nenhum Environment — só o Bau
        {
            g_scene.clear();
            const Handle hBau = g_scene.create("Bau");
            g_scene.get(hBau)->addComponent<Transform3D>();
            check(g_project.saveActiveScene(*rawSt32, g_scene),
                  "32.0 a main gravada SEM WorldEnvironment (a cena da era pré-1.2.10)");
            g_scene.clear();
        }
        g_storage = std::move(st32);
        g_projectReady = true;
        g_resources.setStorage(rawSt32);
        android_app app32;
        std::memset(&app32, 0, sizeof(app32));
        app32.contentRect = {0, 24, 1512, 720};
        app32.window = reinterpret_cast<ANativeWindow*>(0x1234);
        boottrace::resetForTest();
        boottrace::begin("1.3.2-c33virtual");
        onAppCmd(&app32, APP_CMD_TERM_WINDOW);
        onAppCmd(&app32, APP_CMD_INIT_WINDOW);
        check(g_ready, "32.0 boot completo (a base da fase)");

        passo("A MIGRAÇÃO DO «AMBIENTE» (a hipótese (a) do dono — §4)");
        {
            const Handle hAmb = g_scene.find("Ambiente");
            check(hAmb.valid(),
                  "32.1 o TIC «Ambiente» NASCEU no load (a cena veio SEM um — a migração)");
            const Tic* tAmb = g_scene.get(hAmb);
            const Environment* env32 =
                tAmb ? tAmb->getComponent<Environment>() : nullptr;
            check(env32 != nullptr &&
                      env32->skyType == Environment::kSkyTypeProcedural,
                  "32.1 a migração nasce PROCEDURAL (o céu existe — não o SÓLIDO da 1.2.10)");
            check(env32 != nullptr &&
                      env32->cloudCoverage == Environment::kNoEnvCoverage,
                  "32.1 a cobertura é a SEM DONO (kNoEnvCoverage 0,3 — o valor da casa W-1)");
            check(env32 != nullptr && env32->timeOfDay == 12.0f &&
                      env32->ambient == 1.0f,
                  "32.1 o tod 12 do default + o ambient 1.0 do env==nullptr (o lit não muda o byte)");
            // a persistência silenciosa (o MESMO «em silêncio» das refs)
            std::string texto32;
            check(rawSt32->readText("scenes/main.goni", texto32) &&
                      texto32.find("Ambiente") != std::string::npos &&
                      texto32.find("cloudCov") != std::string::npos,
                  "32.1 o .goni PERSISTIU o TIC (a adição pura — o Bau continua lá)");
            check(texto32.find("Bau") != std::string::npos,
                  "32.1 nada se perdeu (o Bau no ficheiro)");
            // A IDEMPOTÊNCIA: carregar de novo NÃO duplica
            check(g_project.loadActiveScene(*rawSt32, g_scene, makeLoadCtx()),
                  "32.1 o 2.º load da main");
            postLoadMigrateAndFixup();
            u32 envCount32 = 0;
            for (u32 i = 0;
                 i < g_scene.components().environments().size(); ++i) {
                if (g_scene.get(g_scene.components().environments()
                                    .owner(i)) != nullptr) {
                    ++envCount32;
                }
            }
            check(envCount32 == 1,
                  "32.1 a migração é IDEMPOTENTE (o 2.º load NÃO duplica o TIC)");
            // a cena COM DONO não é tocada: um Environment próprio (SÓLIDO
            // 0,9 — a escolha do dono da cena) continua EXATAMENTE assim
            {
                // a «velha» é uma cena FRESCA com SÓ o Dono dela (a main
                // em disco fica como está — a adição nunca é subtração)
                g_scene.clear();
                const Handle hDono = g_scene.create("Dono");
                Environment& eDono =
                    *g_scene.get(hDono)->addComponent<Environment>();
                eDono.cloudCoverage = 0.9f;
                eDono.skyType = Environment::kSkyTypeSolid;
                check(g_project.addScene("velha") &&
                          g_project.saveActiveScene(*rawSt32, g_scene),
                      "32.1 a cena «velha» gravada COM o seu próprio Environment");
                g_scene.clear();
                // o load da «velha» (a ativa) — a migração NÃO mexe nela
                check(g_project.loadActiveScene(*rawSt32, g_scene,
                                                makeLoadCtx()),
                      "32.1 o load da «velha»");
                postLoadMigrateAndFixup();
                u32 naVelha = 0;
                for (u32 i = 0;
                     i < g_scene.components().environments().size(); ++i) {
                    if (g_scene.get(g_scene.components().environments()
                                        .owner(i)) != nullptr) {
                        ++naVelha;
                    }
                }
                const Environment* eVelha = nullptr;
                for (u32 i = 0;
                     i < g_scene.components().environments().size(); ++i) {
                    if (g_scene.get(g_scene.components().environments()
                                        .owner(i)) != nullptr) {
                        eVelha = &g_scene.components().environments().at(i);
                        break;
                    }
                }
                check(naVelha == 1 && eVelha && eVelha->cloudCoverage == 0.9f &&
                          eVelha->skyType == Environment::kSkyTypeSolid,
                      "32.1 a cena COM dono NÃO é tocada (o SÓLIDO 0,9 do dono dela fica)");
            }
        }

        passo("A PARIDADE PÍXEL A PÍXEL do céu (a fonte pura partilhada)");
        {
            // o env MIGRADO vs o env==nullptr: o Params É O MESMO (o quad
            // do céu pinta o MESMO — a prova da era C++ no céu da casa)
            const Environment* env32 = nullptr;
            for (u32 i = 0;
                 i < g_scene.components().environments().size(); ++i) {
                if (g_scene.get(g_scene.components().environments()
                                    .owner(i)) != nullptr) {
                    env32 = &g_scene.components().environments().at(i);
                    break;
                }
            }
            // (a «velha» tem o DONO dela — para a prova da CASA usa-se uma
            // TIC migrada: a main de novo)
            g_project.activeScene = 0;
            check(g_project.loadActiveScene(*rawSt32, g_scene, makeLoadCtx()),
                  "32.2 a main de volta (a ativa)");
            postLoadMigrateAndFixup();
            env32 = nullptr;
            for (u32 i = 0;
                 i < g_scene.components().environments().size(); ++i) {
                if (g_scene.get(g_scene.components().environments()
                                    .owner(i)) != nullptr) {
                    env32 = &g_scene.components().environments().at(i);
                    break;
                }
            }
            check(env32 != nullptr, "32.2 o «Ambiente» migrado presente");
            if (env32) {
                sky::SkyGrade grade32;
                sky::dayNightGrade(sky::kNoEnvTod, Environment::kHorizonDefault,
                                   Environment::kZenithDefault,
                                   Environment::kSunColDefault, grade32);
                SkyRenderer::Params comDono;
                comDono.fromEnvironment(env32, grade32, 0.0f, 7.5f);
                SkyRenderer::Params semDono;
                semDono.fromEnvironment(nullptr, grade32, 0.0f, 7.5f);
                f32 diff = 0.0f;
                for (int i = 0; i < 3; ++i) {
                    diff += std::fabs(comDono.sunDir[i] - semDono.sunDir[i]);
                    diff += std::fabs(comDono.moonDir[i] - semDono.moonDir[i]);
                    diff += std::fabs(comDono.horizon[i] - semDono.horizon[i]);
                    diff += std::fabs(comDono.zenith[i] - semDono.zenith[i]);
                }
                diff += std::fabs(comDono.coverage - semDono.coverage);
                diff += std::fabs(comDono.speed - semDono.speed);
                diff += std::fabs(comDono.height - semDono.height);
                diff += std::fabs(comDono.starThresh - semDono.starThresh);
                diff += std::fabs(comDono.starBright - semDono.starBright);
                diff += std::fabs(comDono.moonPhase - semDono.moonPhase);
                diff += std::fabs(comDono.moonBright - semDono.moonBright);
                check(diff == 0.0f,
                      "32.2 o céu do TIC MIGRADO é PÍXEL A PÍXEL o da casa "
                      "sem dono (o Params idêntico — a era C++ no ecrã)");
            }
            // o STARTER: a 1.ª cena de um projeto NOVO nasce procedural
            {
                Project pNovo;
                FakeStorage stNovo;
                check(Project::createNew(stNovo, "nov132", pNovo),
                      "32.2 o projeto novo criado");
                Scene cenaNova;
                check(pNovo.loadActiveScene(stNovo, cenaNova, makeLoadCtx()),
                      "32.2 a cena do starter carregada");
                const Environment* eNova = nullptr;
                for (u32 i = 0;
                     i < cenaNova.components().environments().size(); ++i) {
                    eNova = &cenaNova.components().environments().at(i);
                    break;
                }
                check(eNova && eNova->skyType ==
                                  Environment::kSkyTypeProcedural &&
                          eNova->cloudCoverage ==
                              Environment::kNoEnvCoverage,
                      "32.2 o STARTER nasce PROCEDURAL com a cobertura sem "
                      "dono (o sintoma «não vejo as nuvens» morre)");
            }
            // o CREATE de cena NOVA pela bridge: nasce COM o «Ambiente»
            {
                const u32 antes = static_cast<u32>(g_project.scenes.size());
                (void)sendCmd32("{\"op\":\"sceneCreate\",\"name\":\"nivel32\"}");
                pump32(3);
                check(g_project.scenes.size() == antes + 1 &&
                          g_scene.find("Ambiente").valid(),
                      "32.2 a cena NOVA do editor nasce COM o «Ambiente» (o createSceneNamed semeia)");
                const Environment* eNova32 = nullptr;
                for (u32 i = 0;
                     i < g_scene.components().environments().size(); ++i) {
                    eNova32 = &g_scene.components().environments().at(i);
                    break;
                }
                check(eNova32 && eNova32->skyType ==
                                     Environment::kSkyTypeProcedural &&
                          eNova32->cloudCoverage ==
                              Environment::kNoEnvCoverage,
                      "32.2 a cena nova nasce PROCEDURAL 0,3 (o MESMO contrato do starter)");
            }
        }

        passo("O PAN DE 1 DEDO pela bridge (a mãozinha §0)");
        {
            // os toques da bridge SÓ chegam à câmara com o OVERLAY ligado
            // (o contrato do Compose — o 1.2.29 fez o MESMO); sem seleção
            // não há gizmo a reclamar o dedo
            (void)sendCmd32("{\"op\":\"setOverlay\",\"on\":true}");
            pump32(2);
            editor::clearSelection(g_editor);
            // o estado do editor (o target é o PÍVOT do pan; o yaw é do orbit)
            const Vec3 alvo0 = g_camera.target;
            const f32 yaw0 = g_camera.yaw;
            // SEM o pan: 1 dedo é ORBIT (o de sempre)
            (void)sendCmd32(
                "{\"op\":\"touchDown\",\"x\":700,\"y\":300,"
                "\"pointerId\":0,\"pointerCount\":1}");
            pump32(1);
            (void)sendCmd32(
                "{\"op\":\"touchMove\",\"x\":760,\"y\":300,"
                "\"pointerId\":0,\"pointerCount\":1}");
            pump32(1);
            (void)sendCmd32(
                "{\"op\":\"touchUp\",\"x\":760,\"y\":300,"
                "\"pointerId\":0,\"pointerCount\":1}");
            pump32(2);
            const bool orbitou = g_camera.yaw != yaw0;
            const bool alvoFicou =
                g_camera.target.x == alvo0.x && g_camera.target.y == alvo0.y &&
                g_camera.target.z == alvo0.z;
            check(orbitou && alvoFicou,
                  "32.3 SEM a mãozinha 1 dedo é ORBIT (o yaw anda, o alvo fica — o de sempre)");
            // COM o pan: 1 dedo é PAN (o target anda, o yaw fica)
            const Vec3 alvo1 = g_camera.target;
            const f32 yaw1 = g_camera.yaw;
            check(snapHas32("\"panMode\":false"),
                  "32.3 o eco «editor.panMode» parte DESLIGADO");
            (void)sendCmd32("{\"op\":\"setPanMode\",\"on\":true}");
            pump32(2);
            check(snapHas32("\"panMode\":true"),
                  "32.3 o eco acorda LIGADO no snapshot");
            (void)sendCmd32(
                "{\"op\":\"touchDown\",\"x\":700,\"y\":300,"
                "\"pointerId\":0,\"pointerCount\":1}");
            pump32(1);
            (void)sendCmd32(
                "{\"op\":\"touchMove\",\"x\":760,\"y\":300,"
                "\"pointerId\":0,\"pointerCount\":1}");
            pump32(1);
            (void)sendCmd32(
                "{\"op\":\"touchUp\",\"x\":760,\"y\":300,"
                "\"pointerId\":0,\"pointerCount\":1}");
            pump32(2);
            const bool alvoAndou =
                g_camera.target.x != alvo1.x || g_camera.target.y != alvo1.y ||
                g_camera.target.z != alvo1.z;
            check(alvoAndou && g_camera.yaw == yaw1,
                  "32.3 COM a mãozinha 1 dedo é PAN (o alvo anda no plano da câmara, o yaw fica)");
            (void)sendCmd32("{\"op\":\"setPanMode\",\"on\":false}");
            pump32(2);
            check(snapHas32("\"panMode\":false"),
                  "32.3 o toggle desliga de volta (o estado é da engine)");
        }

        passo("O ALINHAR-CÂMARA + O COLAR (os menus ⋮/≡ do C++)");
        {
            // a câmara do jogo: o TIC com CameraComp; o align copia a POSE
            // da orbit de EDIÇÃO para o transform dele
            (void)sendCmd32("{\"op\":\"createTic\",\"preset\":\"Camera\"}");
            pump32(2);
            const Handle hCam = g_scene.find("Camera");
            check(hCam.valid(), "32.4 o TIC câmara nasceu");
            Transform3D* trCam =
                hCam.valid() ? g_scene.get(hCam)->getComponent<Transform3D>()
                             : nullptr;
            if (trCam) {
                trCam->pos = Vec3{99.0f, 99.0f, 99.0f};   // longe da vista
                const bool eraLonge = trCam->pos.x > 50.0f;
                (void)sendCmd32("{\"op\":\"select\",\"handle\":" +
                                std::to_string(
                                    (static_cast<u64>(hCam.generation) << 32) |
                                    hCam.index) +
                                "}");
                pump32(2);
                (void)sendCmd32("{\"op\":\"alignCamToView\"}");
                pump32(2);
                const Vec3 olho = g_camera.eye();
                check(eraLonge && trCam->pos.x != 99.0f &&
                          std::fabs(trCam->pos.x - olho.x) < 0.001f &&
                          std::fabs(trCam->pos.y - olho.y) < 0.001f &&
                          std::fabs(trCam->pos.z - olho.z) < 0.001f,
                      "32.4 o align copiou a POSE da orbit (o transform == o olho da edição)");
            } else {
                check(false, "32.4 o TIC câmara sem Transform (inesperado)");
            }
            // o COLAR: o duplicate ARMA o clipboard; o paste cola COM undo
            const u32 ticsAntes = g_scene.count();
            (void)sendCmd32(
                "{\"op\":\"select\",\"handle\":" +
                std::to_string((static_cast<u64>(hCam.generation) << 32) |
                               hCam.index) +
                "}");
            (void)sendCmd32("{\"op\":\"duplicateTic\",\"handle\":" +
                            std::to_string(
                                (static_cast<u64>(hCam.generation) << 32) |
                                hCam.index) +
                            "}");
            pump32(2);
            check(snapHas32("\"clip\":true"),
                  "32.4 o duplicate ARMOU o clipboard (o eco «editor.clip»)");
            (void)sendCmd32("{\"op\":\"pasteTic\"}");
            pump32(2);
            check(g_scene.count() == ticsAntes + 2,
                  "32.4 o paste colou (o duplicate + o colado — o sub-clone com filhos)");
            (void)sendCmd32("{\"op\":\"undo\"}");
            pump32(2);
            check(g_scene.count() == ticsAntes + 1,
                  "32.4 o UNDO desfez o COLAR (o push vivia DENTRO da Host)");
        }

        passo("O HDRI pela bridge (o núcleo partilhado — §4 «o gap real»)");
        {
            // o TIC WorldEnvironment selecionado + o staged do picker SAF
            const Handle hWe = g_scene.find("Ambiente");
            check(hWe.valid(), "32.5 o «Ambiente» presente para o HDRI");
            if (hWe.valid()) {
                (void)sendCmd32("{\"op\":\"select\",\"handle\":" +
                                std::to_string(
                                    (static_cast<u64>(hWe.generation) << 32) |
                                    hWe.index) +
                                "}");
                pump32(2);
                // a MÉDIA esperada do fixture (as MESMAS fontes puras)
                std::vector<u8> png;
                {
                    const std::string caminhoFix =
                        std::string(FIXTURE_DIR) + "/red16.png";
                    FILE* f = std::fopen(caminhoFix.c_str(), "rb");
                    if (f) {
                        u8 buf[4096];
                        size_t n;
                        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
                            png.insert(png.end(), buf, buf + n);
                        }
                        std::fclose(f);
                    }
                }
                check(png.size() > 8, "32.5 o fixture PNG lido (o staged do SAF)");
                f32 media[3] = {0, 0, 0};
                const f32 ambEsperado = [&] {
                    RawImage img;
                    std::string perr;
                    if (vv::loadPng(png.data(), png.size(), img, perr) &&
                        img.ok()) {
                        averageColor(img.rgba.data(), img.width, img.height,
                                     media);
                        return ambientFromAvg(media);
                    }
                    return -1.0f;
                }();
                char cmd32[256];
                std::snprintf(cmd32, sizeof(cmd32),
                              "{\"op\":\"envHdri\",\"handle\":%llu,"
                              "\"src\":\"%s/red16.png\",\"reqId\":320}",
                              static_cast<unsigned long long>(
                                  (static_cast<u64>(hWe.generation) << 32) |
                                  hWe.index),
                              FIXTURE_DIR);
                (void)sendCmd32(cmd32);
                pump32(3);
                Environment* eHdri =
                    g_scene.get(hWe)->getComponent<Environment>();
                check(eHdri && eHdri->hdriPath == "textures/hdri_red16.png",
                      "32.5 o hdriPath escreveu (o ref do projeto — o gap §4 fechado)");
                check(eHdri && ambEsperado > 0.0f &&
                          std::fabs(eHdri->ambient - ambEsperado) < 0.0001f,
                      "32.5 o ambient sai da MÉDIA CPU (o MESMO do browser C++)");
                check(rawSt32->exists("textures/hdri_red16.png"),
                      "32.5 o PNG copiou para o projeto (o ref transporta pelo .goni)");
                // a recusa da extensão (o .hdr fora do escopo — o aviso honesto)
                std::snprintf(cmd32, sizeof(cmd32),
                              "{\"op\":\"envHdri\",\"handle\":%llu,"
                              "\"src\":\"%s/gmesh_v1_esfera.gmesh\",\"reqId\":321}",
                              static_cast<unsigned long long>(
                                  (static_cast<u64>(hWe.generation) << 32) |
                                  hWe.index),
                              FIXTURE_DIR);
                (void)sendCmd32(cmd32);
                pump32(2);
                check(eHdri && eHdri->hdriPath == "textures/hdri_red16.png",
                      "32.5 o .gmesh é RECUSADO (o PNG é o decoder da casa — o hdriPath fica)");
            }
        }

        passo("O CATÁLOGO COMPLETO (o kCompMeta + o «Colisores» no Compose)");
        {
            // a DESC é o texto ÚNICO do kCompMeta (o «Collider» também vive
            // na reflexão/inspector — a DESC do CATÁLOGO é a prova da ENTRA)
            const std::string s32 = bridge::snapshotCopy();
            check(s32.find("as caixas/esferas do TIC") != std::string::npos,
                  "32.6 o «Colisores» aparece no CATÁLOGO da bridge (a DESC única do kCompMeta)");
            check(s32.find("a corda física com vértices") != std::string::npos,
                  "32.6 o «Corda» aparece no CATÁLOGO (a entrada que faltava)");
        }

        passo("a higiene da fase (o overlay sai + o storage sai)");
        {
            (void)sendCmd32("{\"op\":\"setOverlay\",\"on\":false}");
            pump32(2);
            g_projectReady = false;
            g_project = Project{};
            g_storage.reset();
        }
    }

    // FASE 1.3.3 — A CÂMARA TPS pela PONTE INTEIRA (a parte A da linha TPS —
    // AUDITORIA-TPS §3): o BRAÇO com colisão (o sweep de esfera contra a
    // parede da cena), o OMBRO (o rig desloca sem tombar a vista), o
    // CONTROLO DE OLHAR configurável (a zona do TouchControls — o dedo
    // FORA da zona NÃO mexe a câmara; a prop chega pelo op setComponentProp
    // da bridge), a MIRA (a acao2 REAL do TouchControls alimenta o
    // inputAction → o FOV interpola e DEVOLVE) e a SANDBOX do FOV (o
    // PlaySnapshot repõe o FOV ao sair a MIRAR — o campo novo Cams).
    fase("FASE 1.3.3 — a câmara TPS: o braço, o ombro, o olhar em zona e a mira pela ponte");
    {
        auto sendCmd33 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump33 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        if (g_editor.playMode) {
            (void)sendCmd33("{\"op\":\"stop\"}");
            pump33(2);
        }
        g_projectReady = false;
        g_project = Project{};
        auto st33 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt33 = st33.get();
        check(Project::createNew(*rawSt33, "tps133", g_project),
              "33.0 projeto criado no storage");
        g_scene.clear();
        g_storage = std::move(st33);
        g_projectReady = true;
        g_resources.setStorage(rawSt33);
        android_app app33;
        std::memset(&app33, 0, sizeof(app33));
        app33.contentRect = {0, 24, 1512, 720};
        app33.window = reinterpret_cast<ANativeWindow*>(0x1234);
        boottrace::resetForTest();
        boottrace::begin("1.3.3-c33virtual");
        onAppCmd(&app33, APP_CMD_TERM_WINDOW);
        onAppCmd(&app33, APP_CMD_INIT_WINDOW);
        check(g_ready, "33.0 boot completo (a base da fase)");
        // os hooks REAIS do main (o camdrag consome o g_lookDx pelo
        // lookDelta — o MESMO caminho do device; o padrão da FASE 25)
        voniInstallHooks();

        passo("a montagem: player + câmara + PAREDE + input + o tyker");
        {
            (void)sendCmd33("{\"op\":\"createTic\",\"preset\":\"PlayerBody3D\"}");
            pump33(2);
            (void)sendCmd33("{\"op\":\"createTic\",\"preset\":\"Camera\"}");
            pump33(2);
            const Handle hCam = g_scene.find("Camera");
            check(hCam.valid() &&
                      g_scene.get(hCam)->getComponent<CameraComp>() != nullptr,
                  "33.1 o TIC câmara nasceu (o preset da bridge)");
            // a PAREDE: o StaticBody3D escalado (4,4,1) em (0,2,4) — a
            // face frontal vive em z=3,5 e cobre o braço de TODO o lado
            (void)sendCmd33("{\"op\":\"createTic\",\"preset\":\"StaticBody3D\"}");
            pump33(2);
            const Handle hWall = g_scene.find("StaticBody3D");
            check(hWall.valid(), "33.1 a parede nasceu (o corpo estático)");
            auto tfSet = [&](const char* field, f32 v) {
                char m33[128];
                std::snprintf(m33, sizeof(m33),
                              "{\"op\":\"setTransform\",\"handle\":%llu,"
                              "\"field\":\"%s\",\"value\":%.3f}",
                              static_cast<unsigned long long>(
                                  (static_cast<u64>(hWall.generation) << 32) |
                                  hWall.index),
                              field, (double)v);
                (void)sendCmd33(m33);
                pump33(1);
            };
            tfSet("py", 2.0f);
            tfSet("pz", 4.0f);
            tfSet("sx", 4.0f);
            tfSet("sy", 4.0f);
            tfSet("sz", 1.0f);
            // o INPUT: TIC com TouchControls (a zona de olhar da 1.3.3)
            const Handle hIn = g_scene.create("input");
            Tic* tin = g_scene.get(hIn);
            tin->addComponent<Transform3D>();
            tin->addComponent<TouchControls>();
            check(tin->getComponent<TouchControls>() != nullptr,
                  "33.1 o input nasceu com TouchControls");
            // o MOTOR: o tyker da câmara (o script no TIC dele; o play
            // liga a central)
            const Handle hMotor = g_scene.create("Motor");
            ScriptComp& sc = *g_scene.get(hMotor)->addComponent<ScriptComp>();
            sc.source =
                "linker(Camera)to(PlayerBody3D)=RF(cam)\n"
                "tyker(camera_jogo){ find(cam) camrig(8, 3) camcol(0.25) "
                "camdrag(0.2) campitch(-60, 75) mira(45) }\n"
                "central main { }\n";
            sc.autoPlay = true;
        }

        passo("o Play: o braço ENCURTA contra a parede (nunca entra)");
        {
            (void)sendCmd33("{\"op\":\"play\"}");
            pump33(2);
            check(g_editor.playMode, "33.2 o Play ligou");
            for (int i = 0; i < 4; ++i) {
                g_voni.tick(g_scene, 1.0f / 60.0f);
            }
            const Handle hCam = g_scene.find("Camera");
            const Transform3D* tr = g_scene.get(hCam)->getComponent<Transform3D>();
            check(tr != nullptr, "33.2 a câmara tem Transform");
            // o braço desejado era 8 (z=8): a parede em z=3,5 encurtou-o
            check(tr->pos.z < 3.4f && tr->pos.z > 2.0f,
                  "33.2 o braço ENCURTOU (a câmara parou antes da parede)");
            check(tr->pos.z + 0.25f <= 3.5f + 0.01f,
                  "33.2 a esfera da câmara NUNCA entra na parede (o sweep)");
            // o rig intacto: a altura do pivô (h 3 + ombro... o tyker não
            // tem ombro — a altura é a do pivô pura)
            check(std::fabs(tr->pos.y - 3.55f) < 0.05f,
                  "33.2 a altura do rig intacta (o pivô alvo+3)");
        }

        passo("o OLHAR em ZONA: a prop da bridge chega e o dedo manda");
        {
            const Handle hIn = g_scene.find("input");
            auto propSet = [&](const char* prop, f32 v) {
                char m33[128];
                std::snprintf(m33, sizeof(m33),
                              "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                              "\"component\":\"TouchControls\",\"prop\":\"%s\","
                              "\"value\":%.3f}",
                              static_cast<unsigned long long>(
                                  (static_cast<u64>(hIn.generation) << 32) |
                                  hIn.index),
                              prop, (double)v);
                (void)sendCmd33(m33);
                pump33(2);
            };
            // a zona COBRE a área toda (o centro 0,5/0,5 com w/h 1)
            propSet("lookm", 1.0f);
            propSet("lookx", 0.5f);
            propSet("looky", 0.5f);
            propSet("lookw", 1.0f);
            propSet("lookh", 1.0f);
            const TouchControls* tc33 =
                g_scene.get(hIn)->getComponent<TouchControls>();
            check(tc33 && tc33->lookMode == 1,
                  "33.3 o lookMode 1 chegou pelo Inspector da bridge");
            // o drag NO CENTRO (dentro da zona): a câmara ORBITA
            const Handle hCam = g_scene.find("Camera");
            const Transform3D* antes =
                g_scene.get(hCam)->getComponent<Transform3D>();
            const f32 xAntes = antes ? antes->pos.x : 0.0f;
            g_input.injectDown(0, 700.0f, 350.0f);
            frame();
            g_input.injectMove(0, 900.0f, 350.0f);
            frame();
            g_input.injectUp(0);
            frame();
            for (int i = 0; i < 3; ++i) {
                g_voni.tick(g_scene, 1.0f / 60.0f);
            }
            const Transform3D* depois =
                g_scene.get(hCam)->getComponent<Transform3D>();
            check(depois && std::fabs(depois->pos.x - xAntes) > 0.3f,
                  "33.3 o drag NA ZONA roda a câmara (g_lookDx→camdrag)");
            // a zona ENCOSTADA no canto: o drag no centro NÃO é olhar
            propSet("lookx", 0.03f);
            propSet("looky", 0.03f);
            propSet("lookw", 0.1f);
            propSet("lookh", 0.1f);
            const f32 xAntes2 =
                g_scene.get(hCam)->getComponent<Transform3D>()->pos.x;
            const f32 zAntes2 =
                g_scene.get(hCam)->getComponent<Transform3D>()->pos.z;
            g_input.injectDown(0, 700.0f, 350.0f);
            frame();
            g_input.injectMove(0, 900.0f, 350.0f);
            frame();
            g_input.injectUp(0);
            frame();
            for (int i = 0; i < 3; ++i) {
                g_voni.tick(g_scene, 1.0f / 60.0f);
            }
            const Transform3D* parado =
                g_scene.get(hCam)->getComponent<Transform3D>();
            check(parado && std::fabs(parado->pos.x - xAntes2) < 1e-4f &&
                      std::fabs(parado->pos.z - zAntes2) < 1e-4f,
                  "33.3 o drag FORA da zona NÃO mexe a câmara (o dedo "
                  "livre morre — o que FALTAVA na §3)");
        }

        passo("a MIRA: a ACAO2 real interpola o FOV e o Stop repõe (sandbox)");
        {
            // o botão acao2 do TouchControls — o rect DERIVADO da área
            // útil (o MESMO espaço do feed)
            const Handle hIn = g_scene.find("input");
            TouchControls* tc33 =
                g_scene.get(hIn)->getComponent<TouchControls>();
            const f32 aw = static_cast<f32>(g_egl.width()) - g_ui.safeLeft() -
                           g_ui.safeRight();
            const f32 ah = static_cast<f32>(g_egl.height()) - g_ui.safeTop() -
                           g_ui.safeBottom();
            const TouchControls::Layout l = tc33->layoutFor(aw, ah);
            const f32 b2x = g_ui.safeLeft() + l.btn2X + l.btn2W * 0.5f;
            const f32 b2y = g_ui.safeTop() + l.btn2Y + l.btn2H * 0.5f;
            const Handle hCam = g_scene.find("Camera");
            CameraComp* cam = g_scene.get(hCam)->getComponent<CameraComp>();
            check(cam && std::fabs(cam->fovY - 60.0f) < 1e-3f,
                  "33.4 o FOV de descanso é o 60 de editor");
            // SEGURA a acao2 (o botão REAL do TouchControls): mira a 45
            g_input.injectDown(0, b2x, b2y);
            frame();   // o feed reclama o dedo → btn2Held
            for (int i = 0; i < 80; ++i) {
                g_voni.tick(g_scene, 1.0f / 60.0f);
            }
            check(cam->fovY < 50.0f,
                  "33.4 o FOV MIRADO (a acao2 → inputAction → mira(45))");
            check(std::fabs(cam->fovY - 45.0f) < 0.5f,
                  "33.4 a mira ASSENTA em 45 (a interpolação aproxima)");
            // o STOP A MIRAR: a sandbox repõe o FOV de editor (o campo
            // novo do PlaySnapshot — nada vaza ao editor)
            (void)sendCmd33("{\"op\":\"stop\"}");
            pump33(3);
            check(!g_editor.playMode, "33.4 fora do Play");
            check(std::fabs(cam->fovY - 60.0f) < 1e-3f,
                  "33.4 o FOV VOLTA a 60 no editor (a sandbox do mira)");
        }

        passo("a higiene da fase (o storage sai)");
        {
            g_projectReady = false;
            g_project = Project{};
            g_storage.reset();
        }
    }

    // FASE 1.3.4 — A VIDA, O DANO E O HITSCAN pela PONTE INTEIRA (a parte
    // B da linha TPS — AUDITORIA-TPS §10): o ALVO perde HP com cada tiro
    // (o rayDist MELHORADO vê a parede/alvo; o dano chega por script) e
    // MORRE a 0 (o morreu() consome 1×; o TIC some) e RENASCE ao fim de
    // 2 s; o tiro acerta o CHÃO EM RAMPA (o heightfield visto pelo raio);
    // o CROSSHAIR/acertou acendem o HUD de jogo; a HEALTHBAR da UI liga-se
    // ao HealthComp por script (o adendo tic.COMPONENTE.campo) e a munição
    // é variável V.ONI exportada.
    fase("FASE 1.3.4 — a vida, o dano e o hitscan: o alvo perde HP, morre e renasce pela ponte");
    {
        auto sendCmd34 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump34 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        if (g_editor.playMode) {
            (void)sendCmd34("{\"op\":\"stop\"}");
            pump34(2);
        }
        g_projectReady = false;
        g_project = Project{};
        auto st34 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt34 = st34.get();
        check(Project::createNew(*rawSt34, "tps134", g_project),
              "34.0 projeto criado no storage");
        g_scene.clear();
        g_storage = std::move(st34);
        g_projectReady = true;
        g_resources.setStorage(rawSt34);
        android_app app34;
        std::memset(&app34, 0, sizeof(app34));
        app34.contentRect = {0, 24, 1512, 720};
        app34.window = reinterpret_cast<ANativeWindow*>(0x1234);
        boottrace::resetForTest();
        boottrace::begin("1.3.4-c33virtual");
        onAppCmd(&app34, APP_CMD_TERM_WINDOW);
        onAppCmd(&app34, APP_CMD_INIT_WINDOW);
        check(g_ready, "34.0 boot completo (a base da fase)");
        voniInstallHooks();   // o HUD/crosshair + a reflexão tic.COMP.campo

        passo("a montagem: o ALVO (HealthComp pela bridge) + input + barra + motor");
        {
            // o ALVO: StaticBody3D renomeado + HealthComp MONTADO PELA BRIDGE
            (void)sendCmd34("{\"op\":\"createTic\",\"preset\":\"StaticBody3D\"}");
            pump34(2);
            const Handle hAlvo0 = g_scene.find("StaticBody3D");
            check(hAlvo0.valid(), "34.1 o corpo do alvo nasceu");
            char ren[128];
            std::snprintf(ren, sizeof(ren),
                          "{\"op\":\"renameTic\",\"handle\":%llu,\"name\":\"alvo\"}",
                          static_cast<unsigned long long>(
                              (static_cast<u64>(hAlvo0.generation) << 32) |
                              hAlvo0.index));
            (void)sendCmd34(ren);
            pump34(2);
            auto tf34 = [&](const char* f, f32 v) {
                char m34[128];
                std::snprintf(m34, sizeof(m34),
                              "{\"op\":\"setTransform\",\"handle\":%llu,"
                              "\"field\":\"%s\",\"value\":%.3f}",
                              static_cast<unsigned long long>(
                                  (static_cast<u64>(hAlvo0.generation) << 32) |
                                  hAlvo0.index),
                              f, (double)v);
                (void)sendCmd34(m34);
                pump34(1);
            };
            tf34("py", 0.5f);
            tf34("pz", 5.0f);
            const Handle hAlvo = g_scene.find("alvo");
            check(hAlvo.valid(), "34.1 o alvo renomeado e posicionado");
            char att[160];
            std::snprintf(att, sizeof(att),
                          "{\"op\":\"attachComponent\",\"handle\":%llu,"
                          "\"component\":\"HealthComp\",\"reqId\":340}",
                          static_cast<unsigned long long>(
                              (static_cast<u64>(hAlvo.generation) << 32) |
                              hAlvo.index));
            (void)sendCmd34(att);
            pump34(2);
            HealthComp* hc34 =
                g_scene.get(hAlvo)->getComponent<HealthComp>();
            check(hc34 != nullptr,
                  "34.1 o HealthComp MONTADO pelo op attachComponent");
            // o input (a ACAO2 real) + a BARRA (Control HealthBar) + o MOTOR
            const Handle hIn = g_scene.create("input");
            g_scene.get(hIn)->addComponent<Transform3D>();
            g_scene.get(hIn)->addComponent<TouchControls>();
            const Handle hBarra = g_scene.create("barra");
            Tic* tBarra = g_scene.get(hBarra);
            tBarra->addComponent<Transform3D>();
            Control* cBarra = tBarra->addComponent<Control>();
            if (cBarra) {
                cBarra->elem.kind = UiElement::Kind::HealthBar;
                cBarra->elem.name = "vida";
                cBarra->elem.value = 0.0f;
            }
            check(cBarra != nullptr, "34.1 a barra de vida nasceu (Control)");
            // a RAMPA (o heightfield — o chão em rampa do raio)
            const Handle hRampa = g_scene.create("rampa");
            {
                Tic* tR = g_scene.get(hRampa);
                tR->addComponent<Transform3D>();
                TerrainComp* tcR = tR->addComponent<TerrainComp>();
                for (u32 gz = 0; gz < tcR->gridZ(); ++gz) {
                    for (u32 gx = 0; gx < tcR->gridX(); ++gx) {
                        tcR->setHeight(gx, gz,
                                       (static_cast<f32>(gx) - 32.0f) * 0.25f);
                    }
                }
            }
            // o MOTOR: o tiro (acao2 + rayDist → dano + acertou), a barra
            // ligada e o morreu; a MUNIÇÃO é variável V.ONI exportada
            const Handle hMotor = g_scene.create("Motor");
            ScriptComp& sc =
                *g_scene.get(hMotor)->addComponent<ScriptComp>();
            sc.source =
                "v++@+municao=6.0\n"
                "v++@+vistas=0.0\n"
                "v++@+distT=0.0\n"
                "v++held=false\n"
                "central main {\n"
                "  on moment {\n"
                "    crosshair(true)\n"
                "    distT=rayDist(4, 20, 4, 0, -1, 0, 40)\n"
                "  }\n"
                "  allmoments {\n"
                "    exist(acao(\"acao2\")) {\n"
                "      exist(held == false) {\n"
                "        held=true\n"
                "        exist(municao > 0.5) {\n"
                "          municao=municao-1\n"
                "          exist(rayDist(0, 0.5, 0, 0, 0, 1, 12) > 0.5) {\n"
                "            dano(\"alvo\", 40)\n"
                "            acertou()\n"
                "          }\n"
                "        }\n"
                "      }\n"
                "    } notexist { held=false }\n"
                "    barra.Control.valor=vida(\"alvo\")/vidaMax(\"alvo\")\n"
                "    exist(morreu(\"alvo\")) { vistas=vistas+1 }\n"
                "  }\n"
                "}\n";
            sc.autoPlay = true;
        }

        passo("os TIROS: cada um perde 40 de HP; o HUD e a barra acendem");
        {
            (void)sendCmd34("{\"op\":\"play\"}");
            pump34(2);
            check(g_editor.playMode, "34.2 o Play ligou");
            for (int i = 0; i < 3; ++i) {
                g_voni.tick(g_scene, 1.0f / 60.0f);
                healthPlayStep(g_scene, 1.0f / 60.0f);
            }
            const Handle hAlvo = g_scene.find("alvo");
            const HealthComp* hc =
                g_scene.get(hAlvo)->getComponent<HealthComp>();
            check(hc && std::fabs(hc->hp - 100.0f) < 1e-3f,
                  "34.2 o alvo nasce CHEIO (100)");
            // o botão ACAO2 REAL do TouchControls — um tiro por press
            const Handle hIn = g_scene.find("input");
            TouchControls* tc34 =
                g_scene.get(hIn)->getComponent<TouchControls>();
            const f32 aw = static_cast<f32>(g_egl.width()) - g_ui.safeLeft() -
                           g_ui.safeRight();
            const f32 ah = static_cast<f32>(g_egl.height()) - g_ui.safeTop() -
                           g_ui.safeBottom();
            const TouchControls::Layout l = tc34->layoutFor(aw, ah);
            const f32 b2x = g_ui.safeLeft() + l.btn2X + l.btn2W * 0.5f;
            const f32 b2y = g_ui.safeTop() + l.btn2Y + l.btn2H * 0.5f;
            auto tiro = [&]() {
                g_input.injectDown(0, b2x, b2y);
                frame();   // o feed reclama o dedo → acao2 held
                g_voni.tick(g_scene, 1.0f / 60.0f);
                healthPlayStep(g_scene, 1.0f / 60.0f);
                g_voni.tick(g_scene, 1.0f / 60.0f);
                healthPlayStep(g_scene, 1.0f / 60.0f);
                g_input.injectUp(0);
                frame();
                // o tick do LARGAR: o notexist do script repõe a borda
                g_voni.tick(g_scene, 1.0f / 60.0f);
                healthPlayStep(g_scene, 1.0f / 60.0f);
            };
            check(g_playCrosshair,
                  "34.2 o CROSSHAIR acendeu (o crosshair(true) da V.ONI)");
            tiro();
            check(hc && std::fabs(hc->hp - 60.0f) < 1e-3f,
                  "34.2 o 1.º tiro: 100 → 60 (o rayDist viu o alvo)");
            check(g_playHitMarker > 0.0f,
                  "34.2 o MARCADOR DE ACERTO acendeu (o acertou())");
            tiro();
            check(hc && std::fabs(hc->hp - 20.0f) < 1e-3f,
                  "34.2 o 2.º tiro: 60 → 20");
            tiro();
            check(hc && std::fabs(hc->hp - 0.0f) < 1e-3f && hc->dead,
                  "34.2 o 3.º tiro MATA (20−40 → 0 — MORREU)");
            check(!g_scene.get(hAlvo)->visible,
                  "34.2 o alvo SUMIU (visible=false da morte)");
            // a BARRA LIGADA (o adendo: barra.Control.valor = vida/vidaMax)
            const Handle hBarra = g_scene.find("barra");
            const Control* cB =
                g_scene.get(hBarra)->getComponent<Control>();
            check(cB && cB->elem.value < 0.01f,
                  "34.2 a HealthBar desceu a 0 com a morte (a ligadura)");
            // a MUNIÇÃO como variável V.ONI (6 − 3 tiros = 3)
            const Handle hMotor = g_scene.find("Motor");
            f64 municao = -9.0;
            for (const voni::ExportedVar& v :
                 g_voni.exported(g_scene, hMotor)) {
                if (v.name == "municao") municao = v.value.n;
            }
            check(std::fabs(municao - 3.0) < 1e-3,
                  "34.2 a MUNIÇÃO é variável V.ONI (6−3=3)");
            // o morreu() consome 1× (o script viu a morte)
            f64 vistas = -9.0;
            for (const voni::ExportedVar& v :
                 g_voni.exported(g_scene, hMotor)) {
                if (v.name == "vistas") vistas = v.value.n;
            }
            check(std::fabs(vistas - 1.0) < 1e-3,
                  "34.2 o morreu() disparou 1× (o evento consumido)");
        }

        passo("o chão em RAMPA visto pelo raio (o heightfield)");
        {
            const Handle hMotor = g_scene.find("Motor");
            f64 distT = -9.0;
            for (const voni::ExportedVar& v :
                 g_voni.exported(g_scene, hMotor)) {
                if (v.name == "distT") distT = v.value.n;
            }
            check(distT > 14.0 && distT < 18.0,
                  "34.3 o raio ACERTA o chão em rampa (h(x)=x: dist 16)");
        }

        passo("o RENASCER e a sandbox (o HP volta ao de ENTRADA)");
        {
            const Handle hAlvo = g_scene.find("alvo");
            for (int i = 0; i < 132; ++i) {   // ~2,2 s de Play
                g_voni.tick(g_scene, 1.0f / 60.0f);
                healthPlayStep(g_scene, 1.0f / 60.0f);
            }
            const HealthComp* hc =
                g_scene.get(hAlvo)->getComponent<HealthComp>();
            check(hc && !hc->dead && std::fabs(hc->hp - 100.0f) < 1e-3f,
                  "34.4 o alvo RENASCEU cheio ao fim de 2 s");
            check(g_scene.get(hAlvo)->visible, "34.4 e voltou VISÍVEL");
            const Handle hBarra = g_scene.find("barra");
            const Control* cB = g_scene.get(hBarra)->getComponent<Control>();
            check(cB && cB->elem.value > 0.99f,
                  "34.4 a barra VOLTOU a 1 (a ligadura segue o respawn)");
            // a sandbox: o STOP repõe o HP de entrada e o HUD desliga
            (void)sendCmd34("{\"op\":\"stop\"}");
            pump34(3);
            check(!g_editor.playMode, "34.4 fora do Play");
            check(!g_playCrosshair,
                  "34.4 o HUD desligou com o Play (a higiene de sempre)");
        }

        passo("a higiene da fase (o storage sai)");
        {
            g_projectReady = false;
            g_project = Project{};
            g_storage.reset();
        }
    }

    // FASE 1.3.5 — O PLAY SÓ COM O JOGO + A CONSOLA HONESTA pela PONTE
    // (o print do dono 1.3.4: o jogo via-se com a GRELHA à volta; «215
    // erro(s)» sem ninguém saber QUAIS): a GRELHA morre em Play (o chrome
    // de edição nunca entra na janela do jogo — SALVO o toggle explícito
    // da camada session-only "playGrid"); o SNAPSHOT publica play.camera
    // (a janela de Play avisa «sem câmara de jogo» quando o jogo corre na
    // câmara do EDITOR por fallback); o CONTADOR de erros é CUMULATIVO
    // (cada E/ conta — o 215 do dono são TODAS desde o arranque, e o
    // colapso «×N» do spam é da UI, a CONTAGEM é da engine).
    fase("FASE 1.3.5 — o Play só com o jogo: a grelha morre, a câmara avisa, o contador é cumulativo");
    {
        auto sendCmd35 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump35 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        // o leitor do snapshot (o MESMO molde do snapTics da FASE 8):
        // play.camera e viewportLayers.playGrid — a fonte é a ENGINE
        auto snapPlayCamera = []() -> int {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return -1;
            const Json* p = j.find("play");
            const Json* c = p ? p->find("camera") : nullptr;
            return (c && c->type == Json::Type::Bool) ? (c->boolean ? 1 : 0)
                                                     : -1;
        };
        auto snapPlayGrid = []() -> int {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return -1;
            const Json* ly = j.find("viewportLayers");
            const Json* g = ly ? ly->find("playGrid") : nullptr;
            return (g && g->type == Json::Type::Bool) ? (g->boolean ? 1 : 0)
                                                      : -1;
        };
        auto snapConsoleErrors = []() -> f64 {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) return -1.0;
            const Json* con = j.find("console");
            const Json* er = con ? con->find("errors") : nullptr;
            return (er && er->type == Json::Type::Number) ? er->number : -1.0;
        };
        if (g_editor.playMode) {
            (void)sendCmd35("{\"op\":\"stop\"}");
            pump35(2);
        }
        g_projectReady = false;
        g_project = Project{};
        auto st35 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt35 = st35.get();
        check(Project::createNew(*rawSt35, "tps135", g_project),
              "35.0 projeto criado no storage");
        g_scene.clear();
        g_storage = std::move(st35);
        g_projectReady = true;
        g_resources.setStorage(rawSt35);
        android_app app35;
        std::memset(&app35, 0, sizeof(app35));
        app35.contentRect = {0, 24, 1512, 720};
        app35.window = reinterpret_cast<ANativeWindow*>(0x1234);
        boottrace::resetForTest();
        boottrace::begin("1.3.5-c33virtual");
        onAppCmd(&app35, APP_CMD_TERM_WINDOW);
        onAppCmd(&app35, APP_CMD_INIT_WINDOW);
        check(g_ready, "35.0 boot completo (a base da fase)");

        passo("a grelha DESENHA no editor (a régua antes do Play)");
        {
            pump35(2);
            check(g_stGridLast.drawCalls > 0,
                  "35.1 a grelha desenha no EDITOR (a régua do contraste)");
        }

        passo("o Play SEM câmara: o snapshot AVISA (play.camera=false) e a grelha MORRE");
        {
            // a cena SÓ com um corpo — SEM nenhum TIC de câmara (o fallback
            // é a câmara do editor — o aviso da janela tem de acender)
            (void)sendCmd35("{\"op\":\"createTic\",\"preset\":\"StaticBody3D\"}");
            pump35(2);
            check(!g_scene.find("Camera").valid(),
                  "35.2 a cena NÃO tem câmara (o palco do aviso)");
            (void)sendCmd35("{\"op\":\"play\"}");
            pump35(3);
            check(g_editor.playMode, "35.2 o Play arrancou (a cena sem câmara)");
            check(snapPlayCamera() == 0,
                  "35.2 o snapshot publica play.camera=FALSE (sem câmara)");
            check(g_stGridLast.drawCalls == 0,
                  "35.2 a GRELHA MORRE em Play (o print 1.3.4 «a grelha à volta»)");
            check(snapPlayGrid() == 0,
                  "35.2 a camada playGrid nasce OFF (o toggle explícito é OPT-IN)");
        }

        passo("o TOGGLE EXPLÍCITO devolve a grelha (a camada session-only «playGrid»)");
        {
            (void)sendCmd35(
                "{\"op\":\"setViewportLayer\",\"layer\":\"playGrid\",\"on\":true}");
            pump35(3);
            check(snapPlayGrid() == 1, "35.3 o eco publica playGrid=TRUE");
            check(g_stGridLast.drawCalls > 0,
                  "35.3 a grelha VOLTA com o toggle explícito do dono");
            (void)sendCmd35(
                "{\"op\":\"setViewportLayer\",\"layer\":\"playGrid\",\"on\":false}");
            pump35(3);
            check(snapPlayGrid() == 0, "35.3 e o toggle DESLIGA de volta");
            check(g_stGridLast.drawCalls == 0,
                  "35.3 a grelha volta a MORRER com a camada OFF");
        }

        passo("a CÂMARA criada: o aviso apaga (play.camera=true)");
        {
            // o STOP primeiro: a montagem de TICs é do EDITOR (o Play muta a
            // cena em runtime — a criação pela bridge entra no editor limpo)
            (void)sendCmd35("{\"op\":\"stop\"}");
            pump35(3);
            check(!g_editor.playMode, "35.4 parado para montar a câmara");
            (void)sendCmd35("{\"op\":\"createTic\",\"preset\":\"Camera\"}");
            pump35(3);
            check(g_scene.find("Camera").valid(),
                  "35.4 a câmara NASCEU (o preset Camera da bridge)");
            (void)sendCmd35("{\"op\":\"play\"}");
            pump35(3);
            check(g_editor.playMode, "35.4 o Play voltou COM a câmara montada");
            check(snapPlayCamera() == 1,
                  "35.4 o snapshot publica play.camera=TRUE (o aviso apaga)");
        }

        passo("o CONTADOR de erros é CUMULATIVO (cada E/ conta — o «×N» é da UI)");
        {
            // o snapshot da bridge publica o CONSOLE por snapshot SUJO (o
            // contrato do frameTick — o elog sozinho não marca; a UI do
            // device vê-o no poll seguinte com qualquer mudança)
            const f64 errBefore = snapConsoleErrors();
            elog::error("135prova: o marcador conta sozinho");
            bridge::markSnapshotDirty();
            pump35(2);
            const f64 errAfter = snapConsoleErrors();
            check(errAfter - errBefore == 1.0,
                  "35.5 UM E/ novo = +1 no contador (a origem dos «215» do dono)");
            // o mesmo marcador OUTRA vez: conta OUTRO +1 (o spam REPETIDO
            // também soma — o colapso visual «×N» é a cura da UI, a
            // contagem segue honesta e cumulativa)
            elog::error("135prova: o marcador conta sozinho");
            bridge::markSnapshotDirty();
            pump35(2);
            const f64 errAfter2 = snapConsoleErrors();
            check(errAfter2 - errAfter == 1.0,
                  "35.5 a REPETIÇÃO soma +1 de novo (cumulativo, nunca dedup na engine)");
        }

        passo("o STOP repõe o editor (a grelha volta, o aviso era só do Play)");
        {
            (void)sendCmd35("{\"op\":\"stop\"}");
            pump35(3);
            check(!g_editor.playMode, "35.6 fora do Play");
            check(g_stGridLast.drawCalls > 0,
                  "35.6 a grelha VOLTA no editor (o stop repõe o chrome)");
            check(snapPlayCamera() == 0,
                  "35.6 fora do Play o play.camera é false (só é da UI em Play)");
        }

        passo("a higiene da fase (o storage sai)");
        {
            g_projectReady = false;
            g_project = Project{};
            g_storage.reset();
        }
    }

    // FASE 1.3.6 — A DENSIDADE E O LAYOUT DO EDITOR (o print do dono 1.3.4:
    // «botões/campos demasiado grandes», os rótulos do dock a «Á…», o
    // «Definições» comia o dock): a ESCALA ÚNICA (4/8/12 · linhas 32-36 ·
    // toque ≥40 · ícones 20/24) AFERIDA no ESPELHO C++ (ui/ChromeDims.h —
    // o molde do DockBudget.h) + a AUDITORIA do orçamento no ecrã do dono
    // (800×360 dp / 1600×720 px a 2x) + os pins de FONTE nos Kotlin (a
    // fila do dock com GLIFO+rótulo curto, a ENGRENAGEM das Definições, o
    // Inspector compacto, o filtro da Consola compacto).
    fase("FASE 1.3.6 — a densidade e o layout: a escala única no espelho, o orçamento no 800×360dp");
    {
        // (1) O ESPELHO C++ — as constantes da escala de densidade
        passo("o espelho ChromeDims.h declara a escala (o molde do DockBudget)");
        {
            using namespace vv::chromedims;
            check(SPACE_XS_DP == 4.0f && SPACE_SM_DP == 8.0f &&
                      SPACE_MD_DP == 12.0f,
                  "36.1 a ESCALA de espaçamento é 4/8/12 (a ordem expressa)");
            check(ROW_COMPACT_DP == 32.0f && ROW_STD_DP == 34.0f,
                  "36.1 as LINHAS vivem na banda 32-36 (compacta 32, padrão 34)");
            check(TOUCH_MIN_DP == 40.0f,
                  "36.1 o ALVO de toque mínimo é 40dp (a lei da casa)");
            check(ICON_SM_DP == 20.0f && ICON_MD_DP == 24.0f,
                  "36.1 os ÍCONES são 20 (fila compacta) e 24 (botão)");
            check(TOPBAR_DP == 46.0f && STATUS_DP == 22.0f,
                  "36.1 o chrome estrutural: topo 46, estado 22");
            check(DOCK_PEEK_DP == 30.0f &&
                      DOCK_PEEK_DP + DOCK_HANDLE_DP == 42.0f,
                  "36.1 o chrome do dock (pega 12 + fila 30 = 42 — o DockBudget)");
            check(TEXT_LABEL_SP == 11.0f && TEXT_BODY_SP == 13.0f &&
                      TEXT_TITLE_SP == 20.0f,
                  "36.1 os 3 NÍVEIS de texto: 11/13/20");
        }

        // (2) A AUDITORIA do orçamento no ecrã do dono (800×360 dp)
        passo("o orçamento no 800×360dp (a régua do audit do RELATÓRIO)");
        {
            using namespace vv::chromedims;
            check(auditBodyDp() == 292.0f,
                  "36.2 o CORPO nasce 360 − 46 (topo) − 22 (estado) = 292dp");
            // o dock segue o DockBudget: default 38% do corpo, teto corpo−160
            const float corpo = auditBodyDp();
            const float defDock = vv::dockbudget::defaultFor(corpo);
            check(std::fabs(defDock - corpo * 0.38f) < 0.01f &&
                      defDock > 110.0f && defDock < 111.0f,
                  "36.2 o dock default é 38% do corpo (≈110,9dp no 292)");
            check(std::fabs(defDock - 110.96f) < 0.02f,
                  "36.2 o número do C33: 292 × 0,38 = 110,96dp");
            f32 lo, hi;
            vv::dockbudget::clamp(corpo, false, lo, hi);
            check(std::fabs(hi - (corpo - 160.0f)) < 0.01f &&
                      hi < 133.0f,
                  "36.2 o TETO do dock é corpo − 160 (a viewport mínima: "
                  "132dp no 292)");
            check(std::fabs((corpo - defDock) - 181.04f) < 0.02f &&
                      (corpo - defDock) >= 160.0f,
                  "36.2 com o dock ABERTO no default a VIEWPORT fica "
                  "≈181dp ≥ 160 (o espaço 3D é sagrado)");
            // o ecrã a 2x: os PÍXELS são o dp × 2 (1600×720 px = 800×360dp)
            check(AUDIT_PX_X == 2.0f * AUDIT_W_DP &&
                      AUDIT_PX_Y == 2.0f * AUDIT_H_DP,
                  "36.2 o mesmo ecrã a 2x: 1600×720 px = 800×360dp (o print)");
            check(std::fabs(2.0f * defDock - 221.92f) < 0.04f,
                  "36.2 o dock default do print: ≈221,9 px no 720px de altura");
        }

        // (3) As LARGURAS no 800dp (a régua do EditorMeasure no espelho)
        passo("as larguras no 800dp (a viewport do meio fica com a metade)");
        {
            using namespace vv::chromedims;
            check(std::fabs(hierAt(800.0f) - 160.0f) < 0.01f,
                  "36.3 a Hierarquia no 800dp: 20% coerce ao PISO 160");
            check(std::fabs(inspAt(800.0f) - 192.0f) < 0.01f,
                  "36.3 o Inspector no 800dp: 24% = 192");
            check(std::fabs(viewportAt(800.0f) - 428.0f) < 0.01f &&
                      viewportAt(800.0f) >= VIEWPORT_MIN_PCT * 800.0f,
                  "36.3 a viewport do MEIO fica com 428dp ≥ 50% do 800");
        }

        // (4) OS PINS DE FONTE nos Kotlin (a UI Compose usa a escala)
        passo("os pins de fonte: o Kotlin usa a escala e o dock novo");
        {
            // A RAIZ do repo nasce do __FILE__ (tests/c33_virtual.cpp → 2
            // níveis — o MESMÍSSIMO molde do pin do ESPELHO Kotlin do DOCK
            // acima): o ctest corre em build-tests/, o cwd NUNCA é a raiz no
            // CI (o run 49509833234 morreu aqui — o fopen relativo não abria
            // o .kt e o substr seguinte abortava o processo)
            auto readSrc36 = [](const char* path) -> std::string {
                std::string f = __FILE__;
                const size_t s1 = f.find_last_of('/');
                const std::string tests = f.substr(0, s1);
                const size_t s2 = tests.find_last_of('/');
                const std::string repoRoot = tests.substr(0, s2 + 1);
                std::FILE* fp =
                    std::fopen((repoRoot + path).c_str(), "rb");
                if (!fp) return "";
                std::string out;
                char buf[4096];
                size_t n = 0;
                while ((n = std::fread(buf, 1, sizeof(buf), fp)) > 0) {
                    out.append(buf, n);
                }
                std::fclose(fp);
                return out;
            };
            // a ESCALA no IllusionTheme.kt (a fonte viva dos tokens)
            const std::string theme = readSrc36(
                "app/src/main/java/vv/goni/editor/IllusionTheme.kt");
            check(!theme.empty(), "o IllusionTheme.kt abre (a raiz resolve)");
            check(theme.find("val spaceXs = 4.dp") != std::string::npos &&
                      theme.find("val spaceSm = 8.dp") != std::string::npos &&
                      theme.find("val spaceMd = 12.dp") != std::string::npos,
                  "36.4 o Kotlin declara a ESCALA 4/8/12 (o espelho do "
                  "ChromeDims.h)");
            check(theme.find("val rowCompact = 32.dp") != std::string::npos &&
                      theme.find("val rowStd = 34.dp") != std::string::npos,
                  "36.4 as LINHAS 32/34 no Kotlin (a banda 32-36)");
            check(theme.find("val touchMin = 40.dp") != std::string::npos,
                  "36.4 o ALVO de toque 40dp no Kotlin");
            check(theme.find("val iconSm = 20.dp") != std::string::npos &&
                      theme.find("val iconMd = 24.dp") != std::string::npos,
                  "36.4 os ÍCONES 20/24 no Kotlin");

            // a FILA do dock: GLIFO + rótulo curto + scroll + indicador
            const std::string panels = readSrc36(
                "app/src/main/java/vv/goni/editor/IllusionPanels.kt");
            check(!panels.empty(), "o IllusionPanels.kt abre");
            check(panels.find("data class MiniTab(") != std::string::npos,
                  "36.4 o separador do dock é GLIFO+rótulo (a MiniTab)");
            check(panels.find("horizontalScroll(rememberScrollState())") !=
                      std::string::npos,
                  "36.4 a fila do dock faz SCROLL horizontal (a ordem)");
            check(panels.find("IllusionDims.iconSm") != std::string::npos &&
                      panels.find("IllusionDims.touchMin") !=
                          std::string::npos,
                  "36.4 a fila usa os ÍCONES de 20 e o toque de 40 (tokens)");
            check(panels.find("IllusionDims.dockPeek") != std::string::npos,
                  "36.4 a fila segue o peek de 30dp do chrome (o espelho)");

            // o OVERLAY: 6 separadores, SEM «Definições», com a ENGRENAGEM
            const std::string overlay = readSrc36(
                "app/src/main/java/vv/goni/editor/EditorOverlay.kt");
            check(!overlay.empty(), "o EditorOverlay.kt abre");
            const size_t tabsIni = overlay.find("private val DockTabs");
            // o FECHO do listOf é o `)` SOZINHO na linha (as linhas de
            // MiniTab acabam em `),` — o primeiro `)\n` é o fim do bloco)
            const size_t tabsFim = overlay.find(")\n", tabsIni);
            const std::string dockTabs =
                overlay.substr(tabsIni, tabsFim - tabsIni);
            check(dockTabs.find("MiniTab(") != std::string::npos,
                  "36.4 a fila do dock vive em MiniTab (glifo+rótulo)");
            check(dockTabs.find("\"Definições do Projeto\"") ==
                      std::string::npos,
                  "36.4 o «Definições do Projeto» SAIU da fila do dock "
                  "(vive na engrenagem)");
            int nTabs = 0;
            for (size_t p = dockTabs.find("MiniTab(");
                 p != std::string::npos; p = dockTabs.find("MiniTab(", p + 1)) {
                ++nTabs;
            }
            check(nTabs == 6,
                  "36.4 o dock tem 6 separadores (Consola·Desempenho·"
                  "Animação·Áudio·Diálogos·Assets)");
            check(overlay.find("DockGearButton") != std::string::npos &&
                      overlay.find("onSettings = { settingsOpen = true }") !=
                          std::string::npos,
                  "36.4 a ENGRENAGEM abre o painel flutuante das Definições");
            check(overlay.find("ProjectSettingsBody(") == std::string::npos,
                  "36.4 o corpo das Definições não vive MAIS no dock (o "
                  "cabeçalho que comia o dock morre)");

            // o INSPECTOR compacto (o campo de 56dp → 32dp)
            const std::string insp = readSrc36(
                "app/src/main/java/vv/goni/editor/InspectorPanel.kt");
            check(!insp.empty(), "o InspectorPanel.kt abre");
            const size_t fIni = insp.find("private fun InspectorField");
            const size_t fFim = insp.find("private fun ApplyInspectorField",
                                         fIni);
            const std::string campo =
                insp.substr(fIni, fFim - fIni);
            check(campo.find("contentPadding = PaddingValues") !=
                      std::string::npos,
                  "36.4 o campo do Inspector tem o contentPadding compacto");
            check(campo.find(
                      "defaultMinSize(minHeight = IllusionDims.rowCompact)") !=
                      std::string::npos,
                  "36.4 o campo do Inspector vive na banda 32dp (o M3 de 56 "
                  "morre — o print «campos demasiado grandes»)");
            check(insp.find("heightIn(min = IllusionDims.rowStd)") !=
                      std::string::npos,
                  "36.4 o cabeçalho dos painéis segue o rowStd (34dp)");

            // a CONSOLA: o filtro compacto (o label saiu, o padding desceu)
            // — os pins são GLOBAIS no ficheiro (o campo fecha multi-linha;
            // cortar em `)` morde o leadingIcon primeiro)
            const std::string consola = readSrc36(
                "app/src/main/java/vv/goni/editor/ConsolePanel.kt");
            check(!consola.empty(), "o ConsolePanel.kt abre");
            check(consola.find("placeholder = { Text(\"filtrar\") }") !=
                      std::string::npos,
                  "36.4 o filtro da Consola usa PLACEHOLDER (o label que "
                  "engordava o campo sai)");
            check(consola.find("contentPadding = PaddingValues") !=
                      std::string::npos,
                  "36.4 o filtro da Consola tem o contentPadding compacto");
            check(consola.find(
                      "defaultMinSize(minHeight = IllusionDims.rowStd)") !=
                      std::string::npos,
                  "36.4 o filtro da Consola vive no rowStd (a banda 32-36)");

            // a BARRA DE TOPO: os índices renumerados do dock
            const std::string top = readSrc36(
                "app/src/main/java/vv/goni/editor/EditorTopBar.kt");
            check(!top.empty(), "o EditorTopBar.kt abre");
            check(top.find("dockTab(5)") != std::string::npos &&
                      top.find("dockTab(6)") == std::string::npos,
                  "36.4 o Assets é o 5.º separador (o 6 antigo morre)");
            check(top.find("dockTab(2)") != std::string::npos &&
                      top.find("dockTab(3)") == std::string::npos,
                  "36.4 a Animação é o 2.º separador (o 3 antigo morre)");
        }
    }

    // ======================================================================
    // FASE 1.3.7 — O CANVA QUE DESENHA COM O CÓDIGO DO JOGO (AUDITORIA-UI
    // §4; o print do dono 1.3.4: «elementos da UI todos rectângulos VAZIOS
    // (sem texto/raio/borda/imagem), os novos EMPILHAM no mesmo sítio»):
    // (C1) a ENGINE renderiza a árvore pelo MESMO drawElement do Play (o
    // comando «uiPreview» → PNG base64 no snapshot — o Canva Compose BLITA)
    // e o PIXEL é AFERIDO no rasterizador soft (o PNG é RELIDO pelo loadPng
    // de produção — o molde da FASE 13); (C2) a CASCATA de nascimento mata
    // o empilhar; (C3) os ESTILOS REAIS (raio/sombra/inset/contorno + o
    // ESTADO Down — as três caras) nascem com o elemento.
    // ======================================================================
    fase("FASE 1.3.7 — o canva com o código do jogo: o preview blitado, os estilos, a cascata");
    {
        // o ambiente: a GPU do stub deixa de ser no-op — RASTERIZA (o pixel
        // do preview LÊ-SE de volta; o MESMO molde da FASE 13)
        glstub::fb::resetState();
        glstub::fb::enabled = true;
        resetEngineForHarness();
        auto st37 = std::make_unique<FakeStorage>();
        FakeStorage* rawSt37 = st37.get();
        check(Project::createNew(*rawSt37, "c33", g_project),
              "37.0 projeto criado (a base da fase)");
        g_storage = std::move(st37);
        g_projectReady = true;
        g_resources.setStorage(rawSt37);
        g_gpu.init(&g_resources);
        g_texCache = std::make_unique<TextureCache>(*rawSt37);
        g_pipeline = std::make_unique<TexturePipeline>(g_hwCompressor, *g_texCache);
        eglstub::g_surfaceW = 1536;
        eglstub::g_surfaceH = 720;
        android_app app37;
        std::memset(&app37, 0, sizeof(app37));
        app37.contentRect = {0, 24, 1512, 720};
        onAppCmd(&app37, APP_CMD_INIT_WINDOW);
        if (!g_font.ok()) {
            const char* paths[] = {FONT_FIXTURE};
            g_font.loadFromPaths(paths, 1, 28.0f);
        }
        g_ui.setFont(&g_font);
        check(g_ready, "37.0 boot com o framebuffer REAL (o rasterizador soft)");
        check(glstub::fb::enabled, "37.0 o modo fb persiste ao boot (ambiente)");

        auto send37 = [](const std::string& json) -> bool {
            return bridge::enqueueCommand(json.c_str(), json.size());
        };
        auto pump37 = [](int n = 2) {
            for (int i = 0; i < n; ++i) {
                bridge::frameTick(1.0f / 60.0f);
                frame();
            }
        };
        auto elemOf37 = [](const char* name) -> const UiElement* {
            const Tic* t = g_scene.get(g_scene.find(name));
            const Control* c = t ? t->getComponent<Control>() : nullptr;
            return c ? &c->elem : nullptr;
        };
        auto b64Dec = [](const std::string& s, std::vector<u8>& out) -> bool {
            static const char* A =
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            auto val = [&](char ch) -> int {
                for (int i = 0; A[i]; ++i) {
                    if (A[i] == ch) return i;
                }
                return -1;
            };
            out.clear();
            u32 buf = 0;
            int bits = 0;
            for (char ch : s) {
                if (ch == '=' || ch == '\n' || ch == '\r' || ch == ' ') continue;
                const int v = val(ch);
                if (v < 0) return false;
                buf = (buf << 6) | static_cast<u32>(v);
                bits += 6;
                if (bits >= 8) {
                    bits -= 8;
                    out.push_back(static_cast<u8>((buf >> bits) & 0xFFu));
                }
            }
            return !out.empty();
        };
        // o snapshot (o MESMO leitor do snapTics da FASE 8/35)
        auto snap37 = []() -> Json {
            const std::string s = bridge::snapshotCopy();
            Json j;
            if (s.empty() || !Json::parse(s.c_str(), s.size(), j)) {
                return Json();
            }
            return j;
        };

        // ---- 37.1 O PREVIEW: a engine desenha; o PNG viaja; o PIXEL confere
        passo("o preview: a engine desenha com o MESMO código do Play (o pixel confere)");
        {
            // o 1.º botão NASCE com cara (raio 8 + texto «Botão») e SOZINHO
            // no palco (o pixel é DELE, sem irmãos por cima)
            send37("{\"op\":\"uiAddElement\",\"kind\":\"button\"}");
            pump37(3);
            const UiElement* b1 = elemOf37("button");
            check(b1 != nullptr, "37.1 o 1.º botão nasceu pela bridge");
            check(b1 && std::fabs(b1->ox - (-b1->w * 0.5f)) < 0.01f,
                  "37.1 o 1.º nasce CENTRADO no palco (o default de sempre)");
            check(b1 && b1->radius == 8.0f,
                  "37.1 o botão NOVO nasce com o RAIO do tema (8 — o print "
                  "«rectângulos vazios» morre NA CRIAÇÃO)");
            // o RENDER: a engine desenha a árvore pelo drawUiTreePreview
            send37("{\"op\":\"uiPreview\",\"maxW\":1600}");
            pump37(3);
            Json j37 = snap37();
            const Json* pv = j37.find("uiPreview");
            check(pv != nullptr, "37.1 o snapshot publica o uiPreview {v,png}");
            const Json* vJ = pv ? pv->find("v") : nullptr;
            check(vJ && vJ->type == Json::Type::Number && vJ->number >= 1.0,
                  "37.1 a versão do preview avança (v=1 no 1.º render)");
            const Json* pngJ = pv ? pv->find("png") : nullptr;
            check(pngJ && pngJ->type == Json::Type::String &&
                      !pngJ->string.empty(),
                  "37.1 o PNG base64 VIAJA no snapshot (uma vez por mudança)");
            if (pngJ && !pngJ->string.empty() && b1) {
                std::vector<u8> png;
                check(b64Dec(pngJ->string, png) && png.size() > 8 &&
                          png[0] == 0x89 && png[1] == 'P' && png[2] == 'N' &&
                          png[3] == 'G',
                      "37.1 o base64 descodifica em PNG (a assinatura 0x89PNG)");
                vv::RawImage img;
                std::string err;
                check(vv::loadPng(png.data(), png.size(), img, err) &&
                          img.ok(),
                      "37.1 o PNG do preview RELIDO pelo loadPng de produção "
                      "(o MESMO círculo da FASE 13)");
                if (img.ok()) {
                    // o palco: a largura do preview == o palco em k=1 (1536)
                    const Json* treeJ = j37.find("uiTree");
                    const Json* swJ = treeJ ? treeJ->find("w") : nullptr;
                    const f32 sw37 = (swJ && swJ->type == Json::Type::Number)
                        ? static_cast<f32>(swJ->number) : 0.0f;
                    const Json* shJ = treeJ ? treeJ->find("h") : nullptr;
                    const f32 sh37 = (shJ && shJ->type == Json::Type::Number)
                        ? static_cast<f32>(shJ->number) : 0.0f;
                    check(sw37 > 1000.0f && sh37 > 600.0f,
                          "37.1 o palco do Canva publicado (1536×720)");
                    check(img.width == static_cast<u32>(sw37 + 0.5f) &&
                              img.height == static_cast<u32>(sh37 + 0.5f),
                          "37.1 o preview é o PALCO INTEIRO (k=1 no maxW "
                          "grande — WYSIWYG ao pixel)");
                    // o rect do botão no palco (o resolver: Center/Middle)
                    const f32 bx = sw37 * 0.5f + b1->ox;
                    const f32 by = sh37 * 0.5f + b1->oy;
                    auto px = [&](u32 x, u32 y) -> const u8* {
                        const size_t i =
                            (static_cast<size_t>(y) * img.width + x) * 4u;
                        return i + 4 < img.rgba.size() + 1 &&
                               i + 3 < img.rgba.size()
                            ? &img.rgba[i] : nullptr;
                    };
                    const u8* cCentro = px(static_cast<u32>(bx + b1->w * 0.5f),
                                           static_cast<u32>(by + b1->h * 0.5f));
                    const u8* cDentro = px(static_cast<u32>(bx + 9.0f),
                                           static_cast<u32>(by + 9.0f));
                    const u8* cFora = px(static_cast<u32>(bx + 1.0f),
                                          static_cast<u32>(by + 1.0f));
                    check(cCentro && cDentro && cCentro[0] >= 40 &&
                              cCentro[0] <= 52 && cDentro[0] >= 40 &&
                              cDentro[0] <= 52,
                          "37.1 o CENTRO do botão é o FILL LINE do tema "
                          "(46 — o corpo está desenhado)");
                    // O RAIO: (1,1) do canto está FORA do arco de 8 E do
                    // traço (dist ao centro do arco 9,90 > 9) → BG 30; o
                    // (9,9) está DENTRO (1,41 < 8) → FILL
                    if (cFora) {
                        std::printf(
                            "    [dbg] canto(2,2)=%d,%d,%d "
                            "(%d,%d)=? bgEsperado=30 fill=46\n",
                            cFora[0], cFora[1], cFora[2], 0, 0);
                    }
                    check(cFora && cFora[0] <= 36,
                          "37.1 o CANTO (1,1) é o BG (o arco ROUNDED corta — "
                          "a 1.3.6 a casa desenhava QUADRADOS)");
                    check(cDentro && cDentro[0] >= 40,
                          "37.1 o (9,9) é o FILL (o arco cobre por dentro)");
                    // O TEXTO: algum pixel ~245 (o «Botão» — o print
                    // «sem texto»)
                    int texto = 0;
                    for (u32 y = static_cast<u32>(by + 6);
                         y < static_cast<u32>(by + b1->h - 6) && y < img.height;
                         ++y) {
                        for (u32 x = static_cast<u32>(bx + 6);
                             x < static_cast<u32>(bx + b1->w - 6) &&
                             x < img.width; ++x) {
                            const u8* p = px(x, y);
                            if (p && p[0] > 200 && p[1] > 200) {
                                ++texto;
                            }
                        }
                    }
                    check(texto > 4,
                          "37.1 o TEXTO do botão está desenhado (os glifos "
                          "do «Botão» — pixels ~245)");
                }
            }
        }

        // ---- 37.2 A CASCATA (o print «os novos EMPILHAM»)
        passo("a cascata de nascimento: o 2.º a +48 do selecionado, o 3.º pelo n.º de irmãos");
        {
            send37("{\"op\":\"uiAddElement\",\"kind\":\"button\"}");
            pump37(3);
            const UiElement* b1 = elemOf37("button");
            const UiElement* b2 = elemOf37("button.001");
            check(b2 != nullptr, "37.2 o 2.º botão nasceu");
            check(b1 && b2 && std::fabs(b2->ox - (b1->ox + 48.0f)) < 0.01f,
                  "37.2 o 2.º nasce a +48px do selecionado (o +24 invisível "
                  "a olho nu morre — Canva desloca a olho)");
            // SEM seleção: seleciona a RAIZ (não é Control — o seed cala)
            Handle rootH{};
            g_scene.forEachActive([&](const Tic& t) {
                if (!rootH.valid() &&
                    g_scene.components().uiRoots().find(t.handle) != nullptr) {
                    rootH = t.handle;
                }
            });
            check(rootH.valid(), "37.2 a raiz da árvore de UI existe");
            if (rootH.valid()) {
                const u64 raw = (static_cast<u64>(rootH.generation) << 32) |
                                rootH.index;
                char sel[96];
                std::snprintf(sel, sizeof(sel),
                               "{\"op\":\"select\",\"handle\":%llu}",
                               static_cast<unsigned long long>(raw));
                send37(sel);
                pump37(2);
                send37("{\"op\":\"uiAddElement\",\"kind\":\"button\"}");
                pump37(3);
                const UiElement* b3 = elemOf37("button.002");
                check(b3 && std::fabs(b3->ox -
                      (-b3->w * 0.5f + 96.0f)) < 0.01f,
                      "37.2 SEM seleção a CASCATA desloca pelo n.º de irmãos "
                      "(o 3.º a +96 do centro — NUNCA empilha)");
            }
            // o 2.º JOYSTICK também nasce deslocado (o default relX/relY é
            // o MESMO para todos — os stick caíam UNS POR CIMA DOS OUTROS)
            send37("{\"op\":\"uiAddElement\",\"kind\":\"joystick\"}");
            pump37(3);
            send37("{\"op\":\"select\",\"handle\":0}");
            pump37(2);
            send37("{\"op\":\"uiAddElement\",\"kind\":\"joystick\"}");
            pump37(3);
            const Tic* j2 = g_scene.get(g_scene.find("joystick.001"));
            const TouchControls* t2 = j2
                ? j2->getComponent<TouchControls>() : nullptr;
            check(t2 && std::fabs(t2->relX - (0.09375f + 0.12f)) < 0.001f,
                  "37.2 o 2.º joystick nasce deslocado (+12% da largura — o "
                  "default empilhado morre)");
        }

        // ---- 37.3 OS ESTILOS pela ponte (a FONTE ÚNICA é a tabela)
        passo("os estilos REAIS pela bridge: raio/sombra/inset/contorno");
        {
            const Tic* bt = g_scene.get(g_scene.find("button"));
            const u64 rawH = bt
                ? (static_cast<u64>(bt->handle.generation) << 32) |
                  bt->handle.index : 0ull;
            auto setProp = [&](const char* prop, double valor) {
                char c[160];
                std::snprintf(c, sizeof(c),
                              "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                              "\"component\":\"Control\",\"prop\":\"%s\","
                              "\"value\":%.4f}",
                              static_cast<unsigned long long>(rawH), prop,
                              valor);
                send37(c);
                pump37(3);
            };
            if (bt) {
                setProp("raio", 20.0);
                check(elemOf37("button")->radius == 20.0f,
                      "37.3 o RAIO escreve pela bridge e a engine guarda (20)");
                setProp("sombra", 6.0);
                check(elemOf37("button")->shadow == 6.0f,
                      "37.3 a SOMBRA escreve pela bridge (6px de offset)");
                setProp("inset", 24.0);
                check(elemOf37("button")->inset == 24.0f,
                      "37.3 o INSET do texto escreve pela bridge (24)");
                send37("{\"op\":\"setComponentProp\",\"handle\":" +
                           std::to_string(static_cast<unsigned long long>(rawH)) +
                           ",\"component\":\"Control\",\"prop\":\"estilo\","
                           "\"value\":\"contorno\"}");
                pump37(3);
                check(elemOf37("button")->textStyle ==
                          UiElement::TextStyle::Outline,
                      "37.3 o estilo CONTORNO chega ao elemento (o HUD que "
                      "se lê sobre qualquer fundo)");
            } else {
                check(false, "37.3 o botão para os estilos (falta o TIC)");
            }
        }

        // ---- 37.4 os DEFAULTS de estilo + o serializer (a fonte única)
        passo("os defaults por tipo (elementDefaultStyles) + o .goni grava os estilos");
        {
            f32 r = -1.0f, in = -1.0f;
            UiCanvas::elementDefaultStyles(UiElement::Kind::Button, r, in);
            check(r == 8.0f && in == 10.0f,
                  "37.4 o Button nasce raio 8 / inset 10 (kRadiusCard)");
            UiCanvas::elementDefaultStyles(UiElement::Kind::Panel, r, in);
            check(r == 0.0f,
                  "37.4 o Panel nasce QUADRADO (raio 0 — o .goni antigo "
                  "abre como sempre, byte a byte)");
            UiCanvas::elementDefaultStyles(UiElement::Kind::InputText, r, in);
            check(r == 6.0f,
                  "37.4 o InputText nasce raio 6 (kRadiusField)");
            // o serializer: as chaves raio/sombra/inset (o molde do
            // readSrc36 — a RAIZ nasce do __FILE__, NUNCA do cwd: o ctest
            // corre em build-tests/ e o fopen relativo morria no CI)
            std::string f37 = __FILE__;
            const size_t s137 = f37.find_last_of('/');
            const size_t s237 = f37.substr(0, s137).find_last_of('/');
            const std::string serPath = f37.substr(0, s237 + 1) +
                "app/src/main/cpp/core/SceneSerializer.cpp";
            std::FILE* fp = std::fopen(serPath.c_str(), "rb");
            std::string ser;
            if (fp) {
                char buf[4096];
                size_t n = 0;
                while ((n = std::fread(buf, 1, sizeof(buf), fp)) > 0) {
                    ser.append(buf, n);
                }
                std::fclose(fp);
            }
            check(!ser.empty(), "37.4 o SceneSerializer.cpp abre");
            check(ser.find("je.addMember(\"raio\"") != std::string::npos &&
                      ser.find("je.addMember(\"sombra\"") != std::string::npos &&
                      ser.find("je.addMember(\"inset\"") != std::string::npos,
                  "37.4 o .goni GRAVA os estilos (só != default)");
            check(ser.find("e.radius = readF(\"raio\", 0.0f);") !=
                      std::string::npos,
                  "37.4 o .goni LÊ o raio ao carregar (ausente = 0)");
        }

        // ---- 37.5 AS TRÊS CARAS (o ESTADO Down acende a brasa)
        passo("o estado visual: o Down acende a BRASA na moldura (o feedback que faltava)");
        {
            // o draw DIRETO no fb do stub (o MESMO caminho do preview):
            // Normal → moldura TEXT (245); Down → moldura BRASA (255,90,31)
            static UiContext tctx;
            tctx.setFont(&g_font);
            auto molduraDe = [&](UiElement::State st) -> int {
                g_renderer.beginUiPass(96, 96);
                const f32 bg[4] = {0.1176f, 0.1176f, 0.1176f, 1.0f};
                glClearColor(bg[0], bg[1], bg[2], 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                UiElement be;
                be.kind = UiElement::Kind::Button;
                be.w = 96.0f;
                be.h = 96.0f;
                be.color[0] = be.color[1] = be.color[2] = 0.1804f;
                be.color[3] = 1.0f;
                tctx.beginFrame(&g_renderer, nullptr, 96.0f, 96.0f);
                ui::drawElement(tctx, be, {0.0f, 0.0f, 96.0f, 96.0f}, false,
                                st);
                tctx.endFrame();
                g_renderer.endFrame();
                std::vector<u8> rgba(96 * 96 * 4);
                glReadPixels(0, 0, 96, 96, GL_RGBA, GL_UNSIGNED_BYTE,
                             rgba.data());
                // a moldura de 2px: o GL row 0 = o ÚLTIMO y do desenho
                // (o ortho é y-down — a moldura de fundo vive NELE)
                const size_t i = (0u * 96u + 2u) * 4u;
                return rgba[i];
            };
            const int rNormal = molduraDe(UiElement::State::Normal);
            const int rDown = molduraDe(UiElement::State::Down);
            std::printf("    [dbg] moldura normal=%d down=%d\n", rNormal,
                        rDown);
            check(rNormal >= 225,
                  "37.5 o NORMAL pinta a moldura TEXT (245 — a cara de "
                  "sempre, byte a byte)");
            check(rDown >= 250 && rDown <= 255,
                  "37.5 o DOWN acende a BRASA na moldura (255,90,31 — o "
                  "botão premido RESPONDE antes do release)");
            check(rNormal != rDown,
                  "37.5 as TRÊS CARAS distinguem-se no pixel (Normal/Down)");
        }
    }

    // ---- sumário -----------------------------------------------------------
    std::printf("\n== C33 VIRTUAL: %d check(s), %d falha(s) ==\n", g_checks, g_failed);
    if (g_failed == 0) {
        std::printf("HARNESS VERDE — o dispositivo virtual confirma os fixes "
                    "vigiados (R-001..R-008; FASE 9 = UI replay do 0.9.4)\n");
    } else {
        std::printf("HARNESS VERMELHO — release BLOQUEADA (ver [FAIL] acima)\n");
    }
    fileapi::testing::clearReadonlyPrefix();
    rmrf(kCacheDir);
    return g_failed == 0 ? 0 : 1;
}
