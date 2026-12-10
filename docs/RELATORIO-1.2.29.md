# RELATORIO-1.2.29.md — O PLAY EM JANELA SOBREPOSTA + OS PAINÉIS DE BAIXO A 1600×720

**versionCode 192 · versionName '1.2.29'** (o gate R-015 afere o par
build.gradle ↔ relatório). A **parte B** da ordem do dono — o Play abre
o jogo NUMA JANELA por cima do editor (o jogo corre + a UI de jogo + o
toque é do PROJETO dentro da janela; o editor por baixo fica PAUSADO; o
Stop fecha e repõe o editor EXATO; a proporção vem das Definições do
Projecto) + os painéis inferiores que se CORTAVAM a 1600×720 px
(800×360 dp). **NÃO toca no caminho de boot** (INIT_WINDOW,
android_main, camadas) — a 1.2.28 (vc 191) fica o ponto de teste limpo
que o dono tem na mão.

---

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| **O Play de antes é ecrã inteiro POR TRÁS dos painéis** (a auditoria pedida: o Play, o ViewportFbo, o PlayMode, a bridge) | **PROVADO por leitura** | `composeOn = overlayActive && !playMode` (main.cpp da 1.2.28): em Play a engine IGNORA o rect Compose e renderiza no `centerRect` de ecrã inteiro; o overlay Compose NÃO muda de layout em Play (zero referências a play no EditorOverlay.kt da 1.2.28) — os painéis ficam VISÍVEIS e INTERATIVOS por cima do jogo; o toque do buraco chega pela bridge (`handleTouch` → `g_input.inject*`); o ViewportFbo NÃO corre em Play (`composeRectUsed` só no editor); o PlaySnapshot (capture/restore) está íntegro desde a F4.2 |
| **O modelo da janela é o MESMO do buraco do viewport** (a decisão (a) do briefing: a janela Compose com buraco, a engine montada ao rect) | **PROVADO por construção + harness** | O rect da janela viaja pelo canal PRÓPRIO `playWindowRect` (px, coords da superfície — o MESMO contrato do `viewportRect`, NUNCA o mesmo comando: os dois vivem ao mesmo tempo); a engine recorta o pass 3D com `glViewport+glScissor` ao rect (o MESMO caminho do editor desde o GRUPO D — SEM 2.º contexto EGL, a proibição do briefing), projeta a câmara de jogo com o ASPECT da janela, e desenho/hit-test da UI de jogo correm no espaço LOCAL dela (`ScopedScreen` do UiContext: origem + clip local + insets a zero). Sem publicação (o harness, a UI C++ clássica, uma bridge velha) o Play é o de ecrã inteiro de sempre BYTE A BYTE |
| **O toque dentro da janela é do jogo; fora é do chrome** | **PROVADO no harness** | A FASE 1.2.29: o toque nasce em coords de SUPERFÍCIE (a rota real do device: o buraco Compose → `touchDown` da bridge), o `handleTouch` converte ao LOCAL da janela (`playwin::toLocal`; fora → descartado, o chrome Compose fica com ele) e o press do botão de jogo dispara NO espaço da janela; o toque fora não injeta |
| **O espaço do input e o do draw são O MESMO no frame** | **PROVADO no harness** (e foi um bug real apanhado) | O poll da janela corre LÁ EM CIMA no frame, ANTES dos feeds (teclado/diálogo/TouchControls/canvas) e do draw — TODOS consomem o `playUiW/playUiH`. Sem o `markSnapshotDirty` na mudança da janela, o uiTree do snapshot nascia com o palco VELHO (o mutante M-29c apanhou-o ao vivo) |
| **A proporção das Definições do Projecto** | **PROVADO no harness** | `setPlayAspect` valida pela tabela (`auto\|4:3\|16:9\|18:9\|1:1`), aplica no átomico, PERSISTE no `settings.goni` do projeto (o MESMO sítio do keepSource/texPerfil) e o snapshot publica o valor REAL da engine (a UI realça o pill que a ENGINE tem). O fit da janela (`playWindowFit`) é o ESPELHO do `playwin::fit` do C++ — pinado dos DOIS lados com os MESMOS números |
| **O Stop repõe o editor EXATO** | **PROVADO no harness** | O esqueleto de painéis Compose NUNCA se desmonta (o estado sobrevive por construção); o PlaySnapshot repõe a pose de editor (o pin da FASE: o px mexido em Play VOLTA ao valor de edição); a janela morre no Stop (bridge + engine, as duas camadas); o anel dos presses morre com o Play (o contrato da 1.2.11) |
| **2 ciclos Play/Stop sem deadlock/fuga** | **PROVADO no harness** | A FASE 1.2.29 fecha 2 voltas completas (Play → janela → toque → Stop) com press a disparar nas DUAS, o contador de frames a andar e SEM janela enganadora entre voltas |
| **Os painéis de baixo completos a 800×360 dp** | **PROVADO por estrutura** (JVM test; o pixel real é do dono) | O CHÃO do dock passou a ser do CONTEÚDO (o chrome `DOCK_CHROME_DP=42` — a pega 12 + a fila 30 — SOMA ao chão de sempre): a 800×360 o corpo do separador sobe de ~84dp para ~126dp (+50%); o teto CEDE ao chão até aos 80% do corpo (o precedente da Consola da 1.2.28); os 7 corpos fazem o SEU scroll (auditado um a um — Consola/Definições/Desempenho/Animação/Áudio/Diálogos/Assets TODOS com verticalScroll/LazyColumn) e os rótulos ACENTUADOS (Definições/Animação/Áudio/Diálogos) seguem pelo gate GLYPH |
| **O layout Compose real no C33** (a janela centrada, o scrim, o chrome, os pills) | **NÃO VERIFICADO** | O CI não corre Compose (a limitação declarada desde a 1.2.0): o kotlinc sem classpath só afere o CONJUNTO de erros (o diff vs a árvore 1.2.28 é VAZIO — zero erros novos); o modelo de medida (o fit, o clamp, o chrome) vive em funções PURAS pinadas. A lista §6 diz o que o dono vê |
| **O teclado in-app dentro de janelas MUITO baixas** | **LIMITAÇÃO documentada** | Em janela o teclado do InputText desenha DENTRO do espaço local (as teclas dimensionam à largura da janela — consistência do input); numa janela de proporção MUITO larga (18:9 em ecrã apertado) as teclas ficam pequenas. A janela de jogo pede espaço; se o dono quiser o teclado em grande, o Play clássico (o overlay desligado) mantém tudo |

## §1 — A AUDITORIA por leitura (o pedido: o Play, o ViewportFbo, o PlayMode, a bridge)

1. **O botão Play**: o trio ▶/⏸/■ da barra Compose (`PlayControls`,
   EditorTopBar.kt) manda os ops `play`/`pause`/`stop` pela bridge; a
   bridge chama `H.enterPlay/leavePlay` (os MESMOS caminhos dos botões
   C++); o `enterPlayMode` (main.cpp) captura o PlaySnapshot, arranca
   os animators/áudio/V.ONI e fecha os overlays.
2. **O render em Play**: `composeOn` exclui o playMode → a engine usa o
   `centerRect` clássico de ecrã inteiro; o scissor do GRUPO D é SÓ do
   editor (`if (!g_editor.playMode)`); o ViewportFbo (a resolução de
   render das Definições) só corre com `composeRectUsed` — NUNCA em
   Play. **O jogo desenhava por trás dos painéis do editor.**
3. **O toque em Play**: o diálogo Compose fica DE PÉ; os toques do
   buraco do viewport chegam pela bridge (`touchDown/Move/Up`) e o
   `handleTouch` injeta no `g_input` (a rota do jogo). Os FEEDS (o claim
   do teclado, o feed do diálogo, os TouchControls, o canvas) correm ao
   INÍCIO do frame com `(w,h)` de ecrã inteiro — **o espaço do input
   era o ecrã, não uma janela** (a lacuna que a janela exigia fechar).
4. **O PlaySnapshot** (core/PlaySnapshot.h): captura/repõe transforms,
   bodies, ui-elems e o soft-destroy da V.ONI — **íntegro**, é a base
   do «Stop repõe o editor EXATO».
5. **O palco da UI** (`uiStage`): reportava o ECRÃ — sem noção de
   proporção de jogo (o Canva editava num palco que NÃO era o do Play).

**A DECISÃO** (a opção (a) do briefing, justificada): a janela é o
MODELO DO BURACO que o editor JÁ usa — a UI Compose desenha a moldura
com o buraco e publica o rect; a engine monta o jogo ao rect. Zero
mecanismos novos de render (o glViewport+scissor do editor desde o
GRUPO D), zero 2.º contexto EGL (proibido sem auditoria — o mesmo
contexto, o mesmo frame), zero blur por frame (proibido — o scrim é
SÓLIDO a 80%), zero «Vulkan» na UI (proibido — conferido por grep).

## §2 — A IMPLEMENTAÇÃO (o que mudou, ficheiro a ficheiro)

- **`ui/PlayWindow.h` (NOVO)** — a matemática PURA da janela: a tabela
  das proporções (o id `w*100+h` do settings.goni), `sane`/`clampToContent`
  (o contrato do `clampViewportToContent`), `toLocal` (o toque
  superfície→janela; fora = não é do jogo) e `fit` (o ESPELHO do
  `playWindowFit` do Kotlin).
- **`ui/UiContext.h/.cpp`** — o `ScopedScreen` (RAII): origem deslocada
  ao emitir (o clip e o hit-test ficam no espaço LOCAL, o batch sai na
  posição da janela), insets a zero e clip local — o molde do
  mini-ecrã do `drawTouchControlsAt`, AGORA mecanismo do UiContext.
  Fora do ScopedScreen (origem 0) o comportamento é o de sempre BYTE A
  BYTE (os 4 pontos de emissão: quad/glyph/gradiente/cantos).
- **`editor-bridge/EditorBridge.h/.cpp`** — o canal PRÓPRIO
  `playWindowRect` (sanidade na bridge, eco `"play":{"window":{ok,x,y,w,h}}`
  no snapshot; o lixo DERRUBA o rect — o MESMO contrato do viewportRect),
  o `setPlayAspect` (o Host valida/persiste; a recusa honesta fora da
  tabela), o `"play"`/`"stop"` a LIMPAR a janela (as DUAS camadas —
  um rect VELHO nunca atravessa uma sessão nova) e o
  `composePlayWindowRect/composePlayWindowClear`.
- **`platform/main.cpp`** — o `g_playWindow` (o rect aceite, com o
  clamp ao content) lido NO TOPO do frame, ANTES do 1.º leitor do
  input (os feeds e o draw partilham o MESMO espaço `playUiW/H`); o
  `markSnapshotDirty` na MUDANÇA (o palco do uiTree mudou — sem isto a
  UI lia rects VELHOS); o aspect da câmara de jogo (e do fallback
  orbit) pelo da JANELA; o recorte GL do pass 3D (glViewport+scissor ao
  rect — o caminho do editor); o bloco do Play com o `ScopedScreen`
  (a UI de jogo TODA no espaço da janela; o teclado in-app idem) e o
  chrome C++ (play bar/statusLine) SÓ sem overlay (o MESMO contrato
  dos painéis do editor); o `handleTouch` com a conversão
  superfície→local (fora = descarta); o `enterPlayMode`/`leavePlayMode`
  a limpar a janela; o `playAspect` no settings.goni (load/save); o
  `uiStage` = a janela em Play com janela, ou o FIT da proporção nas
  Definições (o Canva edita o jogo COMO ele corre — WYSIWYG de
  proporção).
- **`editor/EditorOverlay.kt`** — a `PlayWindowOverlay` (montada por
  ÚLTIMO = topo do z-order, SÓ com `snap.play.mode`): o scrim SÓLIDO
  (o editor por baixo VISÍVEL e PAUSADO — nenhum toque atravessa), a
  moldura com o chrome (o nome da cena + a correr/em pausa + ⏸ + ■ —
  os MESMOS ops da barra de topo) e o BURACO da janela (o gémeo do
  `ViewportHole`: publica o rect ao `PlayWindowGeometry` e encaminha
  os toques pelo `ViewportTouchTracker`); o esqueleto do editor NUNCA
  se desmonta (o Stop repõe por construção).
- **`editor/EditorClient.kt`** — o `PlayState` cresce: o eco da janela
  (ok/x/y/w/h) e a proporção REAL da engine.
- **`settings/SettingsPage.kt`** — a secção «Janela de jogo»: os pills
  Ecrã/4:3/16:9/18:9/1:1 (o realce é o ECO da engine; a recusa de
  rótulo fora da tabela nunca sai da UI — a lista É a tabela).
- **`editor/EditorHeightBudget.kt`** — o `DOCK_CHROME_DP` + o CHÃO do
  dock passa a ser do CONTEÚDO (a correção dos painéis a 800×360) +
  o `PLAY_ASPECTS`/`playAspectValue`/`playWindowFit` (as funções PURAS
  pinadas no CI).

## §3 — PROVAS

- **`tests/test_playwindow1229.cpp` (NOVO, 5 testes)**: a tabela das
  proporções (round-trip label→id→label), o clamp (dentro/fora/
  degenerado), o `toLocal` (bordas e o fora), o fit ESPELHO do Kotlin
  (os MESMOS números: 16:9→460×260 aprox., 1:1→260×260, 18:9→520×260)
  e os ops da bridge (o eco, o lixo que derruba, o play/stop a limpar,
  o canal PRÓPRIO — o viewportRect do editor NÃO mexe na janela).
- **A FASE 1.2.29 do c33_virtual (32 checks)**: o Play CLÁSSICO são sem
  publicação (byte a byte), a janela aceite com o clamp + o eco + o
  log «playWindow USADA», o rect FORA do ecrã encostado, a proporção
  aplicada/persistida/recusada, o toque DENTRO (superfície→local→press),
  o toque FORA (não injeta), o SEGUNDO play também limpa (a dupla
  proteção), a POSE restaurada no Stop (o px de volta), o palco de
  volta ao editor e o CICLO ×2 com press nas duas voltas + frames a
  andar. **c33_virtual: 1366/0.**
- **O test_core**: os 5 testes novos VERDES; a suíte completa com a
  ambiental de SEMPRE (R-039 ENOSPC do disco da sandbox — o CI é o
  árbitro, a 1.2.19 documentou-a).
- **O EditorHeightBudgetTest (CI kotlinc)**: o clamp do dock a 800×360
  (168..168 — o conteúdo 126 + o chrome 42; a Consola 204 como a
  1.2.28), o invariante do teto ≤80% do corpo em QUALQUER par de
  entradas e o `playWindowFit`/tabela (o ESPELHO do C++).
- **O kotlinc sem classpath (o método da 1.2.19)**: o CONJUNTO de erros
  da árvore 1.2.29 vs a 1.2.28 é VAZIO (zero erros novos nos .kt).
- **TODOS os gates VERDES**: docs_lint 200 · docs_lint_state · R-078
  151 · gmesh · ui_vocab · theme_hex 0 hex · hierarchy · D20
  2,86/3,67 · jni_parity · projects_ui · overlay ×2 · reload · glyph ·
  check_main · link_parity 141 TUs · scope · release-identity
  1.2.29/192 (após o bump).

## §4 — O QUE NÃO FOI FEITO (a honestidade da casa)

- **O pixel do C33**: o layout Compose real (o scrim, a moldura, o
  chrome, os pills) NÃO corre no CI — os prints do dono são a prova
  (a lista §6). O modelo de medida é PURO e pinado; o visual segue as
  medidas.
- **O render DENTRO da janela ao pixel**: o recorte GL é o MESMO
  caminho do editor (glViewport+scissor — provado pelos pins do layout
  do editor desde o GRUPO D); o harness aferra a DECISÃO (o rect aceite,
  o aspect, o espaço do input) — o raster da janela fica para o dono.
- **A janela ARRASTÁVEL/redimensionável a meio do Play**: o briefing
  pede a janela + o Stop; a pega de arrasto fica para uma fase futura
  (a publicação já reage a qualquer rect novo — a infraestrutura está).
- **O Play em janela SEM overlay Compose**: a janela é um mecanismo da
  UI Compose (quem publica o rect é ela); o Play clássico C++ fica de
  ecrã inteiro de sempre (a coexistência — o fallback do briefing).

## §5 — MUTAÇÕES (vermelho → repor → verde)

| Mutante | O que parte | Vermelho | Reposta |
|---|---|---|---|
| **M-29a** | a conversão superfície→local do `handleTouch` desligada | FASE 1.2.29 ×2: «o toque NA JANELA dispara o press» + «o press dispara nas DUAS voltas» (o toque caía DESLOCADO — o bug clássico do offset) | VERDE |
| **M-29b** | o `"play"` da bridge sem a limpeza da janela | FASE 1.2.29: «o SEGUNDO play também limpa a janela» (o poll revalidava o rect VELHO — a janela fantasma) | VERDE |
| **M-29c** | o `markSnapshotDirty` calado na mudança da janela | FASE 1.2.29 ×2: «o toque NA JANELA…» + «o press dispara nas DUAS voltas» (o uiTree nascia com o palco VELHO — o bug REAL apanhado ao vivo pelo mutante) | VERDE |
| **M-29d** | o chão do dock sem o chrome (a 1.2.28 outra vez) | EditorHeightBudgetTest:227 — o clamp a 800×360 volta aos 126dp de moldura (~84 de conteúdo: o corte do print do dono) | VERDE |

## §6 — A LISTA DO DONO NO C33 (um passo, um resultado esperado)

1. Instalar o APK `goni-vv-1.2.29-release-signed.apk` (vc 192) POR CIMA
   do 1.2.28 (a assinatura é a mesma — não desinstalar).
2. **Abrir o projeto e tocar no Play (o triângulo verde)** → esperado:
   o jogo abre NUMA JANELA SOBREPOSTA ao editor (o editor escurecido e
   PAUSADO por baixo — nada dele responde ao toque); a janela tem a
   barra própria com o NOME DA CENA + «a correr» + os botões ⏸ e ■.
3. **Tocar DENTRO da janela** (um botão de jogo, o joystick, o canvas)
   → esperado: o JOGO responde (o toque é do projeto dentro da janela;
   tocar no editor por baixo NÃO mexe em nada).
4. **Carregar no ■ (Stop) da janela** → esperado: a janela FECHA e o
   editor volta EXATO — os painéis nos sítios, a seleção, a cena na
   pose de EDIÇÃO (o que o jogo moveu volta ao lugar).
5. **Repetir Play → jogar → Stop 3 vezes seguidas** → esperado: as
   TRÊS voltas funcionam (nenhum travamento, nenhuma janela fantasma,
   o jogo responde ao toque em todas).
6. **As Definições do Projeto → «Janela de jogo»** → esperado: os pills
   Ecrã/4:3/16:9/18:9/1:1; escolher **16:9** e tocar no Play → a
   janela abre COM a proporção 16:9 (as barras na moldura); a escolha
   FICA guardada no projeto (fechar e abrir a app mantém).
7. **Os painéis de baixo a 1600×720 (na horizontal)** → esperado: abrir
   CADA separador (Consola · Definições · Desempenho · Animação · Áudio
   · Diálogos · Assets) → o conteúdo útil CABE (o corpo do separador
   com ≥126dp úteis — ~4 linhas, não as 1-2 de antes), o scroll anda e
   a PEGA de arrastar no topo do dock cresce/encolhe a altura.
8. (Se algo NÃO abrir) **a Consola com o filtro «play»** → esperado: as
   linhas «playWindow USADA …» (o rect aceite) — mandar o print ao
   agente junto com o passo que falhou.

## §7 — O QUE SEGUE

**NADA — a ordem para AQUI («Para no fim da B»)**: as duas releases
(1.2.28 boot + 1.2.29 janela) aguardam os prints do dono no C33. As
camadas Água/Vegetação/Corda seguem ESTACIONADAS até o boot ser
confirmado no aparelho; o regresso delas (e a chuva do ADR-012) é
fase futura por ordem do dono.
