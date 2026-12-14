// editor-bridge/ComponentProps.cpp — A TABELA DE REFLEXÃO (1.2.13 · a
// fase de paridade do dono).
//
// UMA tabela por componente: os metadados (id/rótulo/tipo/limites/cor), a
// LEITURA (o valor como string do protocolo) e a ESCRITA (a defesa —
// tipos estritos, clamps, re-nascimentos) vivem NO MESMO sítio. A bridge
// PERCORRE a tabela (componentsJson publica; setComponentPropValue
// escreve); o gate R-078 (scripts/check_inspector_props.py) afere o trio
// publicação↔escrita↔serializer CONTRA ESTA TABELA.
//
// A ORDEM das entradas é a ORDEM de publicação do Inspector de sempre
// (byte a byte com a 1.2.12). Os BINDS genéricos (member pointer como
// parâmetro de template) cobrem os campos simples; os especiais (clamps
// inline, switches de enum, shapes.front(), resize() do terreno, clima
// que RE-APLICA ao emissor) têm o seu par read/write AQUI, ao lado dos
// metadados — quem lê a tabela vê o contrato INTEIRO.
#include "editor-bridge/ComponentProps.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "components/AmbientEnvironment.h"
#include "components/AnimationPlayer.h"
#include "components/AudioPlayer.h"
#include "components/BodyComp.h"
#include "components/CameraComp.h"
#include "components/Collider.h"
#include "components/Control.h"
#include "components/DialogComp.h"
#include "components/Environment.h"
#include "components/InputMap.h"
#include "components/Light.h"
#include "components/MeshRenderer.h"
#include "components/NpcComp.h"
#include "components/HealthComp.h"   // 1.3.4 (a linha TPS): a vida
#include "components/ParticleEmitter.h"
#include "components/RopeComp.h"
#include "components/ScriptComp.h"
#include "components/SkeletonComp.h"
#include "components/TerrainComp.h"
#include "components/TouchControls.h"
#include "components/UIRoot.h"
#include "components/VegetationComp.h"
#include "components/WaterComp.h"
#include "components/WindTIC.h"
#include "core/Presets.h"     // applyWeatherToTarget (o pós-escrita do clima)
#include "core/Scene.h"
#include "core/Tic.h"

namespace vv {
namespace bridge {
namespace {

// ---------------------------------------------------------------------------
// os utilitários do protocolo (o MESMO formato de sempre: o valor viaja
// como string — "%.4g" p/ números, "sim/não" p/ bools, "a,b,c" p/ vetores)
// ---------------------------------------------------------------------------
Json pstr(const char* s) {
    Json j;
    j.type = Json::Type::String;
    j.string = s;
    return j;
}
Json pstr(const std::string& s) {
    Json j;
    j.type = Json::Type::String;
    j.string = s;
    return j;
}
std::string fmtNum(double v) {
    char b[48];
    std::snprintf(b, sizeof(b), "%.4g", v);
    return std::string(b);
}

using PGet  = Json (*)(const void*);
using PSet  = bool (*)(void*, const Json&);
using PVis  = bool (*)(const void*);
using PMax  = double (*)(const void*);
using PAfter = void (*)(Scene&, Tic&, void*);

// ---------------------------------------------------------------------------
// os BINDS GENÉRICOS — member pointer como parâmetro de template (C++17):
// o campo liga-se AO TIPO, sem offsets nem macros
// ---------------------------------------------------------------------------
template <class C, f32 C::*M>
Json readF32(const void* c) {
    return pstr(fmtNum(static_cast<double>(static_cast<const C*>(c)->*M)));
}
template <class C, f32 C::*M>
bool writeF32(void* c, const Json& v) {
    if (v.type != Json::Type::Number || !std::isfinite(v.number)) return false;
    static_cast<C*>(c)->*M = static_cast<f32>(v.number);
    return true;
}
template <class C, i32 C::*M>
Json readI32(const void* c) {
    return pstr(fmtNum(static_cast<double>(static_cast<const C*>(c)->*M)));
}
template <class C, i32 C::*M>
bool writeI32(void* c, const Json& v) {
    if (v.type != Json::Type::Number || !std::isfinite(v.number)) return false;
    static_cast<C*>(c)->*M = static_cast<i32>(v.number);
    return true;
}
template <class C, bool C::*M>
Json readBool(const void* c) {
    return pstr(static_cast<const C*>(c)->*M ? "sim" : "não");
}
template <class C, bool C::*M>
bool writeBool(void* c, const Json& v) {
    if (v.type != Json::Type::Bool) return false;
    static_cast<C*>(c)->*M = v.boolean;
    return true;
}
template <class C, std::string C::*M>
Json readStr(const void* c) {
    return pstr(static_cast<const C*>(c)->*M);
}
template <class C, std::string C::*M>
bool writeStr(void* c, const Json& v) {
    if (v.type != Json::Type::String) return false;
    static_cast<C*>(c)->*M = v.string;
    return true;
}
template <class C, f32 (C::*M)[3]>
Json readVec3(const void* c) {
    const f32* a = static_cast<const C*>(c)->*M;
    return pstr(fmtNum(a[0]) + "," + fmtNum(a[1]) + "," + fmtNum(a[2]));
}
template <class C, f32 (C::*M)[3]>
bool writeVec3(void* c, const Json& v) {
    if (v.type != Json::Type::Array || v.items.size() < 3) return false;
    f32* a = static_cast<C*>(c)->*M;
    for (int i = 0; i < 3; ++i) {
        if (v.items[i].type != Json::Type::Number) return false;
        a[i] = static_cast<f32>(v.items[i].number);
    }
    return true;
}
template <class C, f32 (C::*M)[4]>
Json readVec4(const void* c) {
    const f32* a = static_cast<const C*>(c)->*M;
    return pstr(fmtNum(a[0]) + "," + fmtNum(a[1]) + "," + fmtNum(a[2]) +
                "," + fmtNum(a[3]));
}
template <class C, f32 (C::*M)[4]>
bool writeVec4(void* c, const Json& v) {
    if (v.type != Json::Type::Array || v.items.size() < 4) return false;
    f32* a = static_cast<C*>(c)->*M;
    for (int i = 0; i < 4; ++i) {
        if (v.items[i].type != Json::Type::Number) return false;
        a[i] = static_cast<f32>(v.items[i].number);
    }
    return true;
}

// os construtores curtos (a tabela lê-se UMA LINHA por prop; o `vis` é a
// condição de publicação — nullptr = publica sempre)
PropDesc num(const char* id, const char* k, PGet rd, PSet wr, double mn,
             double mx, double st, bool w = true, PVis vis = nullptr) {
    // sem escritor = SÓ LEITURA (a regra estrutural: nullptr desliga o w)
    return PropDesc{id, k, PType::Num, wr != nullptr && w, mn, mx, st, 0,
                    false, false, nullptr, vis, nullptr, rd, wr};
}
PropDesc numMax(const char* id, const char* k, PGet rd, PSet wr, double mn,
                double mx, double st, PVis vis, PMax maxFn) {
    return PropDesc{id, k, PType::Num, true, mn, mx, st, 0, false, false,
                    nullptr, vis, maxFn, rd, wr};
}
PropDesc boolean(const char* id, const char* k, PGet rd, PSet wr,
                 bool w = true, PVis vis = nullptr) {
    return PropDesc{id, k, PType::Bool, wr != nullptr && w, 0, 0, 0, 0,
                    false, false, nullptr, vis, nullptr, rd, wr};
}
PropDesc text(const char* id, const char* k, PGet rd, PSet wr,
              bool w = true) {
    return PropDesc{id, k, PType::Str, w, 0, 0, 0, 0, false, false,
                    nullptr, nullptr, nullptr, rd, wr};
}
PropDesc choice(const char* id, const char* k, const PChoice* ch, PGet rd,
                PSet wr, PVis vis = nullptr) {
    return PropDesc{id, k, PType::Choice, true, 0, 0, 0, 0, false, false,
                    ch, vis, nullptr, rd, wr};
}
// o ASSET (o 't' da fase de paridade): caminho com placeholder honesto —
// o PICKER dos importados chega na UI pela lista de assets da bridge
PropDesc asset(const char* id, const char* k, PGet rd, PSet wr,
               bool w = true) {
    return PropDesc{id, k, PType::Asset, w, 0, 0, 0, 0, false, false,
                    nullptr, nullptr, nullptr, rd, wr};
}
PropDesc vec(const char* id, const char* k, u8 n, bool hex, bool linear,
             PGet rd, PSet wr, double mn, double mx, double st,
             bool w = true) {
    return PropDesc{id, k, PType::Vec, w, mn, mx, st, n, hex, linear,
                    nullptr, nullptr, nullptr, rd, wr};
}
// a prop de leitura PURA (o contador, o runtime, o estado)
PropDesc ro(const char* id, const char* k, PType t, PGet rd) {
    return PropDesc{id, k, t, false, 0, 0, 0, 0, false, false,
                    nullptr, nullptr, nullptr, rd, nullptr};
}

// ---------------------------------------------------------------------------
// MESHRENDERER — a malha 3D (a "mesh" é SÓ LEITURA: a atribuição de malha
// IMPORTADA é o caminho da fase de paridade — o picker pela aba Assets,
// nunca texto livre; os 5 slots de textura do material editam por caminho)
// ---------------------------------------------------------------------------
const PropDesc kMeshRenderer[] = {
    ro("mesh", "malha", PType::Asset, [](const void* c) -> Json {
        const MeshRenderer* m = static_cast<const MeshRenderer*>(c);
        return pstr(m->meshPath.empty() ? "(primitiva)" : m->meshPath);
    }),
    asset("tex", "albedo",
          [](const void* c) -> Json {
              const MeshRenderer* m = static_cast<const MeshRenderer*>(c);
              return pstr(m->texPath.empty() ? "(sem)" : m->texPath);
          },
          writeStr<MeshRenderer, &MeshRenderer::texPath>),
    asset("texNormal", "normal map",
          [](const void* c) -> Json {
              const MeshRenderer* m = static_cast<const MeshRenderer*>(c);
              return pstr(m->texNormal.empty() ? "(sem)" : m->texNormal);
          },
          writeStr<MeshRenderer, &MeshRenderer::texNormal>),
    asset("texMetalRough", "rugosidade/metálico",
          [](const void* c) -> Json {
              const MeshRenderer* m = static_cast<const MeshRenderer*>(c);
              return pstr(m->texMetalRough.empty() ? "(sem)"
                                                   : m->texMetalRough);
          },
          writeStr<MeshRenderer, &MeshRenderer::texMetalRough>),
    asset("texEmissive", "emissivo",
          [](const void* c) -> Json {
              const MeshRenderer* m = static_cast<const MeshRenderer*>(c);
              return pstr(m->texEmissive.empty() ? "(sem)" : m->texEmissive);
          },
          writeStr<MeshRenderer, &MeshRenderer::texEmissive>),
    asset("texOcclusion", "oclusão",
          [](const void* c) -> Json {
              const MeshRenderer* m = static_cast<const MeshRenderer*>(c);
              return pstr(m->texOcclusion.empty() ? "(sem)"
                                                  : m->texOcclusion);
          },
          writeStr<MeshRenderer, &MeshRenderer::texOcclusion>),
    vec("tint", "tint", 3, true, false,
        readVec3<MeshRenderer, &MeshRenderer::tint>,
        writeVec3<MeshRenderer, &MeshRenderer::tint>, 0.0, 1.0, 0.05),
    num("lod", "dist. LOD", readF32<MeshRenderer, &MeshRenderer::lodDistance>,
        writeF32<MeshRenderer, &MeshRenderer::lodDistance>, 0.0, 1000.0, 0.5),
    boolean("instancing", "instancing",
            readBool<MeshRenderer, &MeshRenderer::instancing>,
            writeBool<MeshRenderer, &MeshRenderer::instancing>),
    boolean("streaming", "streaming",
            readBool<MeshRenderer, &MeshRenderer::streaming>,
            writeBool<MeshRenderer, &MeshRenderer::streaming>),
    num("metal", "metálico", readF32<MeshRenderer, &MeshRenderer::metalFactor>,
        writeF32<MeshRenderer, &MeshRenderer::metalFactor>, -1.0, 1.0, 0.05),
    num("rough", "rugosidade",
        readF32<MeshRenderer, &MeshRenderer::roughFactor>,
        writeF32<MeshRenderer, &MeshRenderer::roughFactor>, -1.0, 1.0, 0.05),
    // o emissivo por fator único (os 3 canais juntos — o contrato de sempre)
    num("emissive", "emissivo",
        [](const void* c) -> Json {
            return pstr(fmtNum(static_cast<double>(
                static_cast<const MeshRenderer*>(c)->emissFactor[0])));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            MeshRenderer* m = static_cast<MeshRenderer*>(c);
            m->emissFactor[0] = m->emissFactor[1] = m->emissFactor[2] =
                static_cast<f32>(v.number);
            return true;
        },
        0.0, 1.0, 0.05),
    boolean("matfOn", "factores ligados",
            readBool<MeshRenderer, &MeshRenderer::matFactorsOn>,
            writeBool<MeshRenderer, &MeshRenderer::matFactorsOn>),
};

// ---------------------------------------------------------------------------
// LIGHT — a leitura publica a CÓPIA CLAMPADA (o contrato de sempre: o
// Inspector nunca mostra um valor que o clampFields corrigiria); a
// escrita é ESTRITA (tipos exatos + bounded — o setLightProp de sempre)
// ---------------------------------------------------------------------------
const PChoice kLightKindChoices[] = {
    {"directional", "Direcional"}, {"point", "Pontual"}, {"spot", "Spot"},
    {nullptr, nullptr}};
Light lightClamped(const void* c) {
    Light l = *static_cast<const Light*>(c);
    l.clampFields();
    return l;
}
bool lightShowRange(const void* c) {
    return static_cast<const Light*>(c)->kind != Light::Kind::Directional;
}
bool lightShowSpot(const void* c) {
    return static_cast<const Light*>(c)->kind == Light::Kind::Spot;
}
double lightInnerMax(const void* c) {
    return static_cast<double>(lightClamped(c).outerAngleDeg);
}
void lightAfterSet(Scene&, Tic&, void* c) {
    static_cast<Light*>(c)->clampFields();
}
const PropDesc kLight[] = {
    choice("kind", "Tipo", kLightKindChoices,
           [](const void* c) -> Json {
               const Light::Kind k = static_cast<const Light*>(c)->kind;
               return pstr(k == Light::Kind::Directional ? "directional"
                            : k == Light::Kind::Spot ? "spot" : "point");
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               Light::Kind k;
               if (v.string == "directional") k = Light::Kind::Directional;
               else if (v.string == "point") k = Light::Kind::Point;
               else if (v.string == "spot") k = Light::Kind::Spot;
               else return false;
               static_cast<Light*>(c)->kind = k;
               return true;
           }),
    boolean("enabled", "Ativa", readBool<Light, &Light::enabled>,
            writeBool<Light, &Light::enabled>),
    vec("color", "Cor (RGB linear)", 3, true, true,
        [](const void* c) -> Json {
            const Light l = lightClamped(c);
            return pstr(fmtNum(l.color[0]) + "," + fmtNum(l.color[1]) + "," +
                        fmtNum(l.color[2]));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Array || v.items.size() != 3)
                return false;
            f32 rgb[3];
            for (int i = 0; i < 3; ++i) {
                if (v.items[i].type != Json::Type::Number ||
                    !std::isfinite(v.items[i].number)) return false;
                rgb[i] = static_cast<f32>(
                    std::clamp(v.items[i].number, 0.0, 1.0));
            }
            Light* l = static_cast<Light*>(c);
            for (int i = 0; i < 3; ++i) l->color[i] = rgb[i];
            return true;
        },
        0.0, 1.0, 0.01),
    num("intensity", "Intensidade",
        [](const void* c) -> Json {
            return pstr(fmtNum(lightClamped(c).intensity));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            Light* l = static_cast<Light*>(c);
            l->intensity = static_cast<f32>(
                std::clamp(v.number, 0.0, (double)Light::kMaxIntensity));
            return true;
        },
        0.0, Light::kMaxIntensity, 0.1),
    num("range", "Alcance (unid. do mundo)",
        [](const void* c) -> Json {
            return pstr(fmtNum(lightClamped(c).range));
        },
        [](void* c, const Json& v) -> bool {
            Light* l = static_cast<Light*>(c);
            if (l->kind == Light::Kind::Directional) return false;
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            l->range = static_cast<f32>(std::clamp(
                v.number, (double)Light::kMinRange, (double)Light::kMaxRange));
            return true;
        },
        Light::kMinRange, Light::kMaxRange, 0.1, true, lightShowRange),
    numMax("innerAngleDeg", "Meio-ângulo interno (°)",
           [](const void* c) -> Json {
               return pstr(fmtNum(lightClamped(c).innerAngleDeg));
           },
           [](void* c, const Json& v) -> bool {
               Light* l = static_cast<Light*>(c);
               if (l->kind != Light::Kind::Spot) return false;
               if (v.type != Json::Type::Number || !std::isfinite(v.number))
                   return false;
               l->innerAngleDeg = static_cast<f32>(std::clamp(
                   v.number, 0.0, (double)Light::kMaxOuterAngleDeg));
               return true;
           },
           0.0, Light::kMaxOuterAngleDeg, 1.0, lightShowSpot, lightInnerMax),
    num("outerAngleDeg", "Meio-ângulo externo (°)",
        [](const void* c) -> Json {
            return pstr(fmtNum(lightClamped(c).outerAngleDeg));
        },
        [](void* c, const Json& v) -> bool {
            Light* l = static_cast<Light*>(c);
            if (l->kind != Light::Kind::Spot) return false;
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            l->outerAngleDeg = static_cast<f32>(
                std::clamp(v.number, (double)Light::kMinOuterAngleDeg,
                           (double)Light::kMaxOuterAngleDeg));
            return true;
        },
        Light::kMinOuterAngleDeg, Light::kMaxOuterAngleDeg, 1.0, true,
        lightShowSpot),
};

// ---------------------------------------------------------------------------
// CAMERA — os clamps inline de sempre (nunca degenera)
// ---------------------------------------------------------------------------
const PChoice kProjectionChoices[] = {
    {"perspetiva", "Perspetiva"}, {"ortografica", "Ortográfica"},
    {nullptr, nullptr}};
const PropDesc kCamera[] = {
    num("fov", "fov °",
        [](const void* c) -> Json {
            return pstr(fmtNum(static_cast<double>(
                static_cast<const CameraComp*>(c)->fovY)));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            CameraComp* cam = static_cast<CameraComp*>(c);
            cam->fovY = static_cast<f32>(std::clamp(
                v.number, (double)CameraComp::kMinFov,
                (double)CameraComp::kMaxFov));
            return true;
        },
        1.0, 170.0, 1.0),
    num("near", "near",
        [](const void* c) -> Json {
            return pstr(fmtNum(static_cast<double>(
                static_cast<const CameraComp*>(c)->nearZ)));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            CameraComp* cam = static_cast<CameraComp*>(c);
            cam->nearZ = static_cast<f32>(
                std::max(v.number, (double)CameraComp::kMinNear));
            return true;
        },
        0.05, 10.0, 0.05),
    num("far", "far",
        [](const void* c) -> Json {
            return pstr(fmtNum(static_cast<double>(
                static_cast<const CameraComp*>(c)->farZ)));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            CameraComp* cam = static_cast<CameraComp*>(c);
            cam->farZ = static_cast<f32>(
                std::max(v.number, (double)CameraComp::kMinFar));
            return true;
        },
        0.2, 2000.0, 1.0),
    choice("projection", "projeção", kProjectionChoices,
           [](const void* c) -> Json {
               return pstr(CameraComp::projectionName(
                   static_cast<const CameraComp*>(c)->projection));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               static_cast<CameraComp*>(c)->projection =
                   v.string == "ortografica"
                       ? CameraComp::Projection::Orthographic
                       : CameraComp::Projection::Perspective;
               return true;
           }),
    num("orthoSize", "ortho", readF32<CameraComp, &CameraComp::orthoSize>,
        writeF32<CameraComp, &CameraComp::orthoSize>, 0.1, 100.0, 0.1),
    boolean("showFrustum", "frustum",
            readBool<CameraComp, &CameraComp::showFrustum>,
            writeBool<CameraComp, &CameraComp::showFrustum>),
};

// ---------------------------------------------------------------------------
// BODYCOMP — o tipo e a forma por ESCOLHA (o switch de defaults da casa:
// trocar a forma REPÕE os defaults do preset — nunca um OBB torto herdado)
// ---------------------------------------------------------------------------
const PChoice kBodyTypeChoices[] = {
    {"static", "Estático"}, {"character", "Personagem"},
    {"rigid", "Rígido"}, {nullptr, nullptr}};
const PChoice kBodyShapeChoices[] = {
    {"sphere", "Esfera"}, {"aabb", "Caixa alinhada"},
    {"obb", "Caixa orientada"}, {"capsule", "Cápsula"}, {nullptr, nullptr}};
const PChoice kWindProfileChoices[] = {
    {"nenhum", "Nenhum"}, {"folha", "Folha"}, {"arvore", "Árvore"},
    {"corda", "Corda"}, {"bola", "Bola"}, {nullptr, nullptr}};
const PropDesc kBodyComp[] = {
    choice("type", "tipo", kBodyTypeChoices,
           [](const void* c) -> Json {
               return pstr(BodyComp::typeName(
                   static_cast<const BodyComp*>(c)->type));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               BodyType t;
               if (v.string == "static") t = BodyType::Static;
               else if (v.string == "character") t = BodyType::Character;
               else if (v.string == "rigid") t = BodyType::Rigid;
               else return false;
               static_cast<BodyComp*>(c)->type = t;
               return true;
           }),
    choice("shape", "forma", kBodyShapeChoices,
           [](const void* c) -> Json {
               return pstr(BodyComp::shapeName(
                   static_cast<const BodyComp*>(c)->shape));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               BodyComp* b = static_cast<BodyComp*>(c);
               if (v.string == "sphere") b->shape = phys::Sphere{};
               else if (v.string == "aabb") b->shape = phys::AABB{};
               else if (v.string == "obb") b->shape = phys::OBB{};
               else if (v.string == "capsule") b->shape = phys::Capsule{};
               else return false;
               return true;
           }),
    num("velx", "vel x",
        [](const void* c) -> Json {
            return pstr(fmtNum(static_cast<double>(
                static_cast<const BodyComp*>(c)->velocity.x)));
        },
        nullptr, -100.0, 100.0, 0.1),
    num("vely", "vel y",
        [](const void* c) -> Json {
            return pstr(fmtNum(static_cast<double>(
                static_cast<const BodyComp*>(c)->velocity.y)));
        },
        nullptr, -100.0, 100.0, 0.1),
    boolean("grounded", "no chão", readBool<BodyComp, &BodyComp::grounded>,
            nullptr),
    num("rest", "restituição", readF32<BodyComp, &BodyComp::restitution>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            static_cast<BodyComp*>(c)->restitution =
                static_cast<f32>(std::clamp(v.number, 0.0, 1.0));
            return true;
        },
        0.0, 1.0, 0.05),
    choice("windp", "perfil vento", kWindProfileChoices,
           [](const void* c) -> Json {
               return pstr(windProfileName(
                   static_cast<const BodyComp*>(c)->windProfile));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               WindProfile p;
               if (v.string == "folha") p = WindProfile::Folha;
               else if (v.string == "arvore") p = WindProfile::Arvore;
               else if (v.string == "corda") p = WindProfile::Corda;
               else if (v.string == "bola") p = WindProfile::Bola;
               else p = WindProfile::Nenhum;
               static_cast<BodyComp*>(c)->windProfile = p;
               return true;
           }),
    // 1.3.1 (a linha TPS — AUDITORIA-TPS §2): os parâmetros POR CORPO do
    // CharacterBody (defaults = o comportamento de sempre; editáveis com
    // as clamps de defesa da tabela de sempre)
    num("spd", "velocidade", readF32<BodyComp, &BodyComp::speed>,
        writeF32<BodyComp, &BodyComp::speed>, 0.1, 50.0, 0.1),
    num("jmp", "salto", readF32<BodyComp, &BodyComp::jumpSpeed>,
        writeF32<BodyComp, &BodyComp::jumpSpeed>, 0.0, 30.0, 0.1),
    num("grav", "gravidade", readF32<BodyComp, &BodyComp::gravity>,
        writeF32<BodyComp, &BodyComp::gravity>, 0.0, 60.0, 0.5),
    num("acc", "aceleração", readF32<BodyComp, &BodyComp::accel>,
        writeF32<BodyComp, &BodyComp::accel>, 0.0, 100.0, 0.5),
    num("fri", "atrito", readF32<BodyComp, &BodyComp::friction>,
        writeF32<BodyComp, &BodyComp::friction>, 0.0, 100.0, 0.5),
    num("airc", "controlo no ar", readF32<BodyComp, &BodyComp::airControl>,
        writeF32<BodyComp, &BodyComp::airControl>, 0.0, 1.0, 0.05),
    num("step", "degraus", readF32<BodyComp, &BodyComp::stepOffset>,
        writeF32<BodyComp, &BodyComp::stepOffset>, 0.0, 2.0, 0.05),
    num("coy", "coyote (s)", readF32<BodyComp, &BodyComp::coyoteTime>,
        writeF32<BodyComp, &BodyComp::coyoteTime>, 0.0, 1.0, 0.05),
    num("jcut", "corte do salto", readF32<BodyComp, &BodyComp::jumpCut>,
        writeF32<BodyComp, &BodyComp::jumpCut>, 0.0, 1.0, 0.05),
    num("slope", "rampa máx (°)", readF32<BodyComp, &BodyComp::slopeLimit>,
        writeF32<BodyComp, &BodyComp::slopeLimit>, 0.0, 90.0, 1.0),
    boolean("facem", "virar ao andar",
            readBool<BodyComp, &BodyComp::faceMove>,
            writeBool<BodyComp, &BodyComp::faceMove>),
};

// ---------------------------------------------------------------------------
// COLLIDER — a edição é da 1.ª FORMA (as extra são da cena por
// código/serializer — o gizmo por forma é fase futura, ADR-001)
// ---------------------------------------------------------------------------
const PChoice kColliderFormChoices[] = {
    {"caixa", "Caixa"}, {"esfera", "Esfera"}, {"capsula", "Cápsula"},
    {"obb", "Caixa orientada"}, {nullptr, nullptr}};
const ColliderComp::Shape& colFirst(const void* c) {
    return static_cast<const ColliderComp*>(c)->shapes.front();
}
bool colHasShapes(const void* c) {
    return !static_cast<const ColliderComp*>(c)->shapes.empty();
}
bool colShowHe(const void* c) {
    if (!colHasShapes(c)) return false;
    const ColliderComp::Form f = colFirst(c).form;
    return f == ColliderComp::Form::Box || f == ColliderComp::Form::OBB;
}
bool colShowR(const void* c) {
    if (!colHasShapes(c)) return false;
    const ColliderComp::Form f = colFirst(c).form;
    return f == ColliderComp::Form::Sphere ||
           f == ColliderComp::Form::Capsule;
}
bool colShowHh(const void* c) {
    return colHasShapes(c) &&
           colFirst(c).form == ColliderComp::Form::Capsule;
}
const PropDesc kCollider[] = {
    ro("nshapes", "formas", PType::Str, [](const void* c) -> Json {
        char b[32];
        std::snprintf(b, sizeof(b), "%d",
                      static_cast<int>(
                          static_cast<const ColliderComp*>(c)->shapes.size()));
        return pstr(b);
    }),
    choice("form", "forma", kColliderFormChoices,
           [](const void* c) -> Json {
               return pstr(ColliderComp::formName(colFirst(c).form));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               ColliderComp::Shape& s =
                   static_cast<ColliderComp*>(c)->shapes.front();
               if (v.string == "caixa") s.form = ColliderComp::Form::Box;
               else if (v.string == "esfera")
                   s.form = ColliderComp::Form::Sphere;
               else if (v.string == "capsula")
                   s.form = ColliderComp::Form::Capsule;
               else if (v.string == "obb") s.form = ColliderComp::Form::OBB;
               else return false;
               return true;
           },
           colHasShapes),
    num("cx", "centro x",
        [](const void* c) -> Json {
            return pstr(fmtNum(colFirst(c).center.x));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<ColliderComp*>(c)->shapes.front().center.x =
                static_cast<f32>(v.number);
            return true;
        },
        -10.0, 10.0, 0.1, true, colHasShapes),
    num("cy", "centro y",
        [](const void* c) -> Json {
            return pstr(fmtNum(colFirst(c).center.y));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<ColliderComp*>(c)->shapes.front().center.y =
                static_cast<f32>(v.number);
            return true;
        },
        -10.0, 10.0, 0.1, true, colHasShapes),
    num("cz", "centro z",
        [](const void* c) -> Json {
            return pstr(fmtNum(colFirst(c).center.z));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<ColliderComp*>(c)->shapes.front().center.z =
                static_cast<f32>(v.number);
            return true;
        },
        -10.0, 10.0, 0.1, true, colHasShapes),
    // a meia-extensão cúbica (o OBB fino é no .goni — o contrato de sempre)
    num("he", "meia-extensão",
        [](const void* c) -> Json {
            return pstr(fmtNum(colFirst(c).halfExtents.x));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<ColliderComp*>(c)->shapes.front().halfExtents =
                Vec3{static_cast<f32>(v.number), static_cast<f32>(v.number),
                     static_cast<f32>(v.number)};
            return true;
        },
        0.05, 20.0, 0.1, true, colShowHe),
    num("r", "raio",
        [](const void* c) -> Json {
            return pstr(fmtNum(colFirst(c).radius));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            ColliderComp::Shape& s =
                static_cast<ColliderComp*>(c)->shapes.front();
            s.radius = static_cast<f32>(v.number) < 0.05f
                           ? 0.05f
                           : static_cast<f32>(v.number);
            return true;
        },
        0.05, 20.0, 0.1, true, colShowR),
    num("hh", "meia-altura",
        [](const void* c) -> Json {
            return pstr(fmtNum(colFirst(c).halfHeight));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            ColliderComp::Shape& s =
                static_cast<ColliderComp*>(c)->shapes.front();
            s.halfHeight = static_cast<f32>(v.number) < 0.0f
                               ? 0.0f
                               : static_cast<f32>(v.number);
            return true;
        },
        0.05, 20.0, 0.1, true, colShowHh),
    boolean("trigger", "trigger",
            [](const void* c) -> Json {
                return pstr(colFirst(c).trigger ? "sim" : "não");
            },
            [](void* c, const Json& v) -> bool {
                if (v.type != Json::Type::Bool) return false;
                static_cast<ColliderComp*>(c)->shapes.front().trigger =
                    v.boolean;
                return true;
            },
            true, colHasShapes),
    num("mask", "camadas",
        [](const void* c) -> Json {
            return pstr(fmtNum(colFirst(c).mask));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            static_cast<ColliderComp*>(c)->shapes.front().mask =
                static_cast<u8>(std::clamp(v.number, 0.0, 255.0));
            return true;
        },
        0.0, 255.0, 1.0, true, colHasShapes),
};

// ---------------------------------------------------------------------------
// ROPECOMP — a corda: a edição de elos/comprimento RE-NASCE no próximo
// tick (o resetRuntime mata os pontos; sem estado pendurado)
// ---------------------------------------------------------------------------
const PropDesc kRopeComp[] = {
    num("segs", "elos", readI32<RopeComp, &RopeComp::segments>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            RopeComp* r = static_cast<RopeComp*>(c);
            r->segments = static_cast<i32>(v.number);
            r->clampFields();
            r->resetRuntime();
            return true;
        },
        2.0, 24.0, 1.0),
    num("len", "comprimento", readF32<RopeComp, &RopeComp::length>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            RopeComp* r = static_cast<RopeComp*>(c);
            r->length = static_cast<f32>(v.number);
            r->clampFields();
            r->resetRuntime();
            return true;
        },
        0.1, 20.0, 0.1),
    num("r", "raio", readF32<RopeComp, &RopeComp::radius>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            RopeComp* r = static_cast<RopeComp*>(c);
            r->radius = static_cast<f32>(v.number);
            r->clampFields();
            return true;
        },
        0.01, 0.5, 0.01),
};

// ---------------------------------------------------------------------------
// AGUACOMP (a água) / VEGETATIONCOMP (o plantio puro)
// ---------------------------------------------------------------------------
const PropDesc kAguaComp[] = {
    vec("cor", "cor", 3, true, false,
        readVec3<WaterComp, &WaterComp::color>,
        writeVec3<WaterComp, &WaterComp::color>, 0.0, 1.0, 0.05),
    num("alpha", "transparência", readF32<WaterComp, &WaterComp::alpha>,
        writeF32<WaterComp, &WaterComp::alpha>, 0.05, 1.0, 0.05),
    num("wave", "altura de onda", readF32<WaterComp, &WaterComp::waveHeight>,
        writeF32<WaterComp, &WaterComp::waveHeight>, 0.0, 1.0, 0.01),
    boolean("active", "ativa", readBool<WaterComp, &WaterComp::active>,
            writeBool<WaterComp, &WaterComp::active>),
};
void aguaAfterSet(Scene&, Tic&, void* c) {
    static_cast<WaterComp*>(c)->clampFields();
}

const PChoice kVegKindChoices[] = {
    {"capim", "Capim"}, {"arbusto", "Arbusto"}, {"arvore", "Árvore"},
    {nullptr, nullptr}};
const PropDesc kVegetationComp[] = {
    choice("tipo", "Tipo", kVegKindChoices,
           [](const void* c) -> Json {
               return pstr(vegKindName(
                   static_cast<const VegetationComp*>(c)->kind));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               static_cast<VegetationComp*>(c)->kind =
                   vegKindFromName(v.string.c_str());
               return true;
           }),
    num("raio", "raio", readF32<VegetationComp, &VegetationComp::radius>,
        writeF32<VegetationComp, &VegetationComp::radius>, 0.5, 20.0, 0.5),
    num("densidade", "densidade",
        readF32<VegetationComp, &VegetationComp::density>,
        writeF32<VegetationComp, &VegetationComp::density>, 0.1, 20.0, 0.5),
    num("semente", "semente", readI32<VegetationComp, &VegetationComp::seed>,
        writeI32<VegetationComp, &VegetationComp::seed>, 1.0, 9999.0, 1.0),
    boolean("active", "ativa",
            readBool<VegetationComp, &VegetationComp::active>,
            writeBool<VegetationComp, &VegetationComp::active>),
};
void vegAfterSet(Scene&, Tic&, void* c) {
    static_cast<VegetationComp*>(c)->clampFields();
}

// ---------------------------------------------------------------------------
// DIALOGCOMP / NPCCOMP — o CONTEÚDO edita-se na ABA Diálogos do dock (o
// MESMO contrato do Canva: UM editor por domínio); o Inspector mostra a
// CONTAGEM (só leitura — não há edição a perder) com a dica honesta
// ---------------------------------------------------------------------------
const PropDesc kDialogComp[] = {
    ro("falas", "falas", PType::Str, [](const void* c) -> Json {
        char b[48];
        std::snprintf(b, sizeof(b), "%d",
                      static_cast<int>(
                          static_cast<const DialogComp*>(c)->falas.size()));
        return pstr(b);
    }),
};
const PropDesc kNpcComp[] = {
    num("spd", "velocidade", readF32<NpcComp, &NpcComp::speed>,
        writeF32<NpcComp, &NpcComp::speed>, NpcComp::kSpeedMin,
        NpcComp::kSpeedMax, 0.1),
    boolean("loop", "percurso fechado", readBool<NpcComp, &NpcComp::loop>,
            writeBool<NpcComp, &NpcComp::loop>),
    ro("wps", "waypoints", PType::Str, [](const void* c) -> Json {
        char b[32];
        std::snprintf(b, sizeof(b), "%d",
                      static_cast<int>(
                          static_cast<const NpcComp*>(c)->waypoints.size()));
        return pstr(b);
    }),
};
void npcAfterSet(Scene&, Tic&, void* c) {
    static_cast<NpcComp*>(c)->clampFields();
}

// ---------------------------------------------------------------------------
// 1.3.4 (a linha TPS — §10) — HEALTHCOMP: a VIDA do TIC. O «hp agora» é
// RUNTIME (o selo honesto da UI: o valor de Play, NÃO gravado — o gate
// R-078 exige a legenda; a gravação é hpmax/resp/respawnbirth)
// ---------------------------------------------------------------------------
const PropDesc kHealthComp[] = {
    ro("hp", "hp agora", PType::Str, [](const void* c) -> Json {
        const HealthComp* hc = static_cast<const HealthComp*>(c);
        char b[32];
        std::snprintf(b, sizeof(b), "%.0f/%.0f",
                      static_cast<double>(hc->hp),
                      static_cast<double>(hc->hpMax));
        return pstr(b);
    }),
    num("hpmax", "hp máximo", readF32<HealthComp, &HealthComp::hpMax>,
        writeF32<HealthComp, &HealthComp::hpMax>, 1.0, 10000.0, 1.0),
    num("resp", "renascer (s)", readF32<HealthComp, &HealthComp::respawnDelay>,
        writeF32<HealthComp, &HealthComp::respawnDelay>, 0.0, 60.0, 0.5),
    boolean("respawnbirth", "renascer no sítio",
            readBool<HealthComp, &HealthComp::respawnAtBirth>,
            writeBool<HealthComp, &HealthComp::respawnAtBirth>),
};
void healthAfterSet(Scene&, Tic&, void* c) {
    HealthComp* hc = static_cast<HealthComp*>(c);
    if (hc->hpMax <= 0.0f) {
        hc->hpMax = 1.0f;   // a defesa (nunca 0)
    }
    if (!hc->dead && hc->hp > hc->hpMax) {
        hc->hp = hc->hpMax;   // o teto novo corta o vivo (o morto fica)
    }
}

// ---------------------------------------------------------------------------
// ANIMATIONPLAYER — o playing é RUNTIME (não grava por desenho; o selo
// honesto na UI — o gate R-078 exige a legenda)
// ---------------------------------------------------------------------------
const PropDesc kAnimationPlayer[] = {
    boolean("playing", "a tocar",
            readBool<AnimationPlayer, &AnimationPlayer::playing>,
            writeBool<AnimationPlayer, &AnimationPlayer::playing>),
    num("time", "tempo s", readF32<AnimationPlayer, &AnimationPlayer::time>,
        nullptr, 0.0, 3600.0, 0.1),
    ro("clips", "clips", PType::Str, [](const void* c) -> Json {
        char b[32];
        std::snprintf(b, sizeof(b), "%d",
                      static_cast<int>(static_cast<const AnimationPlayer*>(
                                           c)
                                           ->clips.size()));
        return pstr(b);
    }),
};

// ---------------------------------------------------------------------------
// SCRIPT — o autoPlay grava; as linhas são a CONTAGEM (o fluxo do script
// vive no workspace próprio)
// ---------------------------------------------------------------------------
const PropDesc kScript[] = {
    boolean("autoPlay", "autoPlay", readBool<ScriptComp, &ScriptComp::autoPlay>,
            writeBool<ScriptComp, &ScriptComp::autoPlay>),
    ro("linhas", "linhas", PType::Str, [](const void* c) -> Json {
        const ScriptComp* s = static_cast<const ScriptComp*>(c);
        char b[32];
        std::snprintf(b, sizeof(b), "%d", 1 + static_cast<int>(
                           std::count(s->source.begin(), s->source.end(),
                                      '\n')));
        return pstr(b);
    }),
};

// ---------------------------------------------------------------------------
// AUDIOPLAYER — o clip pelo ASSET; o barramento e o 3D (os raios só com o
// posicional LIGADO)
// ---------------------------------------------------------------------------
const PChoice kBusChoices[] = {
    {"efeitos", "Efeitos"}, {"musica", "Música"}, {"interface", "Interface"},
    {nullptr, nullptr}};
bool audioShow3D(const void* c) {
    return static_cast<const AudioPlayer*>(c)->posicional;
}
void audioAfterSet(Scene&, Tic&, void* c) {
    static_cast<AudioPlayer*>(c)->clampFields();
}
const PropDesc kAudioPlayer[] = {
    asset("clip", "clip",
          [](const void* c) -> Json {
              const AudioPlayer* a = static_cast<const AudioPlayer*>(c);
              return pstr(a->clipPath.empty() ? "(sem)" : a->clipPath);
          },
          writeStr<AudioPlayer, &AudioPlayer::clipPath>),
    num("volume", "volume", readF32<AudioPlayer, &AudioPlayer::volume>,
        writeF32<AudioPlayer, &AudioPlayer::volume>, 0.0, 1.0, 0.05),
    num("pitch", "pitch", readF32<AudioPlayer, &AudioPlayer::pitch>,
        writeF32<AudioPlayer, &AudioPlayer::pitch>, 0.5, 2.0, 0.05),
    boolean("loop", "loop", readBool<AudioPlayer, &AudioPlayer::loop>,
            writeBool<AudioPlayer, &AudioPlayer::loop>),
    boolean("autoplay", "autoplay",
            readBool<AudioPlayer, &AudioPlayer::autoplay>,
            writeBool<AudioPlayer, &AudioPlayer::autoplay>),
    choice("bus", "barramento", kBusChoices,
           [](const void* c) -> Json {
               return pstr(audioPlayerBusName(
                   static_cast<const AudioPlayer*>(c)->bus));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               u8 bus = 0;
               if (!audioPlayerBusFromName(v.string, bus)) return false;
               static_cast<AudioPlayer*>(c)->bus = bus;
               return true;
           }),
    boolean("posicional", "3D", readBool<AudioPlayer, &AudioPlayer::posicional>,
            writeBool<AudioPlayer, &AudioPlayer::posicional>),
    num("rint", "dist. mín", readF32<AudioPlayer, &AudioPlayer::raioInterno>,
        writeF32<AudioPlayer, &AudioPlayer::raioInterno>, 0.1, 200.0, 0.5,
        true, audioShow3D),
    num("rext", "dist. máx", readF32<AudioPlayer, &AudioPlayer::raioExterno>,
        writeF32<AudioPlayer, &AudioPlayer::raioExterno>, 0.2, 500.0, 0.5,
        true, audioShow3D),
};

// ---------------------------------------------------------------------------
// PARTICLEEMITTER — o jorro (a física vive no VS; a textura é procedural
// quando não há caminho)
// ---------------------------------------------------------------------------
void particlesAfterSet(Scene&, Tic&, void* c) {
    static_cast<ParticleEmitter*>(c)->clampFields();
}
const PropDesc kParticleEmitter[] = {
    num("max", "máx. part.",
        readI32<ParticleEmitter, &ParticleEmitter::maxParticles>,
        writeI32<ParticleEmitter, &ParticleEmitter::maxParticles>, 1, 2000,
        10),
    num("lifetime", "vida s",
        readF32<ParticleEmitter, &ParticleEmitter::lifetime>,
        writeF32<ParticleEmitter, &ParticleEmitter::lifetime>, 0.1, 20.0,
        0.1),
    num("spawnR", "raio spawn",
        readF32<ParticleEmitter, &ParticleEmitter::spawnRadius>,
        writeF32<ParticleEmitter, &ParticleEmitter::spawnRadius>, 0.15, 60.0,
        0.05),
    num("size0", "tamanho in.",
        readF32<ParticleEmitter, &ParticleEmitter::startSize>,
        writeF32<ParticleEmitter, &ParticleEmitter::startSize>, 0.0, 4.0,
        0.05),
    num("size1", "tamanho fin.",
        readF32<ParticleEmitter, &ParticleEmitter::endSize>,
        writeF32<ParticleEmitter, &ParticleEmitter::endSize>, 0.0, 4.0, 0.05),
    vec("vel", "velocidade", 3, false, false,
        readVec3<ParticleEmitter, &ParticleEmitter::velocity>,
        writeVec3<ParticleEmitter, &ParticleEmitter::velocity>, -20.0, 20.0,
        0.1),
    vec("grav", "gravidade", 3, false, false,
        readVec3<ParticleEmitter, &ParticleEmitter::gravity>,
        writeVec3<ParticleEmitter, &ParticleEmitter::gravity>, -20.0, 20.0,
        0.1),
    vec("col0", "cor inicial", 4, true, false,
        readVec4<ParticleEmitter, &ParticleEmitter::startColor>,
        writeVec4<ParticleEmitter, &ParticleEmitter::startColor>, 0.0, 1.0,
        0.05),
    vec("col1", "cor final", 4, true, false,
        readVec4<ParticleEmitter, &ParticleEmitter::endColor>,
        writeVec4<ParticleEmitter, &ParticleEmitter::endColor>, 0.0, 1.0,
        0.05),
    ro("tex", "textura", PType::Asset, [](const void* c) -> Json {
        const ParticleEmitter* p = static_cast<const ParticleEmitter*>(c);
        return pstr(p->texturePath.empty() ? "(procedural)"
                                           : p->texturePath);
    }),
    boolean("active", "ativo",
            readBool<ParticleEmitter, &ParticleEmitter::active>,
            writeBool<ParticleEmitter, &ParticleEmitter::active>),
};

// ---------------------------------------------------------------------------
// ENVIRONMENT (o WorldEnvironment) — o céu/névoa/lua/estrelas/ciclo
// dia-noite TODO editável (o pedido do dono: «o Inspector com todos os
// campos»)
// ---------------------------------------------------------------------------
void envAfterSet(Scene&, Tic&, void* c) {
    static_cast<Environment*>(c)->clampFields();
}
const PChoice kSkyTypeChoices[] = {
    {"solida", "cor sólida"}, {"procedural", "procedural"},
    {nullptr, nullptr}};
const PropDesc kEnvironment[] = {
    choice("skyType", "céu", kSkyTypeChoices,
           [](const void* c) -> Json {
               return pstr(static_cast<const Environment*>(c)->skyType ==
                                   Environment::kSkyTypeProcedural
                               ? "procedural"
                               : "solida");
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               static_cast<Environment*>(c)->skyType =
                   v.string == "procedural"
                       ? Environment::kSkyTypeProcedural
                       : Environment::kSkyTypeSolid;
               return true;
           }),
    vec("skyColor", "cor do céu", 4, true, false,
        readVec4<Environment, &Environment::skyColor>,
        writeVec4<Environment, &Environment::skyColor>, 0.0, 1.0, 0.05),
    vec("horizon", "horizonte", 3, true, false,
        readVec3<Environment, &Environment::skyColorHorizon>,
        writeVec3<Environment, &Environment::skyColorHorizon>, 0.0, 1.0,
        0.05),
    vec("zenith", "zénite", 3, true, false,
        readVec3<Environment, &Environment::skyColorZenith>,
        writeVec3<Environment, &Environment::skyColorZenith>, 0.0, 1.0, 0.05),
    vec("sun", "cor do sol", 3, true, false,
        readVec3<Environment, &Environment::sunColor>,
        writeVec3<Environment, &Environment::sunColor>, 0.0, 1.0, 0.05),
    vec("sunDir", "dir. do sol", 3, false, false,
        readVec3<Environment, &Environment::sunDirection>,
        writeVec3<Environment, &Environment::sunDirection>, -1.0, 1.0, 0.05),
    num("coverage", "cobertura",
        readF32<Environment, &Environment::cloudCoverage>,
        writeF32<Environment, &Environment::cloudCoverage>, 0.0, 1.0, 0.05),
    num("speed", "vel. nuvens", readF32<Environment, &Environment::cloudSpeed>,
        writeF32<Environment, &Environment::cloudSpeed>, 0.0, 0.2, 0.005),
    num("tod", "hora do dia", readF32<Environment, &Environment::timeOfDay>,
        writeF32<Environment, &Environment::timeOfDay>, 0.0, 24.0, 0.25),
    boolean("autoCycle", "ciclo auto",
            readBool<Environment, &Environment::autoCycle>,
            writeBool<Environment, &Environment::autoCycle>),
    num("cycle", "vel. ciclo",
        readF32<Environment, &Environment::dayCycleSpeed>,
        writeF32<Environment, &Environment::dayCycleSpeed>, 0.0, 1.0, 0.05),
    num("height", "altura nuvens",
        readF32<Environment, &Environment::cloudHeight>,
        writeF32<Environment, &Environment::cloudHeight>, 0.25, 4.0, 0.05),
    num("starDensity", "dens. estrelas",
        readF32<Environment, &Environment::starDensity>,
        writeF32<Environment, &Environment::starDensity>, 0.0, 1.0, 0.05),
    num("starBright", "brilho estrelas",
        readF32<Environment, &Environment::starBrightness>,
        writeF32<Environment, &Environment::starBrightness>, 0.0, 1.0, 0.05),
    num("moonPhase", "fase da lua",
        readF32<Environment, &Environment::moonPhase>,
        writeF32<Environment, &Environment::moonPhase>, 0.0, 1.0, 0.05),
    num("moonBright", "brilho da lua",
        readF32<Environment, &Environment::moonBrightness>,
        writeF32<Environment, &Environment::moonBrightness>, 0.0, 1.0, 0.05),
    num("fogDensity", "névoa",
        readF32<Environment, &Environment::fogDensity>,
        writeF32<Environment, &Environment::fogDensity>, 0.0, 1.0, 0.05),
    vec("fogColor", "cor da névoa", 4, true, false,
        readVec4<Environment, &Environment::fogColor>,
        writeVec4<Environment, &Environment::fogColor>, 0.0, 1.0, 0.05),
    num("ambient", "ambiente", readF32<Environment, &Environment::ambient>,
        writeF32<Environment, &Environment::ambient>, 0.0, 4.0, 0.05),
    ro("hdri", "HDRI", PType::Asset, [](const void* c) -> Json {
        const Environment* e = static_cast<const Environment*>(c);
        return pstr(e->hdriPath.empty() ? "(sem)" : e->hdriPath);
    }),
    boolean("active", "ativo", readBool<Environment, &Environment::active>,
            writeBool<Environment, &Environment::active>),
};

// ---------------------------------------------------------------------------
// WINDTIC — o vento global (a clampFields NORMALIZA a direção)
// ---------------------------------------------------------------------------
void windAfterSet(Scene&, Tic&, void* c) {
    static_cast<WindTIC*>(c)->clampFields();
}
const PropDesc kWindTIC[] = {
    vec("dir", "direção", 3, false, false,
        readVec3<WindTIC, &WindTIC::windDirection>,
        writeVec3<WindTIC, &WindTIC::windDirection>, -1.0, 1.0, 0.05),
    num("strength", "força", readF32<WindTIC, &WindTIC::windStrength>,
        writeF32<WindTIC, &WindTIC::windStrength>, 0.0, 10.0, 0.1),
    boolean("active", "ativo", readBool<WindTIC, &WindTIC::active>,
            writeBool<WindTIC, &WindTIC::active>),
};

// ---------------------------------------------------------------------------
// AMBIENTENVIRONMENT (o Clima) — o clima por ESCOLHA (o id canónico do
// .goni); o pós-escrita RE-APLICA o preset ao emissor alvo (a FONTE ÚNICA
// applyWeatherToTarget — o MESMO caminho do Inspector C++)
// ---------------------------------------------------------------------------
void weatherAfterSet(Scene& s, Tic& t, void* c) {
    applyWeatherToTarget(s, t, *static_cast<AmbientEnvironment*>(c));
}
const PChoice kWeatherChoices[] = {
    {"nenhum", "Nenhum"}, {"chuva", "Chuva"}, {"neve", "Neve"},
    {"trovoada", "Trovoada"}, {nullptr, nullptr}};
const PropDesc kAmbientEnvironment[] = {
    choice("weather", "clima", kWeatherChoices,
           [](const void* c) -> Json {
               const AmbientEnvironment* a =
                   static_cast<const AmbientEnvironment*>(c);
               return pstr(a->weatherType == AmbientEnvironment::kWeatherRain
                               ? "chuva"
                           : a->weatherType ==
                                   AmbientEnvironment::kWeatherSnow
                               ? "neve"
                           : a->weatherType ==
                                   AmbientEnvironment::kWeatherStorm
                               ? "trovoada"
                               : "nenhum");
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               AmbientEnvironment* a = static_cast<AmbientEnvironment*>(c);
               if (v.string == "nenhum")
                   a->weatherType = AmbientEnvironment::kWeatherNone;
               else if (v.string == "chuva")
                   a->weatherType = AmbientEnvironment::kWeatherRain;
               else if (v.string == "neve")
                   a->weatherType = AmbientEnvironment::kWeatherSnow;
               else if (v.string == "trovoada")
                   a->weatherType = AmbientEnvironment::kWeatherStorm;
               else
                   return false;
               return true;
           }),
    num("intensity", "intensidade",
        readF32<AmbientEnvironment, &AmbientEnvironment::intensity>,
        writeF32<AmbientEnvironment, &AmbientEnvironment::intensity>, 0.0,
        1.0, 0.05),
    text("target", "alvo (nome)",
         readStr<AmbientEnvironment, &AmbientEnvironment::targetEmitter>,
         writeStr<AmbientEnvironment, &AmbientEnvironment::targetEmitter>),
    boolean("active", "ativo",
            readBool<AmbientEnvironment, &AmbientEnvironment::active>,
            writeBool<AmbientEnvironment, &AmbientEnvironment::active>),
};

// ---------------------------------------------------------------------------
// TERRENOCOMP — o redimensionamento PRESERVA o rect comum (a grelha é
// global — o que sobrevive fica; a área nova nasce flat) e suja os chunks
// TODOS; as camadas pintáveis 1..3 entram por caminho (o PESO é do PINCEL)
// ---------------------------------------------------------------------------
void terrenoAfterSet(Scene&, Tic&, void* c) {
    static_cast<TerrainComp*>(c)->clampFields();
}
// as camadas 2..4 (std::string texLayer[3] — o bind genérico não chega a
// elementos de array; o par read/write é EXPLÍCITO)
template <u8 I>
bool writeTexLayer(void* c, const Json& v) {
    if (v.type != Json::Type::String) return false;
    static_cast<TerrainComp*>(c)->texLayer[I] = v.string;
    return true;
}
const PropDesc kTerrenoComp[] = {
    num("chunksX", "chunks X",
        [](const void* c) -> Json {
            return pstr(fmtNum(static_cast<double>(
                static_cast<const TerrainComp*>(c)->chunksX)));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            TerrainComp* t = static_cast<TerrainComp*>(c);
            t->resize(static_cast<u32>(v.number), t->chunksZ);
            return true;
        },
        TerrainComp::kChunksMin, TerrainComp::kChunksMax, 1),
    num("chunksZ", "chunks Z",
        [](const void* c) -> Json {
            return pstr(fmtNum(static_cast<double>(
                static_cast<const TerrainComp*>(c)->chunksZ)));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number || !std::isfinite(v.number))
                return false;
            TerrainComp* t = static_cast<TerrainComp*>(c);
            t->resize(t->chunksX, static_cast<u32>(v.number));
            return true;
        },
        TerrainComp::kChunksMin, TerrainComp::kChunksMax, 1),
    num("chunkWorld", "lado chunk",
        readF32<TerrainComp, &TerrainComp::chunkWorld>,
        writeF32<TerrainComp, &TerrainComp::chunkWorld>,
        TerrainComp::kChunkWorldMin, TerrainComp::kChunkWorldMax, 1),
    num("lod1", "LOD 1 dist.", readF32<TerrainComp, &TerrainComp::lod1>,
        writeF32<TerrainComp, &TerrainComp::lod1>, 0.0, TerrainComp::kLodMax,
        1),
    num("lod2", "LOD 2 dist.", readF32<TerrainComp, &TerrainComp::lod2>,
        writeF32<TerrainComp, &TerrainComp::lod2>, 0.0, TerrainComp::kLodMax,
        1),
    vec("tint", "tint", 3, true, false,
        readVec3<TerrainComp, &TerrainComp::tint>,
        writeVec3<TerrainComp, &TerrainComp::tint>, 0.0, 1.0, 0.05),
    asset("tex", "textura base",
          [](const void* c) -> Json {
              const TerrainComp* t = static_cast<const TerrainComp*>(c);
              return pstr(t->texPath.empty() ? "(tint)" : t->texPath);
          },
          writeStr<TerrainComp, &TerrainComp::texPath>),
    asset("tex2", "textura camada 2",
          [](const void* c) -> Json {
              const TerrainComp* t = static_cast<const TerrainComp*>(c);
              return pstr(t->texLayer[0].empty() ? "(base)"
                                                  : t->texLayer[0]);
          },
          writeTexLayer<0>),
    asset("tex3", "textura camada 3",
          [](const void* c) -> Json {
              const TerrainComp* t = static_cast<const TerrainComp*>(c);
              return pstr(t->texLayer[1].empty() ? "(base)"
                                                  : t->texLayer[1]);
          },
          writeTexLayer<1>),
    asset("tex4", "textura camada 4",
          [](const void* c) -> Json {
              const TerrainComp* t = static_cast<const TerrainComp*>(c);
              return pstr(t->texLayer[2].empty() ? "(base)"
                                                  : t->texLayer[2]);
          },
          writeTexLayer<2>),
    boolean("active", "ativo", readBool<TerrainComp, &TerrainComp::active>,
            writeBool<TerrainComp, &TerrainComp::active>),
    ro("verts", "vértices", PType::Str, [](const void* c) -> Json {
        const TerrainComp* t = static_cast<const TerrainComp*>(c);
        char b[32];
        std::snprintf(b, sizeof(b), "%d",
                      static_cast<int>(t->gridX() * t->gridZ()));
        return pstr(b);
    }),
};

// ---------------------------------------------------------------------------
// INPUTMAP / TOUCHCONTROLS / SKELETON
// ---------------------------------------------------------------------------
const PropDesc kInputMap[] = {
    ro("source", "fonte", PType::Str, [](const void* c) -> Json {
        return pstr(static_cast<const InputMap*>(c)->source ? "ligada"
                                                            : "—");
    }),
};
// o 2.º botão (acao2): -1 = o default derivado; os pisos vivem na escrita
const PropDesc kTouchControls[] = {
    num("relX", "pos x", readF32<TouchControls, &TouchControls::relX>,
        writeF32<TouchControls, &TouchControls::relX>, 0.0, 1.0, 0.01),
    num("relY", "pos y", readF32<TouchControls, &TouchControls::relY>,
        writeF32<TouchControls, &TouchControls::relY>, 0.0, 1.0, 0.01),
    num("size", "tamanho", readF32<TouchControls, &TouchControls::size>,
        writeF32<TouchControls, &TouchControls::size>, 0.2, 4.0, 0.1),
    num("sens", "sensibilidade", readF32<TouchControls, &TouchControls::sens>,
        writeF32<TouchControls, &TouchControls::sens>, 0.1, 4.0, 0.1),
    num("dead", "zona morta", readF32<TouchControls, &TouchControls::dead>,
        writeF32<TouchControls, &TouchControls::dead>, 0.0, 0.5, 0.05),
    num("btn2x", "ação2 x", readF32<TouchControls, &TouchControls::btn2RelX>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            const f32 x = static_cast<f32>(v.number);
            static_cast<TouchControls*>(c)->btn2RelX =
                x < -1.0f ? -1.0f : x;
            return true;
        },
        -1.0, 1.0, 0.01),
    num("btn2y", "ação2 y", readF32<TouchControls, &TouchControls::btn2RelY>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            const f32 y = static_cast<f32>(v.number);
            static_cast<TouchControls*>(c)->btn2RelY =
                y < -1.0f ? -1.0f : y;
            return true;
        },
        -1.0, 1.0, 0.01),
    num("btn2size", "ação2 tamanho",
        readF32<TouchControls, &TouchControls::btn2Size>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            const f32 s = static_cast<f32>(v.number);
            static_cast<TouchControls*>(c)->btn2Size = s < 0.2f ? 0.2f : s;
            return true;
        },
        0.2, 4.0, 0.1),
    // 1.3.3 (a linha TPS — AUDITORIA-TPS §3): o CONTROLO DE OLHAR — o
    // modo (0 livre · 1 zona · 2 stick direito), o sítio da zona/stick e a
    // sensibilidade do arrasto (o LIVRE fica cru — byte-compat)
    num("lookm", "olhar: modo",
        [](const void* c) -> Json {
            char b[16];
            std::snprintf(b, sizeof(b), "%d",
                          static_cast<int>(
                              static_cast<const TouchControls*>(c)->lookMode));
            return pstr(b);
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            const f64 m = std::floor(v.number);
            static_cast<TouchControls*>(c)->lookMode =
                (m >= 0.0 && m <= 2.0) ? static_cast<i32>(m) : 0;
            return true;
        },
        0.0, 2.0, 1.0),
    num("lookx", "olhar x", readF32<TouchControls, &TouchControls::lookX>,
        writeF32<TouchControls, &TouchControls::lookX>, 0.0, 1.0, 0.01),
    num("looky", "olhar y", readF32<TouchControls, &TouchControls::lookY>,
        writeF32<TouchControls, &TouchControls::lookY>, 0.0, 1.0, 0.01),
    num("lookw", "olhar largura",
        readF32<TouchControls, &TouchControls::lookW>,
        writeF32<TouchControls, &TouchControls::lookW>, 0.02, 1.0, 0.01),
    num("lookh", "olhar altura",
        readF32<TouchControls, &TouchControls::lookH>,
        writeF32<TouchControls, &TouchControls::lookH>, 0.02, 1.0, 0.01),
    num("looks", "olhar sens",
        readF32<TouchControls, &TouchControls::lookSens>,
        writeF32<TouchControls, &TouchControls::lookSens>, 0.1, 5.0, 0.05),
};
const PropDesc kSkeleton[] = {
    ro("joints", "joints", PType::Str, [](const void* c) -> Json {
        char b[32];
        std::snprintf(b, sizeof(b), "%d",
                      static_cast<int>(static_cast<const SkeletonComp*>(c)
                                           ->joints.size()));
        return pstr(b);
    }),
};

// ---------------------------------------------------------------------------
// CONTROL — o espelho do uiInspectorPlanControl do editor C++ (os campos
// por KIND; o joystick tem o rect DERIVADO do TouchControls — x/y/âncoras
// são do resto)
// ---------------------------------------------------------------------------
const PChoice kAnchorHChoices[] = {
    {"left", "Esquerda"}, {"center", "Centro"}, {"right", "Direita"},
    {nullptr, nullptr}};
const PChoice kAnchorVChoices[] = {
    {"top", "Topo"}, {"middle", "Meio"}, {"bottom", "Fundo"},
    {nullptr, nullptr}};
const PChoice kTextStyleChoices[] = {
    {"normal", "Normal"}, {"negrito", "Negrito"}, {"italico", "Itálico"},
    // 1.3.7 — o CONTORNO (o HUD que se lê sobre qualquer fundo)
    {"contorno", "Contorno"},
    {nullptr, nullptr}};
const PChoice kAlignChoices[] = {
    {"start", "Início"}, {"center", "Centro"}, {"end", "Fim"},
    {nullptr, nullptr}};
const PChoice kActionChoices[] = {
    {"none", "Nenhuma"}, {"show", "Mostrar painel"},
    {"hide", "Esconder painel"}, {"toggle", "Alternar painel"},
    {"scene", "Carregar cena"}, {"spawn", "Spawn de preset"},
    {"trans", "Transição de cena"}, {nullptr, nullptr}};

const UiElement& elemOf(const void* c) {
    return static_cast<const Control*>(c)->elem;
}
bool ctlNotJoystick(const void* c) {
    return static_cast<const Control*>(c)->kind() != Control::Kind::Joystick;
}
bool ctlHasTexto(const void* c) {
    const UiElement::Kind k = elemOf(c).kind;
    return k == UiElement::Kind::Label || k == UiElement::Kind::Button ||
           k == UiElement::Kind::Menu || k == UiElement::Kind::Card ||
           k == UiElement::Kind::Article || k == UiElement::Kind::InputText;
}
bool ctlHasTextura(const void* c) {
    const UiElement::Kind k = elemOf(c).kind;
    return k == UiElement::Kind::Panel || k == UiElement::Kind::Button ||
           k == UiElement::Kind::Image;
}
bool ctlIsLayout(const void* c) {
    const UiElement::Kind k = elemOf(c).kind;
    return k == UiElement::Kind::Menu || k == UiElement::Kind::VBox ||
           k == UiElement::Kind::HBox;
}
bool ctlIsButton(const void* c) {
    return elemOf(c).kind == UiElement::Kind::Button;
}
bool ctlIsScroll(const void* c) {
    return elemOf(c).kind == UiElement::Kind::ScrollVert;
}
// 1.2.22 (Bloco C): os widgets de VALOR (slider/toggle/healthbar) — as
// props vmin/vmax/valor só fazem sentido NELES (a tabela publica com o
// guard: o Inspector esconde nos outros kinds)
bool ctlIsValueWidget(const void* c) {
    const UiElement::Kind k = elemOf(c).kind;
    return k == UiElement::Kind::Slider || k == UiElement::Kind::Toggle ||
           k == UiElement::Kind::HealthBar;
}
bool ctlStretchOn(const void* c) {
    const Control* ct = static_cast<const Control*>(c);
    return ct->kind() != Control::Kind::Joystick && ct->stretch;
}
const char* controlLabel(const void* c) {
    return controlKindName(static_cast<const Control*>(c)->kind());
}

const PropDesc kControl[] = {
    num("x", "x",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).ox)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.ox =
                static_cast<f32>(std::clamp(v.number, -4096.0, 4096.0));
            return true;
        },
        -4096.0, 4096.0, 1.0, true, ctlNotJoystick),
    num("y", "y",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).oy)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.oy =
                static_cast<f32>(std::clamp(v.number, -4096.0, 4096.0));
            return true;
        },
        -4096.0, 4096.0, 1.0, true, ctlNotJoystick),
    num("w", "largura",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).w)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.w =
                static_cast<f32>(std::clamp(v.number, 1.0, 4096.0));
            return true;
        },
        1.0, 4096.0, 1.0),
    num("h", "altura",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).h)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.h =
                static_cast<f32>(std::clamp(v.number, 1.0, 4096.0));
            return true;
        },
        1.0, 4096.0, 1.0),
    choice("ah", "âncora H", kAnchorHChoices,
           [](const void* c) -> Json {
               const int a = static_cast<int>(elemOf(c).anchorH);
               return pstr(a == 0 ? "left" : a == 1 ? "center" : "right");
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               UiElement::AnchorH a;
               if (v.string == "left") a = UiElement::AnchorH::Left;
               else if (v.string == "center") a = UiElement::AnchorH::Center;
               else if (v.string == "right") a = UiElement::AnchorH::Right;
               else return false;
               static_cast<Control*>(c)->elem.anchorH = a;
               return true;
           }),
    choice("av", "âncora V", kAnchorVChoices,
           [](const void* c) -> Json {
               const int a = static_cast<int>(elemOf(c).anchorV);
               return pstr(a == 0 ? "top" : a == 1 ? "middle" : "bottom");
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               UiElement::AnchorV a;
               if (v.string == "top") a = UiElement::AnchorV::Top;
               else if (v.string == "middle") a = UiElement::AnchorV::Middle;
               else if (v.string == "bottom") a = UiElement::AnchorV::Bottom;
               else return false;
               static_cast<Control*>(c)->elem.anchorV = a;
               return true;
           }),
    boolean("stretch", "esticar", readBool<Control, &Control::stretch>,
            writeBool<Control, &Control::stretch>),
    num("ml", "margem esq", readF32<Control, &Control::marginL>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->marginL =
                static_cast<f32>(std::clamp(v.number, 0.0, 4096.0));
            return true;
        },
        0.0, 4096.0, 1.0, true, ctlStretchOn),
    num("mt", "margem topo", readF32<Control, &Control::marginT>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->marginT =
                static_cast<f32>(std::clamp(v.number, 0.0, 4096.0));
            return true;
        },
        0.0, 4096.0, 1.0, true, ctlStretchOn),
    num("mr", "margem dir", readF32<Control, &Control::marginR>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->marginR =
                static_cast<f32>(std::clamp(v.number, 0.0, 4096.0));
            return true;
        },
        0.0, 4096.0, 1.0, true, ctlStretchOn),
    num("mb", "margem fundo", readF32<Control, &Control::marginB>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->marginB =
                static_cast<f32>(std::clamp(v.number, 0.0, 4096.0));
            return true;
        },
        0.0, 4096.0, 1.0, true, ctlStretchOn),
    num("rot", "rotação °",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).rot)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.rot =
                static_cast<f32>(std::clamp(v.number, 0.0, 360.0));
            return true;
        },
        0.0, 360.0, 1.0),
    num("px", "pivô X", readF32<Control, &Control::pivotX>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->pivotX =
                static_cast<f32>(std::clamp(v.number, 0.0, 1.0));
            return true;
        },
        0.0, 1.0, 0.05),
    num("py", "pivô Y", readF32<Control, &Control::pivotY>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->pivotY =
                static_cast<f32>(std::clamp(v.number, 0.0, 1.0));
            return true;
        },
        0.0, 1.0, 0.05),
    vec("cor", "cor", 4, true, false,
        [](const void* c) -> Json {
            const f32* a = elemOf(c).color;
            return pstr(fmtNum(a[0]) + "," + fmtNum(a[1]) + "," +
                        fmtNum(a[2]) + "," + fmtNum(a[3]));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Array) return false;
            UiElement& e = static_cast<Control*>(c)->elem;
            for (size_t i = 0; i < v.items.size() && i < 4; ++i) {
                if (v.items[i].type != Json::Type::Number) return false;
                e.color[i] =
                    static_cast<f32>(std::clamp(v.items[i].number, 0.0, 1.0));
            }
            return true;
        },
        0.0, 1.0, 0.05),
    num("op", "opacidade", readF32<Control, &Control::opacity>,
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->opacity =
                static_cast<f32>(std::clamp(v.number, 0.0, 1.0));
            return true;
        },
        0.0, 1.0, 0.05),
    text("texto", "texto",
         [](const void* c) -> Json { return pstr(elemOf(c).text); },
         [](void* c, const Json& v) -> bool {
             if (v.type != Json::Type::String) return false;
             static_cast<Control*>(c)->elem.text = v.string;
             return true;
         }),
    num("letra", "escala letra",
        [](const void* c) -> Json {
            return pstr(fmtNum(elemOf(c).fontScale));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.fontScale =
                static_cast<f32>(std::clamp(v.number, 0.5, 3.0));
            return true;
        },
        0.5, 3.0, 0.1, true, ctlHasTexto),
    choice("estilo", "estilo", kTextStyleChoices,
           [](const void* c) -> Json {
               return pstr(uiTextStyleName(elemOf(c).textStyle));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               UiElement::TextStyle s;
               if (v.string == "normal") s = UiElement::TextStyle::Normal;
               else if (v.string == "negrito")
                   s = UiElement::TextStyle::Bold;
               else if (v.string == "italico")
                   s = UiElement::TextStyle::Italic;
               // 1.3.7 — o CONTORNO entra no vocabulário do Inspector
               else if (v.string == "contorno")
                   s = UiElement::TextStyle::Outline;
               else return false;
               static_cast<Control*>(c)->elem.textStyle = s;
               return true;
           }),
    asset("tex", "textura",
          [](const void* c) -> Json {
              return pstr(elemOf(c).image.empty() ? "(sem)"
                                                   : elemOf(c).image);
          },
          [](void* c, const Json& v) -> bool {
              if (v.type != Json::Type::String) return false;
              static_cast<Control*>(c)->elem.image = v.string;
              return true;
          }),
    num("spacing", "vão",
        [](const void* c) -> Json {
            return pstr(fmtNum(elemOf(c).spacing));
        },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.spacing =
                static_cast<f32>(std::clamp(v.number, 0.0, 256.0));
            return true;
        },
        0.0, 256.0, 1.0, true, ctlIsLayout),
    num("pad", "pad",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).pad)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.pad =
                static_cast<f32>(std::clamp(v.number, 0.0, 128.0));
            return true;
        },
        0.0, 128.0, 1.0, true, ctlIsLayout),
    choice("align", "alinhamento", kAlignChoices,
           [](const void* c) -> Json {
               return pstr(uiAlignName(elemOf(c).align));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               UiElement::Align a;
               if (v.string == "start") a = UiElement::Align::Start;
               else if (v.string == "center") a = UiElement::Align::Center;
               else if (v.string == "end") a = UiElement::Align::End;
               else return false;
               static_cast<Control*>(c)->elem.align = a;
               return true;
           }),
    boolean("visivel", "visível",
            [](const void* c) -> Json {
                return pstr(elemOf(c).visible ? "sim" : "não");
            },
            [](void* c, const Json& v) -> bool {
                if (v.type != Json::Type::Bool) return false;
                static_cast<Control*>(c)->elem.visible = v.boolean;
                return true;
            }),
    choice("acao", "ação", kActionChoices,
           [](const void* c) -> Json {
               return pstr(uiActionName(elemOf(c).action));
           },
           [](void* c, const Json& v) -> bool {
               if (v.type != Json::Type::String) return false;
               UiElement::Action a;
               if (v.string == "none") a = UiElement::Action::None;
               else if (v.string == "show") a = UiElement::Action::ShowPanel;
               else if (v.string == "hide") a = UiElement::Action::HidePanel;
               else if (v.string == "toggle")
                   a = UiElement::Action::TogglePanel;
               else if (v.string == "scene")
                   a = UiElement::Action::LoadScene;
               else if (v.string == "spawn") a = UiElement::Action::Spawn;
               else if (v.string == "trans")
                   a = UiElement::Action::TransitionScene;
               else return false;
               static_cast<Control*>(c)->elem.action = a;
               return true;
           }),
    text("alvo", "alvo",
         [](const void* c) -> Json { return pstr(elemOf(c).target); },
         [](void* c, const Json& v) -> bool {
             if (v.type != Json::Type::String) return false;
             static_cast<Control*>(c)->elem.target = v.string;
             return true;
         }),
    text("param", "param",
         [](const void* c) -> Json { return pstr(elemOf(c).param); },
         [](void* c, const Json& v) -> bool {
             if (v.type != Json::Type::String) return false;
             static_cast<Control*>(c)->elem.param = v.string;
             return true;
         }),
    num("scroll", "scroll",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).scroll)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            const f32 s = static_cast<f32>(v.number);
            static_cast<Control*>(c)->elem.scroll = s < 0.0f ? 0.0f : s;
            return true;
        },
        0.0, 100000.0, 4.0, true, ctlIsScroll),
    // 1.2.22 (Bloco C · os widgets de valor): o payload do
    // Slider/Toggle/BarraDeVida — a MESMA tabela publica E escreve (o
    // contrato R-078: os três troços — tabela/bridge/serializer — ligados)
    num("vmin", "mínimo",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).vmin)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.vmin =
                static_cast<f32>(std::clamp(v.number, -100000.0, 100000.0));
            return true;
        },
        -100000.0, 100000.0, 0.5, true, ctlIsValueWidget),
    num("vmax", "máximo",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).vmax)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.vmax =
                static_cast<f32>(std::clamp(v.number, -100000.0, 100000.0));
            return true;
        },
        -100000.0, 100000.0, 0.5, true, ctlIsValueWidget),
    num("valor", "valor",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).value)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.value =
                static_cast<f32>(std::clamp(v.number, -100000.0, 100000.0));
            return true;
        },
        -100000.0, 100000.0, 0.05, true, ctlIsValueWidget),
    // 1.3.7 (AUDITORIA-UI §4-C3/C5) — os ESTILOS REAIS no Inspector: o
    // RAIO dos cantos, a SOMBRA (o offset do quad translúcido) e o INSET
    // do texto. NO FIM da tabela (a ordem das 31 primeiras segue — o
    // Inspector de sempre byte a byte; as novas crescem ao fundo no
    // painel que ROLA)
    num("raio", "raio",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).radius)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.radius =
                static_cast<f32>(std::clamp(v.number, 0.0, 64.0));
            return true;
        },
        0.0, 64.0, 1.0),
    num("sombra", "sombra",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).shadow)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.shadow =
                static_cast<f32>(std::clamp(v.number, 0.0, 32.0));
            return true;
        },
        0.0, 32.0, 1.0),
    num("inset", "inset",
        [](const void* c) -> Json { return pstr(fmtNum(elemOf(c).inset)); },
        [](void* c, const Json& v) -> bool {
            if (v.type != Json::Type::Number) return false;
            static_cast<Control*>(c)->elem.inset =
                static_cast<f32>(std::clamp(v.number, 0.0, 64.0));
            return true;
        },
        0.0, 64.0, 1.0),
};

// ---------------------------------------------------------------------------
// UIROOT — o marcador da raiz da árvore de UI
// ---------------------------------------------------------------------------
const PropDesc kUIRoot[] = {
    ro("role", "papel", PType::Str,
       [](const void*) -> Json { return pstr("a raiz da árvore de UI"); }),
};

// ---------------------------------------------------------------------------
// O REGISTO — a ORDEM é a ORDEM de publicação do Inspector de sempre
// (byte a byte com a 1.2.12)
// ---------------------------------------------------------------------------
const CompDesc kAllComps[] = {
    {"MeshRenderer", "Malha 3D", kMeshRenderer, 14, nullptr, nullptr,
     nullptr},
    {"Light", "Luz", kLight, 7, nullptr, nullptr, lightAfterSet},
    {"Camera", "Câmara", kCamera, 6, nullptr, nullptr, nullptr},
    {"BodyComp", "Corpo 3D", kBodyComp, 18, nullptr, nullptr, nullptr},
    {"Collider", "Colisores", kCollider, 10, nullptr, nullptr, nullptr},
    {"RopeComp", "Corda", kRopeComp, 3, nullptr, nullptr, nullptr},
    {"AguaComp", "Água", kAguaComp, 4, nullptr, nullptr, aguaAfterSet},
    {"VegetationComp", "Vegetação", kVegetationComp, 5, nullptr, nullptr,
     vegAfterSet},
    {"DialogComp", "Diálogo", kDialogComp, 1,
     "as falas e as opções editam-se na aba Diálogos do painel inferior",
     nullptr, nullptr},
    {"NpcComp", "NPC", kNpcComp, 3,
     "os waypoints e o diálogo ligado editam-se na aba Diálogos do painel "
     "inferior",
     nullptr, npcAfterSet},
    {"HealthComp", "Vida", kHealthComp, 4, nullptr, nullptr,
     healthAfterSet},
    {"AnimationPlayer", "Animação", kAnimationPlayer, 3, nullptr, nullptr,
     nullptr},
    {"Script", "Script (V.ONI)", kScript, 2, nullptr, nullptr,
     nullptr},
    {"AudioPlayer", "Áudio", kAudioPlayer, 9, nullptr, nullptr,
     audioAfterSet},
    {"ParticleEmitter", "Emissor de partículas", kParticleEmitter, 11,
     nullptr, nullptr, particlesAfterSet},
    {"Environment", "WorldEnvironment", kEnvironment, 21, nullptr, nullptr,
     envAfterSet},
    {"WindTIC", "Vento global", kWindTIC, 3, nullptr, nullptr,
     windAfterSet},
    {"AmbientEnvironment", "Clima", kAmbientEnvironment, 4, nullptr, nullptr,
     weatherAfterSet},
    {"TerrenoComp", "Terreno", kTerrenoComp, 12, nullptr, nullptr,
     terrenoAfterSet},
    {"InputMap", "Input", kInputMap, 1, nullptr, nullptr, nullptr},
    {"TouchControls", "Controlos de toque", kTouchControls, 14, nullptr,
     nullptr, nullptr},
    {"Skeleton", "Esqueleto (import)", kSkeleton, 1, nullptr, nullptr,
     nullptr},
    {"Control", "", kControl, 34, nullptr, controlLabel, nullptr},
    {"UIRoot", "Raiz de UI", kUIRoot, 1, nullptr, nullptr, nullptr},
};

// a contagem das tabelas tem de casar com o nProps do registo (o pin
// reflexao_contagens_confere afere em runtime; aqui é a garantia de leitura)
static_assert(sizeof(kMeshRenderer) / sizeof(PropDesc) == 14, "MeshRenderer");
static_assert(sizeof(kLight) / sizeof(PropDesc) == 7, "Light");
static_assert(sizeof(kCamera) / sizeof(PropDesc) == 6, "Camera");
static_assert(sizeof(kBodyComp) / sizeof(PropDesc) == 18, "BodyComp");
static_assert(sizeof(kCollider) / sizeof(PropDesc) == 10, "Collider");
static_assert(sizeof(kAguaComp) / sizeof(PropDesc) == 4, "AguaComp");
static_assert(sizeof(kVegetationComp) / sizeof(PropDesc) == 5, "Vegetacao");
static_assert(sizeof(kNpcComp) / sizeof(PropDesc) == 3, "NpcComp");
static_assert(sizeof(kHealthComp) / sizeof(PropDesc) == 4, "HealthComp");
static_assert(sizeof(kAudioPlayer) / sizeof(PropDesc) == 9, "AudioPlayer");
static_assert(sizeof(kParticleEmitter) / sizeof(PropDesc) == 11, "Particles");
static_assert(sizeof(kEnvironment) / sizeof(PropDesc) == 21, "Environment");
static_assert(sizeof(kTerrenoComp) / sizeof(PropDesc) == 12, "Terreno");
static_assert(sizeof(kTouchControls) / sizeof(PropDesc) == 14, "Touch");
static_assert(sizeof(kControl) / sizeof(PropDesc) == 34, "Control");

} // namespace

char pTypeChar(PType t) {
    switch (t) {
        case PType::Num:    return 'n';
        case PType::Bool:   return 'b';
        case PType::Str:    return 's';
        case PType::Vec:    return 'a';
        case PType::Choice: return 'e';
        case PType::Asset:  return 't';
    }
    return 's';
}

const CompDesc* compDescOf(const char* name) {
    if (name == nullptr) return nullptr;
    for (const CompDesc& d : kAllComps) {
        if (std::strcmp(d.name, name) == 0) return &d;
    }
    return nullptr;
}

// 1.2.25 (adendo V.ONI · Bloco F): a instância pelo nome do registo —
// MOVIDO do EditorBridge.cpp para a tabela (a fonte única da reflexão:
// a bridge E a V.ONI chegam à instância pelo MESMO caminho)
void* componentByName(ComponentStore& cs, Handle h, const std::string& name) {
    if (name == "MeshRenderer")      return cs.meshRenderers().find(h);
    if (name == "Light")             return cs.lights().find(h);
    if (name == "Camera")            return cs.cameras().find(h);
    if (name == "BodyComp")          return cs.bodies().find(h);
    if (name == "Collider")          return cs.colliders().find(h);
    if (name == "RopeComp")          return cs.ropes().find(h);
    if (name == "AguaComp")          return cs.waters().find(h);
    if (name == "VegetationComp")    return cs.vegetations().find(h);
    if (name == "DialogComp")        return cs.dialogs().find(h);
    if (name == "NpcComp")           return cs.npcs().find(h);
    if (name == "HealthComp")        return cs.healths().find(h);
    if (name == "AnimationPlayer")   return cs.animators().find(h);
    if (name == "Script")            return cs.scripts().find(h);
    if (name == "AudioPlayer")       return cs.audioPlayers().find(h);
    if (name == "ParticleEmitter")   return cs.particleEmitters().find(h);
    if (name == "Environment")       return cs.environments().find(h);
    if (name == "WindTIC")           return cs.winds().find(h);
    if (name == "AmbientEnvironment") return cs.ambients().find(h);
    if (name == "TerrenoComp")       return cs.terrains().find(h);
    if (name == "InputMap")          return cs.inputMaps().find(h);
    if (name == "TouchControls")     return cs.touchControls().find(h);
    if (name == "Skeleton")          return cs.skeletons().find(h);
    if (name == "Control")           return cs.controls().find(h);
    if (name == "UIRoot")            return cs.uiRoots().find(h);
    return nullptr;
}

} // namespace bridge
} // namespace vv
