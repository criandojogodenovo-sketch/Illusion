# RELATORIO-1.2.1.md — a reparação do overlay no C33 real + o hub em duas colunas

**versionCode 142 · versionName 1.2.1 · artifact `goni-vv-1.2.1-release-signed`**

> O briefing 1.2.1 do dono: os testes em dispositivo REAL (Realme C33,
> 1600×720 px, landscape) mostram que a 1.2.0 FALHOU — o Inspector solto
> no centro (x≈465–1104px, ~40% da largura), a viewport 3D em fatia de
> ~64px, faixas pretas laterais de 64px e a Hierarquia vazia/escura. A
> ordem do dono: instrumentar e corrigir COM EVIDÊNCIA; o layout alvo em
> números; o hub em duas colunas com o olho reduzido; NÃO declarar
> sucesso sem screenshot real — sem ela, escrever NÃO VERIFICADO. Este
> relatório cumpre a ordem: §1 a instrumentação, §2 o audit, §3–§5 as
> curas, §7 a verificação HONESTA.

## §1 A INSTRUMENTAÇÃO (a evidência antes de tudo — o passo 1 do dono)

A CADEIA DE MEDIDA inteira fica logada em runtime — cada valor no seu
sítio, SEMPRE NA MUDANÇA (nunca por frame; a mesma cláusula do log da
bridge). O ficheiro novo
`app/src/main/java/vv/goni/editor/OverlayDiagnostics.kt` publica no
logcat com a tag **`ILLUSION/OVERLAY`**; o motor completa a cadeia com
as linhas que JÁ existiam (`bridge: viewport Compose …` do
EditorBridge.cpp) e UMA nova (`viewport USADO …` do main.cpp — o rect
pós-clamp que a engine REALMENTE usa).

**Como colher no dispositivo (o comando do dono):**

```
adb logcat -s ILLUSION/OVERLAY GONI
```

As famílias de linhas (a ordem conta — é a história de uma sessão):

| Linha | O que prova | Onde nasce |
|---|---|---|
| `janela[attach]: layoutParams w=-1 h=-1 …cutoutMode=2` | o MATCH_PARENT chegou ao WindowManager (-1 = MATCH_PARENT) e o cutout shortEdges está ativo | OverlayHost.kt (attach) |
| `janela[attach]: decor 1600x720px origem no ecra (0,0)` | O TAMANHO REAL da janela do Dialog + a origem — a 1.2.0 não tinha isto e a janela apertada passava despercebida | OverlayHost.kt (attach/post/600ms) |
| `insets[attach]: decor ve sysBar(t=…,…)` | os insets QUE O DECOR VÊ | OverlayHost.kt |
| `insets[raiz]: raiz aplica safeDrawing t=… px` | os insets que a RAIZ Compose aplica (UMA vez — comparados com os do decor: se forem SOMADOS, o double-inset voltou) | EditorOverlay.kt (raiz) |
| `layout: corpo 800x360dp modo=DOCK … hier=160dp insp=192dp viewport=428dp (53%) …` | AS LARGURAS REAIS de Hierarquia/Inspector/viewport + a decisão dock/gaveta | EditorOverlay.kt (SideEffect on-change) |
| `viewport-origem: posNaJanela(…)+(…) = origem(…)` | a soma que produz o rect (positionInWindow + a origem da janela no ecrã) | ViewportHole (onGloballyPositioned) |
| `viewport-enviado: rect 856x…px em (340,…)` | O RECT ENVIADO pelo Compose (px, coords da superfície) | ViewportGeometry.publish |
| `bridge: viewport Compose 856x… em (340,…) px` | O RECT RECEBIDO pelo motor (o par do envio — tem de BATER) | EditorBridge.cpp (execCommand) |
| `viewport-eco: ok=true rect 856x…` | o ECO do snapshot (a engine ACEITOU) | EditorOverlay.kt (LaunchedEffect) |
| `viewport USADO 856x… em (340,…) px [content 1600x720, compose]` | o rect pós-clamp que a engine USA no glViewport/scissor/aspect | main.cpp (frame, on-change) |

**Os valores PREVISTOS pelo modelo para o C33** (a matemática do código
1.2.1 — consequência determinística das fórmulas do §4, NÃO uma medição;
a medição real é a coluna do dono, colada com o logcat acima):

| Valor | Previsto (C33 800×360dp, dock) | Medido no device |
|---|---|---|
| janela decor | 1600×720px em (0,0) | a colher |
| insets aplicados (uma vez) | cutout num dos lados (0..64px); barras 0 (immersive) | a colher |
| corpo (maxWidth) | ≈800dp (menos o cutout, se houver) | a colher |
| modo | DOCK (800−160−192−20=428 ≥ 400) | a colher |
| hierarquia | 160dp (20% do corpo, piso) | a colher |
| inspector | 192dp (24% do corpo) | a colher |
| viewport | 428dp = 53,5% da largura | a colher |
| rect enviado = eco = usado | x≈(160+10)×2=340px · y≈(46+inset)×2px · w≈856px | a colher |

A leitura da prova: **enviado = recebido = eco = usado** e a janela
1600×720 em (0,0) — qualquer divergência nestas linhas É o bug, com o
número e o sítio.

## §2 O AUDIT (a cadeia de causas da falha 1.2.0 — ficheiro:linha)

O dono viu a 1.2.0 com o Inspector solto no centro, a viewport em fatia,
as faixas pretas e a hierarquia escura. O audit do código da 1.2.0 achou
a CADEIA (cada elo explicado com o sintoma que produz):

1. **A JANELA DO DIÁLOGO NASCEVA COM O TEMA POR DEFEITO** —
   `OverlayHost.kt:74` (a 1.2.0): `Dialog(activity)` usa o tema de
   diálogo da plataforma — uma janela **FLUTUANTE**: o WindowManager
   pode apertá-la à largura-padrão dos diálogos (o exacto
   `usePlatformDefaultWidth` que o dono suspeitou) e, em landscape com
   cutout, recuar das bordas do notch → as **faixas pretas laterais** e
   o conteúdo a nascer MENOR que o ecrã. O `setLayout(MATCH_PARENT,
   MATCH_PARENT)` da 1.2.0 não basta num tema flutuante.
2. **O DECOR CONSUMIA OS INSETS (double-inset)** — o tema por defeito
   trás `decorFitsSystemWindows=true`: o decor PADA os insets do
   sistema/cutout E a raiz Compose voltava a aplicar o
   `windowInsetsPadding(WindowInsets.safeDrawing)`
   (EditorOverlay.kt:209-213 da 1.2.0) — os painéis nasciam EMPURRADOS
   para dentro: o **Inspector «solto no centro»**.
3. **A DECISÃO DO LAYOUT MISTURAVA DUAS LARGURAS** —
   `EditorOverlay.kt:147-155` (a 1.2.0): os DEFAULTS de abertura liam
   `cfg.screenWidthDp` (a configuração da ACTIVITY, 800dp) mas a decisão
   dock/gaveta media o `maxWidth` da BoxWithConstraints (a largura REAL
   do diálogo, MENOR depois do aperto do elo 1). Quando as duas
   divergiam, os defaults «largo» (os DOIS painéis abertos) caíam num
   layout de GAVETAS: o drawer do inspector (344dp) cobria o corpo com o
   SCRIM de 55% (EditorOverlay.kt:333-348 da 1.2.0) — a **hierarquia
   «vazia/escura»** (estava lá, ESCURA por baixo do scrim) e o inspector
   alinhado ao fim de um diálogo apertado e centrado lia-se como
   «solto no centro».
4. **O INVARIANTE DA VIEWPORT NÃO EXISTIA** — os tetos das pegas da
   1.2.0 (hier até 38% + insp até 42% do corpo) permitiam
   800−304−336−20=140dp de buraco (17,5%): sem a regra dos **50%**, as
   pegas podiam repetir a 1.1.0. Com a janela apertada do elo 1, o
   buraco publicado ao motor FICAVA numa faixa estreita — a engine
   recortava o 3D a um rect DESALINHADO do buraco visível e só a
   interseção mostrava cena: a **viewport «em fatia de ~64px»** com o
   resto da superfície limpo a preto (as faixas).

O elo 1+2 era INVISÍVEL ao audit da 1.2.0 (RELATORIO-1.2.0 §1) porque o
dispositivo virtual do CI afere a ENGINE, não a janela Android do
overlay — a limitação declarada no §7 daquele relatório.

## §3 A JANELA (a cura nº1 — o par que faltava)

O par do dono — `usePlatformDefaultWidth=false` +
`decorFitsSystemWindows=false` — traduzido para o Dialog cru da casa:

- **O TEMA NÃO-FLUTUANTE TRANSLÚCIDO** — `res/values/styles.xml`
  (`Illusion.EditorOverlay`: `windowIsFloating=false`,
  `windowIsTranslucent=true`, `windowBackground=transparent`,
  `backgroundDimEnabled=false`) + `res/values-v27/styles.xml`
  (`windowLayoutInDisplayCutoutMode=shortEdges`): o MATCH_PARENT passa
  a valer o ECRÃ INTEIRO, até às bordas do notch.
- **O DECOR NÃO CONSOME OS INSETS** — `OverlayHost.kt`:
  `setDecorFitsSystemWindows(false)` (API 30+; pré-30 as flags
  `SYSTEM_UI_FLAG_LAYOUT_STABLE|FULLSCREEN|HIDE_NAVIGATION` no decor) —
  quem aplica os insets é a RAIZ Compose, **UMA vez**
  (`windowInsetsPadding(WindowInsets.safeDrawing)` no ÚNICO sítio do
  EditorOverlay.kt — o gate §8 aferra).
- O fundo transparente + `clearFlags(FLAG_DIM_BEHIND)` mantêm-se (o
  viewport é a cena em vivo POR BAIXO — zero scrim por defeito da
  janela).

## §4 O MODELO DE MEDIDA ALVO (a cura nº2 — os números do briefing)

O objecto novo `EditorMeasure` (EditorOverlay.kt) — os números do dono
num sítio só, e o gate `overlay_layout_check.py` aferra-os no CI:

- **HIERARQUIA à esquerda**: `(corpo × 0,20)` com piso **160dp** (teto
  300dp);
- **INSPECTOR à direita**: `(corpo × 0,24)` com teto **280dp** (piso
  180dp);
- **VIEWPORT ao centro**: todo o espaço restante e **NUNCA < 50% da
  largura** (`VIEWPORT_MIN_PCT = 0,50`): os TETOS DINÂMICOS das pegas
  (`hierCeil`/`inspCeil`) clampeiam o arrasto contra o invariante —
  as pegas NÃO conseguem repetir a 1.1.0;
- **O TESTE DO DOCK** (`dockFits`): se nem os pisos honram os 50%, os
  painéis passam a **GAVETAS sobre a viewport** (ancoradas às bordas, ≤
  metade do corpo cada) — e as gavetas são **SEM SCRIM**: nenhum
  composable opaco cobre o buraco (o token `scrim` da 1.2.0 SAIU do
  layout; o toque na zona 3D é da engine; fecha-se pelo toggle da
  toolbar, sempre visível no alto);
- **UMA SÓ LARGURA**: os DEFAULTS nascem do CORPO REAL (o `maxWidth`
  da BoxWithConstraints) e da decisão que o MESMO corpo produz — a
  divergência do elo 3 morre;
- A barra de topo em cima, a barra de estado fina em baixo, o conjunto
  de baixo nas abas com o cabeçalho próprio (a 1.2.0 mantém-se), os
  painéis ANCORADOS às bordas — nada flutua no meio.

No C33 (corpo ≈800dp): hier 160 · insp 192 · viewport 428dp (53,5%) —
DOCK. Num corpo de 660dp: 160+180+20=360 > 330 → GAVETAS.

## §5 O HUB (a cura nº3 — o visual de engine: Unity Hub/Godot)

- **O OLHO REDUZIDO E CENTRADO, A ÍRIS INTEIRA** — `EyeBackground.kt`:
  o quadrado das camadas passa de `1,15× a dimensão MAIOR` (a íris
  CORTAVA nas bordas no ecrã de 360dp) para **`1,8× a dimensão MENOR`**
  — a íris ocupa ~44% do quadrado do asset (medido: 287..736 de 1024),
  logo ~285dp numa tela de 360dp: INTEIRA, com margem para o paralaxe.
  O modo de movimento reduzido desenha o composto estático no MESMO
  quadrado (sobre o token `hubEyeBack`).
- **O SCRIM DE LEGIBILIDADE SOB O TEXTO** — o gradiente HORIZONTAL com
  os tokens `hubScrimSolid/hubScrimFade/hubScrimClear` (IllusionTheme.kt,
  a fonte única R-030): sólido na coluna da marca/acções, a abrir para o
  lado da lista — o texto ganha contraste, o olho respira.
- **DUAS COLUNAS** — `ProjectManagerActivity.kt`: à ESQUERDA (40%) a
  marca (wordmark + tagline) e as acções no painel de vidro com a
  hierarquia de engine (o **Criar projeto** cheio a OCUPAR A LINHA,
  Importar/Definições em contorno por baixo); à DIREITA (60%) o painel
  **PROJETOS** com a pesquisa, a ordenação e a contagem.
- **A LISTA NUNCA MAIS CORTADA EM BAIXO** — a LazyVerticalGrid vive num
  painel de ALTURA LIMITADA com o **SCROLL PRÓPRIO** (`weight(1f)`): a
  1.2.0 embutia a grelha numa `verticalScroll` com um
  `.height(((shown.size + 1) / 2 * 150).dp)` calculado — a conta falhava
  no C33 e o fim da lista ficava fora do ecrã; agora o painel é que
  limita e a grelha rola lá dentro (o padrão de altura PROIBIDO pelo
  gate).

## §6 A PRESERVAÇÃO (o tripé)

- **O OVERLAY COMPOSE MANTÉM-SE** — nenhum editor clássico foi
  adicionado; o fallback «UI clássica» (o botão da toolbar que desliga o
  overlay e devolve os painéis C++) segue INTACTO e o editor C++ pur0
  segue de pé (a coexistência da ETAPA 0).
- **A BRIDGE SEGUE ADITIVA** — o protocolo 2 sem mudanças; o comando
  `viewportRect` e o eco são os da 1.2.0; a ÚNICA linha nova no motor é
  o log `viewport USADO` (on-change) — zero alteração de comportamento.
- **A ASSINATURA** segue a keystore da casa (docs/SIGNING.md; o CI
  assina com os secrets `VV_*` — o artifact `goni-vv-1.2.1-release-signed`).

## §7 A VERIFICAÇÃO (a Parte G — o que FOI e o que NÃO FOI)

**VERIFICADO no hospedeiro (o sandbox desta sessão — provas coladas):**

- `test_core` **0 falhas** (a suíte inteira; GONI_SKIP=os 2 pesados de
  sempre da sandbox: `regress_streaming_paralelo`, `sentinela_r039`) —
  incluindo os pins ×3 da bridge viewportRect e o pin `ctx_state_vc_bate`
  (vc 142 ↔ build.gradle);
- `check_main.sh` VERDE (o main.cpp com o log novo compila nos stubs) ·
  `link_parity.sh` VERDE (125 TUs da app ligam);
- Os gates Python TODOS VERDES: `theme_hex` (0 hex fora do Theme — os
  tokens hubScrim* nasceram no IllusionTheme.kt) · `ui_vocab` ·
  `glyph_source` · `projects_ui` (o contrato do hub segue: os 5 diálogos
  escuros, a grelha adaptável, o vazio com CTA, os 4 estados) ·
  `hierarchy_check` · `jni_parity` · `gizmo_camera_medidas` ·
  `gmesh_docs_check` · `reload_concurrency_check` · `release_identity`
  (1.2.1/142/RELATORIO-1.2.1.md) · **`overlay_layout_check` — o gate
  NOVO** (§8) VERDE;
- O CRASH do 1.º rascunho do log `viewport USADO` (o `%d` com `f32` —
  comportamento indefinido no vsnprintf, apanhado pelo `viewport_gizmo_no_mundo`
  do test_core) foi CURADO com `%f`+cast — a suíte apanhar o regresso é
  a prova de que o pin funciona.

**NÃO VERIFICADO — em ecrã real (a ordem expressa do dono):** o sandbox
não tem SDK/emulador Android (a limitação declarada desde o §7 do
RELATORIO-1.2.0) e o CI também não corre o Compose em ecrã nenhum.
**NÃO HÁ SCREENSHOT REAL do Hub nem do Editor** nesta entrega — logo, o
layout alvo (§4/§5) está IMPLEMENTADO e AFERRADO ESTRUTURALMENTE (o gate
§8), mas **NÃO VERIFICADO VISUALMENTE**. O passo-a-passo do dono:

1. instalar o artifact do CI `goni-vv-1.2.1-release-signed`;
2. `adb logcat -s ILLUSION/OVERLAY GONI` e abrir o editor — colar as
   linhas da tabela do §1 na coluna «medido»;
3. as DUAS screenshots: o Hub (duas colunas, a íris inteira) e o Editor
   landscape (Hierarquia + viewport + Inspector SIMULTÂNEOS, a barra de
   topo, a barra fina de baixo);
4. a prova de fogo da cadeia: `viewport-enviado` = `bridge: viewport
   Compose` = `viewport-eco` = `viewport USADO`, e `janela[attach]:
   decor 1600x720px origem (0,0)`.

## §8 O GATE NOVO (o contrato do briefing no CI)

`scripts/overlay_layout_check.py` — o check ESTRUTURAL (a cultura do
jni_parity/projects_ui: o CI não tem ecrã, o fonte é o que ele afere):
a janela (tema não-flutuante, decor sem insets, MATCH_PARENT, cutout,
insets UMA vez) · o modelo (20%/160dp, 24%/280dp, ≥50%, gavetas, zero
scrim) · a cadeia de medida (as famílias de log todas) · o hub (duas
colunas 0,40/0,60, o scroll próprio, o olho 1,8× min-dim, o scrim nos
tokens). Ligado ao job core-tests do release.yml — vermelho bloqueia a
release.

## §9 O VEREDICTO DO CI

**O run 46242812635 (o commit 2307b43) — VERDE inteiro**
(https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46242812635):

- **core-tests VERDE** — os gates TODOS: scope-check · docs-lint ·
  STATE.md · docs de formato · ui-vocab · theme-hex · hierarchy-check ·
  medidas do gizmo · a suíte `test_core` inteira (com os pins ×3 da
  bridge viewportRect e o pin `ctx_state_vc_bate` 142) · check_main ·
  link_parity 125 TUs · jni_parity · os testes JVM (ProjectsFormat,
  ReloadGate) · reload-concurrency · acentos · **o gate NOVO
  `overlay_layout_check` VERDE** (a janela + o modelo + a cadeia + o
  hub do briefing §4/§5);
- **c33-virtual VERDE** — o replay da sessão real no dispositivo
  virtual (1536×720 + insets) + as sentinelas JVM + os gates de padrões
  proibidos/crash, e o `viewport USADO` vivo no engine.log do
  dispositivo (o log novo em acção já na engine);
- **build-release VERDE** — `BUILD SUCCESSFUL in 1m51s`; o
  **artifact `goni-vv-1.2.1-release-signed` (13,5 MB)** publicado; o
  apksigner VERDE com o certificado da casa:
  `Signer #1 certificate DN: CN=ILLUSION, OU=ILLUSION,
  O=criandojogodenovo-sketch, L=Luanda, ST=Luanda, C=AO` (o MESMO da
  §1 do docs/SIGNING.md); o gate release-identity VERDE (1.2.1 · 142 ·
  RELATORIO-1.2.1.md);
- **verify-entry-symbols VERDE** (ANativeActivity_onCreate /
  android_main na lib).

O CAMINHO até ao verde (a história honesta): o 1.º push (8700cc9) era
verde nos testes e REBENTOU no kotlinc — `Unresolved reference
'IllusionEditorOverlay'`: os estilos com PONTO geram o campo do R com
UNDERSCORE (`R.style.Illusion_EditorOverlay`) — o sandbox sem SDK não
compila Kotlin e o CI É o compilador desta camada; curado no commit
2307b43 (com a lição no STATE.md). O §7 segue verdadeiro na mesma: o CI
compila e afere, mas NÃO TEM ECRÃ — a verificação VISUAL continua a ser
do dono.

## §10 A ENTREGA CLASSIFICADA (a Parte H)

| Item | Estado |
|---|---|
| Instrumentação runtime (janela/insets/enviado/eco/usado/larguras) | IMPLEMENTADO + VERIFICADO no fonte (gate §8); os VALORES medidos são do device (§7) |
| Janela do overlay (não-flutuante, decor sem insets, cutout, insets 1×) | IMPLEMENTADO + VERIFICADO estruturalmente; NÃO VERIFICADO em ecrã |
| Layout alvo (hier 20%/160 · insp 24%/280 · viewport ≥50% · gavetas sem scrim) | IMPLEMENTADO + VERIFICADO estruturalmente; NÃO VERIFICADO em ecrã |
| Hub (duas colunas, olho reduzido com íris inteira, scrim, lista sem corte) | IMPLEMENTADO + VERIFICADO estruturalmente; NÃO VERIFICADO em ecrã |
| Overlay Compose mantido / editor clássico NÃO adicionado | VERIFICADO (o fallback segue no sítio; zero UI clássica nova) |
| Screenshots reais do dispositivo/emulador | **NÃO VERIFICADO — não existem** (o §7 declara o passo-a-passo) |
| O APK 1.2.1 assinado | produzido pelo CI do push (veredicto no §9) |
