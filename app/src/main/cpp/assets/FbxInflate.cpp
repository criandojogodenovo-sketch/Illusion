// assets/FbxInflate.cpp — o decoder zlib/DEFLATE do FBX (RFC 1950/1951).
//
// ANIM-IMPORT F2: o array do FBX binário (Encoding=1) é um stream zlib; o
// decode é PURO (zero dependências) — o mesmo espírito do loadPng da casa.
// A implementação segue o RFC 1951 ao pé da letra:
//   §3.2.3  blocos armazenados (BTYPE=00)
//   §3.2.5  huffman fixo (BTYPE=01) — os códigos 7/5 bits e o 0..17 do 4
//   §3.2.6  huffman dinâmico (BTYPE=10) — HLIT/HDIST/HCLEN + a tabela de
//           código dos comprimentos com os códigos 16/17/18 de repetição
//   §3.2.2  os símbolos de comprimento 257..285/distância 0..29 com as
//           tabelas base+extra bits do RFC
// O leitor de bits é LSB-first (o DEFLATE empilha ao contrário); os
// códigos huffman leem-se também LSB-first com a árvore canónica.
#include "assets/FbxInflate.h"

#include <cstring>

namespace vv {

namespace {

// ---- o leitor de bits LSB-first (o DEFLATE empilha do bit pequeno) -------
struct BitReader {
    const std::uint8_t* p;
    size_t len;
    size_t pos = 0;     // bytes consumidos
    std::uint32_t buf = 0;   // os bits à espera (LSB = o próximo a sair)
    int nbits = 0;      // quantos bits válidos há no buf

    BitReader(const std::uint8_t* data, size_t length) : p(data), len(length) {}

    bool eof() const { return pos >= len && nbits <= 0; }

    // pega 1 bit; false quando o stream acabou (o chamador trata: um
    // bloco TRUNCADO é malformado, o huffman nunca «inventa» zeros)
    bool bit(std::uint32_t& out) {
        if (nbits == 0) {
            if (pos >= len) {
                return false;
            }
            buf = p[pos++];
            nbits = 8;
        }
        out = buf & 1u;
        buf >>= 1;
        --nbits;
        return true;
    }

    // pega N bits (N<=24) LSB-first — o inteiro com o primeiro bit no
    // peso pequeno (o RFC chama-lhe «preamble»/little-endian de bits)
    bool bits(std::uint32_t n, std::uint32_t& out) {
        out = 0;
        for (std::uint32_t i = 0; i < n; ++i) {
            std::uint32_t b = 0;
            if (!bit(b)) {
                return false;
            }
            out |= b << i;
        }
        return true;
    }

    // alinha ao byte (o armazenado pede-o) — descarta os bits parciais
    void align() {
        buf = 0;
        nbits = 0;
    }

    // lê bytes crus (usado pelo bloco armazenado; exige alinhamento)
    bool bytes(std::uint8_t* dst, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            if (nbits > 0) {   // ainda há bits parciais: consome-os primeiro
                std::uint32_t b = 0;
                if (!bit(b)) {
                    return false;
                }
                dst[i] = static_cast<std::uint8_t>(b);
                continue;   // (não acontece com align() chamado antes)
            }
            if (pos >= len) {
                return false;
            }
            dst[i] = p[pos++];
        }
        return true;
    }
};

// ---- a árvore de huffman canónica (RFC 1951 §3.2.2) ----------------------
// A construção das tabelas base/extra de comprimento/distância segue o RFC
// ao pé da letra; a árvore lê os códigos bit a bit LSB-first.
struct HuffTree {
    // counts[k] = quantos códigos de comprimento k; symbols[i] = o símbolo
    // em ordem canónica. O decode percorre bit a bit (o caminho lento e
    // legível — o propósito aqui é CORRETUDE auditável, não a velocidade:
    // o array do FBX do device é de dezenas de MB e o inflate inteiro é
    // ONE-SHOT fora do caminho quente do frame)
    std::uint16_t counts[16] = {0};      // índice 1..15
    std::vector<std::uint16_t> symbols;

    // constrói das contagens de comprimento de código (o «code lengths
    // array» do RFC); maxSymbols == 0 na entrada = árvore vazia legal
    // (o bloco sem distâncias: os códigos de distância não existem)
    // A tabela de offsets é a SOMA CUMULATIVA das contagens (o puff): as
    // posições na tabela de símbolos por comprimento — NÃO o espaço de
    // códigos (a variante <<1 escreveria fora do array com o fixo do RFC)
    void build(const std::uint8_t* lengths, size_t n) {
        std::memset(counts, 0, sizeof(counts));
        for (size_t i = 0; i < n; ++i) {
            ++counts[lengths[i]];
        }
        counts[0] = 0;   // comprimento 0 = símbolo ausente
        std::uint16_t offs[17] = {0};
        for (int l = 1; l <= 15; ++l) {
            offs[l + 1] = static_cast<std::uint16_t>(
                offs[l] + counts[l]);
        }
        symbols.assign(n, 0);
        for (size_t i = 0; i < n; ++i) {
            if (lengths[i] == 0) {
                continue;
            }
            symbols[offs[lengths[i]]++] = static_cast<std::uint16_t>(i);
        }
    }

    bool decode(BitReader& br, std::uint16_t& out) const {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int l = 1; l <= 15; ++l) {
            std::uint32_t b = 0;
            if (!br.bit(b)) {
                return false;
            }
            code |= static_cast<int>(b);
            const int count = counts[l];
            if (code - first < count) {   // está dentro da faixa deste l
                out = symbols[index + (code - first)];
                return true;
            }
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        return false;   // código maior que 15 bits = malformado
    }
};

// as tabelas base/extra do RFC 1951 §3.2.3 (comprimento) e §3.2.4/3.2.5
// (distância) — os valores EXATOS do RFC, sem decimal ajustado
constexpr std::uint16_t kLenBase[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51,
    59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::uint8_t kLenExtra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4,
    4, 5, 5, 5, 5, 0};
constexpr std::uint16_t kDistBase[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
    513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385,
    24577};
constexpr std::uint8_t kDistExtra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10,
    10, 11, 11, 12, 12, 13, 13};

// o huffman FIXO (§3.2.5): litorais 256..279 = 7 bits (0000000..0010111),
// 280..287 = 8 (11000000..11000111); comprimentos 0..143 = 8 bits,
// 144..255 = 9, 0 e 17 = 7. Constroi-se uma vez.
void buildFixedTrees(HuffTree& lit, HuffTree& dist) {
    std::uint8_t lengths[288];
    size_t i = 0;
    for (; i < 144; ++i) lengths[i] = 8;
    for (; i < 256; ++i) lengths[i] = 9;
    for (; i < 280; ++i) lengths[i] = 7;
    for (; i < 288; ++i) lengths[i] = 8;
    lit.build(lengths, 288);
    std::uint8_t dlengths[30];
    for (i = 0; i < 30; ++i) dlengths[i] = 5;
    dist.build(dlengths, 30);
}

// a ordem do HCLEN (§3.2.6) — a permutação EXATA do RFC
constexpr std::uint8_t kCodeLenOrder[19] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

// o bloco dinâmico lê as SUAS árvores; devolve false com why preenchido
bool readDynamicTrees(BitReader& br, HuffTree& lit, HuffTree& dist,
                     std::string& why) {
    std::uint32_t hlit = 0, hdist = 0, hclen = 0;
    if (!br.bits(5, hlit) || !br.bits(5, hdist) || !br.bits(4, hclen)) {
        why = "cabecalho do bloco dinamico truncado (HLIT/HDIST/HCLEN)";
        return false;
    }
    hlit += 257;   // 257..286
    hdist += 1;    // 1..30
    hclen += 4;    // 4..19
    if (hlit > 286 || hdist > 30) {
        why = "HLIT/HDIST fora da lei do RFC 1951 ("
              + std::to_string(hlit) + "/" + std::to_string(hdist) + ")";
        return false;
    }
    // a tabela de comprimentos de CÓDIGO em si (19 símbolos, ordem HCLEN)
    std::uint8_t cl[19] = {0};
    for (std::uint32_t i = 0; i < hclen; ++i) {
        std::uint32_t v = 0;
        if (!br.bits(3, v)) {
            why = "HCLEN truncado";
            return false;
        }
        cl[kCodeLenOrder[i]] = static_cast<std::uint8_t>(v);
    }
    HuffTree clTree;
    clTree.build(cl, 19);
    // os comprimentos das DUAS árvores juntos (HLIT + HDIST símbolos) com
    // os códigos 16/17/18 de repetição (§3.2.7)
    std::uint8_t lengths[286 + 30];
    size_t nl = 0;
    const size_t total = static_cast<size_t>(hlit) + hdist;
    while (nl < total) {
        std::uint16_t sym = 0;
        if (!clTree.decode(br, sym)) {
            why = "arvore de comprimentos malformada (codigo huffman sem "
                  "raiz) no simbolo " + std::to_string(nl);
            return false;
        }
        if (sym < 16) {
            lengths[nl++] = static_cast<std::uint8_t>(sym);
            continue;
        }
        std::uint32_t rep = 0, val = 0;
        if (sym == 16) {
            if (nl == 0) {
                why = "codigo 16 (repete o anterior) sem anterior";
                return false;
            }
            if (!br.bits(2, rep)) {
                why = "codigo 16 truncado";
                return false;
            }
            const std::uint8_t prev = lengths[nl - 1];
            for (std::uint32_t i = 0; i < rep + 3 && nl < total; ++i) {
                lengths[nl++] = prev;
            }
        } else if (sym == 17) {
            if (!br.bits(3, rep)) {
                why = "codigo 17 truncado";
                return false;
            }
            val = 0;
            for (std::uint32_t i = 0; i < rep + 3 && nl < total; ++i) {
                lengths[nl++] = static_cast<std::uint8_t>(val);
            }
        } else {   // 18
            if (!br.bits(7, rep)) {
                why = "codigo 18 truncado";
                return false;
            }
            for (std::uint32_t i = 0; i < rep + 11 && nl < total; ++i) {
                lengths[nl++] = 0;
            }
        }
    }
    lit.build(lengths, hlit);
    dist.build(lengths + hlit, hdist);
    return true;
}

// ---- o inflate cru (RFC 1951) ---------------------------------------------
bool inflateBlocks(BitReader& br, std::vector<std::uint8_t>& out,
                   std::string& why) {
    bool finalBlock = false;
    while (!finalBlock) {
        std::uint32_t bfinal = 0, btype = 0;
        if (!br.bit(bfinal)) {
            why = "o stream acabou antes do fim do bloco (truncado)";
            return false;
        }
        if (!br.bits(2, btype)) {
            why = "BTYPE truncado";
            return false;
        }
        finalBlock = bfinal != 0;
        if (btype == 0) {
            // ---- armazenado (§3.2.3): alinha, LEN/NLEN complementados ----
            br.align();
            std::uint8_t ln[4];
            if (!br.bytes(ln, 4)) {
                why = "cabecalho LEN/NLEN do bloco armazenado truncado";
                return false;
            }
            const std::uint32_t len =
                static_cast<std::uint32_t>(ln[0]) |
                (static_cast<std::uint32_t>(ln[1]) << 8);
            const std::uint32_t nlen =
                static_cast<std::uint32_t>(ln[2]) |
                (static_cast<std::uint32_t>(ln[3]) << 8);
            if ((len ^ 0xFFFFu) != nlen) {
                why = "NLEN != ~LEN no bloco armazenado (podre)";
                return false;
            }
            if (len > 0) {
                const size_t base = out.size();
                out.resize(base + len);
                if (!br.bytes(out.data() + base, len)) {
                    why = "dados do bloco armazenado truncados";
                    return false;
                }
            }
            continue;
        }
        HuffTree lit, dist;
        if (btype == 1) {
            buildFixedTrees(lit, dist);
        } else if (btype == 2) {
            if (!readDynamicTrees(br, lit, dist, why)) {
                return false;
            }
        } else {
            why = "BTYPE=11 e reservado/ilegal no RFC 1951";
            return false;
        }
        // ---- os símbolos: litoral OU comprimento+distância ---------------
        for (;;) {
            std::uint16_t sym = 0;
            if (!lit.decode(br, sym)) {
                why = "codigo literal malformado (arvore sem raiz)";
                return false;
            }
            if (sym < 256) {
                out.push_back(static_cast<std::uint8_t>(sym));
            } else if (sym == 256) {
                break;   // fim do bloco
            } else {
                sym -= 257;
                if (sym >= 29) {
                    why = "simbolo de comprimento fora da lei (286/287)";
                    return false;
                }
                std::uint32_t extra = 0;
                if (kLenExtra[sym] > 0 &&
                    !br.bits(kLenExtra[sym], extra)) {
                    why = "bits extra do comprimento truncados";
                    return false;
                }
                const std::uint32_t length = kLenBase[sym] + extra;
                std::uint16_t dsym = 0;
                if (!dist.decode(br, dsym)) {
                    why = "codigo de distancia malformado";
                    return false;
                }
                if (dsym >= 30) {
                    why = "simbolo de distancia fora da lei (30)";
                    return false;
                }
                // o extra da DISTANcia recomeca em ZERO — o valor do
                // comprimento NAO vaza (o bug do DIST 7 onde era 3: o 4
                // do comprimento entrava na distancia sem bits extra)
                std::uint32_t dextra = 0;
                if (kDistExtra[dsym] > 0 &&
                    !br.bits(kDistExtra[dsym], dextra)) {
                    why = "bits extra da distancia truncados";
                    return false;
                }
                const std::uint32_t distance = kDistBase[dsym] + dextra;
                if (distance > out.size()) {
                    why = "distancia " + std::to_string(distance) +
                          " maior que a saida acumulada (referencia antes "
                          "do inicio)";
                    return false;
                }
                const size_t from = out.size() - distance;
                for (std::uint32_t i = 0; i < length; ++i) {
                    out.push_back(out[from + i]);
                }
            }
            if (out.size() > kFbxInflateMaxOut) {
                why = "a saida do inflate passou o teto de 256 MB "
                      "(zipper-bomba?)";
                return false;
            }
        }
    }
    return true;
}

}  // namespace

std::uint32_t fbxAdler32(const std::uint8_t* data, size_t len) {
    std::uint32_t a = 1, b = 0;
    for (size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

bool fbxInflateRaw(const std::uint8_t* src, size_t len,
                   std::vector<std::uint8_t>& out, std::string& why) {
    if (src == nullptr && len > 0) {
        why = "fonte nula";
        return false;
    }
    BitReader br(src, len);
    return inflateBlocks(br, out, why);
}

bool fbxZlibDecompress(const std::uint8_t* src, size_t len,
                       std::vector<std::uint8_t>& out, std::string& why) {
    out.clear();
    if (len < 6) {   // 2 cabecalho + 4 adler do fim (um stream VAZIO tem
                     // os 6: 78 01 03 00 + adler(1) = 6 bytes — o RFC 1950
                     // §2.2 tem o stream vazio exato)
        why = "stream zlib curto demais (" + std::to_string(len) + " bytes)";
        return false;
    }
    const std::uint8_t cmf = src[0], flg = src[1];
    if ((cmf & 0x0Fu) != 8u) {
        why = "CM != 8 (o zlib so conhece o deflate)";
        return false;
    }
    if (((cmf << 8) | flg) % 31u != 0u) {
        why = "FCHECK dos 2 bytes de cabecalho discorda (podre)";
        return false;
    }
    if ((flg & 0x20u) != 0u) {   // FDICT
        why = "FDICT a 1 — dicionario pre-definido (o FBX nunca usa)";
        return false;
    }
    if (!fbxInflateRaw(src + 2, len - 2 - 4, out, why)) {
        return false;
    }
    // o adler-32 do fim (big-endian, os ULTIMOS 4 bytes)
    const std::uint32_t want =
        (static_cast<std::uint32_t>(src[len - 4]) << 24) |
        (static_cast<std::uint32_t>(src[len - 3]) << 16) |
        (static_cast<std::uint32_t>(src[len - 2]) << 8) |
        static_cast<std::uint32_t>(src[len - 1]);
    const std::uint32_t got = fbxAdler32(out.data(), out.size());
    if (want != got) {
        why = "adler-32 do fim discorda (esperado " +
              std::to_string(want) + ", decodificado " +
              std::to_string(got) + ") — stream podre";
        return false;
    }
    return true;
}

}  // namespace vv
