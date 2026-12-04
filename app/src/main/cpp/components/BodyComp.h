#pragma once
// components/BodyComp.h — corpo de física do TIC (F4).
//
// Três tipos (semântica Godot/Unlight):
//   Static    — não se move; alvo dos sweeps dos outros (chão/parede)
//   Character — movido por input+gravidade, sweep + slide (move_and_slide)
//   Rigid     — gravidade + colisão primitiva contra Static (cai, para,
//               desliza). SEM solver de stacking/resting: dois Rigid
//               empilhados podem intersectar — PLACEHOLDER documentado
//               (ver physics/PhysicsSystem.h e o relatório da fase).
//
// `shape` guarda os parâmetros LOCAIS da forma (relativos ao Transform3D do
// dono — ver physics/Shapes.h); o PhysicsSystem deriva a forma de mundo por
// tick aplicando pos/rot/scale do transform. velocity/grounded são estado de
// runtime (não persistidos no .goni — corpo novo nasce em repouso).
#include "core/Component.h"
#include "core/Types.h"   // 1.2.6: Handle (os triggers do tick anterior)
#include "physics/Shapes.h"
#include <string>
#include <variant>
#include <vector>

namespace vv {

enum class BodyType : u8 {
    Static    = 0,
    Character = 1,
    Rigid     = 2,
};

// 1.2.8 (ADR-011) — OS PERFIS DE VENTO: como cada corpo REAGE ao campo
// (windAt). O default é `Nenhum` — o vento NUNCA afeta a física (byte a
// byte, o .goni antigo não muda). Os PARÂMETROS de cada perfil são DADOS
// (a tabela kWindProfiles — aferrável por pins; o Inspector escolhe o
// perfil, os parâmetros vivem aqui):
//   • área   — a área efetiva exposta (u²); a bola deriva de π·r² (a sua
//     frente REAL, calculada no tick — o valor da tabela não conta)
//   • drag   — o arrasto (a taxa de convergência à velocidade do vento)
//   • massS  — a escala de massa (a folha ×0.1 — leve, voa; a bola ×1)
//   • swayF  — a frequência da mola do balanço (Hz; 0 = sem mola)
//   • swayD  — o amortecimento da mola (ζ)
//   • swayA  — a escala da força no balanço (o corpo/cluster INTEIRO
//     abana — a honesta do ADR: NÃO é cada folha)
enum class WindProfile : u8 {
    Nenhum = 0,   // o default: o vento NUNCA afeta
    Folha  = 1,   // balanço leve — tudo exposto, massa ×0.1
    Arvore = 2,   // tronco rígido, a copa abana — suave
    Corda  = 3,   // o contrato da corda (a RopeComp — por SEGMENTO)
    Bola   = 4,   // deriva pouco — π·r², arrasto baixo
};

struct WindProfileData {
    f32 area;    // u² (a área efetiva; Bola ignora — π·r² no tick)
    f32 drag;    // a taxa de arrasto
    f32 massS;   // a escala de massa
    f32 swayF;   // Hz da mola (0 = sem mola)
    f32 swayD;   // ζ do amortecimento
    f32 swayA;   // a escala da força do balanço
};

// a TABELA (os índices são os WindProfile — uma linha por perfil; o swayD
// é o ζ da mola: <1 = subamortecido, o corpo ABANA e assenta)
inline constexpr WindProfileData kWindProfiles[5] = {
    /* Nenhum */ {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f},
    /* Folha  */ {1.0f, 3.0f, 0.1f, 2.2f, 0.5f, 0.16f},
    /* Arvore */ {0.6f, 1.0f, 1.0f, 0.8f, 0.7f, 0.06f},
    /* Corda  */ {0.02f, 2.0f, 0.2f, 0.0f, 0.0f, 0.0f},
    /* Bola   */ {0.0f, 0.15f, 1.0f, 0.0f, 0.0f, 0.0f},
};

// o nome canónico (o Inspector/serializer escolhem por nome)
inline const char* windProfileName(WindProfile p) {
    switch (p) {
        case WindProfile::Folha:  return "folha";
        case WindProfile::Arvore: return "arvore";
        case WindProfile::Corda:  return "corda";
        case WindProfile::Bola:   return "bola";
        default:                  return "nenhum";
    }
}

// Forma do corpo: parâmetros LOCAIS de uma das quatro formas (vv::phys).
using BodyShape = std::variant<phys::Sphere, phys::AABB, phys::OBB, phys::Capsule>;

class BodyComp : public Component {
public:
    BodyType type = BodyType::Static;
    BodyShape shape = phys::Capsule{};
    Vec3 velocity{0.0f, 0.0f, 0.0f};
    bool grounded = false;

    // 1.2.8 (ADR-011) — o PERFIL DE VENTO (default Nenhum = o de sempre,
    // byte a byte; serializado "windp" SÓ quando != Nenhum)
    WindProfile windProfile = WindProfile::Nenhum;

    // 1.2.8 (ADR-011) — o estado do BALANÇO (folha/árvore; RUNTIME, NÃO
    // serializado — o mesmo contrato de velocity/grounded: corpo novo
    // nasce em repouso). O repouso captura-se no 1.º tick com perfil.
    Vec3 swayRest{0.0f, 0.0f, 0.0f};
    Vec3 swayOff{0.0f, 0.0f, 0.0f};
    Vec3 swayVel{0.0f, 0.0f, 0.0f};
    bool swayInit = false;

    // 1.2.6 (ADR-001 P2) — RESTITUIÇÃO 0..1 (0 = o comportamento de SEMPRE,
    // byte a byte: assenta no contacto; serializado "rest" SÓ quando != 0).
    // O reflexo só dispara acima de kRestitutionMinSpeed (limiar
    // anti-jitter — abaixo dele o corpo assenta em vez de tremer).
    f32 restitution = 0.0f;
    static constexpr f32 kRestitutionMinSpeed = 1.0f;   // u/s (o limiar)

    // ---- 1.2.6 (ADR-001 P3) — EVENTOS DE COLISÃO (runtime, NÃO serializado)
    // O PhysicsSystem escreve; a V.ONI lê pelas funções hit()/entered()/
    // exited() (o consumo é 1×: ler "gasta" o evento). O evento regista-se
    // no corpo que SE MOVE (o mover) — o alvo estático não recebe.
    std::string lastHitName;      // nome do último TIC do contacto sólido
    bool hitPending = false;     // há contacto sólido não lido
    std::string lastEnterName;    // nome do último TRIGGER em que ENTRou
    bool enterPending = false;
    std::string lastExitName;     // nome do último TRIGGER de que SAIU
    bool exitPending = false;
    // os triggers em que o corpo estava no tick ANTERIOR (enter/exit por
    // diferença de conjunto — Handles, não nomes: os nomes mudam à vontade)
    std::vector<Handle> trigOverlaps;

    // nome canônico do tipo (serializer/Inspector/testes)
    static const char* typeName(BodyType t) {
        switch (t) {
            case BodyType::Character: return "character";
            case BodyType::Rigid:     return "rigid";
            default:                  return "static";
        }
    }
    static const char* shapeName(const BodyShape& s) {
        switch (s.index()) {
            case 0: return "sphere";
            case 1: return "aabb";
            case 2: return "obb";
            default: return "capsule";
        }
    }
};

} // namespace vv
