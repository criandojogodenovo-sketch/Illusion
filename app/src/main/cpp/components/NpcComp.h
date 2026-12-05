#pragma once
// components/NpcComp.h — O NPC (1.2.12 · ADR-008 P1: os NPCs por
// waypoints do dono).
//
// O pedido do dono (FASE 5): o NPC com a ÁREA DE DETEÇÃO (reusa os
// TRIGGERS do Collider de 1.2.6 — os eventos entered/exited), o PERCURSO
// por waypoints (a lista de TICs-alvo do ADR-008 §Decisão 1: «waypoints
// = lista de TICs-alvo» — a SplineComp do ADR-007 ainda não existe) e a
// LIGAÇÃO ao diálogo (abre o DialogComp ligado quando o jogador entra).
//
// A IA É HONESTA (ADR-008 §Alternativas): sem navmesh, sem steering — o
// PERCURSO DETERMINÍSTICO anda em LINHA RETA entre waypoints à velocidade
// `speed` (u/s); sem desvio de obstáculos até haver onHit (a limitação
// documentada do ADR — nunca escondida). O Y segue o TERRENO ATIVO
// (quando existe); sem terreno o Y fica como estava (o chão do autor).
//
// A DETEÇÃO reusa a MÁQUINA dos triggers: a área é um Collider
// trigger=true do PRÓPRIO TIC (o preset «NPC» cria-o — esfera r=3);
// o PhysicsSystem escreve os pares (trigger,mover) no anel de eventos
// (1.2.12 — o MESMO pass de overlap da 1.2.6, só com o livro-caixa a
// mais); o npc::tick CONTA os enters/exits DESTE TIC (o contador `inside`
// do runtime) — detetado = inside > 0. O jogador é um MOVER (BodyComp
// não-estático — o MESMO contrato dos triggers da V.ONI).
//
// O COMPORTAMENTO: detetado PAUSA a caminhada (o NPC para — o jogador é
// o rei) e abre o diálogo ligado 1× POR ENTRADA (re-armado ao sair —
// entrar de novo volta a abrir); sair retoma o percurso NO PONTO onde
// parou. Em Play SÓ (fora do Play o NPC fica quieto — o MESMO contrato
// do relógio da água/vento: o editor edita, o Play corre).
//
// Campos (a aba Diálogos edita a lista; o Inspector edita os escalares):
//   waypoints — os NOMES dos TICs do percurso (o teto kMaxWp corta)
//   speed     — u/s (0.5..6; default 2)
//   loop      — percurso fechado (true) ou para no fim (false)
//   dialog    — o NOME do TIC DialogComp a abrir ao detetar ("" = nenhum)
//
// GL-free / physics-free: o header é PURO (o anel de eventos entra pelo
// npc::Step — o main extrai da física; os pins correm sem física nenhuma).
#include "core/Component.h"
#include "core/Types.h"

#include <cmath>
#include <string>
#include <vector>

namespace vv {

class Scene;
struct Tic;

class NpcComp : public Component {
public:
    // os tetos/defaults da casa (o clampFields afere; documentados)
    static constexpr u32 kMaxWp = 16;          // o teto do percurso
    static constexpr f32 kSpeedDefault = 2.0f; // u/s — o passo do NPC
    static constexpr f32 kSpeedMin = 0.5f;
    static constexpr f32 kSpeedMax = 6.0f;
    static constexpr f32 kChegada = 0.05f;     // u — o limiar de chegada

    std::vector<std::string> waypoints;   // os NOMES dos TICs do percurso
    f32   speed = kSpeedDefault;          // serializado "spd" só se != default
    bool  loop = true;                    // serializado "loop" só se != default
    std::string dialog;                   // serializado "dlg" (o link)

    // ---- o RUNTIME (NÃO serializado — nasce e morre com o Play) -------
    u32   wpIndex = 0;        // o waypoint ATUAL (o alvo da caminhada)
    i32   inside = 0;         // corpos dentro da área (detetado = > 0)
    bool  dlgShown = false;   // o diálogo desta ENTRADA já abriu (re-armável)
    bool  done = false;       // !loop: chegou ao fim e parou

    // a clamp de defesa (o padrão da casa: NaN volta ao default, o
    // intervalo corta, o teto trunca — nada de comportamento por corrupção)
    void clampFields() {
        if (!std::isfinite(speed)) speed = kSpeedDefault;
        if (speed < kSpeedMin) speed = kSpeedMin;
        if (speed > kSpeedMax) speed = kSpeedMax;
        if (waypoints.size() > kMaxWp) {
            waypoints.resize(kMaxWp);
        }
        if (wpIndex >= waypoints.size() && !waypoints.empty()) {
            wpIndex = 0;   // a lista encolheu — volta ao início (nunca fantasma)
        }
        if (inside < 0) inside = 0;
    }

    // o nome canónico do componente (o serializer/Inspector)
    static const char* compName() { return "NpcComp"; }
};

// ---------------------------------------------------------------------------
// 1.2.12 — AS PURAS DO NPC (host-testáveis; o main chama por passo fixo).
// O passo RECEBE os eventos de deteção já extraídos do anel da física
// (o npc::Step) — o header não inclui physics/ (a camada fica limpa).
// ---------------------------------------------------------------------------
namespace npc {

// o retrato da deteção DESTE NPC neste passo (o main conta os pares do
// anel de triggers cujo dono é ESTE TIC; os pins injetam direto)
struct Step {
    i32 enters = 0;   // corpos que ENTRARAM na área neste passo
    i32 exits  = 0;   // corpos que SAÍRAM
};

// abre o diálogo pelo NOME do TIC (o main liga ao runtime; "" = ignora)
using OpenDialogFn = bool (*)(void* user, const char* ticName);

// O PASSO do NPC: conta a deteção, pausa/abre o diálogo, anda o percurso.
// O Y segue o TERRENO ATIVO quando `terrainHeight` devolve true (o main
// liga à MESMA superfície da física; nullptr = sem terreno — o Y fica).
using TerrainAtFn = bool (*)(void* user, f32 x, f32 z, f32* outY);

void tick(Scene& scene, Tic& owner, NpcComp& n, f32 dt, const Step& det,
          void* user, OpenDialogFn openDialog, TerrainAtFn terrainAt);

// o avanço PURO em direção ao alvo (a matemática sem cena — o pin afere
// o determinismo): devolve true quando CHEGOU (dist < kChegada)
bool stepTowards(f32& x, f32& z, f32 tx, f32 tz, f32 speed, f32 dt);

} // namespace npc
} // namespace vv
