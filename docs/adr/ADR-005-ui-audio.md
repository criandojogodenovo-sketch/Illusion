# ADR-005 — UI de jogo e áudio

- **Estado:** ACEITE · árvore de UI + runtime IMPLEMENTADOS E FUNCIONAIS · ÁudioWorkspace+misturador IMPLEMENTADOS · áudio por script IMPLEMENTADO NA 1.2.5 · InputText IMPLEMENTADO NA 1.2.7 (P1 · RELATORIO-1.2.7.md) · ScrollVert IMPLEMENTADO NA 1.2.7 (P2 · idem) · o ESTILO DOS 2 MOCKUPS DO DONO (tokens azul-escuros, hub de barra lateral SEM fundo animado, editor com dock inferior + Inspector em secções) IMPLEMENTADO NA 1.2.10 (FASE 3 · RELATORIO-1.2.10.md) · A FASE 4 DO DONO IMPLEMENTADA NA 1.2.11 (a aba UI estilo Canva — o editor de UI em painel dedicado com os rects RESOLVIDOS da engine, âncoras/snap/camadas/pincel de estilo, o Control editável pela bridge; a aba Áudio no dock — clipes/import/pré-escuta + o MISTURADOR Música/Efeitos/Interface PERSISTIDO no manifesto (settings.audio) + o 3D mín/máx + o barramento por TIC; o playSound com barramento e o uiPressed() à V.ONI · RELATORIO-1.2.11.md) · rotação de ecrã AUSENTE (lock global)
- **Data:** 2026-12-03 · **Fontes:** auditoria bloco 7 (confirmada no código)

## Contexto

A UI de jogo é a árvore `UIRoot` + `Control` (`components/Control.h`, 0.12-B,
inspirado no Godot): Label/Button/Panel/Image/Menu/Card/Article/VBox/HBox/
Joystick são KINDS do mesmo componente (cláusula anti-overengineering), o
runtime é `ui/UiRuntime.h` (âncoras 3×3, draw por cima da cena sem depth,
hit-test topo-ganha, ações declarativas — painéis por nome, carregar cena,
spawn de preset), o layout é fonte única (`controlRect`), o editor de UI é o
`ui/EditorUi.cpp` e a timeline de animação 2D é o `ui/Timeline.h` (scrub que
aplica pose ao vivo, keys por row, linear↔bezier).
O áudio: `core/AudioEngine.h` (misturador de software puro — vozes com
cursor/loop/volume/pitch/posicional por raio, sem locks no callback),
`components/AudioPlayer.h` (o TIC de áudio), `platform/AudioOut.*` (backend
AAudio/stub), `assets/AudioCodecs.cpp` (`.gi`), `ui/AudioWorkspace.h`
(0.8.11 — import/gravação/preview/apagar/atribuir/renomear, picos por clip).
A gravação já existe no workspace (com permissão de micro, `StorageBridge.cpp:871`).

## Problema

A auditoria provou ausências: widgets de texto/entrada e scroll/grid de
conteúdo (a UI de jogo é display+botões); a rotação de ecrã está bloqueada
GLOBALLY no manifest (`app/src/main/AndroidManifest.xml:63-65,80-82` —
`sensorLandscape` + `configChanges`) e o Kotlin nunca chama
`setRequestedOrientation` (grep = 0); o áudio por script não existia
(resolvido na 1.2.5 — `playSound/stopSound`, ADR-003).

## Decisão

1. **Áudio por script: FEITO na 1.2.5** (ver ADR-003) — os clipes importados
   na aba Áudio são tocáveis por script; as vozes morrem com a run.
2. Widgets novos como KINDS do `Control` (o padrão Joystick): P1 `InputText`
   — **FEITO na 1.2.7** (o teclado in-app é o `drawTextInput` purpose 19 do
   editor — o MESMO `keyboardLayout`; a escrita é AO VIVO pelo hook `onInput`
   do Control, que pode FILTRAR/RECUSAR; a prop `texto` lê/escreve pela
   V.ONI; o pre-claim do diálogo não rouba o dedo do joystick) —
   P2 `ScrollVert` — **FEITO na 1.2.7** (filhos com offset −`scroll`, o h é o
   viewport FIXO; o drag é a máquina ScrollMath com o TAP re-despachado; o
   hit-test clipa ao viewport; `scroll` só viaja quando != 0). Cada um foi
   1 kind + draw/hit-test no `UiRuntime` + payload serializado.
3. Rotação de ecrã: FORA do roadmap imediato; se o dono a pedir, o caminho é
   `activity.requestedOrientation` ao abrir/fechar a janela (a activity tem
   `configChanges=orientation|screenSize` → NÃO é recriada; a surface é
   redimensionada e a máquina de recuperação EGL existente
   (`main.cpp:6442,6536` — ackSwapLoss/contextRecover) trata o caso). Os
   painéis Compose precisam de layouts portrait — esforço L, risco médio-alto
   no C33 (resize de ANativeWindow no driver — não medido).
4. Gravação por SCRIPT fica desligada: a gravação é uma ferramenta do EDITOR
   (permissão + UI dedicada); expô-la a scripts abre risco de gravação
   involuntária em jogos partilhados.

## Alternativas

- **HTML/WebView para a UI de jogo:** rejeitado — peso, jank, e a UI atual é
  testável em CPU (batches) — um ativo estratégico do projeto.
- **Desbloquear a rotação globalmente:** rejeitado — o jogo e o editor 3D são
  desenhados para landscape 800×360; retrato partiria os painéis.

## Consequências

- **Positivas:** a UI continua pura/aferrável; cada widget é pequeno e
  compatível (kinds ignorados por builds antigas — forward-compat do
  SceneSerializer).
- **Negativas:** sem scroll, UIs com muita lista ficam apertadas até P2;
  jogos em retrato não são possíveis (decisão de produto, documentada).

## Dependências

- P1 (InputText): IME do editor de script (existe); `UiRuntime` hit-test.
- P2 (Scroll): `ui/ScrollMath.h` (existe, usado pelo AudioWorkspace).

## Compatibilidade

Kinds novos + campos não-default no `.goni` (padrão da casa). Nada muda nos
kinds existentes.

## Riscos

- InputText em telemóveis com IME agressivo (o editor de script resolveu —
  reusar o mesmo caminho); scroll em UI com âncoras — pins geométricos.

## Critérios de aceitação

- **P1:** pin de escrita (toque→focus→input→`onInput` do Control) + serialização;
  no `c33_virtual`, escrever num InputText durante o Play não rouba o dedo do
  joystick (slots).
- **P2:** pin de conteúdo 3× a altura com âncora de fundo; o último item
  acessível por scroll.
- **Áudio (1.2.5, cumprido):** pins `test_voni.cpp`/`test_wiring092.cpp`
  (ADR-003) + referência regenerada.
