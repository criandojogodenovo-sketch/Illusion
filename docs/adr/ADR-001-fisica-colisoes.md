# ADR-001 — Física e colisões

- **Estado:** ACEITE (arquitetura) · física base IMPLEMENTADA E FUNCIONAL · colisores PARCIAIS · triggers/camadas/eventos AUSENTES · restituição/ragdoll/cordas AUSENTES
- **Data:** 2026-12-03 · **Fontes:** auditoria dos 12 blocos (confirmada no código), campanha 1.2.5 (ADR-003 FASE 1)

## Contexto

A engine corre num Realme C33 (Android 13, 4 GB RAM, GPU PowerVR GE8320, GLES 3.0 —
ver `docs/AGUA-AUDITORIA.md` §0). A física nasceu arcade (F4), orientada a
personagem, e evoluiu com o heightfield do terreno (T4). O `BodyComp`
(`app/src/main/cpp/components/BodyComp.h`) define 3 tipos (Static/Character/Rigid
— semântica Godot `move_and_slide`) e 4 formas (`std::variant<phys::Sphere,
phys::AABB, phys::OBB, phys::Capsule>`). O `PhysicsSystem`
(`app/src/main/cpp/physics/PhysicsSystem.cpp`) faz sweep+slide primitivo:
gravidade 18 u/s², damping `1-k·dt`, clamp de queda `kMaxFallSpeed`, repouso no
heightfield (`terrainRest`), **sem** solver de stacking/resting (PLACEHOLDER
documentado em `BodyComp.h:11-14`) e **sem** transferência de momento (o
empurrão num Rigid é editar `velocity` no Inspector).

## Problema

O que o dono pediu (auditoria): colisores editáveis com parâmetros, triggers,
camadas, raycasts e eventos de colisão; física de ragdoll, corda, corpo mole,
bola com restituição e tecido. O que existe hoje: tipo e forma do corpo trocam-se
no Inspector (`editor-bridge/EditorBridge.cpp:435-437`, flags `true,"s"`), mas
os **parâmetros da forma** (raio/extensões/altura) não têm props; greps por
`trigger|layer|raycast|onHit` em `physics/` devolvem 0.

## Decisão

1. Manter o solver arcade sweep+slide (Euler semi-implícito, ver ADR-002) —
   **não** adicionar um solver generalista (Bullet/Jolt): determinismo aferrado
   pelos 1128 checks, binário pequeno, e o GE8320 não aguenta simulação pesada.
2. Ordem de evolução por fases (cada uma precisa de CONTINUAR do dono):
   - P1: parâmetros da forma editáveis no Inspector (raio/extensões/altura por
     variante do `std::variant`) — pequena, pura, sem tocar no solver.
   - P2: restituição simples (campo `restitution 0..1` no `BodyComp`, default 0
     = byte a byte de hoje) + eventos de colisão como comando V.ONI (`onHit`) —
     os pares de contacto já existem no `contacts_`.
   - P3: triggers (flag `isTrigger` + overlap sem resposta) e camadas (u8 mask +
     teste de bits no `moveBody`).
   - Depois (só com medição no C33): corda, ragdoll (a `SkeletonComp` do
     skinning já existe), stacking por iterações de posição.
3. `mesh collider` triângulado fica FORA (custo de sweep no telemóvel); o
   meio-termo futuro é convex hull (a avaliar com o bench R-017).

## Alternativas

- **Bullet/Jolt via CMake:** rejeitado — peso de binário, determinismo em risco,
  overkill para o estilo dos jogos-alvo (decisão coerente com §4 do STATE.md:
  evitar dependências pesadas).
- **Destruir o sweep e reescrever com GJK/EPA:** rejeitado — reescrita
  desnecessária; o sweep+slide cobre o caso de uso principal (personagem).

## Consequências

- **Positivas:** zero risco de regressão no caminho quente (física intacta nas
  P1-P3); cada fase é aferrável por pins puros no `test_core`.
- **Negativas:** jogos que precisem de empilhar caixas ou material bounce
  continuam sem suporte até P2+; o limite honesto (sweep lateral contra encosta,
  `docs/RELATORIO-TERRENO.md`) mantém-se.

## Dependências

- P1: nenhuma (Inspector + serializer só gravam não-default, padrão 0.12-B).
- P2 (eventos): o caminho RF/handler da V.ONI (ADR-003) — já existe.
- P3 (camadas): toca `moveBody` — exige pins de regressão novos.

## Compatibilidade

Campos novos são opcionais com default (`mask=0xFF`, `restitution=0`,
`isTrigger=false`) — `.goni` antigos reproduzem byte a byte o comportamento
anterior (regra §5 do STATE.md).

## Riscos

- Restituição: jitter de contacto (mitigação: só reflete `|v|` acima de um
  limiar; default 0 = comportamento de hoje).
- Camadas: esquecer um par no `moveBody` (mitigação: uma função única
  `layersCollide(a,b)` testada em tabela).
- Ragdoll/cordas: contactos por tick sobem — **só entra com medição no C33**
  (DrawStats + bench R-017); não há benchmarks inventados.

## Critérios de aceitação (por fase)

- **P1:** editar raio de uma esfera no Inspector e o corpo parar num chão
  diferente; round-trip `dump == dump(load(dump))` (o teste que apanhou o
  W-1); CI verde.
- **P2:** bola com `restitution=1` quica e estabiliza em N quiques (pin com
  contagem determinística); script V.ONI recebe `onHit` do par (pin no
  `test_wiring092.cpp`).
- **P3:** TIC em camada X atravessa TIC em camada Y e colide com Z (pin de
  tabela); trigger dispara 1× por entrada (pin de histerese).
