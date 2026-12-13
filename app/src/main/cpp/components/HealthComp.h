#pragma once
// components/HealthComp.h — COMPONENTE VIDA (1.3.4 · a linha TPS —
// AUDITORIA-TPS §10: «Vida e dano: a HealthBar é só widget; sem HP
// lógico, sem dano/morte/respawn»).
//
// Um TIC com HealthComp tem VIDA: hp (0..hpMax) por runtime, MORRE a 0
// (some — visible=false — e dispara o evento `morreu()` da V.ONI, a
// leitura consome 1×) e RENASCE passados `respawnDelay` segundos (0 =
// morto fica morto) na POS DE NASCIMENTO do Play (capturada no 1.º tick;
// o PlaySnapshot repõe tudo ao sair — a sandbox de sempre).
//
// A FONTE ÚNICA do passo da vida é vv::healthPlayStep (em baixo —
// header-only GL-free, o molde do PlaySnapshot): o main chama-a no passo
// fixo EM PLAY ao lado do npcPlayStep; os testes chamam-na direto. O
// dano entra pela V.ONI (dano("alvo", q)) → Host::damageTic → o hp
// desce; a MORTE é SEMPRE do healthPlayStep (uma só dona de transições).
//
// Serializado: "hpmax"/"resp"/"respawnbirth" SÓ quando != default (o
// .goni de sempre não ganha um byte — componentes NOVOS, defaults NOVOS).
// O hp/birthPos/dead são RUNTIME (o TIC novo nasce cheio).
#include "core/Component.h"
#include "core/Types.h"
#include "math/Math.h"

namespace vv {

class Scene;

class HealthComp : public Component {
public:
    // ---- campos EDITÁVEIS (serializados quando != default) --------------
    f32  hpMax = 100.0f;        // o teto de vida (o hp nasce nele em Play)
    f32  respawnDelay = 2.0f;   // s até renascer (0 = morto fica morto)
    bool respawnAtBirth = true; // renasce na pos de nascimento do Play

    // ---- o RUNTIME (NÃO serializado) --------------------------------------
    f32  hp = 100.0f;           // 0..hpMax (o clamp é da defesa de sempre)
    bool dead = false;          // a 0 de hp (visible=false até renascer)
    bool diedPending = false;   // o evento morreu() — a leitura CONSOME
    f32  respawnLeft = 0.0f;    // o que falta do respawn (s)
    bool birthSet = false;      // a pos de nascimento já foi capturada
    Vec3 birthPos{0.0f, 0.0f, 0.0f};
};

// A FONTE ÚNICA do passo da vida (uma só dona de transições) vive NO
// HealthComp.cpp (GL-free — o molde do TouchControls.cpp): o main chama-a
// no passo fixo EM PLAY ao lado do npcPlayStep; os testes chamam-na direto.
// O contrato, por passo fixo:
//   • o 1.º tick captura a pos de nascimento e enche o hp (hpMax);
//   • hp <= 0 e vivo → MORREU: diedPending (o morreu() consome), some
//     (visible=false; o TIC fica ACTIVE — o find/física/scripts vêem-no:
//     o cadáver sólido é o limite documentado; a camada de colisão por
//     máscara da fila §15 resolve-o) e arma o respawn (respawnDelay>0);
//   • morto com respawn: conta atrás e RENASCE (visible, hp cheio, à
//     pos de nascimento se respawnAtBirth).
void healthPlayStep(Scene& scene, f32 dt);

} // namespace vv
