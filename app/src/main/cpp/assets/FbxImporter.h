#pragma once
// assets/FbxImporter.h — o leitor de FBX 7.x (binário E ASCII) da ANIM-IMPORT F2.
//
// O SUBCONJUNTO REAL e documentado (docs/FBX_formato.md é a fonte de
// verdade dos limites):
//   · BINÁRIO 7.1..7.4 (registos de 32 bits) e 7.5+ (registos de 64 bits);
//     6.x e maiores que 7.7 são RECUSADOS com a mensagem honesta.
//   · ASCII 7.x (o «FBX ASC» — o exporter de texto).
//   · GEOMETRIA: Vertices/PolygonVertexIndex (triangulação em leque dos
//     polígonos >3), Normals/UV nos modos Direct|ByPolygonVertex|ByVertice
//     (os outros mapeamentos avisam e caem na normal por defeito).
//   · MATERIAIS: o PRIMEIRO Material ligado à geometria, POR NOME, com a
//     cor diffuse; texturas e ligações extra AVISAM (não entram em F2).
//   · PELE: Models «LimbNode» (a cadeia OO) + Cluster (Indexes/Weights/
//     Transform = o inverse bind do glTF); >4 influências por vértice são
//     descartadas do excesso com o aviso e os pesos renormalizados.
//   · CLIPS: AnimationStack (1 clip por stack, a PRIMEIRA camada) com
//     T/R/S por joint em keys lineares (ktime 1s = 46186158000).
//   · O RESTO (câmaras, luzes, blendshapes, NURBS, cache de geometria,
//     médias embutidas, camadas extra de anima) CONTA-SE e AVISA — nunca
//     silêncio (o §3 da auditoria F0: o mesmo direito de avisar do glTF).
//
// A SAÍDA é um GltfModel (a MESMA forma do glTF): o downstream de sempre
// (merge em mundo → writeGMesh → gltfAttachSkin/gltfAttachClips → .gm)
// consome-o SEM saber que a fonte era FBX.
//
// GL-free/puro — aferrado no CI (tests/test_fbx_import.cpp).
#include <cstdint>
#include <string>
#include <vector>

#include "assets/GltfImporter.h"   // GltfModel & o downstream de sempre

namespace vv {

namespace fbx {

// ---- o orçamento do parse (a mesma lei dos outros importadores) ---------
constexpr std::uint32_t kMaxNodes = 200000;
constexpr std::uint64_t kMaxArrayBytes = 512ull * 1024 * 1024;
constexpr std::uint32_t kMaxJoints = 128;      // o cap do UBO de sempre

// as contas do que foi IGNORADO (as causas logam uma linha cada; o toast
// recebe o total — o mesmo Stats::formatWarn do glTF)
struct Ignored {
    std::uint32_t cameras = 0;
    std::uint32_t lights = 0;
    std::uint32_t blendShapes = 0;
    std::uint32_t materialsExtra = 0;   // materiais ligados além do 1.º
    std::uint32_t textures = 0;
    std::uint32_t animLayersExtra = 0;
    std::uint32_t clustersNoJoint = 0;
    std::uint32_t weightsExtra = 0;      // influências descartadas >4
    std::uint32_t mappingSkip = 0;       // normais/UV com mapeamento fora
    std::uint32_t total() const {
        return cameras + lights + blendShapes + materialsExtra + textures +
               animLayersExtra + clustersNoJoint + weightsExtra +
               mappingSkip;
    }
};

// o resultado do parse: o modelo no formato glTF + o que foi ignorado +
// a versão do ficheiro (a honestidade do relatório)
struct ParseOut {
    GltfModel model;
    Ignored ignored;
    std::uint32_t version = 0;    // 7100..7700
    bool ascii = false;
};

// ---- a API pública ---------------------------------------------------------
// o BINÁRIO (o magic «Kaydara FBX Binary»): parse completo → ParseOut.
// `data` é o ficheiro INTEIRO em memória (o caller leu com o orçamento).
bool parseFbxBinary(const std::uint8_t* data, size_t len, ParseOut& out,
                    std::string& err);

// o ASCII (o «FBX ASC»): o MESMO contrato.
bool parseFbxAscii(const char* data, size_t len, ParseOut& out,
                   std::string& err);

// o despacho pela magic (binário «Kaydara...» / ASCII «;»+«FBX»): escolhe
// o parser certo ou devolve false com o err honesto (não é FBX).
bool parseFbxAny(const std::uint8_t* data, size_t len, ParseOut& out,
                 std::string& err);

}  // namespace fbx
}  // namespace vv
