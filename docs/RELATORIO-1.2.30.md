# RELATORIO-1.2.30.md — O FIX DO PRINT DO DONO 1.2.29: A JANELA DE PLAY VAZIA, O DOCK DESPROPORCIONADO, A CONSOLA CORTADA

**versionCode 193 · versionName '1.2.30'** (o gate R-015 afere o par
build.gradle ↔ relatório). A ordem do dono (a parte A da sessão
1.2.30+1.2.31): o print do C33 com a v1.2.29 provou que **o motor
arranca** (fps 58–60, 12 tics, 4 draws, viewport viva) e que **a janela
de Play abre** («scenes/main.goni · a correr», o botão vermelho Stop)
— mas **o interior da janela está vazio, na cor azul-escuro do painel,
não preto**, e o jogo não se vê; com a Consola aberta **a viewport fica
numa faixa de ~100 px e a Hierarquia fica sem lista**; **as linhas da
Consola estão cortadas a meio da frase** («…as cenas antigas carreg») e
**o aviso «componente estacionado» repete-se**. **NÃO toca no caminho
de boot** (INIT_WINDOW, android_main, camadas) — a coexistência com a
1.2.28/191 continua; a parte B (1.2.31) NÃO toca no boot nem no código
da janela de Play (esta fica o ponto de teste limpo).

---

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| **O interior azul-escuro é o COMPOSE a tapar** (a hipótese do dono: «o PlayWindowOverlay pinta um fundo opaco no centro») | **PROVADO por leitura** | DUAS camadas opacas cobriam o jogo: (1) o scrim `.background(bg α0.80)` no `fillMaxSize()` — tapava o ECRÃ INTEIRO, o buraco incluído; (2) a `Column` da janela com `.background(IllusionTokens.panel)` — o AZUL-ESCURO do print por baixo do buraco. O motor desenhava o jogo no rect (o scissor 1.2.29 estava certo) e o Compose tapava-o por cima |
| **O rect chegava a C++ e o Y está certo** (as outras hipóteses: scissor/glViewport com eixo Y trocado; o rect nunca chega) | **PROVADO por leitura + harness** | `renderY = h − y − hJanela` (main.cpp, a conversão topo-esquerda→GL está correcta); a FASE 1.2.29 já provava o eco `play.window ok=true` e o `playWindow USADA`; a FASE 1.2.30 nova afirma o par rect→draw (`g_playWindowDiag`). As hipóteses Y/rect ficam REFUTADAS por leitura — a causa era o Compose |
| **A repetição do «componente estacionado» é o EDGE-TRIGGER PARTIDO pelo buffer 112** | **PROVADO (a causa raiz estava PROVADA no harness antes do fix)** | `DrawDiag::report` guardava a cópia do motivo em `char reason[112]` (trunca a 111) e logava o ORIGINAL (124 — o `kMotivo` do Parked.h); no frame seguinte o `strcmp` comparava 124 ≠ 111 → «mudou» → logava OUTRA VEZ — **a cada frame**. Medido no harness 1.2.29: **2050 linhas** de «componente estacionado» ≈ 3 TICs × ~683 frames. O fix (`reason[256]`) assenta o edge: a FASE 1.2.30 aferra **3 linhas por 3 TICs e ZERO novas em 10 frames** |
| **A linha cortada «…as cenas antigas carreg»** | **PROVADO por medição** | A linha completa tem ~199-210 chars (ts 27 + prefixo do draw 45-51 + motivo 124); o `kViewerLineMax=200` do `readTail` cortava-a. 512 carrega a linha INTEIRA (o pin escreve 300+ chars e aferra o INÍCIO e o FIM no tail) |
| **O dock desproporcionado** | **PROVADO por leitura + medição** | O clamp 1.2.29 no C33 (corpo ~272dp) tinha o CHÃO (35% do ecrã + chrome ≈ 161dp; Consola 204dp) ACIMA do TETO (50% do corpo ≈ 136dp) → range DEGENERADO num ponto fixo → o dock comia o corpo (viewport ~68dp ≈ a faixa do print; as colunas laterais espremidas = a Hierarquia sem lista). O clamp novo: teto = corpo−160 (a viewport mínima), default 38% (~103dp), chão 98dp, o chão da Consola CEDE quando não cabe |
| **O layout novo (dock só sob a viewport, colunas laterais até ao fundo)** | **PROVADO por estrutura** | A Hierarquia/Inspector ficam com a altura INTEIRA do corpo com a Consola aberta (a lista fica útil); o dock vive DENTRO da coluna central (a viewport encolhe em altura, nunca leva scrim); a altura do dono PERSISTE nas definições (`editor_dock_height_dp`; -1 = o default de 38%) |
| **O contorno de diagnóstico na janela** | **PROVADO no harness** (o pixel é do dono) | A engine desenha um traço fino VERDE-LIMA (`theme::PLAY_DIAG` #A6E22E) no rect publicado (4 quads no batch de solids — SEM blur, SEM texto): contorno+clearColor = a engine desenhou; contorno+azul = o Compose tapa; sem contorno = o rect nunca chegou a C++. A FASE 1.2.30 aferra o par rect→draw e a morte no Stop |
| **A defesa do comando perdido da janela** | **PROVADO por construção + pin de texto** | `PlayWindowGeometry.republish()` + o `LaunchedEffect(snap.play)` pelo eco `play.window.ok=false` (o MESMO molde do `viewportEcho`/`ViewportGeometry` de sempre): a bridge que acorda depois do 1.º layout já não perde a janela |
| **O layout Compose real no C33** (o buraco transparente a revelar o jogo, o scrim em faixas, o dock novo) | **NÃO VERIFICADO** | O CI não corre Compose (a limitação declarada desde a 1.2.0): o kotlinc sem classpath só afere o CONJUNTO de erros (o diff vs a árvore 1.2.29 traz APENAS as cascatas esperadas do ruído androidx — `positionInRoot` importado pelo MESMO padrão do `positionInWindow`); a matemática (faixas, clamp, default) vive em funções PURAS pinadas + o espelho C++. A lista §6 diz o que o dono vê |
| **O desempenho no GE8320** | **NÃO MEDIDO** (a regra da casa) | O contorno são 4 quads no batch de UI (o custo de UM gizmo — a FASE conta os checks, não os ms); a faixa do scrim são 4 `drawRect` por frame (o custo do backdrop de sempre). NENHUM número de ms do GE8320 é afirmado — o dono lê o fps no print |

## §1 — A AUDITORIA por leitura (o pedido: o PlayWindowOverlay, o caminho playWindowRect→scissor, o dock, a Consola)

1. **O PlayWindowOverlay (Kotlin, EditorOverlay.kt)**: o scrim
   `.background(bg.copy(alpha = 0.80f)).fillMaxSize()` pintava o ecrã
   INTEIRO — **incluindo o futuro buraco**; a `Column` da janela
   (`.background(IllusionTokens.panel)`) pintava o azul-escuro **por
   baixo do buraco**. O jogo da engine (desenhado no rect publicado,
   com o clearColor do ambiente dentro do scissor) ficava ESCONDIDO
   por baixo das duas camadas — **o interior «vazio» do print**.
2. **O caminho C++**: `bridge op playWindowRect` → sanidade →
   `g_playWindow` (o poll no TOPO do frame, antes dos feeds) →
   `glViewport+glScissor` com `renderY = h − y − hJanela` (a conversão
   CORRECTA) → o `ScopedScreen` da UI de jogo no espaço local. **O
   rect chegava e o Y está certo** — refutado por leitura, sem tocar.
3. **O eco**: o snapshot publica `play.window.ok` — mas a UI 1.2.29 NÃO
   o vigiava (o `ViewportGeometry` do editor JÁ tinha a defesa do
   republish; a janela não). Um comando perdido = a janela órfã.
4. **O dock**: a `dockClamp` 1.2.29 — `contentFloor = max(96, 35% do
   ecrã) + 42` e o teto `max(50% do corpo, chão)` capped a 80%: no C33
   o chão 161-204dp > teto 136dp → **range degenerado 204..204** → o
   dock fixo a 204dp com o corpo a 272dp (a faixa ~68dp do print). O
   dock vivia POR BAIXO do corpo INTEIRO — comia a altura de TODAS as
   colunas (a Hierarquia «sem lista»).
5. **A Consola**: o `ConsoleBody` desenha `Text` com wrap (as linhas
   quebram por inteiro — CORRECTO); o corte vinha do C++: o buffer
   `reason[112]` do DrawDiag (a cópia truncada que PARTIA o edge — a
   repetição) e o `kViewerLineMax=200` do `readTail` (a frase cortada
   a meio). O aviso repetido ENCHIA a Consola — as 200 linhas do tail
   eram TODAS a mesma frase.

## §2 — A IMPLEMENTAÇÃO (o que mudou, ficheiro a ficheiro)

- **`render/DrawDiag.cpp`** — `char reason[112]` → **`reason[256]`** (a
  cópia do motivo fica IGUAL ao original → o edge assente: UMA linha
  por TIC e por carregamento de cena — o contrato pedido). Cabe o
  motivo mais longo da casa (o buffer do `motivoAgua` é 224).
- **`platform/EngineLog.h`** — `kViewerLineMax` 200 → **512** (a linha
  do DrawDiag — e qualquer linha de diagnóstico comprida — chega INTEIRA
  ao tail da Consola e ao «Ver logs»).
- **`ui/Theme.h` + `ui/UiContext.h`** — o token **`playDiag`**
  (#A6E22E, ligado por `static_assert` como os demais) para o contorno
  de diagnóstico. (Os tokens `colliderSolid/Trigger/Selected` da 1.2.31
  já entram na MESMA mesa — uma edição só ao inicializador.)
- **`platform/main.cpp`** — o **`g_playWindowDiag`** (o par rect→draw
  que o harness aferra) + o contorno: `g_ui.frame(x, y, w, h, 2px,
  theme::PLAY_DIAG)` DEPOIS do `ScopedScreen` (coords de superfície),
  SEM blur e SEM texto — 4 quads no batch de solids. A limpeza no
  `leavePlayMode` (o flag nunca fica pendurado).
- **`ui/PlayWindow.h`** — **`scrimBands`** (NOVO): as 4 faixas
  (topo/fundo/esquerda/direita) que cobrem o ecrã MENOS o rect do
  buraco — o ESPELHO C++ do `playScrimBands` do Kotlin (o molde do
  `fit` da 1.2.29: os pinos cruzam as duas margens).
- **`ui/DockBudget.h` (NOVO)** — a matemática PURA do dock: o default
  38% do corpo, a viewport mínima 160dp (o teto = corpo−160 capped a
  80%), o chão 98dp (chrome 42 + 2 linhas 56), o chão da Consola 204
  (R-086) que CEDE quando não cabe — o ESPELHO C++ do
  `dockClamp/dockDefaultFor/dockApplied` do Kotlin.
- **`EditorHeightBudget.kt`** — o clamp NOVO (o chão de 35% do ecrÃ
  MORRE — era a causa), `VIEWPORT_MIN_DP=160`, `DOCK_DEFAULT_PCT=0.38`,
  `dockDefaultFor`/`dockApplied` (o sentinel -1 = «o dono ainda não
  escolheu») e o **`playScrimBands`** (o espelho Kotlin).
- **`EditorOverlay.kt`** — a **`PlayWindowOverlay` reescrita**: o scrim
  em FAIXAS (`drawBehind` + `playScrimBands` — o buraco fica LIVRE), a
  moldura SEM `.background(panel)` (só o chrome `panelAlt` + o border
  1dp), o buraco transparente publica o rect e reporta a posição NO
  ESPAÇO DO SCRIM (`onHoleInScrim`); o **`PlayWindowGeometry.republish`**
  + o `LaunchedEffect(snap.play)` pelo eco (a defesa do comando
  perdido); o **DOCK MUROU-SE para DENTRO da coluna central** (só sob a
  viewport; a Hierarquia/Inspector seguem até ao fundo); a altura do
  dock persiste (`AppSettingsStore.setDockHeight` com `runCatching`).
- **`settings/AppSettings.kt`** — a pref `editor_dock_height_dp`
  (`dockHeight`/`setDockHeight` com o `hubAttempt` da casa; -1 =
  default).
- **`tests/test_fix1230.cpp` (NOVO)** + a **FASE 1.2.30** do
  `c33_virtual.cpp` (ver §3).

## §3 — AS PROVAS (pins + mutações, o método da casa)

**test_core local (g++-14, o MESMO compilador do pin ubuntu-24.04 do
CI): 1543 testes, 1542 OK + a ambiental R-039 (ENOSPC — errno 28 do
disco da sandbox, a de sempre; o CI é o árbitro). A base 1.2.29 media
1539 pelo MESMO método: +4 pins novos.**

**O harness c33_virtual: 1386 checks, 0 falhas** (a 1.2.29 media 1366:
+20 checks da FASE 1.2.30).

Os 4 pins novos de `test_fix1230.cpp` (com as 4 mutações
vermelho→repor→verde):

1. **`fix1230_drawdiag_motivo_longo_edge_uma_linha`** — o kMotivo REAL
   (124 chars) entra 1×; a CÓPIA guardada é IGUAL byte a byte; 10
   frames depois ZERO linhas novas; a linha no tail está INTEIRA.
   *M-A1: `reason` volta a 112 → VERMELHO (a cópia trunca — o warn por
   frame ressuscita); reposto → verde.*
2. **`fix1230_readtail_linha_inteira`** — uma linha de 300+ chars
   (sentinelas no início E no fim) sai COMPLETA no tail.
   *M-A2: `kViewerLineMax` volta a 200 → VERMELHO em DOIS pins (o
   readtail E o «carregam sem erro» do pin 1 — o corte exacto do
   print); reposto → verde.*
3. **`fix1230_scrim_bands_o_buraco_fica_livre`** — a soma das faixas =
   ecrã − buraco; NENHUMA faixa interseta o buraco; a grelha de pontos
   reconstrói o ecrã INTEIRO (sem furos); o rect fora é clampado; o buraco
   que engole o ecrã dá faixas ZERO; NaN/zero → false.
   *M-A3: a faixa esquerda em altura total (atravessa o buraco) →
   VERMELHO (a soma e a interseção apanham-na); reposto → verde.*
4. **`fix1230_dock_budget_o_c33_recupera_a_viewport`** — no C33
   (corpo 272): teto 112 (= 272−160), chão 98, a Consola CEDE, o
   default 103.36 CABE, o aplicado corta o guardado acima do teto; no
   corpo 700 o chão da Consola 204 VIVE e o teto continua preso à
   viewport mínima; o INVARIANTE corpo−teto ≥ 160 em TODOS os corpos.
   *M-A4: o teto volta a 50% do corpo → VERMELHO (o teto 136 da
   degeneração); reposto → verde.*

A FASE 1.2.30 do c33_virtual (o caminho REAL, com device virtual):

- **o contorno**: play + `playWindowRect` → `g_playWindowDiag.drawn`
  com o rect EXACTO; o Stop desliga-o (a limpeza no `leavePlayMode`);
- **a repetição morre**: 3 TICs estacionados (Water/Vegetation/Rope) →
  EXACTAMENTE 3 linhas novas; 10 frames depois ZERO; a frase INTEIRA
  no log;
- **o espelho Kotlin**: os pinos LÊEM O FONTE (o molde dos gates
  R-078/ui-vocab) — as constantes do dock (`VIEWPORT_MIN_DP = 160f`,
  `DOCK_DEFAULT_PCT = 0.38f`, `bodyDp - VIEWPORT_MIN_DP`,
  `CONSOLE_DOCK_MIN_DP = 204f`), o `playScrimBands` existe, a
  `PlayWindowOverlay` NÃO contém `background(IllusionTokens.panel)` (o
  fix), o scrim usa as faixas e o `republish` existe.

## §4 — O QUE O HARNESS NÃO PROVA (a lista honesta)

- **A composição real do Compose no C33**: que o buraco transparente
  revela o jogo no device (o `drawBehind` das faixas por cima da
  superfície GL). O harness aferra a MATEMÁTICA das faixas e o texto do
  fix — o pixel é o print do dono (§6 passo 2 lê-o pelo contorno).
- **O layout medido do dock no device** (que a viewport fica com
  ~169dp e a Hierarquia mostra a lista): pinada a MATEMÁTICA e a
  ESTRUTURA (o dock dentro da coluna central — o pin de texto); a
  medição real é do dono.
- **O desempenho no GE8320** (fps com o contorno + faixas): NENHUM ms
  é afirmado; a contagem de draws (4 quads + 4 rects) é estrutural.
- **A persistência da altura do dock entre reinícios da app**: a pref
  existe e a leitura/escrita seguem o padrão da casa — o reboot real é
  do dono.

## §5 — COMPAT (a regra da casa: nada parte)

- O Play CLÁSSICO (sem publicação de janela — a UI C++ e o harness)
  segue BYTE A BYTE (a FASE 1.2.29 re-corre na suite: verde).
- O `viewportRect` do editor NÃO se toca (o canal da janela é PRÓPRIO
  desde a 1.2.29).
- O dock recolhido (peek 30dp) segue igual; o default novo só nasce
  quando o dono ainda NÃO escolheu (a pref antiga não existia — não há
  valor legado a migrar).
- As cenas .goni NÃO mudam de formato (zero serialização nova).
- O boot NÃO se toca (a auditoria §1 é toda do lado Compose/dock/log).

## §6 — O DONO NO C33: um passo, um resultado esperado

Instala o APK assinado da release (o artefacto `goni-vv-1.2.30-release
-signed.apk`, vc 193 — o SHA256 viaja no corpo da release).

1. **Abre o editor e carrega o projecto.** Esperado: o arranque COMO
   na 1.2.29 (fps 58–60, a viewport viva) — o boot não mudou.
2. **Carrega no Play (o triângulo verde).** Esperado: a janela
   sobreposta abre e **o interior mostra o JOGO** (a cena com o
   clearColor do ambiente — o céu/ambiente do projecto) com **um
   contorno fino VERDE-LIMA** à volta da área do jogo. Se o interior
   continuar azul-escuro COM contorno visível → o Compose ainda tapa
   (diz-mo no print); se NÃO houver contorno → o rect não chegou (o
   print decide).
3. **Toca no jogo dentro da janela** (um botão de jogo, se o projecto
   tiver). Esperado: o jogo responde ao toque DENTRO da janela (o
   1.2.29 já publicava o rect; agora vê-se).
4. **Stop (o quadrado vermelho).** Esperado: a janela fecha e o editor
   volta EXACTO (a pose, a seleção, os painéis).
5. **Play → Stop ×3 seguidos.** Esperado: as três voltas abrem e
   fecham a janela sem enganar nem morrer (o ciclo da 1.2.29 segue).
6. **Abre a Consola (o separador de baixo).** Esperado: o dock ocupa
   ~38% da altura (a viewport fica com PELO MENOS metade do ecrã
   útil — nunca mais a faixa de ~100px) e **a Hierarquia e o Inspector
   mantêm as listas ÚTEIS até ao fundo** (as colunas laterais já não
   encolhem com o dock).
7. **Arrasta a pega do dock para cima/baixo.** Esperado: o dock
   redimensiona com LIMITE (nunca come a viewport abaixo de ~160dp) e
   **a escolha fica gravada** (fecha e abre a app: o dock volta à
   altura que escolheste).
8. **Lê as linhas da Consola.** Esperado: as linhas LONGAS aparecem
   INTEIRAS (a frase do «componente estacionado» termina em «…carregam
   sem erro») e o aviso aparece **UMA vez por TIC** — não mais a
   sequência infinita da 1.2.29.
9. **16:9 nas Definições do Projecto + Play.** Esperado: a janela com
   a proporção escolhida e o jogo lá dentro (o contorno acompanha o
   rect).

O print de cada passo é a prova (a regra da casa: sem screenshot do
C33 nada fica «concluído»).
