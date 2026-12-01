// assets/FbxImporter.cpp — o leitor de FBX 7.x (binário E ASCII) da F2.
//
// A ARQUITETURA em três camadas:
//   1. A ÁRVORE: os registos do FBX (nome + props tipadas + filhos) — o
//      MESMO formato lógico do binário e do ASCII (a gramática textual
//      «Nome: valores { filhos }» espelha os registos binários).
//   2. OS LEITORES: o binário (7.1-7.4 registos u32 · 7.5+ registos u64 ·
//      arrays zlib via FbxInflate) e o ASCII (tokenizador sobre a gramática
//      de sempre). Ambos devolvem a MESMA árvore.
//   3. A CAMINHADA (comum): Objects + Connections → GltfModel — geometria
//      (triangulação em leque), materiais por NOME, pele (LimbNode +
//      Cluster), clips (Stack→Layer→CurveNode→Curve) e os avisos honestos
//      do que fica fora (câmaras/luzes/blendshapes/texturas/...).
// A SAÍDA é um GltfModel: o downstream de sempre consome-o sem saber que
// a fonte era FBX.
#include "assets/FbxImporter.h"

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <algorithm>

#include "assets/FbxInflate.h"
#include "math/Math.h"   // Vec3/Quat/Mat4

namespace vv {

namespace fbx {

namespace {

// ---------------------------------------------------------------------------
// 1) A ÁRVORE — a representação comum dos registos do FBX
// ---------------------------------------------------------------------------
// Uma propriedade tem CÓDIGO de tipo + corpo; os arrays (f/d/l/i/b/c)
// descodificam (zlib incluído) para dArr/iArr. Os escalares numéricos
// espelham em num (double) + inum (inteiro exato).
struct Prop {
    char t = 0;
    double num = 0.0;
    std::int64_t inum = 0;
    bool bval = false;
    std::string str;
    std::vector<std::uint8_t> raw;
    std::vector<double> dArr;
    std::vector<std::int64_t> iArr;
};

struct FbxNode {
    std::string name;
    std::vector<Prop> props;
    std::vector<FbxNode> children;
    const FbxNode* child(const char* nm) const {
        for (const FbxNode& c : children) {
            if (c.name == nm) return &c;
        }
        return nullptr;
    }
};

// os accessores posicionais («Geometry: 123, "Geometry::x", "Mesh"»)
std::int64_t propI(const FbxNode& n, size_t i) {
    return i < n.props.size() ? n.props[i].inum : 0;
}
const char* propS(const FbxNode& n, size_t i) {
    return i < n.props.size() ? n.props[i].str.c_str() : "";
}
// a propriedade FILHA «X» com array de doubles (ex.: «Vertices: *24 {..}»)
const std::vector<double>* childDArr(const FbxNode& n, const char* nm) {
    const FbxNode* c = n.child(nm);
    if (c == nullptr || c->props.empty()) return nullptr;
    return &c->props[0].dArr;
}
const std::vector<std::int64_t>* childIArr(const FbxNode& n, const char* nm) {
    const FbxNode* c = n.child(nm);
    if (c == nullptr || c->props.empty()) return nullptr;
    return &c->props[0].iArr;
}
const char* childStr(const FbxNode& n, const char* nm) {
    const FbxNode* c = n.child(nm);
    if (c == nullptr || c->props.empty()) return "";
    return c->props[0].str.c_str();
}

// ---------------------------------------------------------------------------
// 2a) O LEITOR BINÁRIO
// ---------------------------------------------------------------------------
constexpr char kMagicBin[] = "Kaydara FBX Binary  ";   // 20 bytes + 1A 00

struct BinReader {
    const std::uint8_t* d;
    size_t len;
    size_t pos = 0;
    std::string why;

    bool rd1(std::uint8_t& v) {
        if (pos + 1 > len) return fail("ficheiro truncado (leitura de 1)");
        v = d[pos++];
        return true;
    }
    bool rd4(std::uint32_t& v) {
        if (pos + 4 > len) return fail("ficheiro truncado (leitura de 4)");
        std::memcpy(&v, d + pos, 4);
        pos += 4;
        return true;
    }
    bool rd8(std::uint64_t& v) {
        if (pos + 8 > len) return fail("ficheiro truncado (leitura de 8)");
        std::memcpy(&v, d + pos, 8);
        pos += 8;
        return true;
    }
    bool rdBuf(std::uint8_t* dst, size_t n) {
        if (pos + n > len) return fail("bloco fora do ficheiro");
        std::memcpy(dst, d + pos, n);
        pos += n;
        return true;
    }
    bool fail(const char* msg) {
        if (why.empty()) why = msg;
        return false;
    }
};

bool readScalar(BinReader& br, Prop& p, std::string& why) {
    std::uint8_t t8 = 0;
    if (!br.rd1(t8)) { why = br.why; return false; }
    p.t = static_cast<char>(t8);
    switch (p.t) {
        case 'Y': {
            std::uint8_t b[2];
            if (!br.rdBuf(b, 2)) { why = br.why; return false; }
            std::int16_t v;
            std::memcpy(&v, b, 2);
            p.inum = v;
            p.num = static_cast<double>(v);
            return true;
        }
        case 'C': {
            std::uint8_t b = 0;
            if (!br.rd1(b)) { why = br.why; return false; }
            p.bval = b != 0;
            p.inum = p.bval ? 1 : 0;
            p.num = p.bval ? 1.0 : 0.0;
            return true;
        }
        case 'I': {
            std::uint8_t b[4];
            if (!br.rdBuf(b, 4)) { why = br.why; return false; }
            std::int32_t v;
            std::memcpy(&v, b, 4);
            p.inum = v;
            p.num = static_cast<double>(v);
            return true;
        }
        case 'F': {
            std::uint8_t b[4];
            if (!br.rdBuf(b, 4)) { why = br.why; return false; }
            float v;
            std::memcpy(&v, b, 4);
            p.num = static_cast<double>(v);
            p.inum = static_cast<std::int64_t>(v);
            return true;
        }
        case 'D': {
            std::uint8_t b[8];
            if (!br.rdBuf(b, 8)) { why = br.why; return false; }
            std::memcpy(&p.num, b, 8);
            p.inum = static_cast<std::int64_t>(p.num);
            return true;
        }
        case 'L': {
            std::uint8_t b[8];
            if (!br.rdBuf(b, 8)) { why = br.why; return false; }
            std::int64_t v;
            std::memcpy(&v, b, 8);
            p.inum = v;
            p.num = static_cast<double>(v);
            return true;
        }
        case 'S':
        case 'R': {
            std::uint32_t n = 0;
            if (!br.rd4(n)) { why = br.why; return false; }
            if (n > br.len - br.pos) {
                why = "string/cru fora do ficheiro";
                return false;
            }
            p.raw.resize(n);
            if (n > 0 && !br.rdBuf(p.raw.data(), n)) { why = br.why; return false; }
            if (p.t == 'S') {
                p.str.assign(reinterpret_cast<const char*>(p.raw.data()), n);
            }
            return true;
        }
        default:
            why = std::string("código de propriedade FBX desconhecido: '") +
                  p.t + "'";
            return false;
    }
}

bool readArray(BinReader& br, std::uint8_t code, Prop& p, std::string& why) {
    // consome o CÓDIGO de tipo (o caller repôs a posição para trás para
    // o escolher — o byte É daqui; sem isto o n leria 'd'+09 = 2404)
    std::uint8_t t8 = 0;
    if (!br.rd1(t8)) { why = br.why; return false; }
    if (t8 != code) {
        why = "código de array discorda do despacho";
        return false;
    }
    std::uint32_t n = 0, enc = 0, clen = 0;
    if (!br.rd4(n) || !br.rd4(enc) || !br.rd4(clen)) {
        why = br.why.empty() ? "cabeçalho de array truncado" : br.why;
        return false;
    }
    const size_t esz = code == 'd' || code == 'l' ? 8
                     : code == 'f' || code == 'i' ? 4 : 1;
    const std::uint64_t want = static_cast<std::uint64_t>(n) * esz;
    if (want > kMaxArrayBytes) {
        why = "array FBX acima do orçamento (" + std::to_string(want) +
              " bytes)";
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (enc == 0) {
        if (br.len - br.pos < want) {
            why = "array cru fora do ficheiro";
            if (getenv("FBXDBG")) fprintf(stderr, "[dbg] pos=%zu len=%zu want=%llu n=%u esz=%zu code=%c\n", br.pos, br.len, (unsigned long long)want, n, esz, code);
            return false;
        }
        bytes.resize(static_cast<size_t>(want));
        if (want > 0 && !br.rdBuf(bytes.data(), static_cast<size_t>(want))) {
            why = br.why;
            return false;
        }
    } else if (enc == 1) {
        if (static_cast<size_t>(clen) > br.len - br.pos) {
            why = "array comprimido fora do ficheiro";
            return false;
        }
        std::vector<std::uint8_t> comp(clen);
        if (clen > 0 && !br.rdBuf(comp.data(), clen)) {
            why = br.why;
            return false;
        }
        if (!fbxZlibDecompress(comp.data(), comp.size(), bytes, why)) {
            return false;
        }
        if (bytes.size() != want) {
            why = "array zlib descodificado com tamanho errado (" +
                  std::to_string(bytes.size()) + " em vez de " +
                  std::to_string(want) + ")";
            return false;
        }
    } else {
        why = "encoding de array FBX desconhecido (" + std::to_string(enc) + ")";
        return false;
    }
    p.t = 'a';
    const size_t cnt = n;
    p.dArr.resize(cnt);
    p.iArr.resize(cnt);
    for (size_t i = 0; i < cnt; ++i) {
        double dv = 0.0;
        std::int64_t iv = 0;
        switch (code) {
            case 'd': { double v; std::memcpy(&v, &bytes[i * 8], 8); dv = v; iv = (std::int64_t)v; break; }
            case 'f': { float v;   std::memcpy(&v, &bytes[i * 4], 4); dv = v; iv = (std::int64_t)v; break; }
            case 'l': { std::int64_t v; std::memcpy(&v, &bytes[i * 8], 8); dv = (double)v; iv = v; break; }
            case 'i': { std::int32_t v; std::memcpy(&v, &bytes[i * 4], 4); dv = v; iv = v; break; }
            default: { dv = bytes[i]; iv = bytes[i]; break; }   // b/c
        }
        p.dArr[i] = dv;
        p.iArr[i] = iv;
    }
    return true;
}

// lê um REGISTO (u32 em 7.1-7.4 · u64 em 7.5+); o NULL record fecha a
// nidificação (isNull=true); EndOffset fora do ficheiro = erro honesto.
bool readNode(BinReader& br, bool wide, FbxNode& out, bool& isNull,
              std::string& why, std::uint32_t depth) {
    isNull = false;
    std::uint64_t endOffset = 0, numProps = 0, propLen = 0;
    std::uint32_t nameLen = 0;
    if (!wide) {
        std::uint32_t e = 0, np = 0, pl = 0;
        if (!br.rd4(e) || !br.rd4(np) || !br.rd4(pl)) { why = br.why; return false; }
        endOffset = e;
        numProps = np;
        propLen = pl;
        std::uint8_t nl = 0;
        if (!br.rd1(nl)) { why = br.why; return false; }
        nameLen = nl;
    } else {
        if (!br.rd8(endOffset) || !br.rd8(numProps) || !br.rd8(propLen)) {
            why = br.why;
            return false;
        }
        if (!br.rd4(nameLen)) { why = br.why; return false; }
    }
    if (endOffset == 0 && numProps == 0 && propLen == 0 && nameLen == 0) {
        isNull = true;
        return true;
    }
    if (endOffset > br.len) {
        why = "EndOffset do registo fora do ficheiro";
        return false;
    }
    if (depth > 64) {
        why = "nidificação de registo mais funda que 64";
        return false;
    }
    if (nameLen > 4096) {
        why = "nome de registo gigante (ficheiro podre?)";
        return false;
    }
    out.name.resize(nameLen);
    if (nameLen > 0 &&
        !br.rdBuf(reinterpret_cast<std::uint8_t*>(&out.name[0]), nameLen)) {
        why = br.why;
        return false;
    }
    const size_t propsEnd = br.pos + static_cast<size_t>(propLen);
    if (propsEnd > br.len || propsEnd < br.pos) {
        why = "lista de propriedades fora do ficheiro";
        return false;
    }
    for (std::uint64_t i = 0; i < numProps; ++i) {
        if (br.pos >= propsEnd) break;
        const size_t save = br.pos;
        std::uint8_t code = 0;
        if (!br.rd1(code)) { why = br.why; return false; }
        Prop p;
        br.pos = save;
        if (code == 'f' || code == 'd' || code == 'l' || code == 'i' ||
            code == 'b' || code == 'c') {
            if (!readArray(br, code, p, why)) return false;
        } else {
            if (!readScalar(br, p, why)) return false;
        }
        out.props.push_back(std::move(p));
    }
    br.pos = propsEnd;   // o fim DECLARADO da lista manda
    while (br.pos < static_cast<size_t>(endOffset)) {
        FbxNode child;
        bool childNull = false;
        if (!readNode(br, wide, child, childNull, why, depth + 1)) {
            return false;
        }
        if (childNull) break;
        out.children.push_back(std::move(child));
    }
    br.pos = static_cast<size_t>(endOffset);
    return true;
}

// ---------------------------------------------------------------------------
// 2b) O LEITOR ASCII — o tokenizador da gramática «Nome: valores { ... }»
// ---------------------------------------------------------------------------
struct AsciiLex {
    const char* p;
    const char* end;
    std::string why;

    enum Tok : std::uint8_t {
        TEnd = 0, TLBrace, TRBrace, TColon, TComma, TStar, TIdent, TNum, TStr,
    };
    Tok tok = TEnd;
    std::string text;
    double num = 0.0;
    std::int64_t inum = 0;

    void skipWs() {
        while (p < end) {
            const char c = *p;
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++p;
            } else if (c == ';' || (c == '/' && p + 1 < end && p[1] == '/')) {
                if (c == '/') p += 2; else ++p;
                while (p < end && *p != '\n') ++p;
            } else {
                break;
            }
        }
    }

    bool next() {
        skipWs();
        text.clear();
        if (p >= end) { tok = TEnd; return true; }
        const char c = *p;
        if (c == '{') { tok = TLBrace; ++p; return true; }
        if (c == '}') { tok = TRBrace; ++p; return true; }
        if (c == ':') { tok = TColon; ++p; return true; }
        if (c == ',') { tok = TComma; ++p; return true; }
        if (c == '*') {
            tok = TStar;
            ++p;
            readNum();
            return true;
        }
        if (c == '"') {
            ++p;
            while (p < end && *p != '"') text.push_back(*p++);
            if (p < end) ++p;
            tok = TStr;
            return true;
        }
        if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.') {
            tok = TNum;
            readNum();
            return true;
        }
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_') {
            while (p < end) {
                const char k = *p;
                if ((k >= 'A' && k <= 'Z') || (k >= 'a' && k <= 'z') ||
                    (k >= '0' && k <= '9') || k == '_' || k == '.') {
                    text.push_back(k);
                    ++p;
                } else {
                    break;
                }
            }
            tok = TIdent;
            return true;
        }
        why = std::string("carácter inesperado no FBX ASCII: '") + c + "'";
        tok = TEnd;
        return false;
    }

    void readNum() {
        const char* s = p;
        while (p < end) {
            const char k = *p;
            if ((k >= '0' && k <= '9') || k == '-' || k == '+' || k == '.' ||
                k == 'e' || k == 'E') {
                ++p;
            } else {
                break;
            }
        }
        text.assign(s, static_cast<size_t>(p - s));
        num = 0.0;
        inum = 0;
        if (!text.empty()) {
            num = std::strtod(text.c_str(), nullptr);
            inum = std::strtoll(text.c_str(), nullptr, 10);
        }
    }
};

bool asciiParseNodes(AsciiLex& lx, FbxNode& parent, std::string& why,
                     std::uint32_t depth) {
    if (depth > 64) {
        why = "nidificação ASCII mais funda que 64";
        return false;
    }
    for (;;) {
        if (lx.tok == AsciiLex::TEnd || lx.tok == AsciiLex::TRBrace) {
            return true;   // o caller fecha o '}' dele
        }
        if (lx.tok != AsciiLex::TIdent) {
            why = "esperava um nome de nó no FBX ASCII";
            return false;
        }
        FbxNode node;
        node.name = lx.text;
        if (!lx.next() || lx.tok != AsciiLex::TColon) {
            why = "o nome '" + node.name + "' sem ':' no ASCII";
            return false;
        }
        if (!lx.next()) { why = lx.why; return false; }
        while (lx.tok == AsciiLex::TNum || lx.tok == AsciiLex::TStr) {
            Prop pv;
            if (lx.tok == AsciiLex::TStr) {
                pv.t = 'S';
                pv.str = lx.text;
            } else {
                pv.t = 'D';
                pv.num = lx.num;
                pv.inum = lx.inum;
            }
            node.props.push_back(std::move(pv));
            if (!lx.next()) { why = lx.why; return false; }
            if (lx.tok == AsciiLex::TComma) {
                if (!lx.next()) { why = lx.why; return false; }
            }
        }
        // array: «*N { a: v,v,v }» — o '*' veio como TStar
        if (lx.tok == AsciiLex::TStar) {
            if (!lx.next() || lx.tok != AsciiLex::TLBrace) {
                why = "array '" + node.name + "' sem '{'";
                return false;
            }
            if (!lx.next()) { why = lx.why; return false; }
            if (lx.tok == AsciiLex::TIdent && lx.text == "a") {
                if (!lx.next() || lx.tok != AsciiLex::TColon) {
                    why = "'a' sem ':' no array '" + node.name + "'";
                    return false;
                }
                if (!lx.next()) { why = lx.why; return false; }
            }
            Prop pv;
            pv.t = 'a';
            while (lx.tok == AsciiLex::TNum) {
                pv.dArr.push_back(lx.num);
                pv.iArr.push_back(lx.inum);
                if (pv.dArr.size() > kMaxArrayBytes / sizeof(double)) {
                    why = "array ASCII acima do orçamento";
                    return false;
                }
                if (!lx.next()) { why = lx.why; return false; }
                if (lx.tok == AsciiLex::TComma) {
                    if (!lx.next()) { why = lx.why; return false; }
                }
            }
            if (lx.tok != AsciiLex::TRBrace) {
                why = "array '" + node.name + "' sem '}'";
                return false;
            }
            if (!lx.next()) { why = lx.why; return false; }
            // o array É a prop do nó (a MESMA forma do binário)
            node.props.push_back(std::move(pv));
        }
        if (lx.tok == AsciiLex::TLBrace) {
            if (!lx.next()) { why = lx.why; return false; }
            if (!asciiParseNodes(lx, node, why, depth + 1)) return false;
            if (lx.tok != AsciiLex::TRBrace) {
                why = "esperava '}' para fechar '" + node.name + "'";
                return false;
            }
            if (!lx.next()) { why = lx.why; return false; }
        }
        parent.children.push_back(std::move(node));
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// 3) A CAMINHADA — Objects + Connections → GltfModel
// ---------------------------------------------------------------------------
namespace {

constexpr double kKTimePerSecond = 46186158000.0;
constexpr f32 kDegToRad = 0.017453292519943295f;

std::string stripObjName(const char* s) {
    std::string n = s != nullptr ? s : "";
    const size_t pos = n.find("::");
    return pos == std::string::npos ? n : n.substr(pos + 2);
}

struct Conn {
    std::int64_t src = 0;
    std::int64_t dst = 0;
    std::string prop;
    bool op = false;
};

struct Obj {
    const FbxNode* n = nullptr;
    std::int64_t id = 0;
    std::string name;   // limpo (sem «Model::»)
    std::string type;   // «Mesh», «LimbNode», «Cluster», ...
};

// um cluster de pele: joint + índices + pesos + inverseBind
struct Cluster {
    const Obj* joint = nullptr;
    std::vector<std::int64_t> idxs;
    std::vector<double> wts;
    Mat4 ibm = Mat4::identity();
};

struct Walker {
    ParseOut& out;
    std::string& err;
    std::map<std::int64_t, Obj> objs;
    std::vector<Conn> conns;
    // geoId → os clusters (a ordem DO FICHEIRO — os skinJoints indexam-na)
    std::map<std::int64_t, std::vector<Cluster>> skinByGeo;
    // a ordem de criação dos GltfNodes (Models) — id → índice
    std::map<std::int64_t, i32> nodeOfId;

    explicit Walker(ParseOut& o, std::string& e) : out(o), err(e) {}

    std::vector<const Conn*> connsOf(std::int64_t id, bool asSrc) const {
        std::vector<const Conn*> r;
        for (const Conn& c : conns) {
            if (asSrc ? c.src == id : c.dst == id) r.push_back(&c);
        }
        return r;
    }
    // o objeto pelo id E pelo NOME do registo («Geometry»/«Model»/...)
    const Obj* findObj(std::int64_t id, const char* kind) const {
        const auto it = objs.find(id);
        if (it == objs.end()) return nullptr;
        if (kind != nullptr && it->second.n->name != kind) return nullptr;
        return &it->second;
    }
    const Obj* parentModel(std::int64_t id) const {
        for (const Conn* c : connsOf(id, true)) {
            if (c->op) continue;
            if (const Obj* m = findObj(c->dst, "Model")) return m;
        }
        return nullptr;
    }

    bool run(const FbxNode& root) {
        // ---- Objects: o inventário ----------------------------------------
        const FbxNode* objects = root.child("Objects");
        if (objects == nullptr) {
            err = "FBX sem a secção Objects (nada a importar?)";
            return false;
        }
        for (const FbxNode& o : objects->children) {
            if (o.props.size() < 2) continue;
            Obj ob;
            ob.n = &o;
            ob.id = propI(o, 0);
            ob.name = stripObjName(propS(o, 1));
            ob.type = o.props.size() > 2 ? propS(o, 2) : "";
            objs[ob.id] = ob;
            // os avisos do que fica FORA (nunca silêncio — o §3 da F0)
            if (o.name == "Camera") ++out.ignored.cameras;
            if (o.name == "Light") ++out.ignored.lights;
            if (o.name == "Video") ++out.ignored.textures;
            if (o.name == "NodeAttribute" && ob.type == "Shape") {
                ++out.ignored.blendShapes;
            }
        }
        // ---- Connections --------------------------------------------------
        if (const FbxNode* cn = root.child("Connections")) {
            for (const FbxNode& c : cn->children) {
                if (c.name != "C" || c.props.size() < 3) continue;
                Conn cc;
                cc.op = c.props[0].str == "OP";
                cc.src = c.props[1].inum;
                cc.dst = c.props[2].inum;
                if (c.props.size() > 3) cc.prop = c.props[3].str;
                conns.push_back(std::move(cc));
            }
        }
        GltfModel& model = out.model;
        // ---- os nós: UM GltfNode por Model --------------------------------
        for (const auto& kv : objs) {
            const Obj& ob = kv.second;
            if (ob.n->name != "Model") continue;
            GltfNode gn;
            gn.name = ob.name.empty() ? "fbx_node" : ob.name;
            readTrs(*ob.n, gn);
            model.nodes.push_back(gn);
            nodeOfId[ob.id] = static_cast<i32>(model.nodes.size() - 1);
        }
        // os pais: OO Model(filho)→Model(pai)
        for (const auto& kv : objs) {
            const Obj& ob = kv.second;
            if (ob.n->name != "Model") continue;
            const i32 childIdx = nodeOfId[ob.id];
            if (const Obj* par = parentModel(ob.id)) {
                const auto pit = nodeOfId.find(par->id);
                if (pit != nodeOfId.end() && pit->second != childIdx) {
                    model.nodes[static_cast<size_t>(childIdx)].parent =
                        pit->second;
                }
            }
        }
        // ---- as malhas: Model(Mesh) → Geometry → MeshData -----------------
        for (const auto& kv : objs) {
            const Obj& ob = kv.second;
            if (ob.n->name != "Model" || ob.type != "Mesh") continue;
            const Obj* geo = geometryOf(ob.id);
            i32 meshIdx = -1;
            if (geo != nullptr) {
                const Obj* mat = materialOf(geo->id, ob.id);
                if (!buildMesh(*geo, mat, model, meshIdx)) return false;
            }
            model.nodes[static_cast<size_t>(nodeOfId[ob.id])].mesh = meshIdx;
        }
        if (model.meshes.empty()) {
            err = "FBX sem malha trianguável no subconjunto (câmaras/luzes/"
                  "NURBS não importam; .obj e .glb seguem para a geometria)";
            return false;
        }
        // ---- a PELE + os CLIPS --------------------------------------------
        if (!buildSkins(model)) return false;
        if (!buildAnims(model)) return false;
        return true;
    }

    // o TRS de um Model (Properties70/60 OU os filhos Lcl* diretos)
    void readTrs(const FbxNode& model, GltfNode& gn) const {
        const FbxNode* src = model.child("Properties70");
        if (src == nullptr) src = model.child("Properties60");
        Vec3 t{0.0f, 0.0f, 0.0f}, r{0.0f, 0.0f, 0.0f}, s{1.0f, 1.0f, 1.0f};
        if (src != nullptr) {
            for (const FbxNode& p : src->children) {
                if (p.name != "P" || p.props.size() < 5) continue;
                const std::string key = p.props[1].str;
                const double a = p.props[4].num;
                const double b = p.props.size() > 5 ? p.props[5].num : 0.0;
                const double c = p.props.size() > 6 ? p.props[6].num : 0.0;
                if (key == "Lcl Translation") {
                    t = Vec3{(f32)a, (f32)b, (f32)c};
                } else if (key == "Lcl Rotation") {
                    r = Vec3{(f32)a, (f32)b, (f32)c};
                } else if (key == "Lcl Scaling") {
                    s = Vec3{(f32)a, (f32)b, (f32)c};
                } else if (key == "RotationOrder" && a != 0.0) {
                    // eEulerXYZ (0) é o default; outra ordem AVISA
                    ++out.ignored.mappingSkip;
                }
            }
        } else {
            if (const std::vector<double>* v = childDArr(model, "LclTranslation"))
                t = Vec3{(f32)(*v)[0], (f32)(*v)[1], (f32)(*v)[2]};
            if (const std::vector<double>* v = childDArr(model, "LclRotation"))
                r = Vec3{(f32)(*v)[0], (f32)(*v)[1], (f32)(*v)[2]};
            if (const std::vector<double>* v = childDArr(model, "LclScaling"))
                s = Vec3{(f32)(*v)[0], (f32)(*v)[1], (f32)(*v)[2]};
        }
        gn.translation = t;
        gn.rotation = Quat::fromEuler(r.x * kDegToRad, r.y * kDegToRad,
                                      r.z * kDegToRad);
        gn.scale = s;
    }

    // a geometria ligada a um Model (OO com um registo «Geometry»)
    const Obj* geometryOf(std::int64_t modelId) const {
        for (const Conn* c : connsOf(modelId, false)) {
            if (const Obj* g = findObj(c->src, "Geometry")) {
                if (g->type == "Mesh" || g->type.empty()) return g;
            }
        }
        return nullptr;
    }

    // o PRIMEIRO material ligado à geometria/modelo (extra conta o aviso)
    const Obj* materialOf(std::int64_t geoId, std::int64_t modelId) const {
        const Obj* first = nullptr;
        int seen = 0;
        for (const std::int64_t anchor : {geoId, modelId}) {
            if (anchor == 0) continue;
            for (const Conn* c : connsOf(anchor, false)) {
                if (const Obj* m = findObj(c->src, "Material")) {
                    ++seen;
                    if (first == nullptr) first = m;
                }
            }
            for (const Conn* c : connsOf(anchor, true)) {
                if (const Obj* m = findObj(c->dst, "Material")) {
                    ++seen;
                    if (first == nullptr) first = m;
                }
            }
        }
        if (seen > 1) {
            out.ignored.materialsExtra +=
                static_cast<std::uint32_t>(seen - 1);
        }
        return first;
    }

    // ---- a construção da malha (triangulação em leque) -------------------
    bool buildMesh(const Obj& geo, const Obj* material, GltfModel& model,
                   i32& meshIdxOut) {
        const FbxNode& g = *geo.n;
        const std::vector<double>* vts = childDArr(g, "Vertices");
        const std::vector<std::int64_t>* pvi =
            childIArr(g, "PolygonVertexIndex");
        if (vts == nullptr || pvi == nullptr ||
            vts->size() < 9 || pvi->size() < 3) {
            err = "geometria FBX sem Vertices/PolygonVertexIndex";
            return false;
        }
        if (vts->size() / 3 > 65535) {
            err = "geometria FBX acima do teto de 65535 vértices do caminho "
                  "fundido (o subconjunto F2 materializa; o glTF dividido "
                  "por nós é o caminho para modelos maiores)";
            return false;
        }
        MeshData md;
        const std::string matName =
            material ? (material->name.empty() ? "default" : material->name)
                     : "default";
        // normais/UV do subconjunto (Direct · ByPolygonVertex · ByVertice)
        const std::vector<double>* nrms = nullptr;
        bool nrmByVertex = false;
        if (const FbxNode* le = g.child("LayerElementNormal")) {
            const std::string mapping = childStr(*le, "MappingInformationType");
            const std::string ref = childStr(*le, "ReferenceInformationType");
            if ((mapping == "ByVertice" || mapping == "ByVertex" ||
                 mapping == "ByPolygonVertex") &&
                ref.find("IndexToDirect") == std::string::npos) {
                nrms = childDArr(*le, "Normals");
                nrmByVertex = mapping != "ByPolygonVertex";
            } else {
                ++out.ignored.mappingSkip;
            }
        }
        const std::vector<double>* uvs = nullptr;
        bool uvByVertex = false;
        if (const FbxNode* le = g.child("LayerElementUV")) {
            const std::string mapping = childStr(*le, "MappingInformationType");
            const std::string ref = childStr(*le, "ReferenceInformationType");
            if ((mapping == "ByVertice" || mapping == "ByVertex" ||
                 mapping == "ByPolygonVertex") &&
                ref.find("IndexToDirect") == std::string::npos) {
                uvs = childDArr(*le, "UV");
                uvByVertex = mapping != "ByPolygonVertex";
            } else {
                ++out.ignored.mappingSkip;
            }
        }
        const size_t nv = vts->size() / 3;
        md.vertices.resize(nv);
        for (size_t i = 0; i < nv; ++i) {
            Vertex v;
            v.pos = Vec3{(f32)(*vts)[i * 3], (f32)(*vts)[i * 3 + 1],
                         (f32)(*vts)[i * 3 + 2]};
            v.normal = Vec3{0.0f, 1.0f, 0.0f};
            v.uv = Vec2{0.0f, 0.0f};
            if (nrms != nullptr && nrmByVertex && nrms->size() >= nv * 3) {
                v.normal = Vec3{(f32)(*nrms)[i * 3], (f32)(*nrms)[i * 3 + 1],
                                (f32)(*nrms)[i * 3 + 2]};
            }
            if (uvs != nullptr && uvByVertex && uvs->size() >= nv * 2) {
                v.uv = Vec2{(f32)(*uvs)[i * 2], (f32)(*uvs)[i * 2 + 1]};
            }
            md.vertices[i] = v;
        }
        // os cantos: ByPolygonVertex aplica por CANTO (a aproximação do
        // subconjunto: o ÚLTIMO canto visto do vértice ganha)
        size_t corner = 0;
        std::vector<bool> cornerSeen(nv, false);
        std::vector<u16> poly;
        MeshData::Group grp;
        grp.material = matName;
        grp.firstIndex = 0;
        grp.indexCount = 0;
        auto flushPoly = [&]() {
            if (poly.size() < 3) {
                poly.clear();
                return;
            }
            for (size_t k = 1; k + 1 < poly.size(); ++k) {
                md.indices.push_back(poly[0]);
                md.indices.push_back(poly[k]);
                md.indices.push_back(poly[k + 1]);
                grp.indexCount += 3;
            }
            poly.clear();
        };
        for (const std::int64_t raw : *pvi) {
            u16 idx = raw < 0 ? static_cast<u16>(-(raw + 1))   // ~i == -i-1
                              : static_cast<u16>(raw);
            if (idx >= nv) continue;   // índice fora — salta honesto
            poly.push_back(idx);
            if (raw < 0) {
                if (nrms != nullptr && !nrmByVertex &&
                    corner < nrms->size() / 3 && !cornerSeen[idx]) {
                    md.vertices[idx].normal =
                        Vec3{(f32)(*nrms)[corner * 3],
                             (f32)(*nrms)[corner * 3 + 1],
                             (f32)(*nrms)[corner * 3 + 2]};
                    cornerSeen[idx] = true;
                }
                if (uvs != nullptr && !uvByVertex &&
                    corner < uvs->size() / 2 && !cornerSeen[idx]) {
                    md.vertices[idx].uv =
                        Vec2{(f32)(*uvs)[corner * 2],
                             (f32)(*uvs)[corner * 2 + 1]};
                }
                ++corner;
                flushPoly();
            }
        }
        if (md.indices.empty()) {
            err = "geometria FBX sem triângulos (PolygonVertexIndex?)";
            return false;
        }
        md.groups.push_back(grp);
        // o material POR NOME na tabela do modelo (a via do merge)
        i32 matIdx = -1;
        if (material != nullptr) {
            GltfMaterial gm;
            fillMaterial(*material, gm);
            for (size_t i = 0; i < model.materials.size(); ++i) {
                if (model.materials[i].name == gm.name) {
                    matIdx = static_cast<i32>(i);
                    break;
                }
            }
            if (matIdx < 0) {
                model.materials.push_back(gm);
                matIdx = static_cast<i32>(model.materials.size() - 1);
            }
        }
        model.meshes.push_back(std::move(md));
        model.meshMaterial.push_back(matIdx);
        meshIdxOut = static_cast<i32>(model.meshes.size() - 1);
        return true;
    }

    // a cor diffuse → baseColor (o PBR fica neutro — documentado)
    void fillMaterial(const Obj& mat, GltfMaterial& gm) const {
        gm.name = mat.name.empty() ? "default" : mat.name;
        gm.metallic = 0.0f;
        gm.roughness = 1.0f;
        const FbxNode* p70 = mat.n->child("Properties70");
        if (p70 == nullptr) p70 = mat.n->child("Properties60");
        if (p70 == nullptr) return;
        for (const FbxNode& p : p70->children) {
            if (p.name != "P" || p.props.size() < 5) continue;
            const std::string key = p.props[1].str;
            if (key == "DiffuseColor" || key == "Diffuse Color") {
                gm.baseColor[0] = static_cast<f32>(p.props[4].num);
                gm.baseColor[1] =
                    static_cast<f32>(p.props.size() > 5 ? p.props[5].num : 0.0);
                gm.baseColor[2] =
                    static_cast<f32>(p.props.size() > 6 ? p.props[6].num : 0.0);
                gm.baseColor[3] = 1.0f;
            }
        }
    }

    // ---- a PELE: Skin→Clusters→LimbNodes → skinJoints + GltfSkin --------
    bool buildSkins(GltfModel& model) {
        bool any = false;
        for (size_t mi = 0; mi < model.meshes.size(); ++mi) {
            // o geo que produziu ESTA malha (a ordem de criação bate com a
            // ordem dos Models Mesh — cada geo alimenta a malha seguinte)
            if (applySkinToMesh(mi, model)) any = true;
        }
        if (!any) return true;
        return collectSkin(model);
    }

    bool applySkinToMesh(size_t meshIdx, GltfModel& model) {
        MeshData& md = model.meshes[meshIdx];
        // a geometria desta malha: o Model Mesh cuja ordem bate
        std::int64_t geoId = 0;
        {
            size_t seen = 0;
            for (const auto& kv : objs) {
                const Obj& ob = kv.second;
                if (ob.n->name != "Model" || ob.type != "Mesh") continue;
                const Obj* geo = geometryOf(ob.id);
                if (geo == nullptr) continue;
                if (seen == meshIdx) {
                    geoId = geo->id;
                    break;
                }
                ++seen;
            }
        }
        if (geoId == 0) return false;
        const Obj* skin = nullptr;
        for (const Conn* c : connsOf(geoId, false)) {
            if (const Obj* d = findObj(c->src, "Deformer")) {
                if (d->type == "Skin") { skin = d; break; }
            }
        }
        if (skin == nullptr) return false;
        std::vector<Cluster> clusters;
        for (const Conn* c : connsOf(skin->id, false)) {
            const Obj* cl = findObj(c->src, "Deformer");
            if (cl == nullptr || cl->type != "Cluster") continue;
            Cluster cd;
            for (const Conn* jm : connsOf(cl->id, false)) {
                if (const Obj* m = findObj(jm->src, "Model")) {
                    if (m->type == "LimbNode" || m->type == "Limb" ||
                        m->type == "Root") {
                        cd.joint = m;
                        break;
                    }
                }
            }
            if (cd.joint == nullptr) {
                ++out.ignored.clustersNoJoint;
                continue;
            }
            if (const std::vector<std::int64_t>* ix = childIArr(*cl->n, "Indexes")) {
                cd.idxs = *ix;
            }
            if (const std::vector<double>* wt = childDArr(*cl->n, "Weights")) {
                cd.wts = *wt;
            }
            if (const std::vector<double>* tf = childDArr(*cl->n, "Transform")) {
                if (tf->size() >= 16) {
                    for (int r = 0; r < 16; ++r) {
                        cd.ibm.m[r] = (f32)(*tf)[r];
                    }
                }
            }
            clusters.push_back(std::move(cd));
        }
        if (clusters.empty()) return false;
        // as influências por vértice (>4: as menores caem + aviso + renorm)
        const size_t nv = md.vertices.size();
        std::vector<std::vector<std::pair<double, size_t>>> infl(nv);
        for (size_t ci = 0; ci < clusters.size(); ++ci) {
            const Cluster& cd = clusters[ci];
            const size_t n = std::min(cd.idxs.size(), cd.wts.size());
            for (size_t k = 0; k < n; ++k) {
                const std::int64_t v = cd.idxs[k];
                if (v < 0 || v >= static_cast<std::int64_t>(nv)) continue;
                if (cd.wts[k] <= 0.0) continue;
                infl[static_cast<size_t>(v)].emplace_back(cd.wts[k], ci);
            }
        }
        md.skinJoints.assign(nv * 4, 0);
        md.skinWeights.assign(nv * 4, 0.0f);
        for (size_t v = 0; v < nv; ++v) {
            auto& iv = infl[v];
            std::sort(iv.begin(), iv.end(),
                      [](const std::pair<double, size_t>& a,
                         const std::pair<double, size_t>& b) {
                          return a.first > b.first;
                      });
            if (iv.size() > 4) {
                out.ignored.weightsExtra +=
                    static_cast<std::uint32_t>(iv.size() - 4);
                iv.resize(4);
            }
            double total = 0.0;
            for (const auto& p : iv) total += p.first;
            if (total <= 0.0) continue;
            for (size_t c = 0; c < 4 && c < iv.size(); ++c) {
                md.skinJoints[v * 4 + c] = static_cast<u8>(iv[c].second);
                md.skinWeights[v * 4 + c] = (f32)(iv[c].first / total);
            }
        }
        skinByGeo[geoId] = std::move(clusters);
        return true;
    }

    // a GltfSkin (joints pais-primeiro + ibm + origToJoint)
    bool collectSkin(GltfModel& model) {
        // os joints em ordem de FICHEIRO (o índice dos skinJoints)
        std::vector<const Obj*> fileJoints;
        std::map<const Obj*, size_t> filePos;
        std::map<const Obj*, Mat4> fileIbm;
        for (const auto& kv : skinByGeo) {
            for (const Cluster& cd : kv.second) {
                if (filePos.find(cd.joint) == filePos.end()) {
                    filePos[cd.joint] = fileJoints.size();
                    fileJoints.push_back(cd.joint);
                    fileIbm[cd.joint] = cd.ibm;
                }
            }
        }
        if (fileJoints.empty()) return true;
        if (fileJoints.size() > kMaxJoints) {
            err = "pele FBX acima do cap de 128 joints do UBO";
            return false;
        }
        // o reordenado PAIS-PRIMEIRO (o iterativo de sempre)
        std::vector<const Obj*> ordered;
        std::set<const Obj*> done;
        bool progressed = true;
        while (ordered.size() < fileJoints.size() && progressed) {
            progressed = false;
            for (const Obj* j : fileJoints) {
                if (done.count(j) != 0) continue;
                const Obj* par = parentModel(j->id);
                if (par == nullptr || done.count(par) != 0 ||
                    filePos.find(par) == filePos.end()) {
                    ordered.push_back(j);
                    done.insert(j);
                    progressed = true;
                }
            }
        }
        for (const Obj* j : fileJoints) {
            if (done.count(j) == 0) ordered.push_back(j);   // ciclo — entra
        }
        GltfSkin gs;
        gs.name = "fbx_skin";
        gs.nodeToJoint.assign(model.nodes.size(), -1);
        std::map<const Obj*, i32> jointIdx;
        for (const Obj* j : ordered) {
            GltfJoint gj;
            gj.name = j->name.empty() ? "joint" : j->name;
            const i32 ni = nodeOfId.count(j->id) != 0 ? nodeOfId[j->id] : -1;
            if (ni >= 0 && ni < static_cast<i32>(model.nodes.size())) {
                gj.pos = model.nodes[static_cast<size_t>(ni)].translation;
                gj.rot = model.nodes[static_cast<size_t>(ni)].rotation;
                gj.scale = model.nodes[static_cast<size_t>(ni)].scale;
                gs.nodeToJoint[static_cast<size_t>(ni)] =
                    static_cast<i32>(gs.joints.size());
            }
            const Obj* par = parentModel(j->id);
            if (par != nullptr && jointIdx.count(par) != 0) {
                gj.parent = jointIdx[par];
            }
            gj.inverseBind =
                fileIbm.count(j) != 0 ? fileIbm[j] : Mat4::identity();
            jointIdx[j] = static_cast<i32>(gs.joints.size());
            gs.joints.push_back(gj);
        }
        // o origToJoint (os skinJoints indexam a ordem DE FICHEIRO)
        gs.origToJoint.assign(fileJoints.size(), -1);
        for (size_t k = 0; k < fileJoints.size(); ++k) {
            const auto it = jointIdx.find(fileJoints[k]);
            if (it != jointIdx.end()) gs.origToJoint[k] = it->second;
        }
        model.skins.push_back(std::move(gs));
        return true;
    }

    // ---- os CLIPS: Stack→Layer→CurveNode→Curve ---------------------------
    bool buildAnims(GltfModel& model) {
        for (const auto& kv : objs) {
            const Obj& ob = kv.second;
            if (ob.n->name != "AnimationStack") continue;
            GltfAnimation ga;
            ga.name = ob.name.empty() ? "fbx_clip" : ob.name;
            const Obj* layer = nullptr;
            for (const Conn* c : connsOf(ob.id, false)) {
                if (const Obj* l = findObj(c->src, "AnimationLayer")) {
                    if (layer == nullptr) {
                        layer = l;
                    } else {
                        ++out.ignored.animLayersExtra;
                    }
                }
            }
            if (layer == nullptr) continue;
            for (const Conn* cn : connsOf(layer->id, false)) {
                const Obj* cnode = findObj(cn->src, "AnimationCurveNode");
                if (cnode == nullptr) continue;
                // o alvo: OP ao Model com a propriedade (Lcl Translation &c)
                const Obj* target = nullptr;
                std::string prop;
                for (const Conn* t : connsOf(cnode->id, true)) {
                    if (!t->op) continue;
                    if (const Obj* m = findObj(t->dst, "Model")) {
                        target = m;
                        prop = t->prop;
                        break;
                    }
                }
                if (target == nullptr) continue;
                GltfAnimChannel::Path path;
                if (prop == "T" || prop == "Lcl Translation") {
                    path = GltfAnimChannel::Path::Translation;
                } else if (prop == "R" || prop == "Lcl Rotation") {
                    path = GltfAnimChannel::Path::Rotation;
                } else if (prop == "S" || prop == "Lcl Scaling") {
                    path = GltfAnimChannel::Path::Scale;
                } else {
                    continue;   // Visibility &c. — fora do subconjunto
                }
                // as curvas x/y/z: OP da AnimationCurve ao CurveNode
                std::vector<double> tx, vx, vy, vz;
                size_t nkeys = 0;
                for (const Conn* ac : connsOf(cnode->id, false)) {
                    if (!ac->op) continue;
                    const Obj* curve = findObj(ac->src, "AnimationCurve");
                    if (curve == nullptr) continue;
                    const std::vector<std::int64_t>* kt =
                        childIArr(*curve->n, "KeyTime");
                    const std::vector<double>* kv =
                        childDArr(*curve->n, "KeyValueFloat");
                    if (kt == nullptr || kv == nullptr || kt->empty()) continue;
                    if (ac->prop == "x") {
                        for (const std::int64_t t : *kt) {
                            tx.push_back((double)t / kKTimePerSecond);
                        }
                        vx = *kv;
                        nkeys = std::max(nkeys, vx.size());
                    } else if (ac->prop == "y") {
                        vy = *kv;
                        nkeys = std::max(nkeys, vy.size());
                    } else if (ac->prop == "z") {
                        vz = *kv;
                        nkeys = std::max(nkeys, vz.size());
                    }
                }
                if (tx.empty() || vx.empty()) continue;
                // monta o sampler (rotação vira quat — euler-lossy do 0.8.0)
                GltfAnimSampler s;
                s.components =
                    path == GltfAnimChannel::Path::Rotation ? 4 : 3;
                s.interp = GltfAnimSampler::kInterpLinear;
                for (size_t i = 0; i < tx.size() && i < vx.size(); ++i) {
                    s.times.push_back((f32)tx[i]);
                    const double x = vx[i];
                    const double y = i < vy.size() ? vy[i] : 0.0;
                    const double z = i < vz.size() ? vz[i] : 0.0;
                    if (path == GltfAnimChannel::Path::Rotation) {
                        const Quat q = Quat::fromEuler(
                            (f32)x * kDegToRad, (f32)y * kDegToRad,
                            (f32)z * kDegToRad);
                        s.values.push_back(q.x);
                        s.values.push_back(q.y);
                        s.values.push_back(q.z);
                        s.values.push_back(q.w);
                    } else {
                        s.values.push_back((f32)x);
                        s.values.push_back((f32)y);
                        s.values.push_back((f32)z);
                    }
                }
                if (s.times.empty()) continue;
                ga.samplers.push_back(std::move(s));
                GltfAnimChannel ch;
                const auto it = nodeOfId.find(target->id);
                ch.node = it != nodeOfId.end() ? it->second : -1;
                ch.path = path;
                ch.sampler = static_cast<i32>(ga.samplers.size() - 1);
                ga.channels.push_back(ch);
                (void)nkeys;
            }
            if (!ga.samplers.empty()) {
                model.animations.push_back(std::move(ga));
            }
        }
        return true;
    }
};

}  // namespace

// ---------------------------------------------------------------------------
// 4) A API PÚBLICA — o despacho binário/ASCII
// ---------------------------------------------------------------------------
bool parseFbxBinary(const std::uint8_t* data, size_t len, ParseOut& out,
                    std::string& err) {
    if (data == nullptr || len < 27) {
        err = "FBX binário curto demais (nem o cabeçalho cabe)";
        return false;
    }
    // o magic: «Kaydara FBX Binary  \x1A\x00» + versão u32
    if (std::memcmp(data, kMagicBin, 20) != 0 || data[20] != 0x1A ||
        data[21] != 0x00) {
        err = "o magic FBX binário não bate (não é um .fbx binário?)";
        return false;
    }
    std::uint32_t version = 0;
    std::memcpy(&version, data + 22, 4);
    out.version = version;
    if (version < 7100) {
        err = "FBX binário 6.x (versão " + std::to_string(version) +
              ") — fora do subconjunto F2 (7.1+); reexporta como FBX 7.x "
              "ASCII ou binário";
        return false;
    }
    if (version > 7700) {
        err = "FBX binário versão " + std::to_string(version) +
              " — desconhecida do subconjunto F2 (7.1..7.7)";
        return false;
    }
    const bool wide = version >= 7500;   // 7.5+: registos de 64 bits
    BinReader br{data, len, 22 + 4, {}};
    FbxNode root;
    std::string why;
    // os registos de topo até o NULL record (o rodapé segue — ignorado)
    while (br.pos < br.len) {
        FbxNode n;
        bool isNull = false;
        if (!readNode(br, wide, n, isNull, why, 0)) {
            err = "FBX binário malformado: " + (why.empty() ? "?" : why);
            return false;
        }
        if (isNull) break;   // o NULL de topo — o rodapé fica fora
        if (root.children.size() > kMaxNodes) {
            err = "FBX com mais registos de topo que o orçamento";
            return false;
        }
        root.children.push_back(std::move(n));
    }
    Walker w(out, err);
    if (!w.run(root)) return false;
    return true;
}

bool parseFbxAscii(const char* data, size_t len, ParseOut& out,
                   std::string& err) {
    AsciiLex lx{data, data + len, {}};
    if (!lx.next()) {
        err = "FBX ASCII ilegível: " + (lx.why.empty() ? "?" : lx.why);
        return false;
    }
    FbxNode root;
    std::string why;
    if (!asciiParseNodes(lx, root, why, 0)) {
        err = "FBX ASCII malformado: " + (why.empty() ? "?" : why);
        return false;
    }
    // a versão: FBXHeaderExtension → FBXVersion
    out.ascii = true;
    if (const FbxNode* hdr = root.child("FBXHeaderExtension")) {
        if (const FbxNode* v = hdr->child("FBXVersion")) {
            if (!v->props.empty()) out.version = (std::uint32_t)v->props[0].num;
        }
    }
    if (out.version != 0 && out.version < 7100) {
        err = "FBX ASCII 6.x — fora do subconjunto F2 (7.x)";
        return false;
    }
    Walker w(out, err);
    if (!w.run(root)) return false;
    return true;
}

bool parseFbxAny(const std::uint8_t* data, size_t len, ParseOut& out,
                 std::string& err) {
    if (data == nullptr || len < 8) {
        err = "ficheiro curto demais para ser FBX";
        return false;
    }
    if (std::memcmp(data, kMagicBin, 20) == 0) {
        return parseFbxBinary(data, len, out, err);
    }
    // o ASCII: começa por «;» (comentário) ou «FBX...» — bytes legíveis
    if (data[0] == ';' || data[0] == 'F' || data[0] == 'f') {
        return parseFbxAscii(reinterpret_cast<const char*>(data), len, out,
                             err);
    }
    err = "não é um FBX conhecido (binário «Kaydara» nem ASCII)";
    return false;
}

}  // namespace fbx
}  // namespace vv
