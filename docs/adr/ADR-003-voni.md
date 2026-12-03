# ADR-003 — V.ONI (a linguagem de script)

- **Estado:** ACEITE · núcleo IMPLEMENTADO E FUNCIONAL · **FASE 1 (destroy + som) IMPLEMENTADA NESTA CAMPANHA (1.2.5)** · dicionários/classes/gravação AUSENTES · Blueprint visual PROPOSTO
- **Data:** 2026-12-03 · **Fontes:** auditoria bloco 8; `voni/` inteiro lido; o diff desta campanha

## Contexto

A V.ONI é uma linguagem própria com VM completa (`app/src/main/cpp/voni/`):
registo central (VoniRegistry — 1 handler + 1 linha + Docs obrigatória, zero
parser), runtime (`VoniVm.cpp` — `kCommands` lista fechada + dispatch por
caminho), linkers/tykers (`VoniAst.h:185-231`, `VoniTykers.cpp` — RFs com
rejeição de ciclos e teto de profundidade 256, 16 componentes), docs derivadas
do registo (gerador `voni_refgen` → `VONI_referencia.md`/`llms-full.txt`,
afinadas byte a byte pelo R-013), sandbox de 200k iterações por tick
(`core/VoniSystem.h`), estrutura `central main { on moment { } allmoments { } }`.
O dispatcher corre no `TickGroup::Update` (passo fixo — ADR-002).

## Problema

A auditoria provou ausências que travavam o gameplay: **destroy** de TIC e
**áudio por script** não existiam (greps `destru|dicion|classe|áudio|som|volume`
em `voni/` = 0 comandos; os únicos `play/stop/blend` são de ANIMAÇÃO,
`VoniTykers.cpp:546+`). Dicionários, classes e gravação por script também
não existem. O dono autorizou a fase 1: destroy + som.

## Decisão (o que a FASE 1 fez — 1.2.5)

1. **destroy(alvo) = SOFT-DESTROY**: o `EngineHost::destroyTic` desativa o TIC
   (`active=false` + `visible=false` — sai do jogo: `Scene::find` só vê ativos)
   SEM mutação estrutural. Porquê soft: (a) não parte as iterações do tick
   (`forEachActive`/`runs_`); (b) não contorna o undo do editor; (c) o sandbox
   do Play o repõe — o `PlaySnapshot` ganhou `actives` (handle+visible) e o
   restore re-ativa ANTES das poses (`core/PlaySnapshot.h`). O destroy REAL
   estrutural fica para fase futura (exige snapshot de existência — recreação
   de TICs ao sair do Play) e é decisão do dono.
2. **playSound(clip, volume?, loop?) / stopSound()**: comandos na `kCommands` +
   entradas `Kind::Comando` no registo (Docs obrigatória). O áudio vive no main
   (cache de clipes `.gi` + `AudioEngine`) — injetado por hooks
   (`VoniSystem::setAudioFns`, o padrão do `transition`); **a voz fica
   AGARRADA à run** (`Run::voices`): morre com ela (TIC destruído, stop do
   editor, sair do Play — `killVoices` em todos os pontos de erase). Nunca
   ficam vozes órfãs a tocar.
3. Defaults «indisponível» nas novas virtuals do `Host` (o padrão do
   `stopAnim/spawnTic`) — hospedeiros sem cena/áudio respondem com erro
   legível, o script não morre.
4. A referência pública foi REGENERADA do registo (`voni_refgen`) — R-013
   continua verde.

O que fica explicitamente DE FORA desta fase: dicionários, classes, gravação
por script (mic), eventos nomeados custom, Blueprint visual.

## Alternativas

- **destroy real estrutural (cena.destroy na hora):** rejeitado para já —
  invalida o `forEachActive` quando o top-level/on moment corre na fase 1 do
  tick, contorna o undo e fura o sandbox do Play (o snapshot só repunha poses).
  Fica como fase futura com snapshot de existência.
- **Áudio por componente de tyker (`som()`):** adiável — o pedido do dono era
  disparar som de LÓGICA de script (comandos em `allmoments`), não compor
  comportamento; os comandos cobrem ambos os casos.
- **stopSound(voiceId) com id na linguagem:** rejeitado — expor ids de voz à
  linguagem é estado maleável; «as vozes da run» cobre o caso de uso (jingle,
  loop de ambiente).

## Consequências

- **Positivas:** gameplay básico fechado (matar inimigos, dar som a eventos);
  zero risco de vida-órfã de áudio; o sandbox do Play continua honesto.
- **Negativas:** TICs desativados por destroy ficam em memória (bloat em
  jogos com milhares de destroys — aceitável na fase 1; o destroy real
  resolve na fase futura); destroy no editor Run (fora do Play) é
  persistente ao gravar (não passa pelo undo — documentado).

## Dependências

- `AudioEngine::play/stop` (0.8.11) + cache `audioClipFor` (main).
- `PlaySnapshot` (F4.2/B3) — estendido ADITIVAMENTE.

## Compatibilidade

Nenhuma mudança de formato `.goni`; os novos comandos são aditivos; a
referência pública regenera do registo (mesma fonte). `VoniEngineHost` ganhou
parâmetros de ctor COM DEFAULTS — os callers existentes (e o wiring092)
compilam sem mudança.

## Riscos

- Vozes agarradas à run: um script que queira um som que SOBREVIVA à run
  (ex.: música de fim de nível) não consegue — caso a tratar na fase de
  diálogos/eventos de jogo com um `playSoundGlobal` explícito.
- Soft-destroy + spawn: um TIC desativado continua a reservar nome único
  (spawn gera `box.001`…) — comportamento já aceite; a testar em jogo real.

## Critérios de aceitação (todos CUMPRIDOS na 1.2.5)

- Pins de linguagem: destroy Txt+TIC+erros que ensinam; playSound 3 formas +
  erros (caminho/volume/loop); stopSound com/sem argumentos
  (`tests/test_voni.cpp`).
- Pins de MOTOR: soft-destroy na cena real (TIC desativado, find não o vê,
  iteração do tick sobrevive); vozes morrem com a run (3 vozes → stopAll →
  3 stops); erro do clip chega ao diagnóstico do script; o snapshot repõe o
  `active` (com o `visible` de editor) — `tests/test_wiring092.cpp`.
- R-013 verde (referência = registo, byte a byte); `test_core` completo sem
  novas falhas (ver `IMPLEMENTATION_STATUS.md`).

## Blueprint visual (PROPOSTO — não implementado)

Viável e barato em risco: os nós geram o MESMO texto V.ONI (nós =
componentes/tykers, arestas = linkers) e a VM não muda; o validador com
«erros que ensinam» dá feedback perfeito ao grafo; o `ScriptEditor.cpp`
já tem editor+highlight; o registo já tem `skeleton` por entrada (base do
arrastar do nó). Esforço L. Fica para o dono autorizar.
