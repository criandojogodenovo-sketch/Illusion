# ADR-002 — Tempo e interpolação

- **Estado:** ACEITE · passo fixo IMPLEMENTADO E FUNCIONAL · interpolação de render AUSENTE (API reservada)
- **Data:** 2026-12-03 · **Fontes:** auditoria bloco 5 (confirmada no código)

## Contexto

O loop principal usa timestep fixo clássico: `fixedDt = 1/60` + acumulador +
guard anti-spiral de 5 passos/frame (`app/src/main/cpp/core/Time.h:15-18`,
`Time.cpp:15-35`). Toda a simulação (animação, V.ONI, transforms em
`TickGroup::Update`; física em `TickGroup::Physics`) corre dentro dos passos
fixos com `fixedDt` (`app/src/main/cpp/platform/main.cpp:11769-11774` e o loop
em `:11836-11844` — `g_systems.run` só existe nesse ponto). A ponte da UI
Compose corre por FRAME com dt real (`bridge::frameTick(g_frameDt)`,
`main.cpp:11824`). A pausa congela os passos e mantém o render
(`main.cpp:11834`). O `vm.dt` da V.ONI é o dt fixo passado pelo dispatcher
(`voni/VoniVm.cpp:1746`, `voni/VoniEngineHost.h:100-102`).

## Problema

O render desenha o ÚLTIMO estado fixo — sem interpolação entre passos. A
30 fps a simulação continua correta (2 passos/frame), mas visualmente o mesmo
estado é desenhado mais do que um frame. `Time::alpha()` existe e está
reservado («interpolação futura (F2+)», `Time.h:26`) mas NÃO é usado; greps
`interpol` em `physics/` = 0. Nota honesta: o efeito a 30 fps no C33 **não foi
medido** (o aparelho é do dono; sem benchmark inventado).

## Decisão

1. Manter o passo fixo 1/60 + guard de 5 (modelo correto e determinístico —
   os 1128 checks do `c33_virtual` dependem dele).
2. Interpolação de render como FASE própria (não na 1.2.5): guardar pose
   anterior por corpo no `PhysicsSystem`, e no draw escrever
   `pos = lerp(prev, curr, Time::alpha())` num caminho de render que NÃO
   alimenta a simulação de volta (senão o passo seguinte lê a pose interpolada
   e a física diverge).
3. Critério de não-regressão: com `alpha==1` (ou com o passe desligado) os
   goldens R-074 ficam BYTE-IDÊNTICOS — a interpolação é só de desenho.

## Alternativas

- **Timestep 100% variável:** rejeitado — perde determinismo e o contrato dos
  testes; a física fica dependente da taxa do aparelho.
- **Interpolar os Transform3D dos TICs diretamente:** rejeitado — o
  `TransformSystem` (FONTE ÚNICA, decisão §4 do STATE.md) e o gizmo leem esses
  valores; interpolar ali infetaria a edição. A pose interpolada vive SÓ no
  draw (cache de render por corpo).

## Consequências

- **Positivas:** simulação imune à taxa de render; a interpolação pode entrar
  por trás de uma flag sem partir nada.
- **Negativas:** mais um estado por corpo (prev/curr) e um passo extra por
  frame no draw — custo a MEDIR no C33 (DrawStats) antes de aceitar.

## Dependências

- `Time::alpha()` (existe); o caminho de draw das malhas (`render/BlockMesh`);
  goldens R-074 para o critério byte-idêntico.

## Compatibilidade

Nenhuma mudança de formato. O comportamento por omissão (interpolação OFF)
é o de hoje, byte a byte.

## Riscos

- Escrever a pose interpolada no transform do TIC por engano (a física lê-o) —
  mitigado por um struct de render separado + pin que afere que o
  `Transform3D` não muda entre o fim dos passos e o draw.
- Custo por frame no GE8320 — medir antes; se falhar o orçamento, a
  interpolação fica desligada por omissão (flag por projeto).

## Critérios de aceitação

- Pin puro: `lerp(prev, curr, alpha)` exato para 3 valores de alpha (0, 0.5, 1).
- Pin de não-contaminação: o transform do TIC após N frames interpolados é
  IGUAL ao de hoje (a simulação nunca vê a pose de render).
- Goldens R-074 com interpolação OFF: byte a byte os de hoje.
- Bench R-017 antes/depois no CI + relatório com os números (nada declarado
  sem medição).
