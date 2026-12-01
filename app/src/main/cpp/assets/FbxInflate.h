#pragma once
// assets/FbxInflate.h — o decoder zlib/DEFLATE (RFC 1950/1951) do FBX.
//
// ANIM-IMPORT F2: os ARRAYS do FBX binário (vertices/normais/índices/pesos/
// tempos de animação) chegam com Encoding=1 = um STREAM zlib por array. O
// engine não liga dependências de fora (a casa decodifica o PRÓPRIO PNG) —
// este inflate é PURO C++17 (sem zlib externa), com os TRÊS tipos de bloco
// (armazenado/huffman fixo/huffman dinâmico), as tabelas de comprimento e
// distância do RFC 1951 §3.2.5/3.2.6 e o wrapper RFC 1950 (2 bytes de
// cabeçalho + dados + adler-32 — VERIFICADO; o adler errado é ficheiro
// podre, não silêncio).
//
// Contrato:
//   fbxZlibDecompress(src, len, out) — o stream COMPLETO RFC 1950
//   fbxInflateRaw(src, len, out)     — só os blocos DEFLATE (RFC 1951)
// Malformado → false com `why` preenchido (a mensagem diz o byte e a causa;
// NUNCA um crash — o import avisa e o array entra vazio com o log honesto).
//
// Limites declarados (a mesma lei do resto do pipeline):
//   - o orçamento de saída é do CHAMADOR (o teto de bytes do AssetConverter);
//     aqui só se recusa o STREAM que ultrapassa `kFbxInflateMaxOut` (256 MB
//     — o zipper-bomba morre com nome e número, não com um bad_alloc).
// GL-free/puro — aferrado no CI (tests/test_fbx_import.cpp, pins
// fbx_inflate_*).
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vv {

constexpr std::uint64_t kFbxInflateMaxOut = 256ull * 1024 * 1024;

// RFC 1950 (o stream zlib): 2 bytes CMF/FLG + blocos DEFLATE + adler-32.
// Verifica: CM=8 (o único deflatado), FCHECK dos bytes, DICTID fora (não
// há dicionário no FBX), e o ADLER-32 do fim (big-endian) contra o que o
// decode produziu — um adler discordante é STREAM PODRE (false com why).
bool fbxZlibDecompress(const std::uint8_t* src, size_t len,
                       std::vector<std::uint8_t>& out, std::string& why);

// RFC 1951 puro (os blocos). `why` diz o bit/código da causa se malformado.
bool fbxInflateRaw(const std::uint8_t* src, size_t len,
                   std::vector<std::uint8_t>& out, std::string& why);

// o adler-32 do RFC 1950 (o checksum do fim do stream zlib; exposto p/ os
// pins do CI aferirem contra valores conhecidos)
std::uint32_t fbxAdler32(const std::uint8_t* data, size_t len);

}  // namespace vv
