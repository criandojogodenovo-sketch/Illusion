#pragma once
// components/Collider.h — os COLISORES do TIC (1.2.6 · ADR-001 P1/P3).
//
// "Componente Collider próprio, independente do BodyComp. Vários por TIC."
// Como o ComponentStore guarda UM componente por tipo e por TIC, o "vários
// por TIC" vive DENTRO do componente: `shapes` é a LISTA de formas.
//
// Formas: caixa (AABB local), esfera, cápsula e OBB (as 4 que o physics/
// Shapes.h já tem). Parâmetros LOCAIS (relativos ao Transform3D do dono —
// o PhysicsSystem deriva o mundo por tick, o MESMO contrato do BodyComp).
//
// Opções por forma: `trigger` (true = overlap SEM resposta física — o corpo
// NÃO colide, só gera eventos enter/exit) e `mask` (u8, bitmasks de camadas
// — 0xFF = todas; o raycast filtra por ele).
//
// MIGRAÇÃO BYTE-COMPAT (o contrato da campanha): projetos antigos sem
// Collider comportam-se IGUAL — o BodyComp sem Collider usa a `shape` dele
// (o caminho de sempre); o loader NÃO cria Collider implícito nenhum (o
// comportamento antigo é o BodyComp sozinho; "converter em colisor
// implícito" seria DUPLICAR a forma — o Loader deixa estar e o
// PhysicsSystem prefere o Collider SÓ quando existe).
//
// GL-free / Android-free — host-testável (test_physics.cpp).
#include "core/Component.h"
#include "core/Types.h"
#include "math/Math.h"

#include <string>
#include <vector>

namespace vv {

class ColliderComp : public Component {
public:
    enum class Form : u8 {
        Box = 0,      // AABB local (min/max derivados de center+halfExtents)
        Sphere = 1,
        Capsule = 2,  // eixo Y local do dono (o MESMO do phys::Capsule)
        OBB = 3,      // caixa orientada (rot local do shape)
    };

    // 1.2.31 (os colisores visíveis): a CAIXA default do ATTACH PELA
    // BRIDGE vive NO REGISTO (ComponentStore.cpp — o caminho por NOME
    // que a UI, a V.ONI e o load usam), NÃO no ciclo de vida attach():
    // o contrato R-078 da 1.2.13 diz que um Collider nascido VAZIO
    // publica SÓ «nshapes» (a condição de visibilidade honesta — os
    // pins reflexao_condicoes_de_visibilidade/publish_os_ids_de_sempre
    // aferram-no); quem traz as formas PRÓPRIAS (presets, pins) usa o
    // add-with-init — o attach nunca vê dados incompletos.

    struct Shape {
        Form form = Form::Box;
        Vec3 center{0.0f, 0.0f, 0.0f};       // centro local
        Vec3 halfExtents{0.5f, 0.5f, 0.5f};  // box/obb (meia-extensão)
        f32  radius = 0.5f;                  // esfera; raio da cápsula
        f32  halfHeight = 0.25f;             // cápsula (meia-altura do segmento)
        Quat rot = Quat::identity();          // obb (orientação local do shape)
        bool trigger = false;                 // true = overlap sem resposta
        u8   mask = 0xFF;                     // camadas (bitmask)

        bool isDefaultBox() const {
            return form == Form::Box && center.x == 0.0f && center.y == 0.0f &&
                   center.z == 0.0f && halfExtents.x == 0.5f &&
                   halfExtents.y == 0.5f && halfExtents.z == 0.5f &&
                   !trigger && mask == 0xFF;
        }
    };

    std::vector<Shape> shapes;

    // o 1.º SÓLIDO (o PhysicsSystem usa a forma de movimento do mover)
    const Shape* firstSolid() const {
        for (const Shape& s : shapes) {
            if (!s.trigger) {
                return &s;
            }
        }
        return nullptr;
    }

    static const char* formName(Form f) {
        switch (f) {
            case Form::Sphere:  return "esfera";
            case Form::Capsule: return "capsula";
            case Form::OBB:     return "obb";
            default:            return "caixa";
        }
    }
};

} // namespace vv
