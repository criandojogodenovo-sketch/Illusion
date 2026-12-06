// editor-bridge/VoniReflect.cpp — o ADAPTADOR da tabela do Inspector para
// a linguagem V.ONI (1.2.25 · o adendo do Bloco F). A FONTE ÚNICA é o
// ComponentProps (a tabela da 1.2.13): o registo de componentes vem do
// compDescOf, a instância do componentByName, a defesa do pd.write e o
// pós-escrita do afterSet — ZERO lógica duplicada (o R-078 continua a
// aferir o trio contra a MESMA tabela; este ficheiro é só a conversão do
// protocolo «%.4g»/«sim»/«a,b,c» para os tipos da linguagem).
#include "editor-bridge/VoniReflect.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/Json.h"
#include "core/Scene.h"
#include "core/Tic.h"
#include "editor-bridge/ComponentProps.h"

namespace vv {
namespace bridge {
namespace {

// o protocolo da tabela é TEXTO ("%.4g" · "sim"/"não" · "a,b,c(,d)") —
// a linguagem quer valores tipados. O parse é o espelho EXATO dos
// formatadores do ComponentProps (fmtNum/readBool/readVec3/readVec4).
bool parseNum(const std::string& s, f64& out) {
    char* fim = nullptr;
    out = std::strtod(s.c_str(), &fim);
    return fim != nullptr && *fim == '\0' && std::isfinite(out);
}

// "a,b,c(,d)" → até 4 floats (o readVec3/readVec4 da tabela)
bool parseVec(const std::string& s, f32* v, int want) {
    std::string tok;
    int n = 0;
    for (size_t i = 0; i <= s.size() && n < want; ++i) {
        if (i == s.size() || s[i] == ',') {
            f64 x = 0;
            if (!parseNum(tok, x)) return false;
            v[n++] = static_cast<f32>(x);
            tok.clear();
        } else {
            tok += s[i];
        }
    }
    return n == want;
}

// voni::Value → o Json TIPADO que o pd.write espera (o writeF32 quer
// Number, o writeBool quer Bool, o writeStr quer String, o writeVec3/4
// quer Array de Numbers — os MESMOS contratos da bridge)
bool valueToJson(const voni::Value& v, const PropDesc& pd, Json& out) {
    using voni::Type;
    switch (pd.type) {
        case PType::Num:
            if (v.t == Type::Num) { out = Json::makeNumber(v.n); return true; }
            if (v.t == Type::Int) {
                out = Json::makeNumber(static_cast<f64>(v.i));
                return true;
            }
            return false;
        case PType::Bool:
            if (v.t == Type::Bool) { out = Json::makeBool(v.b); return true; }
            return false;
        case PType::Str:
        case PType::Choice:
        case PType::Asset:
            if (v.t == Type::Txt) { out = Json::makeString(v.s); return true; }
            return false;
        case PType::Vec: {
            if (pd.vecN == 3 && v.t == Type::Vec3) {
                Json arr = Json::makeArray();
                for (int i = 0; i < 3; ++i) {
                    arr.addItem(Json::makeNumber(v.v3[i]));
                }
                out = std::move(arr);
                return true;
            }
            // o vec4 (RGBA) escreve-se como Texto "r,g,b,a" — a linguagem
            // não tem Vec4 e um Vec3 mudaria o alfa em silêncio (nunca)
            if (pd.vecN == 4 && v.t == Type::Txt) {
                f32 c[4];
                if (!parseVec(v.s, c, 4)) return false;
                Json arr = Json::makeArray();
                for (int i = 0; i < 4; ++i) {
                    arr.addItem(Json::makeNumber(c[i]));
                }
                out = std::move(arr);
                return true;
            }
            return false;
        }
    }
    return false;
}

// a prop pela tabela (o MESMO lookup do setComponentPropValue — a ponte
// entre o id canónico e o PropDesc; nullptr = não existe NA TABELA)
const PropDesc* propOf(const CompDesc& d, const char* prop) {
    for (u16 i = 0; i < d.nProps; ++i) {
        if (std::strcmp(d.props[i].id, prop) == 0) return &d.props[i];
    }
    return nullptr;
}

std::string tipoDaTabela(PType t, u8 vecN) {
    switch (t) {
        case PType::Num:    return "Num (número)";
        case PType::Bool:   return "Bool (sim/não)";
        case PType::Str:    return "Texto";
        case PType::Choice: return "Texto (o id da escolha)";
        case PType::Asset:  return "Texto (o caminho do asset)";
        case PType::Vec:
            return vecN == 4 ? "Texto \"r,g,b,a\" (a cor RGBA)"
                             : "Vec3 (x,y,z)";
    }
    return "?";
}

} // namespace

bool compPropGetVoni(Scene& s, Tic& t, const char* comp, const char* prop,
                     voni::Value& out, std::string& err) {
    const CompDesc* d = compDescOf(comp);
    if (d == nullptr) {
        err = std::string("o componente '") + comp +
              "' não faz parte da tabela do Inspector (os nomes são os do "
              "registo: AguaComp, AudioPlayer, Control… — veja a Docs)";
        return false;
    }
    void* inst = componentByName(s.components(), t.handle, comp);
    if (inst == nullptr) {
        err = "o TIC '" + std::string(t.name) + "' não tem o componente '" +
              comp + "' (attach(\"" + std::string(t.name) + "\", \"" + comp +
              "\") primeiro)";
        return false;
    }
    const PropDesc* pd = propOf(*d, prop);
    if (pd == nullptr) {
        err = std::string("a prop '") + prop + "' não existe em '" + comp +
              "' (a tabela do Inspector manda — veja a Docs)";
        return false;
    }
    if (pd->read == nullptr) {
        err = std::string("'") + comp + "." + prop + "' não tem leitura";
        return false;
    }
    const Json j = pd->read(inst);
    const std::string txt = j.type == Json::Type::String ? j.string
                                                          : j.dump();
    switch (pd->type) {
        case PType::Num: {
            f64 n = 0;
            if (!parseNum(txt, n)) {
                err = "o valor lido de '" + std::string(comp) + "." + prop +
                      "' não é um número («" + txt + "»)";
                return false;
            }
            out = voni::Value::ofNum(n);
            return true;
        }
        case PType::Bool:
            out = voni::Value::ofBool(txt == "sim");
            return true;
        case PType::Str:
        case PType::Choice:
        case PType::Asset:
            out = voni::Value::ofTxt(txt);
            return true;
        case PType::Vec: {
            if (pd->vecN == 4) {
                // o RGBA viaja como Texto "r,g,b,a" (a linguagem não tem
                // Vec4 — documentado na entrada do registo)
                out = voni::Value::ofTxt(txt);
                return true;
            }
            f32 c[3] = {0, 0, 0};
            if (!parseVec(txt, c, pd->vecN == 2 ? 2 : 3)) {
                err = "o valor lido de '" + std::string(comp) + "." + prop +
                      "' não é um vetor («" + txt + "»)";
                return false;
            }
            out = voni::Value::ofVec3(c[0], c[1], c[2]);
            return true;
        }
    }
    err = "tipo desconhecido na tabela";
    return false;
}

bool compPropSetVoni(Scene& s, Tic& t, const char* comp, const char* prop,
                     const voni::Value& v, std::string& err) {
    const CompDesc* d = compDescOf(comp);
    if (d == nullptr) {
        err = std::string("o componente '") + comp +
              "' não faz parte da tabela do Inspector (veja a Docs)";
        return false;
    }
    void* inst = componentByName(s.components(), t.handle, comp);
    if (inst == nullptr) {
        err = "o TIC '" + std::string(t.name) + "' não tem o componente '" +
              comp + "' (attach(\"" + std::string(t.name) + "\", \"" + comp +
              "\") primeiro)";
        return false;
    }
    const PropDesc* pd = propOf(*d, prop);
    if (pd == nullptr) {
        err = std::string("a prop '") + prop + "' não existe em '" + comp +
              "' (a tabela do Inspector manda — veja a Docs)";
        return false;
    }
    if (!pd->writable || pd->write == nullptr) {
        err = std::string("'") + comp + "." + prop +
              "' é só de leitura (a tabela marca — o Inspector segue a "
              "mesma regra)";
        return false;
    }
    Json j;
    if (!valueToJson(v, *pd, j)) {
        err = "o valor não serve para '" + std::string(comp) + "." + prop +
              "' — o campo é " + tipoDaTabela(pd->type, pd->vecN) +
              " e veio " + voni::typeName(v.t);
        return false;
    }
    if (!pd->write(inst, j)) {
        err = "a engine recusou escrever '" + std::string(comp) + "." +
              prop + "' com esse valor (a defesa da tabela — os limites " +
              "e o tipo exato estão na Docs do Inspector)";
        return false;
    }
    if (d->afterSet != nullptr) d->afterSet(s, t, inst);
    return true;
}

} // namespace bridge
} // namespace vv
