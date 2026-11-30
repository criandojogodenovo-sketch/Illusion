// tests/test_fbx_import.cpp — ANIM-IMPORT F2: o FBX 7.x (binário E ASCII).
//
// Os pins (o subconjunto REAL do docs/FBX_formato.md — cada um afirma o
// que foi MEDIDO):
//   · fbx_inflate_*: o decoder zlib/DEFLATE PURO contra streams REAIS
//     (huffman dinâmico e fixo gerados pelo zlib de referência, embebidos
//     como bytes) + as recusas honestas (adler podre, CM errado, FDICT,
//     stream truncado) — a fundação dos arrays comprimidos do FBX.
//   · fbx_bin_triangulo_pele_e_clip: o BINÁRIO 7.4 (registos u32) inteiro
//     — a malha triangulada, o material por nome com a diffuse, o TRS do
//     Model (euler GRAUS→quat), a pele (cluster com Indexes/Weights/
//     Transform) e o clip (ktime 46186158000/s → segundos exatos).
//   · fbx_bin_array_zlib: o MESMO conteúdo com o Vertices comprimido
//     (Encoding=1 — o caminho do inflate dentro do registo binário).
//   · fbx_ascii_o_mesmo: o «FBX ASC» — a gramática textual parseia para
//     o MESMO modelo.
//   · fbx_rejeita_versao_6x: o 6.x binário recusa com a mensagem honesta.
//   · fbx_avisos_honestos: câmaras/luzes/vídeos/blendshapes contam-se no
//     parse (nunca silêncio — o §3 da auditoria F0).
//   · fbx_convert_gera_gmesh_e_gm: o importFile('.fbx') end-to-end — o
//     .gmesh fundido em MUNDO com o material por nome e o .gm com
//     esqueleto+clips (o MESMO downstream do glTF).
//
// GL-free/puro — corre no CI Linux.
#include "TestFramework.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

#include "assets/AssetConverter.h"
#include "assets/FbxImporter.h"
#include "assets/FbxInflate.h"
#include "assets/GOwnFormats.h"
#include "core/FsStorage.h"
#include "platform/EngineLog.h"

using namespace vv;
using test::nearEqF;
using test::vecNearF;

namespace {

// ---------------------------------------------------------------------------
// o mini-escritor de FBX binário (a fonte dos fixtures — o MESMO formato
// que o parser lê; os registos são u32 como o 7.1-7.4 de sempre)
// ---------------------------------------------------------------------------
struct FbxW {
    std::vector<u8> b;
    void w8(u8 v) { b.push_back(v); }
    void wU32(u32 v) {
        for (int i = 0; i < 4; ++i) b.push_back((v >> (i * 8)) & 0xFF);
    }
    void wI64(i64 v) {
        const u64 u = static_cast<u64>(v);
        for (int i = 0; i < 8; ++i) b.push_back((u >> (i * 8)) & 0xFF);
    }
    void wD(double v) {
        u64 u;
        std::memcpy(&u, &v, 8);
        for (int i = 0; i < 8; ++i) b.push_back((u >> (i * 8)) & 0xFF);
    }
    void wStr(const char* s) {
        const u32 n = static_cast<u32>(std::strlen(s));
        wU32(n);
        for (u32 i = 0; i < n; ++i) b.push_back(static_cast<u8>(s[i]));
    }
};

struct FN {   // o nó do fixture: nome + props + filhos
    struct P {
        char t = 'I';     // I L D S d i l Z
        double d = 0.0;
        i64 i = 0;
        std::string s;
        std::vector<double> arr;
        std::vector<i64> iarr;
    };
    std::string name;
    std::vector<P> props;
    std::vector<FN> kids;
};

// um stream zlib com blocos DEFLATE armazenados (RFC1950+1951) — para a
// fixture do array comprimido (exercita o inflate INTEIRO dentro do registo)
std::vector<u8> zlibStored(const std::vector<u8>& raw) {
    std::vector<u8> z;
    z.push_back(0x78);
    z.push_back(0x01);
    size_t off = 0;
    for (;;) {
        const size_t chunk = raw.size() - off < 0xFFFF ? raw.size() - off
                                                       : 0xFFFF;
        const bool last = (off + chunk) >= raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(static_cast<u8>(chunk & 0xFF));
        z.push_back(static_cast<u8>((chunk >> 8) & 0xFF));
        const u16 nlen = static_cast<u16>(~static_cast<u16>(chunk));
        z.push_back(static_cast<u8>(nlen & 0xFF));
        z.push_back(static_cast<u8>((nlen >> 8) & 0xFF));
        for (size_t i = 0; i < chunk; ++i) z.push_back(raw[off + i]);
        off += chunk;
        if (last) break;
    }
    u32 a = 1, b = 0;
    for (const u8 c : raw) {
        a = (a + c) % 65521u;
        b = (b + a) % 65521u;
    }
    z.push_back(static_cast<u8>(b >> 8));
    z.push_back(static_cast<u8>(b & 0xFF));
    z.push_back(static_cast<u8>(a >> 8));
    z.push_back(static_cast<u8>(a & 0xFF));
    return z;
}

size_t emitNode(FbxW& w, const FN& n) {
    const size_t base = w.b.size();
    w.wU32(0);   // EndOffset placeholder
    w.wU32(static_cast<u32>(n.props.size()));
    w.wU32(0);   // PropertyListLen placeholder
    w.w8(static_cast<u8>(n.name.size()));
    for (const char c : n.name) w.b.push_back(static_cast<u8>(c));
    const size_t propsStart = w.b.size();
    for (const FN::P& p : n.props) {
        switch (p.t) {
            case 'I': w.w8('I'); w.wU32(static_cast<u32>(p.i)); break;
            case 'L': w.w8('L'); w.wI64(p.i); break;
            case 'D': w.w8('D'); w.wD(p.d); break;
            case 'S': w.w8('S'); w.wStr(p.s.c_str()); break;
            case 'd':   // array f64 cru
            case 'Z': {  // array f64 COMPRIMIDO (encoding 1)
                w.w8('d');
                std::vector<u8> raw(p.arr.size() * 8);
                for (size_t i = 0; i < p.arr.size(); ++i) {
                    u64 u;
                    std::memcpy(&u, &p.arr[i], 8);
                    for (int k = 0; k < 8; ++k) {
                        raw[i * 8 + k] = static_cast<u8>(u >> (k * 8));
                    }
                }
                if (p.t == 'd') {
                    w.wU32(static_cast<u32>(p.arr.size()));
                    w.wU32(0);
                    w.wU32(static_cast<u32>(raw.size()));
                    for (const u8 c : raw) w.b.push_back(c);
                } else {
                    const std::vector<u8> z = zlibStored(raw);
                    w.wU32(static_cast<u32>(p.arr.size()));
                    w.wU32(1);
                    w.wU32(static_cast<u32>(z.size()));
                    for (const u8 c : z) w.b.push_back(c);
                }
                break;
            }
            case 'i': {  // array i32 cru
                w.w8('i');
                w.wU32(static_cast<u32>(p.iarr.size()));
                w.wU32(0);
                w.wU32(static_cast<u32>(p.iarr.size() * 4));
                for (const i64 v : p.iarr) {
                    w.wU32(static_cast<u32>(v));
                }
                break;
            }
            case 'l': {  // array i64 cru (os KeyTime do clip)
                w.w8('l');
                w.wU32(static_cast<u32>(p.iarr.size()));
                w.wU32(0);
                w.wU32(static_cast<u32>(p.iarr.size() * 8));
                for (const i64 v : p.iarr) w.wI64(v);
                break;
            }
            default:
                break;
        }
    }
    const size_t propsEnd = w.b.size();
    const u32 pl = static_cast<u32>(propsEnd - propsStart);
    std::memcpy(&w.b[base + 8], &pl, 4);
    bool anyKid = false;
    for (const FN& k : n.kids) {
        emitNode(w, k);
        anyKid = true;
    }
    if (anyKid) {
        for (int i = 0; i < 13; ++i) w.b.push_back(0);   // o NULL record
    }
    const u32 eo = static_cast<u32>(w.b.size());
    std::memcpy(&w.b[base], &eo, 4);
    return base;
}

FN mkP70(const char* key, double x, double y, double z) {
    FN p;
    p.name = "P";
    p.props = {
        {'S', 0, 0, "nome"}, {'S', 0, 0, key}, {'S', 0, 0, "A+"},
        {'S', 0, 0, "A"},    {'D', x, 0, ""},  {'D', y, 0, ""},
        {'D', z, 0, ""},
    };
    p.props[0].s = "x";
    p.props[0].s = key;
    p.props[1].s = key;
    // o NOME de exibição e o KEY: usa o key nos dois (o parser lê o 2.º)
    return p;
}

// o ficheiro COMPLETO: um triângulo com pele (1 osso) + 1 clip + material
// (o «verticesZlib» escreve o Vertices comprimido — o pin do array zlib)
std::vector<u8> makeFbx(bool verticesZlib, std::uint32_t version = 7400,
                        bool comAnim = true) {
    FbxW w;
    for (const char* m = "Kaydara FBX Binary  "; *m; ++m) {
        w.b.push_back(static_cast<u8>(*m));
    }
    w.b.push_back(0x1A);
    w.b.push_back(0x00);
    w.wU32(version);
    // ---- Objects ----------------------------------------------------------
    FN objects;
    objects.name = "Objects";
    FN geo;
    geo.name = "Geometry";
    geo.props = {{'L', 0, 100, ""}, {'S', 0, 0, "Geometry::tri"},
                 {'S', 0, 0, "Mesh"}};
    {
        FN v;
        v.name = "Vertices";
        v.props.push_back({'Z', 0, 0, "", {}, {}});
        if (!verticesZlib) v.props[0].t = 'd';
        v.props[0].arr = {0, 0, 0, 1, 0, 0, 0, 1, 0};
        geo.kids.push_back(v);
        FN p;
        p.name = "PolygonVertexIndex";
        p.props.push_back({'i', 0, 0, "", {}, {}});
        p.props[0].iarr = {0, 1, -3};   // o ~2 fecha o polígono
        geo.kids.push_back(p);
        FN ver;
        ver.name = "GeometryVersion";
        ver.props = {{'I', 0, 124, ""}};
        geo.kids.push_back(ver);
    }
    FN rootModel;
    rootModel.name = "Model";
    rootModel.props = {{'L', 0, 200, ""}, {'S', 0, 0, "Model::root"},
                       {'S', 0, 0, "Mesh"}};
    FN bone;
    bone.name = "Model";
    bone.props = {{'L', 0, 300, ""}, {'S', 0, 0, "Model::osso"},
                  {'S', 0, 0, "LimbNode"}};
    {
        FN p70;
        p70.name = "Properties70";
        p70.kids.push_back(mkP70("Lcl Translation", 0, 0, 0));
        p70.kids.push_back(mkP70("Lcl Rotation", 0, 90, 0));   // GRAUS
        p70.kids.push_back(mkP70("Lcl Scaling", 1, 1, 1));
        bone.kids.push_back(p70);
    }
    FN skin;
    skin.name = "Deformer";
    skin.props = {{'L', 0, 400, ""}, {'S', 0, 0, "Deformer::pele"},
                  {'S', 0, 0, "Skin"}};
    FN cluster;
    cluster.name = "Deformer";
    cluster.props = {{'L', 0, 500, ""}, {'S', 0, 0, "SubDeformer::cls"},
                     {'S', 0, 0, "Cluster"}};
    {
        FN ix;
        ix.name = "Indexes";
        ix.props.push_back({'i', 0, 0, "", {}, {}});
        ix.props[0].iarr = {0, 1, 2};
        cluster.kids.push_back(ix);
        FN wt;
        wt.name = "Weights";
        wt.props.push_back({'d', 0, 0, "", {}, {}});
        wt.props[0].arr = {1.0, 1.0, 1.0};
        cluster.kids.push_back(wt);
        FN tf;
        tf.name = "Transform";
        tf.props.push_back({'d', 0, 0, "", {}, {}});
        tf.props[0].arr = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        cluster.kids.push_back(tf);
    }
    FN mat;
    mat.name = "Material";
    mat.props = {{'L', 0, 600, ""}, {'S', 0, 0, "Material::mat"}, {'S', 0, 0, ""}};
    {
        FN p70;
        p70.name = "Properties70";
        FN p;
        p.name = "P";
        p.props = {{'S', 0, 0, "Diffuse Color"},
                   {'S', 0, 0, "DiffuseColor"},
                   {'S', 0, 0, "Color"},
                   {'S', 0, 0, ""},
                   {'D', 0.2, 0, ""},
                   {'D', 0.8, 0, ""},
                   {'D', 0.4, 0, ""}};
        p70.kids.push_back(p);
        mat.kids.push_back(p70);
    }
    objects.kids.push_back(geo);
    objects.kids.push_back(rootModel);
    objects.kids.push_back(bone);
    objects.kids.push_back(skin);
    objects.kids.push_back(cluster);
    objects.kids.push_back(mat);
    if (comAnim) {
        FN stack;
        stack.name = "AnimationStack";
        stack.props = {{'L', 0, 700, ""}, {'S', 0, 0, "Take_001"},
                       {'S', 0, 0, ""}};
        FN alayer;
        alayer.name = "AnimationLayer";
        alayer.props = {{'L', 0, 701, ""}, {'S', 0, 0, "BaseLayer"},
                        {'S', 0, 0, ""}};
        FN cnode;
        cnode.name = "AnimationCurveNode";
        cnode.props = {{'L', 0, 702, ""}, {'S', 0, 0, "T"}, {'S', 0, 0, ""}};
        const i64 ktimes[2] = {0, 46186158000};   // 0s e 1s EXATOS
        auto mkCurve = [&](i64 id, const char* axis, double v0, double v1) {
            FN c;
            c.name = "AnimationCurve";
            c.props = {{'L', 0, id, ""}, {'S', 0, 0, axis}, {'S', 0, 0, ""}};
            FN kt;
            kt.name = "KeyTime";
            kt.props.push_back({'l', 0, 0, "", {}, {}});
            kt.props[0].iarr = {ktimes[0], ktimes[1]};
            c.kids.push_back(kt);
            FN kv;
            kv.name = "KeyValueFloat";
            kv.props.push_back({'d', 0, 0, "", {}, {}});
            kv.props[0].arr = {v0, v1};
            c.kids.push_back(kv);
            return c;
        };
        objects.kids.push_back(stack);
        objects.kids.push_back(alayer);
        objects.kids.push_back(cnode);
        objects.kids.push_back(mkCurve(703, "x", 0.0, 2.0));
        objects.kids.push_back(mkCurve(704, "y", 0.0, 0.0));
        objects.kids.push_back(mkCurve(705, "z", 0.0, 0.0));
    }
    emitNode(w, objects);
    // ---- Connections ------------------------------------------------------
    FN conns;
    conns.name = "Connections";
    auto mkC = [&](const char* ty, i64 a, i64 b, const char* prop = nullptr) {
        FN c;
        c.name = "C";
        c.props = {{'S', 0, 0, ty}, {'L', static_cast<double>(a), a, ""},
                   {'L', static_cast<double>(b), b, ""}};
        if (prop != nullptr) c.props.push_back({'S', 0, 0, prop});
        return c;
    };
    conns.kids.push_back(mkC("OO", 100, 200));   // geo → model
    conns.kids.push_back(mkC("OO", 400, 100));  // skin → geo
    conns.kids.push_back(mkC("OO", 500, 400));  // cluster → skin
    conns.kids.push_back(mkC("OO", 300, 500));  // bone → cluster
    conns.kids.push_back(mkC("OO", 600, 100));  // mat → geo
    if (comAnim) {
        conns.kids.push_back(mkC("OO", 701, 700));   // layer → stack
        conns.kids.push_back(mkC("OO", 702, 701));   // cnode → layer
        conns.kids.push_back(mkC("OP", 703, 702, "x"));
        conns.kids.push_back(mkC("OP", 704, 702, "y"));
        conns.kids.push_back(mkC("OP", 705, 702, "z"));
        conns.kids.push_back(mkC("OP", 702, 300, "Lcl Translation"));
    }
    emitNode(w, conns);
    // o NULL de topo + rodapé mínimo (o parser ignora-o)
    for (int i = 0; i < 13; ++i) w.b.push_back(0);
    return w.b;
}

// a versão ASCII do MESMO conteúdo (sem pele/clip — o pin do formato textual)
const char* kFbxAscii = R"(; FBX 7.4.0 project file
FBXHeaderExtension:  {
	FBXVersion: 7400
}
Objects:  {
	Geometry: 100, "Geometry::tri", "Mesh" {
		Vertices: *9 {
			a: 0,0,0,1,0,0,0,1,0
		}
		PolygonVertexIndex: *3 {
			a: 0,1,-3
		}
	}
	Model: 200, "Model::root", "Mesh" {
		Version: 232
		Properties70:  {
			P: "Lcl Translation", "Lcl Translation", "A+", "A",1,2,3
		}
	}
}
Connections:  {
	C: "OO",100,200
}
)";

}  // namespace

// ---------------------------------------------------------------------------
// o decoder zlib/DEFLATE — streams REAIS embebidos
// ---------------------------------------------------------------------------
TEST(fbx_inflate_zlib_real_dinamico) {
    // corpus «"FBX-C33-ILLUSION-"×64» comprimido no nível 9 (huffman
    // dinâmico) pelo zlib de referência — os 36 bytes embebidos
    static const u8 z[] = {
        120, 218, 115, 115, 138, 208, 117, 54, 54, 214, 245, 244, 241, 9,
        13, 246, 244, 247, 211, 117, 27, 21, 24, 21, 24, 21, 24, 21, 32,
        78, 0, 0, 249, 173, 31, 208};
    std::vector<u8> plain;
    for (int i = 0; i < 64; ++i) {
        const char* s = "FBX-C33-ILLUSION-";
        for (const char* p = s; *p; ++p) {
            plain.push_back(static_cast<u8>(*p));
        }
    }
    std::vector<u8> out;
    std::string why;
    EXPECT(fbxZlibDecompress(z, sizeof(z), out, why));
    EXPECT_MSG(out == plain, "o dinâmico descodifica byte a byte (%zu B)",
               out.size());
}

TEST(fbx_inflate_zlib_real_fixo) {
    // corpus «bytes(0..255)×4» comprimido no nível 1 (huffman FIXO)
    static const u8 z[] = {
        120, 1, 99, 96, 100, 98, 102, 97, 101, 99, 231, 224, 228, 226,
        230, 225, 229, 227, 23, 16, 20, 18, 22, 17, 21, 19, 151, 144, 148,
        146, 150, 145, 149, 147, 87, 80, 84, 82, 86, 81, 85, 83, 215, 208,
        212, 210, 214, 209, 213, 211, 55, 48, 52, 50, 54, 49, 53, 51, 183,
        176, 180, 178, 182, 177, 181, 179, 119, 112, 116, 114, 118, 113,
        117, 115, 247, 240, 244, 242, 246, 241, 245, 243, 15, 8, 12, 10,
        14, 9, 13, 11, 143, 136, 140, 138, 142, 137, 141, 139, 79, 72, 76,
        74, 78, 73, 77, 75, 207, 200, 204, 202, 206, 201, 205, 203, 47,
        40, 44, 42, 46, 41, 45, 43, 175, 168, 172, 170, 174, 169, 173,
        171, 111, 104, 108, 106, 110, 105, 109, 107, 239, 232, 236, 234,
        238, 233, 237, 235, 159, 48, 113, 210, 228, 41, 83, 167, 77, 159,
        49, 115, 214, 236, 57, 115, 231, 205, 95, 176, 112, 209, 226, 37,
        75, 151, 45, 95, 177, 114, 213, 234, 53, 107, 215, 173, 223, 176,
        113, 211, 230, 45, 91, 183, 109, 223, 177, 115, 215, 238, 61, 123,
        247, 237, 63, 112, 240, 208, 225, 35, 71, 143, 29, 63, 113, 242,
        212, 233, 51, 103, 207, 157, 191, 112, 241, 210, 229, 43, 87, 175,
        93, 191, 113, 243, 214, 237, 59, 119, 239, 221, 127, 240, 240, 209,
        227, 39, 79, 159, 61, 127, 241, 242, 213, 235, 55, 111, 223, 189,
        255, 240, 241, 211, 231, 47, 95, 191, 125, 255, 241, 243, 215,
        239, 63, 127, 255, 253, 103, 24, 245, 255, 104, 252, 143, 224,
        244, 15, 0, 228, 201, 254, 16};
    std::vector<u8> plain;
    for (int rep = 0; rep < 4; ++rep) {
        for (int i = 0; i < 256; ++i) {
            plain.push_back(static_cast<u8>(i));
        }
    }
    std::vector<u8> out;
    std::string why;
    EXPECT(fbxZlibDecompress(z, sizeof(z), out, why));
    EXPECT_MSG(out == plain, "o fixo descodifica byte a byte (%zu B)",
               out.size());
}

TEST(fbx_inflate_recusas_honestas) {
    std::vector<u8> out;
    std::string why;
    // adler podre: o stream do dinâmico com o último byte trocado
    u8 bad[] = {120, 218, 115, 115, 138, 208, 117, 54, 54, 214,
                245, 244, 241, 9,  13,  246, 244, 247, 211, 117,
                27,  21,  24,  21,  24,  21,  24,  21,  32,  78,
                0,   0,   249, 173, 31,  208};
    bad[35] = 209;   // o adler-32 deixa de casar
    EXPECT(!fbxZlibDecompress(bad, sizeof(bad), out, why));
    EXPECT(why.find("adler") != std::string::npos);
    // CM errado (o zlib só conhece o 8)
    const u8 cm[] = {0x79, 0x01, 0x03, 0x00, 0x00, 0x00, 0x00, 0x01};
    EXPECT(!fbxZlibDecompress(cm, sizeof(cm), out, why));
    EXPECT(why.find("CM") != std::string::npos);
    // FDICT a 1 (dicionário — o FBX nunca usa; o FLG 0x20 mantém o FCHECK
    // válido: 0x7820 % 31 == 0 — o rejeitado é O dicionário, não o checksum)
    const u8 fd[] = {0x78, 0x20, 0x01, 0x02, 0x03, 0x04};
    EXPECT(!fbxZlibDecompress(fd, sizeof(fd), out, why));
    EXPECT(why.find("FDICT") != std::string::npos);
    // stream truncado no meio dos blocos
    static const u8 z[] = {120, 218, 115, 115, 138, 208, 117, 54};
    EXPECT(!fbxZlibDecompress(z, sizeof(z), out, why));
}

// ---------------------------------------------------------------------------
// o parser FBX binário/ASCII
// ---------------------------------------------------------------------------
TEST(fbx_bin_triangulo_pele_e_clip) {
    const std::vector<u8> fbx = makeFbx(false);
    fbx::ParseOut po;
    std::string err;
    EXPECT_MSG(parseFbxBinary(fbx.data(), fbx.size(), po, err), "%s",
               err.c_str());
    EXPECT(po.version == 7400);
    const GltfModel& m = po.model;
    EXPECT(m.nodes.size() == 2u);   // root + osso
    EXPECT(m.nodes[0].name == "root");
    EXPECT(m.nodes[0].mesh == 0);
    EXPECT(m.nodes[1].name == "osso");
    // o euler GRAUS do FBX (0, 90, 0) → quat 90°Y exato
    EXPECT(nearEqF(m.nodes[1].rotation.y, 0.70710678f));
    EXPECT(nearEqF(m.nodes[1].rotation.w, 0.70710678f));
    EXPECT(nearEqF(m.nodes[1].rotation.x, 0.0f));
    // a malha: triangulada em leque, material por nome, skinada
    EXPECT(m.meshes.size() == 1u);
    const MeshData& md = m.meshes[0];
    EXPECT(md.vertices.size() == 3u);
    EXPECT(md.indices.size() == 3u);
    EXPECT(vecNearF(md.vertices[1].pos, Vec3{1, 0, 0}));
    EXPECT(md.groups.size() == 1u);
    EXPECT(md.groups[0].material == "mat");
    EXPECT_MSG(md.skinned(), "a pele do cluster entra no MeshData");
    // o material: nome + diffuse
    EXPECT(m.materials.size() == 1u);
    EXPECT(m.materials[0].name == "mat");
    EXPECT(nearEqF(m.materials[0].baseColor[1], 0.8f));
    EXPECT(nearEqF(m.materials[0].baseColor[2], 0.4f));
    // a pele: 1 joint com o inverseBind do Transform (identidade aqui)
    EXPECT(m.skins.size() == 1u);
    EXPECT(m.skins[0].joints.size() == 1u);
    EXPECT(m.skins[0].joints[0].name == "osso");
    EXPECT(m.skins[0].origToJoint.size() == 1u);
    EXPECT(m.skins[0].origToJoint[0] == 0);
    // os pesos: os 3 vértices no joint 0 com peso 1
    EXPECT(md.skinJoints.size() == 12u);
    EXPECT(md.skinJoints[0] == 0 && md.skinJoints[11] == 0);
    EXPECT(nearEqF(md.skinWeights[0], 1.0f));
    // o clip: 1 canal T no osso, ktime → SEGUNDOS exatos
    EXPECT(m.animations.size() == 1u);
    const GltfAnimation& a = m.animations[0];
    EXPECT(a.name == "Take_001");
    EXPECT(a.channels.size() == 1u);
    EXPECT(a.channels[0].node == 1);   // o osso
    EXPECT(a.channels[0].path == GltfAnimChannel::Path::Translation);
    EXPECT(a.samplers.size() == 1u);
    EXPECT(a.samplers[0].times.size() == 2u);
    EXPECT(nearEqF(a.samplers[0].times[0], 0.0f));
    EXPECT(nearEqF(a.samplers[0].times[1], 1.0f));   // 46186158000 ktime
    EXPECT(nearEqF(a.samplers[0].values[3], 2.0f));  // o x final
    EXPECT(a.samplers[0].components == 3u);
    // nada ignorado neste ficheiro
    EXPECT(po.ignored.total() == 0u);
}

TEST(fbx_bin_array_zlib) {
    // o MESMO conteúdo com o Vertices comprimido (Encoding=1 — o inflate
    // corre DENTRO do registo binário)
    const std::vector<u8> fbx = makeFbx(true);
    fbx::ParseOut po;
    std::string err;
    EXPECT_MSG(parseFbxBinary(fbx.data(), fbx.size(), po, err), "%s",
               err.c_str());
    const MeshData& md = po.model.meshes[0];
    EXPECT(md.vertices.size() == 3u);
    EXPECT(vecNearF(md.vertices[0].pos, Vec3{0, 0, 0}));
    EXPECT(vecNearF(md.vertices[1].pos, Vec3{1, 0, 0}));
    EXPECT(vecNearF(md.vertices[2].pos, Vec3{0, 1, 0}));
}

TEST(fbx_ascii_o_mesmo) {
    fbx::ParseOut po;
    std::string err;
    EXPECT_MSG(parseFbxAscii(kFbxAscii, std::strlen(kFbxAscii), po, err),
               "%s", err.c_str());
    EXPECT(po.ascii);
    EXPECT(po.version == 7400);
    const GltfModel& m = po.model;
    EXPECT(m.meshes.size() == 1u);
    EXPECT(m.meshes[0].vertices.size() == 3u);
    EXPECT(m.meshes[0].indices.size() == 3u);
    EXPECT(vecNearF(m.meshes[0].vertices[1].pos, Vec3{1, 0, 0}));
    // o TRS do Model em ASCII (Properties70 → P)
    EXPECT(m.nodes.size() == 1u);
    EXPECT(vecNearF(m.nodes[0].translation, Vec3{1, 2, 3}));
    EXPECT(m.nodes[0].mesh == 0);
}

TEST(fbx_rejeita_versao_6x) {
    const std::vector<u8> fbx = makeFbx(false, 6100, false);
    fbx::ParseOut po;
    std::string err;
    EXPECT(!parseFbxBinary(fbx.data(), fbx.size(), po, err));
    EXPECT_MSG(err.find("6.x") != std::string::npos,
               "a recusa nomeia a versão: %s", err.c_str());
    // e a 7.8+ idem (desconhecida do subconjunto 7.1..7.7)
    const std::vector<u8> fbx8 = makeFbx(false, 7800, false);
    EXPECT(!parseFbxBinary(fbx8.data(), fbx8.size(), po, err));
    EXPECT(err.find("desconhecida") != std::string::npos);
}

TEST(fbx_avisos_honestos) {
    // o ficheiro com câmara/luz/vídeo/blendshape — CONTA, nunca silêncio
    FbxW w;
    for (const char* m2 = "Kaydara FBX Binary  "; *m2; ++m2) {
        w.b.push_back(static_cast<u8>(*m2));
    }
    w.b.push_back(0x1A);
    w.b.push_back(0x00);
    w.wU32(7400);
    FN objects;
    objects.name = "Objects";
    auto mkObj = [&](const char* kind, i64 id, const char* name,
                     const char* type) {
        FN o;
        o.name = kind;
        o.props = {{'L', 0, id, ""}, {'S', 0, 0, name}, {'S', 0, 0, type}};
        return o;
    };
    objects.kids.push_back(mkObj("Camera", 800, "Camera::cam", ""));
    objects.kids.push_back(mkObj("Light", 801, "Light::luz", ""));
    objects.kids.push_back(mkObj("Video", 802, "Video::tex", ""));
    objects.kids.push_back(mkObj("NodeAttribute", 803, "NodeAttr::sh",
                                 "Shape"));
    // e a geometria MÍNIMA para o parse não morrer por «sem malha»
    FN geo;
    geo.name = "Geometry";
    geo.props = {{'L', 0, 100, ""}, {'S', 0, 0, "Geometry::tri"},
                 {'S', 0, 0, "Mesh"}};
    {
        FN v;
        v.name = "Vertices";
        v.props.push_back({'d', 0, 0, "", {}, {}});
        v.props[0].arr = {0, 0, 0, 1, 0, 0, 0, 1, 0};
        geo.kids.push_back(v);
        FN p;
        p.name = "PolygonVertexIndex";
        p.props.push_back({'i', 0, 0, "", {}, {}});
        p.props[0].iarr = {0, 1, -3};
        geo.kids.push_back(p);
    }
    objects.kids.push_back(geo);
    // o Model que recebe a geometria (sem ele não há malha a importar)
    FN rootModel;
    rootModel.name = "Model";
    rootModel.props = {{'L', 0, 200, ""}, {'S', 0, 0, "Model::root"},
                       {'S', 0, 0, "Mesh"}};
    objects.kids.push_back(rootModel);
    emitNode(w, objects);
    FN conns;
    conns.name = "Connections";
    {
        FN c;
        c.name = "C";
        c.props = {{'S', 0, 0, "OO"},
                   {'L', static_cast<double>(100), 100, ""},
                   {'L', static_cast<double>(200), 200, ""}};
        conns.kids.push_back(c);
    }
    emitNode(w, conns);
    for (int i = 0; i < 13; ++i) w.b.push_back(0);
    fbx::ParseOut po;
    std::string err;
    EXPECT(parseFbxBinary(w.b.data(), w.b.size(), po, err));
    EXPECT_MSG(po.ignored.cameras == 1u, "a câmara CONTA");
    EXPECT(po.ignored.lights == 1u);
    EXPECT(po.ignored.textures == 1u);
    EXPECT(po.ignored.blendShapes == 1u);
    EXPECT(po.ignored.total() == 4u);
}

// ---------------------------------------------------------------------------
// o importFile end-to-end (o MESMO downstream do glTF)
// ---------------------------------------------------------------------------
TEST(fbx_convert_gera_gmesh_e_gm) {
    const std::string dir =
        "/tmp/goni_fbx_" + std::to_string(::getpid());
    const std::string src = dir + "/modelo.fbx";
    std::string rm = "rm -rf " + dir;
    (void)system(rm.c_str());
    (void)system(("mkdir -p " + dir).c_str());
    FILE* f = std::fopen(src.c_str(), "wb");
    const std::vector<u8> fbx = makeFbx(false);
    std::fwrite(fbx.data(), 1, fbx.size(), f);
    std::fclose(f);
    EXPECT(vv::elog::init((dir + "/logs").c_str()));
    FsStorage st((dir + "/proj").c_str());
    convert::Output out;
    convert::Stats stats;
    std::string err;
    const bool ok = convert::importFile(src, "modelo.fbx", st, nullptr, out,
                                        stats, err);
    EXPECT_MSG(ok, "import: %s", err.c_str());
    if (!ok) {
        elog::shutdown();
        (void)system(rm.c_str());
        return;
    }
    // o .gmesh fundido em MUNDO com o material por nome
    EXPECT(out.meshes.size() == 1u);
    EXPECT(out.meshes[0].find(".gmesh") != std::string::npos);
    EXPECT(stats.verts == 3u);
    EXPECT(stats.indices == 3u);
    EXPECT(stats.meshes == 1u);
    // o .gm com o esqueleto (1 joint) e o clip «Take_001»
    EXPECT(!out.anim.empty());
    std::vector<u8> gm;
    EXPECT(st.readBytes(out.anim, gm));
    GAnimFile anim;
    std::string gerr;
    EXPECT(readGAnim(gm.data(), gm.size(), anim, gerr));
    EXPECT_MSG(anim.joints.size() == 1u, "o joint do cluster no .gm (%s)",
               gerr.c_str());
    EXPECT(anim.joints[0].name == "osso");
    EXPECT_MSG(anim.clips.size() == 1u, "o Take_001 vira clip");
    EXPECT(anim.clips[0].name == "Take_001");
    EXPECT(stats.clips == 1u);
    EXPECT(stats.joints == 1u);
    elog::shutdown();
    (void)system(rm.c_str());
}
