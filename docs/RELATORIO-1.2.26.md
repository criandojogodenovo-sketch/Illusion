# RELATORIO-1.2.26.md — A ESTABILIDADE: OS RENDERERS NO BOOT + O WATCHDOG DO «COLAR»

**versionCode 189 · versionName '1.2.26'** (o gate R-015 afere o par
build.gradle ↔ workflow ↔ relatório). O **BLOCO 1** da fase do objetivo
único («um utilizador consegue criar, editar, jogar e exportar um jogo
simples só no telemóvel»): **estabilidade, prioridade absoluta — (1) a
água, a corda e a vegetação visíveis no C33; (2) o fim do travamento do
motor.** Sem funcionalidades novas.

A base: a ponta real de `wip/paridade-1.2.13` (8e09c23 = tag
**v1.2.25-C33**, vc 188 — o último run verde nos 4 jobs). NOTA de
fidelidade ao prompt: o dono disse «ponta actual de integracao-1.2.4» —
verificado AO VIVO: esse ramo está no estado **1.2.9** (vc 172,
0da7df6) e é **25 commits ATRÁS** da ponta real (que o CONTÉM por
inteiro, 0 commits únicos); basar nele destruiria 16 releases
(1.2.10..1.2.25). A 1.2.26 basa-se na ponta REAL e diz-o aqui.

---

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| A causa da água/corda/vegetação invisíveis é o **boot que nunca inicializa os 3 renderers** (as camadas registadas FALTAVAM na `bootLayers` do INIT_WINDOW) | **PROVADO** (ficheiro:linha) | main.cpp: a `bootLayers` listava só gpu-cube/grid/sky/particles/renderer; «ropes»/«agua»/«vegetacao» registadas no gestor (glResourcesRegister) mas fora da lista — o init delas só corria num `contextRecover` (perda de contexto). M-1 (apagar as 3 da lista) reproduz AO VIVO o sintoma do dono no c33_virtual: 5 checks vermelhos |
| Os shaders da água/corda/vegetação já eram GE8320-safe | **PROVADO** (leitura) | WaterShader.h: FS com `precision highp float;`+`precision highp int;` (a lição P0/R-076 desde a 1.2.9); RopeRender: shader mínimo (posição+cor); VegetationShader: o hash `uint` vive no **VS** (int/uint highp por defeito na spec GLES3) e o FS tem o highp int. A hipótese (a) do prompt (MEDIUMP) está REFUTADA para os três — a (b) «o init nunca é chamado» é a verdadeira |
| A linha «o renderizador da água não inicializou» chega à Consola com o nome REAL do TIC | **PROVADO** | Os três `drawdiag::report` passam `wt2->name/rtN->name/vtD->name` (o nome próprio do TIC); o preset cria «Water»/«Rope»/«Vegetation» (1.2.24). O print do dono «StaticBody3D (Água)» era um TIC genuinamente chamado StaticBody3D com o componente Água attachado (fluxo AddComponent) — o nome estava CERTO; a mensagem melhora em 1.2.26 com a nota «512 plantas»/«shader simples» na linha positiva |
| O travamento (dump 1.2.25/188: tick parado 1099 ms, held=false, goni-engine em do_epoll_wait, últimos comandos setOverlay/setViewportRenderMode 200/select) = **o loop no ramo bloqueante `ALooper_pollAll(-1)`** | **PROVADO** (por eliminação + reprodução) | O loop só bloqueia em epoll com `!g_ready` (g_ready só vai a falso no TERM_WINDOW/DESTROY); um INIT que falha a meio (EGL/renderer) faz `break` SEM retry — o sistema NÃO re-envia o INIT e o motor dorme PARA SEME. A janela do overlay Compose é um DIALOG com janela PRÓPRIA — segue viva («botões respondem, viewport não»). Reproduzido no c33_virtual com o injetor `eglstub::failNextInitCalls` (a assinatura exata: !g_ready com a janela viva) e CURADO pelo watchdog |
| O **modo 200** (a escala de render — 200% supersampling, NÃO uma vista) trava o motor | **HIPÓTEESE REFUTADA no plano lógico** | SceneScale.h: os «modos» são escalas (50..200%, -1080/-1440); o caminho 200% (FBO offscreen + glBlitFramebuffer) tem fallback gracioso (ViewportFbo.reject → render direto). A FASE 1.2.26 cicla os 8 modos × {sem seleção, TIC selecionado} × {editor, Play}: o tick anda e o frame desenha em TODOS (a prova LÓGICA). **O comportamento do DRIVER GE8320 com o modo 200 fica NÃO VERIFICADO sem o aparelho** — é o passo 1 da lista §7 |
| O watchdog do boot recupera a janela sozinho («o sair e voltar a entrar do dono, agora automático») | **PROVADO** (c33_virtual) | bootWatchdogDue (a decisão pura) + bootWatchdogRun (TERM+INIT sintético): a FASE 1.2.26 mostra o boot a FALHAR (assinatura do dump), o watchdog a ESPERAR 0.5 s, a ACORDAR com a janela viva, a janela a RENASCER e o frame a VOLTAR — com o motivo no log e no anel de eventos |
| O dump do detector distingue «pausado de propósito» (fundo do Android) de «bloqueado» | **PROVADO** (c33_virtual) | A linha «loop:» no probe: fundo = `ready=0 boot=ok`; stall = `ready=0 boot=1/6…` com retries; bloqueio de swap = `ready=1` com o tick parado. O PerfMonitor (Kotlin) cola a linha «loop:» no grito MOTOR PARADO e no dump |
| As ondas visíveis, a corda desenhada, a vegetação em instâncias NO ECRÃ DO C33 | **NÃO VERIFICADO** (sem aparelho — a regra da casa: CI verde não prova ecrã) | A lista «o que testar no C33» no §7 — um passo, um resultado esperado; nada se declara concluído sem o screenshot do dono |

## §1 — PARTE 1: a água, a corda e a vegetação invisíveis

### 1.1 O diagnóstico pedido (o item 1 do prompt — onde o init é chamado)

O init dos três renderers vive no sistema de camadas da F1
(0.12-Z2): `glResourcesRegister()` regista `layerRecreateRopes/Water/Veg`
(que chamam `g_ropes/g_water/g_veg.init()`), e o `APP_CMD_INIT_WINDOW`
recria as camadas pela `bootLayers`. **O caminho do editor Compose é o
MESMO** — a UI Compose é um overlay sobre a MESMA engine (o Dialog não
tem contexto GL próprio); não há «init do editor C++» vs «init do
Compose»: há UM boot. A falha: a `bootLayers` NÃO incluía as três
camadas — o prompt pergunta «se chega a ser chamado no caminho do
editor Compose»: **não chegava a ser chamado em NENHUM caminho** (só no
`contextRecover` de uma perda de contexto, que um arranque saudável
nunca dispara — por isso o sintoma aparecia «do nada» e um
fundo/recents às vezes o curava).

### 1.2 O registo por shader (o pedido: compile/link/info-log/getError/versão/precisão)

Já existia e está confirmado: cada renderer faz `glGetShaderiv
(GL_COMPILE_STATUS)` + `glGetShaderInfoLog` (LOGE por shader) +
`glGetProgramiv(GL_LINK_STATUS)` + `glGetProgramInfoLog` + o dreno do
`glGetError` (o `drainGlErrors` da casa antes de cada passe — «os
pecados de trás não são da água»). **NOVO em 1.2.26**: a linha
**glcaps** por INIT_WINDOW no engine.log (renderer · GL · GLSL · FS
highp float/int bits+range — `logGlCapsOnce` no main) e os «pronto» dos
três renderers TAMBÉM no engine.log (a Consola do editor lê-o — antes
só o logcat via o nascimento).

### 1.3 O fallback simples garantido (o item 3)

`WaterRender`/`VegetationRender` ganham o par SIMPLES
(`kVertexSimpleSrc`/`kFragmentSimpleSrc`): posição + cor + alpha (a
água: a grelha posicionada SEM onda/normal e o FS cor+alpha; a
vegetação: o bilboard SEM vento/hash e o quad SÓLIDO na cor do tipo —
ambos com o `precision highp int;` da lição P0). O init tenta o
COMPLETO; se compilar/ligar falhar, o SIMPLES assume (`fallback_`), o
AVISO vai à Consola (elog::warn — o canal que o tail lê) e o draw
CONTINUA (1 draw call; a linha positiva ganha a nota «shader simples»).
Se até o SIMPLES falhar: o errBuf_ de sempre (o DrawDiag diz o motivo —
nunca o silêncio). A corda é o caso honesto documentado no código: o
shader dela JÁ É o mínimo garantido (posição+cor); um «fallback» seria
idêntico a ele.

### 1.4 A vegetação desenha instâncias reais (o item 4)

`VegetationRender::draw`: `glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0,
4, n)` — n instâncias (o atributo divisor 1), bilboards procedurais
(capim 3 lâminas/arbusto/árvore tronco+copa, MASK discard). **NOVO**: a
linha positiva da Consola ganha a NOTA «N plantas» (a contagem REAL do
draw — o dono lê as instâncias sem abrir o log) e os motivos de
«contagem 0» já existiam desde a 1.2.14 («densidade×raio dá 0 plantas»,
com os valores).

## §2 — PARTE 2: o travamento com a UI viva

### 2.1 A auditoria das esperas (o item 7)

- `ALooper_pollAll(g_ready ? 0 : -1)`: **a única espera sem timeout do
  loop** — e só no ramo `!g_ready`. Era a armadilha: um boot falhado
  deixava o loop aí PARA SEME (o dump: do_epoll_wait). CURA: enquanto o
  boot está falhado com a janela viva, o poll usa **timeout 500 ms** —
  o loop acorda para RE-TENTAR.
- `eglSwapBuffers` (via `swapAndWatch`): o retorno é verificado
  (EGL_CONTEXT_LOST/BAD_ALLOC → `contextRecover` no MESMO frame — a
  0.12-Z2 F1; BAD_SURFACE/BAD_NATIVE_WINDOW esperam o TERM/INIT do
  sistema, documentado). Um swap que BLOQUEIA no driver (buffer queue
  cheia) é invisível à própria thread — para isso existe o DETECTOR: o
  PerfMonitor grita ao 1 s e o dump (agora com a linha «loop:»
  `ready=1` + tick parado) aponta EXATAMENTE para esse caso.
- `ackSwapLoss`/recuperação de contexto: a cadeia 0.12-Z2 confirmada
  intacta (a sonda por frame `contextEnsureAlive` + o gestor de camadas
  `recreateAll` + o cooldown de 30 frames); o R-072 segue verde.
- A fila de frames: o motor não tem fila própria — desenha ao ritmo do
  loop (poll 0 = contínuo); a fila que o dump mostrava era a da BRIDGE
  (vazia = a engine drenou — o bloqueio era DEPOIS do drain, no loop).

### 2.2 O watchdog do boot (o item 8: «timeout e recuperação a 1 s»)

O stall provado é o boot falhado (não há frame PORQUE não há g_ready) —
a recuperação a 1 s pedida é o WATCHDOG: `bootWatchdogDue` (falhou +
janela viva + ≥0.5 s) e `bootWatchdogRun` (o ciclo TERM+INIT SINTÉTICO
— o MESMO caminho do lifecycle, zero atalhos). O passo falhado fica
registado (`g_bootFailStep`) e o MOTIVO viaja no log («o boot FALHOU no
passo «X» — a recriar a janela (tentativa #N)») e no anel de eventos.
No c33_virtual: o «colar» é REPRODUZIDO (a assinatura exata do dump) e
CURADO (a janela renasce, os renderers voltam, o frame anda).

### 2.3 O dump alargado (o item 9)

`platform/EngineLoopDiag.h` NOVO (GL-free, mutex-guarded): o anel dos
últimos **20 eventos do MOTOR** (lifecycle completo, passos de boot,
perda/recuperação de contexto, falhas de swap, watchdog, mudanças de
modo de render) + o retrato (ready, frames, renderMode, play/pausa,
inits/terms/recuperações/retries, bootFail). A sonda `probe()` da
bridge cola o bloco «=== o estado do loop da engine ===» (a linha
«loop:» + os eventos) — o dump do PerfMonitor ganha-o
AUTOMATICAMENTE. O grito «MOTOR PARADO» (Log.e, 1×/s) leva a linha
«loop:» consigo (o PerfMonitor extrai-a da sonda — runCatching, o
detector nunca é a vítima). **A distinção pedida**: fundo do Android =
`ready=0 boot=ok` (o sistema é dono da janela — NÃO é travamento);
stall do boot = `ready=0 boot=<passo>` com retries a subir; loop vivo
com swap preso = `ready=1 frames` congelado.

### 2.4 O teste de regressão do modo que falha (o item 10)

A FASE 1.2.26 do c33_virtual cicla **os 8 modos** (50/75/100/125/150/
200/-1080/-1440) × {sem seleção, TIC selecionado} × {editor, Play}: em
cada passo o modo APLICA (`g_viewportRenderMode`) e o frame ANDA
(`g_framesDrawn` — o tick visível, agora contado em TODOS os exits do
`frame()`). **Nenhum modo trava** — o que falhava era o LIFECYCLE (o
boot), não a escala 200; a regressão vigiada é a R-084 (camadas +
watchdog) + a sentinela de fonte + a FASE. O comportamento do DRIVER
GE8320 no modo 200 (custo/estabilidade do FBO 2×) é medição do dono.

## §3 — A sentinela R-084 + os pins

- `tests/test_sentinels.cpp`: **regress_boot_layers_1226** (R-084) — as
  3 camadas na bootLayers + o watchdog no loop (fonte afervada, o molde
  R-068/R-072).
- `tests/test_estabilidade1226.cpp` NOVO (5 pins): o fallback da água e
  da vegetação (o injetor `failShaderCompileCalls` do stub mata o
  COMPLETO; o SIMPLES assume; o aviso chega ao engine.log; o re-init
  saudável LIMPA o fallback), os fontes mínimos do fallback (sem
  onda/Fresnel/hash/discard; com o highp int), a NOTA da linha positiva
  (lastNoteOf novo), o ANEL de eventos (os últimos 20, cronologia, a
  linha «loop:», boot=ok).
- `tests/c33_virtual.cpp`: a FASE 1.2.26 (6 passos — ver §2/§1; 25
  checks) + 2 CONTRACT CHANGES documentadas nos pins de 1.2.9 (o
  «precision highp int;» e o cross do bilboard contam 2 agora: o shader
  COMPLETO e o SIMPLES; o fallback repete os básicos garantidos).
- `PerfMonitor.kt`: o grito MOTOR PARADO com a linha «loop:» (a
  distinção fundo≠bloqueio no logcat também).
- Stubs: `glstub::failShaderCompileCalls` (o injetor de compile — o
  molde do failNextGenObjects), `eglstub::failNextInitCalls` (o injetor
  do boot), `glGetString`/`glGetShaderPrecisionFormat` (a linha glcaps
  no hospedeiro).

## §4 — O que NÃO mudou (a cláusula calma)

Zero funcionalidades novas de produto: o .goni/.gmesh intocados, a ABI
da bridge só APPEND (`engineLoopDiag` NO FIM do Host), o protocolo 2
idem, os DrawDiag report com um parâmetro OPCIONAL (os pins antigos
seguem verdes), o draw da água/corda/vegetação pixel-idêntico com os
shaders completos (o fallback só entra se o completo MORRER).

## §5 — As MUTAÇÕES coladas (quebrar → vermelho → repor → verde)

- **M-1** (as 3 camadas apagadas da `bootLayers`): VERMELHO ×5 na FASE
  1.2.26 — `os TRÊS renderers nascem no BOOT`, `o log do boot da
  água/corda/vegetação`, `a linha POSITIVA da água` (O SINTOMA DO DONO
  REPRODUZIDO AO VIVO). REPOSTA: `HARNESS VERDE — 1326 check(s), 0
  falha(s)`.
- **M-Ea** (o fallback devolve false sem tentar o SIMPLES —
  `prog_ = 0;` no lugar do buildProgram simples): VERMELHO ×2 no pin
  `estabilidade1226_agua_o_fallback_simples_garante_o_draw`
  (`wr.init()` + «o SIMPLES garantido NÃO assumiu (a água ficaria
  invisível — o print do dono)»). REPOSTA: OK.
- **M-Eb** (o anel sem história — só a vaga 0): VERMELHO ×2 no pin do
  anel (`evento-06` sumiu + a cronologia partiu). REPOSTA: OK.

## §6 — As provas da suite (o hospedeiro; o CI é o árbitro)

- `test_core` local: 1534 testes — 1533 OK + **a ambiental de sempre**
  (R-039 ENOSPC do disco da sandbox, `sentinela_r039_50m_verts…` — a
  flake documentada; no CI passa).
- `c33_virtual` local: **1326 checks, 0 falhas** (a FASE 1.2.26 incluída).
- Baseline confirmada ANTES das edições (1528: 1527 OK + R-039) — as
  4 falhas intermédias durante o desenvolvimento (2 pins de contagem de
  1.2.9 + R-068/R-072 enganados pelo switch de nomes novo) foram
  diagnosticadas e curadas (o switch virou if/else de propósito — as
  sentinelas procuram os `case APP_CMD_*` REAIS).

## §7 — O QUE TESTAR NO C33 (um passo, um resultado esperado)

Nada disto está declarado concluído sem estas capturas do dono:

1. **A água desenha com ondas**: instalar o APK 1.2.26 → projeto novo →
   «+» → **Water** → a Consola mostra `WaterRender: pronto` e a linha
   `draw: o TIC «Water» (Água) desenha — 1 draw(s), N vértices, pos…` →
   **a superfície azul aparece na viewport COM as ondas a andar** (a
   crista viaja na direção do vento). Screenshot esperado: água visível
   + a linha da Consola. (Se sair CHATA sem Fresnel: a Consola diz
   «shader SIMPLES» — capturar igual.)
2. **A corda desenha**: «+» → **Rope** → a linha do prego âmbar
   esticada para baixo desde o 1.º frame do EDITOR (sem Play). Com
   Play: a corda balança (verlet).
3. **A vegetação desenha instâncias**: «+» → **Vegetation** → a linha
   positiva termina em «— N plantas» (a contagem real) → erva/arbustos/
   árvores VISÍVEIS à volta do TIC (com vento: a copa dobra).
4. **O ciclo de escalas SEM travar**: Definições → escala de render →
   passar por 50/75/100/125/150/**200**%/1080/1440 → **a viewport nunca
   colga** (pode ficar mais lenta no 200% — anotar o FPS do topo). No
   200%: capturar o FPS e dizer se a imagem fica MAIS suave (o
   supersampling).
5. **O «colar» morreu** (o teste do sintoma original): com o editor
   aberto, ir ao fundo (Home) e VOLTAR (recents) 3× seguidas → **a
   viewport volta a desenhar em TODAS as voltas sem sair da app**. Se
   alguma vez colar: esperar 1 s — o watchdog RE-CRIA a janela sozinho
   (a Consola mostra `watchdog: o boot FALHOU no passo «…» — a recriar
   a janela` e `RECUPEROU`) — capturar essas duas linhas.
6. **O dump diz porquê** (se algo colar mesmo assim): o cartão do
   arranque seguinte (ou `c33-last-freeze.txt`) agora tem o bloco
   `=== o estado do loop da engine ===` com a linha `loop: ready=…
   boot=…` e os últimos 20 eventos — capturar o ficheiro INTEIRO.
7. **A linha glcaps**: no arranque, a Consola mostra `glcaps: renderer
   PowerVR GE8320…` — capturar a linha (confirma as precisões do FS no
   device).

## §8 — Os passos seguintes (o resto do objetivo único)

O BLOCO 1 fecha aqui (estabilidade). A fila: BLOCO 2 (Play em janela +
painéis flutuantes + barras finas), BLOCO 3 (o bug grave dos canais de
animação), BLOCO 4 (colisores visíveis), BLOCO 5 (a UI de jogo
decente), BLOCO 6 (a matemática V.ONI + o jogo de referência
«Recolha»), BLOCO 7 (exportar APK/AAB) — cada um com a sua release, o
seu relatório e a sua lista «o que testar no C33».
