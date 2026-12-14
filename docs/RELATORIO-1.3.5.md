# RELATORIO-1.3.5.md — O PLAY SÓ COM O JOGO, O TOQUE E A CONSOLA HONESTA

**versionCode 200 · versionName '1.3.5'** (o gate R-015 afere o par
build.gradle ↔ relatório). A ordem do dono (a «1.3.5 — Play isolado,
toque, Consola» do prompt de três releases — o §15 da AUDITORIA-TPS
proposta e renumerada: a «1.3.5» antiga das camadas de colisão cede à
linha do dono; fica registada na fila).

- **(A1) o Play mostra SÓ o jogo** — o scrim opaco cobre o editor
  inteiro (a Hierarquia, o Inspector, o dock, a barra de topo/ferramentas
  deixam de ver-se por baixo), a GRELHA da engine morre em Play salvo o
  toggle explícito do chrome, e a janela AVISA quando a cena não tem
  câmara de jogo;
- **(A2) o 1.º toque na Hierarquia selecciona** — o contrato FASE UI C do
  editor C++ restaurado (o OLHO e o ⋮ só existem na linha SELECIONADA);
- **(A3) os nomes com reticências** — o nome da linha e o título do
  painel deixam de cortar a uma letra / dobrar com o chip «1 ×»;
- **(A4) a Consola honesta** — o «×N» colapsa o spam, o chip do contador
  FILTRA os erros, e o ponto vermelho da barra de topo acende SÓ com
  erros NOVOS (o «215 erro(s)» explicado);
- **(A5) só auditoria** — o recurso do editor C++ de executar o script
  NA CENA sem Play (encontrado: função, ficheiro:linha) + a proposta do
  port com snapshot e restauro.

**Não se tocou no caminho de boot nem na janela de Play (o molde de
1.2.29/1.2.30 segue); água, vegetação e corda continuam estacionadas.**

## §1 O que foi implementado

### A1 — O PLAY MOSTRA SÓ O JOGO

A causa dos quatro sintomas do print (Hierarquia/Inspector/toolbar «à
volta» + a grelha):

1. **O scrim era translúcido** — `EditorOverlay.kt:883-901` (as quatro
   faixas a `bg.copy(alpha = 0.80f)` do `playScrimBands` + o scrim cheio
   do mesmo tom): o editor por baixo ficava VISÍVEL escurecido. **A
   cura**: as faixas e o scrim cheio passam a `IllusionTokens.bg` SÓLIDO
   (`EditorOverlay.kt` — a ordem literal do dono: «Cobre o editor com
   scrim modal; fica o Stop e o HUD do jogo»). O toque continua preso
   (o `pointerInput` do scrim ocupa o hit-path — o editor por baixo
   não recebe NADA) e o Stop do chrome repõe o editor exato.
2. **A grelha desenhava em Play** — `platform/main.cpp:8151-8155` (o
   `showGrid` só olhava os masks de debug `gldbg`, NUNCA o playMode; o
   passe 3D do Play corre full-screen — `main.cpp:10201` — e a grelha
   ia junto). **A cura**: `showGrid` ganha `&& (!g_editor.playMode ||
   g_playGridOn)` — a grelha é chrome de EDIÇÃO, morre em Play. O
   **toggle explícito** (a ressalva do dono: «salvo toggle explícito») é
   a camada session-only `playGrid` no canal `setViewportLayer`
   (`main.cpp:13133-13190`, ao lado de `colliders`/`icons`), com o botão
   no chrome da janela (`EditorOverlay.kt` — o ícone da grelha junto ao
   pausa/stop; o estado REAL vem do eco `viewportLayers.playGrid` do
   snapshot — `EditorBridge.cpp:2771-2775`). Os glifos e os colisores já
   estavam mortos em Play por construção (`main.cpp:10908`,
   `main.cpp:12800`); os gizmos idem (`main.cpp:1114`).
3. **Sem câmara: aviso claro** — o snapshot publica `play.camera`
   (`EditorBridge.cpp:2695-2698` via o hook novo `bh.playHasCamera`
   — `main.cpp:13041-13050`, lê `findActiveCameraTic` —
   `core/CameraUtil.h:22`): quando a cena NÃO tem câmara de jogo, o
   chrome acende a faixa amarela «sem câmara de jogo — a vista é a do
   editor (cria um TIC «Câmara»)» (`EditorOverlay.kt` — sob a linha de
   estado do chrome; some quando há câmara). O jogo segue a correr na
   câmara do editor (o fallback de `main.cpp:10187`) — mas o dono PASSA
   a SABER, em vez de adivinhar pelo enquadramento estranho.

### A2 — O 1.º TOQUE NA HIERARQUIA SELECIONA

**A auditoria da causa provável (a hipótese do dono era a 1.3.2):**
confirmada com uma nuance. A 1.3.2 (`3489cc1`, a PARTE C da paridade)
acrescentou à `HierarchyPanel.kt`: o arrasto por longa-prensa (o
`detectDragGesturesAfterLongPress` da LazyColumn — `HierarchyPanel.kt`
`pointerInput(flat)`) — **que NÃO consome o toque simples** (o tap
chega ao `.clickable` da linha: o detector de longa-prensa espera 400 ms
e devolve null no UP; o tap limpo passa) — e o chip «N ×». **A causa
real**: a 1.3.2 desenhou o OLHO (30dp) e o ⋮ (30dp) clicáveis em TODAS
as linhas (`HierarchyPanel.kt` da 1.3.2), e a zona de 40dp do ícone de
tipo alterna a multi-selecção em qualquer linha. O editor C++ NÃO
funciona assim: **os controlos só existem na linha SELECIONADA** — o
contrato FASE UI C, `ui/EditorUi.cpp:1286-1290`: «o OLHO e o ⋮ só
respondem na linha SELECIONADA (o desenho é o contrato; nas outras
linhas a zona é corpo da linha — seleciona)» e `EditorUi.cpp:1116-1118`
(«nas linhas NÃO selecionadas o nome usa a largura TODA»). No C33, o
1.º toque na zona do OLHO/⋮ (60dp finais da linha) abria o diálogo ou
trocava a visibilidade EM VEZ de seleccionar — e na zona do ícone
(40dp) alternava a multi em silêncio (só o chip pequeno acende) — o dono
toca de novo e «à 2.ª ou 3.ª vez» a linha acende: o sintoma exato do
print.

**A cura** (`HierarchyPanel.kt` — o TicRow): `val controlsRow =
selected`; o OLHO/⋮ só existem na linha seleccionada; nas outras a
zona é corpo (o toque selecciona — o 1.º toque cumpre). O reparent por
arrasto (a longa-prensa) SOBREVIVE intacto e a multi-selecção pela zona
do ícone segue o gesto do C++ (`EditorUi.cpp:1322-1339`) — o gap era SÓ
o OLHO/⋮. PROVADO estruturalmente (o gate `scripts/check_135_play_
toque_consola.py` afere o `controlsRow`, a longa-prensa e o
`reparentTic`; a mutação M-5 pinta-os de novo em todas as linhas e o
gate fica VERMELHO). **O que o gate NÃO prova**: o gesto ao vivo no
ecrã do C33 (o Compose não corre no harness — a lista §5).

### A3 — NOMES COM RETICÊNCIAS + O TÍTULO NÃO DOBRA

- O NOME da linha (`HierarchyPanel.kt`, o Text do `tic.name`) ganha
  `overflow = TextOverflow.Ellipsis` — o corte seco a uma letra («A»,
  «P», «C» do print) morre: mostra o que couber + «…», e o nome
  COMPLETO vive no `contentDescription` da linha.
- Com a A2, as linhas NÃO seleccionadas ganham ~60dp de volta (os
  controlos deixam de existir lá) — o nome respira no painel de 160dp
  do C33.
- O título «HIERARQUIA» ganha `maxLines = 1 + Ellipsis` — deixa de
  dobrar para «HIERARQU / IA» quando o chip «1 ×» nasce (o peso do
  título cede ao chip numa linha SÓ).

### A4 — A CONSOLA HONESTA (o «215 erro(s)»)

**O que o contador é** — `editor-bridge/EditorBridge.cpp:2415-2423`: o
snapshot publica `console.errors = elog::errCount()` e
`platform/EngineLog.h:62-68`: «lineCount() sobe em CADA linha lógica;
errCount() sobe só nas 'E/'» — **um contador MONÓTONO CUMULATIVO desde
o arranque da engine**. Os «215 erro(s)» do print são TODAS as linhas
E/ escritas desde o boot (o boot, o load do projecto, a sessão inteira)
— não «215 problemas AGORA». O tail visível é só das últimas 200
linhas (`EditorBridge.cpp:2416`, `elog::readTail(…, 200, …)`) — os
erros do arranque podem já ter saído da vista (contados, não lidos).

**De onde vêm E/ (a auditoria ficheiro:linha, 208 sítios)**:
`platform/main.cpp` (70 — boot 1..6/6, import, layout, autosave),
`platform/StorageBridge.cpp` (30), `core/SafStorage.cpp` (24 — o
circuit-breaker das SAF), `editor-bridge/EditorBridge.cpp` (20 — as
recusas), `platform/AudioOutDevice.cpp` (18 — os retries de stream),
`render/BlockMesh.cpp` (16 — o streaming de blocos), `render/GpuAssets.cpp`
(6), `assets/AssetConverter.cpp` (5), `platform/OboeBackend.cpp` (4),
`ui/UiRuntime.cpp` (3), `platform/FileApi.cpp` (3), `core/FsStorage.cpp`
(4). Os padrões que REPETEM em loop (o perfil do spam): a recriação da
camada GL que falha e RETENTA (`render/GlResources.h:139-155` — cada
retry = 1 E/; no virtual são 6+ seguidas), os timeouts SAF com a sonda
de reabertura (`core/SafStorage.cpp` — o circuito de ~2 s) e os retries
de áudio (`AudioOutDevice.cpp:435`/`311`).

**O ponto vermelho do topo explicado** — `EditorTopBar.kt:265-277` (o
código de 1.3.4): o indicador da bridge fazia `snap.consoleErrors > 0
→ vermelho` — com o contador CUMULATIVO, `> 0` é PRATICAMENTE SEMPRE
verdadeiro (acende no primeiro E/ do boot e nunca mais apaga): o ponto
«sem explicação» das 21:31 do print era ISSO. **A cura** é o contrato
do editor C++ (`ui/BottomPanel.h:124-126`: «o ponto acende de novo SÓ
com um E/» — compara `errCount()` com o ack do último abrir da Consola):
o Compose ganha o `consoleAck` (`EditorClient.kt` — um StateFlow; o
corpo da Consola VISTA come o ack — `ConsolePanel.kt` — e o ponto
compara `consoleErrors > consoleAck`, com o rótulo ao lado que DIZ
«N erro(s) novo(s)»; verde é silêncio).

**O DEDUP «×N»** — `ConsolePanel.kt`: `dedupConsole()` colapsa as
repetidas CONSECUTIVAS da mesma mensagem (a chave é nível + mensagem —
o timestamp corta; 200 iguais = UMA linha com «×200»). A CONTAGEM da
engine segue cumulativa e honesta (PROVADO: a FASE 1.3.5 do c33_virtual
afirma +1 por E/ e +1 pela repetição — o dedup é da UI, nunca da fonte).
**O chip do contador FILTRA** — o pedido literal do dono: o «N erro(s)»
é o botão (1.º toque = só os E/; 2.º = tudo; o chip acende quando o
filtro está ON) — o print do dono com a 1.3.5 vai mostrar AS MENSAGENS
dos erros colapsadas com «×N», que é o que falta saber (§4).

### A5 — SÓ AUDITORIA: o script a correr NA CENA sem Play (o recurso que faltou à auditoria)

**Encontrado.** O editor C++ clássico tem o botão **Run** no editor de
script que arranca o script NO TIC e NA CENA — SEM entrar em Play — e o
script continua a correr no editor frame a frame:

- **o botão**: `ui/ScriptEditor.cpp:1307-1330` — `kRunId`/`kStopId`
  (o `ui.widgetHit` do header do editor); o contrato documentado em
  `ui/ScriptEditor.h:54-56`: «RUN/STOP (§10): Run = editorRestart no
  VoniSystem (compila + arranca); erro de compile/corrida aparece na
  BARRA DE ERRO com linha + mensagem E no engine.log — nunca crash.
  Stop = editorStop».
- **o caminho no main**: `platform/main.cpp:5390-5416`
  (`scriptEditorRun` — o elog `voni: script a correr (editor Run)`) e
  `main.cpp:5418-5425` (`scriptEditorStop`).
- **a FONTE ÚNICA**: `core/VoniSystem.h:44-52` (`editorStart` /
  `editorStop` / `editorRunning` / `editorRestart`) — implementação em
  `core/VoniSystem.cpp:62-105`. O tick de VONI (`VoniSystem.h:9-16`)
  percorre os TICs com ScriptComp: **«Editor (Run do editor de script):
  o editorStart marca a run»** — a run marcada `editorDriven` corre NO
  EDITOR, fora do Play, e `stopPlayRuns()` (`VoniSystem.h:176-177`)
  mata SÓ as runs de Play: **«as do editor Run continuam»**.
- **a COMPOSE JÁ TEM METADE**: a bridge expõe os ops `scriptRun` /
  `scriptStop` (`editor-bridge/ScriptBridge.cpp:205-213` →
  `VoniSystem::editorStart/editorStop`) e o Inspector Compose já chama
  por aí o controlo Run/Stop por TIC (`ScriptWorkspace.kt:566-592`, o
  `ScriptRuntimeControl`).

**O que falta (a proposta do port — NÃO implementado, como pedido):**
a run de editor MUTA A CENA DIRETAMENTE sem rede de segurança — sem o
`PlaySnapshot` que o Play tem (`core/PlaySnapshot.h`; a captura/restauro
em `main.cpp` ao entrar/sair do Play). A proposta: o op novo
`scriptRunSandbox` na bridge que (1) captura o `PlaySnapshot` da cena
(como o `enterPlayMode`), (2) chama o `editorStart` e deixa o tick
correr o script NA CENA (o «ver o script a funcionar antes de jogar»),
(3) no `scriptStop` devolve o `PlaySnapshot` — o restauro do editor
EXATO, o MESMO molde do Stop do Play. O script editor Compose ganha o
par Run/Stop no header (o molde do `kRunId` C++) com a barra de erro
linha+mensagem (o `diagnosticData` do ScriptBridge já a transporta).
**Fica na fila** (o dono: «fica para depois o script a correr no
editor»).

## §2 Provas (o que o harness AFERE)

- **FASE 1.3.5 NOVA no c33_virtual** (`tests/c33_virtual.cpp` — 22 checks
  novos; **1558/0 verde**): a grelha desenha no editor (35.1), MORRE em
  Play (35.2 — o print «a grelha à volta»), o toggle `playGrid`
  devolve-a e desliga-a de volta (35.3 — o eco do snapshot afere os
  DOIS), o `play.camera` publica false sem câmara (35.2) e true com a
  câmara montada (35.4), o contador é cumulativo (+1 por E/, +1 pela
  repetição — 35.5) e o Stop repõe o editor (35.6). A régua das
  DrawStats da grelha é o global novo `g_stGridLast` (`main.cpp` — o
  MESMO molde do `g_st3dLast`).
- **GATE ESTRUTURAL NOVO no CI** (`scripts/check_135_play_toque_
consola.py` — 14 asserções, registado no `release.yml`): o scrim opaco,
  o gate do playMode na grelha + a camada playGrid + o hook
  playHasCamera no C++; o `controlsRow` FASE UI C + a longa-prensa do
  reparent + as reticências do nome e do título no Kotlin; o dedup
  «×N» + o chip que filtra + o ponto com ACK + o ack da Consola.
- **MUTAÇÕES M-1..M-8 vermelho→repôr→verde** (8/8 —
  `scripts/mutations_135.py`): a grelha volta a desenhar em Play (M-1),
  o aviso mente sempre-true (M-2), o toggle engole o valor (M-3), o scrim
  volta translúcido (M-4), o OLHO/⋮ volta a todas as linhas (M-5), o nome
  perde as reticências (M-6), o dedup morre (M-7) e o ponto volta ao
  vermelho eterno (M-8) — CADA UM parte o pin esperado (FASE ou gate).
- **Suite core**: verde no CI (o árbitro); o pin ambiental r039 falha SÓ
  no sandbox local por disco (a nota de sempre).
- **docs-lint / STATE.md / CODEMAP / ui-vocab / theme-hex**: verdes
  (corridos locais antes do push).

## §3 O que o harness NÃO prova (a declaração honesta)

1. **O pixel do Compose** — o c33_virtual replica a ENGINE, não o
   Compose: o scrim opaco, o aviso «sem câmara», o chip que filtra, o
   «×N» desenhado e as reticências são AFERIDOS por estrutura + o CI
   compila o Kotlin; o PIXEL é do dono no C33 (a §5).
2. **O gesto ao vivo** — o 1.º toque do dedo no C33 (o gate afere o
   contrato do fonte; a mão é do dono).
3. **QUAIS são os 215 erros do dispositivo do dono** — a auditoria
   lista os 208 sítios E/ e os padrões que repetem (GlResources.h:139-155,
   SafStorage, AudioOutDevice), mas o conteúdo exacto do log do C33 é
   **NÃO VERIFICADO sem o print** (§4) — a 1.3.5 torna esse print
   LEGÍVEL (o chip filtra e o «×N» colapsa o spam).

## §4 O que se pede ao dono no C33 (o print que falta)

Abrir o separador Consola e tocar no **«N erro(s)»** — a lista fica SÓ
com os E/ colapsados com «×N»: um print dessa lista diz se os 215 são
**spam repetido** (uma linha com «×200») ou **erros reais diversos**
(200 linhas diferentes) — e cada linha traz a MENSAGEM legível.

## §5 A lista de verificação no C33 (um passo, um resultado esperado)

1. **Instalar por cima** do 1.3.4 (a assinatura é a mesma — não
   desinstalar).
2. **Play** → a janela mostra **SÓ o jogo**: sem a Hierarquia, o
   Inspector, a barra de ferramentas e a grelha à volta — o ecrã é o
   jogo + o Stop (e o HUD de jogo).
3. **O botão da grelha no chrome** → liga/desliga a grelha DENTRO do
   jogo (a escolha explícita; o default é OFF).
4. **Uma cena SEM câmara** → Play → a faixa amarela **«sem câmara de
   jogo — a vista é a do editor»**; criar o TIC «Câmara» e voltar ao
   Play → a faixa SOME.
5. **Hierarquia — o 1.º toque numa linha NÃO seleccionada** (mesmo na
   zona do fim, onde estava o OLHO) → **selecciona à primeira**; o OLHO
   e o ⋮ só aparecem NA linha seleccionada.
6. **Os nomes** → o que couber + «…» (nunca mais «A»/«P»/«C»); o título
   **HIERARQUIA** fica numa linha com o chip «1 ×».
7. **Consola** → tocar no **«N erro(s)»** → só os E/ com «×N»; tocar de
   novo → tudo. **Mandar o print** (§4).
8. **O ponto no topo**: abre a Consola → o ponto **apaga** (verde); com
   a Consola fechada, um erro novo → **acende + o rótulo «N erro(s)
   novo(s)»**; volta a abrir → apaga.
9. **Arrastar por longa-prensa** continua a fazer o reparent (a 1.3.2
   intacta) e o ⋮ abre as ações na linha seleccionada.
10. (Se algo falhar) **a Consola com o filtro «bridge»** → as linhas
    «editor:»/«voni:» dizem o que a engine fez — mandar o print ao agente.

## §6 Ficheiros tocados

```
app/src/main/cpp/platform/main.cpp        (g_playGridOn + g_stGridLast + o gate da grelha + a camada playGrid + o hook playHasCamera)
app/src/main/cpp/editor-bridge/EditorBridge.h   (o hook playHasCamera do Host)
app/src/main/cpp/editor-bridge/EditorBridge.cpp (play.camera no snapshot + viewportLayers.playGrid)
app/src/main/java/vv/goni/editor/EditorClient.kt (camera/playGrid no parse + o consoleAck)
app/src/main/java/vv/goni/editor/EditorOverlay.kt (o scrim opaco + o aviso + o toggle no chrome)
app/src/main/java/vv/goni/editor/HierarchyPanel.kt (o FASE UI C + as reticências)
app/src/main/java/vv/goni/editor/ConsolePanel.kt (o dedup ×N + o chip que filtra + o ack)
app/src/main/java/vv/goni/editor/EditorTopBar.kt (o ponto com ACK + o rótulo)
tests/c33_virtual.cpp                     (a FASE 1.3.5 — 22 checks)
scripts/check_135_play_toque_consola.py   (o gate estrutural NOVO no CI)
.github/workflows/release.yml             (o passo do gate 1.3.5)
app/build.gradle                          (vc 200 · 1.3.5)
STATE.md · CODEMAP.md                     (os índices, no MESMO commit)
```
