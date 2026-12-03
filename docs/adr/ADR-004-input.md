# ADR-004 — Input

- **Estado:** ACEITE · joystick+salto editáveis IMPLEMENTADOS E FUNCIONAIS · multitoque PARCIAL · gestos PARCIAIS (pinch manual) · acelerómetro/gamepad AUSENTES
- **Data:** 2026-12-03 · **Fontes:** auditoria bloco 6 (confirmada no código)

## Contexto

O input de jogo vive em `components/TouchControls.h` (0.7.3; F4-D): joystick
virtual + 1 botão «jump», campos EDITÁVEIS no Inspector de UI (posição em
frações da área útil — resolução-independente, tamanho, sensibilidade, zona
morta, cor), slots de toque (`joySlot_`/`btnSlot_`, `ownsSlot` impede a câmara
de roubar o dedo), `axis()` [-1,1]×sens e `action("jump")`. A física consome
via `components/InputMap.h` (liga 0..1 fonte `InputSource` por TIC). O caminho
do toque: Compose injeta com «o mesmo modelo InputState do AInputQueue
clássico» (`app/src/main/java/vv/goni/editor/EditorOverlay.kt:481`),
`pointerId→slot` + `pointerCount` (`:535`); ops `touchDown/Move/Up/Cancel` na
bridge (`editor-bridge/EditorBridge.cpp:1672-1686`); dois caminhos:
`composeOn ? g_viewportTouches.input() : g_input` (`platform/main.cpp:8424`).

## Problema

A auditoria provou: 1 botão de ação apenas; SEM framework de gestos
(GestureDetector grep = 0 — o pinch de 2 dedos é manual: orbit do viewport
`main.cpp:9243`, editor UI `ui/EditorUi.cpp:5673`); SEM acelerómetro
(grep SensorManager/ASensor/TYPE_ACCELEROMETER = 0); SEM gamepad;
SEM remapeamento em runtime (o `InputMap` liga UMA fonte por TIC).

## Decisão

1. Manter a arquitetura (fontes de input por componente + slots) — está certa
   e é testável sem GL.
2. Evolução por fases:
   - P1: **botões de ação adicionais** no `TouchControls` (a máquina de slots
     já existe — `btn2X/btn2Y/…` + `action("acao2")`; kinds do `Control`
     já recebem `Joystick`, o padrão é o mesmo).
   - P2: remapeamento por projeto (o `InputMap` ganha um mapa nome→fonte de
     ação; o `.goni` transporta).
   - P3: acelerómetro — Kotlin `SensorManager` → comando da bridge → nova
     `InputSource` (inclinarr o telemóvel). Opcional — a decidir pelo dono.
3. Gamepad FORA do roadmap imediato (bluetooth + polling no Android = risco de
   jank no touch path por fio de input extra).

## Alternativas

- **Reescrever o input em Compose (gestos na UI):** rejeitado — o modelo
  InputState partilhado (Compose + AInputQueue) é a razão de o Play e o
  editor terem o MESMO gesto; duplicar partiria o `c33_virtual`.
- **Multitoque >3 dedos / gestos de 3 dedos:** rejeitado — não há caso de uso
  num jogo de telemóvel em landscape 800×360 dp.

## Consequências

- **Positivas:** P1 é pequena e aferrável (o layout já é derivável dos
  campos); o jogo ganha botão de ação (correr/atirar) sem tocar na física.
- **Negativas:** até P2, jogos com esquemas alternativos de controlo não são
  possíveis; acelerómetro fica dependente de decisão do dono.

## Dependências

- P1: `Control.h` (kinds), `SceneSerializer` (campos não-default),
  `UiRuntime` (desenho em Play — o TouchControls desenha em ui/).
- P3: bridge + Kotlin (permissões de sensor NÃO precisam de runtime grant).

## Compatibilidade

Campos novos no `TouchControls` com defaults que reproduzem o layout único
de sempre (padrão 0.7.3/0.12-B: byte-compat no `.goni`).

## Riscos

- Sobreposição de botões em ecrãs pequenos (800×360 dp): mitigar com pins de
  layout mínimos (os botões nunca sobrepõem o joystick — teste geométrico).

## Critérios de aceitação

- **P1:** pin `test_joystick.cpp` — 2 botões + joystick simultâneos (3 slots)
  com `ownsSlot` correto; round-trip do serializer; no `c33_virtual`, 3 toques
  simultâneos na mesma frame sem perda.
- **P2:** `.goni` com remap carrega e a física usa a ação nova (pin de
  integração no `test_physics.cpp`).
- **P3:** pin de unidade da fonte do sensor (fake) + medição de custo por
  frame no CI antes de aceitar.
