# ADR-008 — Gameplay: veículos, NPCs e diálogos

- **Estado:** ACEITE · destroy + som por script IMPLEMENTADOS NA 1.2.5 (ADR-003) · veículos AUSENTES · diálogos AUSENTES · IA de NPC AUSENTE (comportamentos primitivos existem) · eventos de jogo = a V.ONI
- **Data:** 2026-12-03 · **Fontes:** auditoria bloco 11 (confirmada no código)

## Contexto

O sistema de eventos do jogo É a V.ONI: `on moment`/`allmoments`, linkers
(ligações propriedade→propriedade com RF nomeada) e tykers (blocos de
comportamento ativados por RF — `follow`, `Change`, `camrig`…, com rejeição de
ciclos e teto 256 — `voni/VoniAst.h:185-231`, `voni/VoniTykers.cpp`). A
1.2.5 acrescentou `destroy(alvo)` (soft) e `playSound/stopSound` — os dois
blocos que faltavam ao loop de gameplay básico (matar inimigo, dar som a um
evento). Greps provam ausências: veículos (`vehicle|carro|roda|wheel|avião`
= 0 em código de jogo), diálogos de jogo (os «diálogos» do código são do
editor/permissões), navmesh/IA (`navmesh|pathfind|patrulha|npc` = 0).

## Problema

O dono pediu TICs de veículos (carro com carroçaria e rodas, moto, camião,
avião), diálogos e navegação/IA de NPC. Nada disso existe; o que existe são
os comportamentos primitivos da V.ONI e a física arcade (ADR-001).

## Decisão (ordem por fases)

1. **NPC por waypoints** (P1): waypoints = a `SplineComp` do ADR-007 (ou lista
   de TICs-alvo); o comportamento anda por `follow` + `limit` existentes;
   comando V.ONI `path(nome_da_spline)` novo (1 handler + 1 linha no
   registo). IA honesta: sem navmesh, sem steering — percurso determinístico.
2. **Carro** (P2): componente `Vehicle` NOVO — input pelo `InputMap` (ADR-004,
   o caminho fonte→física já existe), suspensão = força vertical
   `k·(repouso−dist)·amortecimento` por 4 raycasts contra o terreno
   (o `terrainRest` já devolve superfície), yaw pelo steer; rodas = TICs
   filhos com rotação X pela velocidade (o TransformSystem já propaga
   pais→filhos). Carroçaria = mesh de um `.gmesh` normal no MESMO TIC.
   Moto/camião/avião = PRESETS do carro (geometria/limites), não sistemas
   novos; avião = forças fake (empuxo + pitch), SEM aerodinâmica real.
3. **Diálogos** (P3): componente `Dialog` (lista de falas + opções +
   alvo) + painel `UiRuntime` (os Control/Button e as ações declarativas já
   existem) + comando V.ONI `dialog(nome)` para abrir. Sem áudio por linha
   até a gravação valer a pena (a gravação por script ficou FORA — ADR-005).
4. **Eventos de colisão** (P4, depende do ADR-001 P2): `onHit(A,B)` para a
   V.ONI — os pares de contacto já se contam no `PhysicsSystem`.

## Alternativas

- **Behavior trees/FSM de IA:** rejeitado — overengineering antes de haver
  jogos que o peçam; os tykers cobrem comportamento compositivo.
- **Navmesh real (recast):** rejeitado — peso de binário + geração lenta no
  telemóvel; waypoints cobrem o estilo.
- **Vehicle com solver de rodas físico:** rejeitado — sem solver de
  constraints (ADR-001), e arcade é o estilo do alvo.

## Consequências

- **Positivas:** cada fase é pequena, testável em pins puros e usa o que
  existe (InputMap, terreno, TransformSystem, UiRuntime, registo V.ONI).
- **Negativas:** NPCs sem desvio de obstáculos até haver `onHit` (P4); o carro
  arcade pode derrapar em encostas íngremes (limite do sweep lateral,
  documentado no RELATORIO-TERRENO).

## Dependências

- P1: ADR-007 (SplineComp) + `follow`/`limit` (existem).
- P2: ADR-001 (resti­tuição ajuda), ADR-004 (botões: acelerar/travar precisam
  do P1 do input — 2.º botão).
- P3: `UiRuntime` (existe) + Inspector.
- P4: ADR-001 P2 (eventos de contacto).

## Compatibilidade

Componentes/comandos novos aditivos; nenhum formato muda.

## Riscos

- 4 raycasts/tick por carro: barato, mas o teto de carros por cena deve ser
  medido no C33 (DrawStats) antes de prometer — sem benchmark inventado.
- Diálogo + UI em 800×360 dp: painéis de diálogo têm limite de linhas
  (pin de layout mínimo).

## Critérios de aceitação (por fase)

- **P1:** NPC percorre a spline fechada N voltas sem sair do raio (pin de
  tolerância); `path()` no registo com Docs (R-013 verde).
- **P2:** carro conduz com joystick+2.º botão, sobe rampa de terreno com
  inclinação < X sem atravessar (pin de integração no `test_physics.cpp`);
  as 4 rodas rodam com a velocidade (pin de rotação).
- **P3:** diálogo com 2 opções avança por toque e dispara `playSound` (pin
  e2e no `c33_virtual`); a UI não rouba o dedo do joystick (slots).
- **P4:** `onHit` chega ao script com o NOME do outro TIC (pin de par).
