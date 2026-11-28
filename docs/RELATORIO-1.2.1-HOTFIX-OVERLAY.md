# ILLUSION 1.2.1 — HOTFIX DO OVERLAY

**Diagnóstico, correção e estado de verificação**

Realme C33 · 1600×720 px · 800×360 dp · landscape · 2026-11-29

> **NÃO VERIFICADO.** O sandbox não tem Android SDK, `adb`, emulador nem `/dev/kvm`.
> Não há screenshots reais do Hub nem do Editor. Os valores da secção 6 são
> **previstos por cálculo**, não medidos em dispositivo. Este relatório não marca
> a correção como concluída.

---

## 1. Resumo

O 1.2.0 falhou no C33 porque a janela do overlay **não era ecrã inteiro**. O
`Dialog` nativo nascia com a largura padrão da plataforma (cerca de 320 dp) e o
conteúdo Compose era medido nessa janela. A decisão `wide` era tomada pelo
`LocalConfiguration.screenWidthDp` (800 dp), não pelo `maxWidth` real da janela
(320 dp). A `Row` transbordava, o inspector — o último filho fixo — ficava solto
no centro, a hierarquia desaparecia e o viewport era uma fatia. O root ainda
pintava um fundo opaco por cima do 3D e os insets eram aplicados duas vezes.

O hotfix corrige as quatro causas na fonte, adiciona logs em runtime e um
`DiagnosticStrip` visível no ecrã. O código passa nos gates locais: `check_main.sh`
(sintaxe C++), `test_core` com 0 falhas, `theme_hex_check`, `ui_vocab_check`,
`projects_ui_check`, `hierarchy_check`, `glyph_source_check` e `docs_lint`.
A verificação no dispositivo continua **NÃO VERIFICADA**.

---

## 2. O que o dono viu e o que o fonte dizia

| Sintoma no C33 | Causa no fonte | Onde |
|---|---|---|
| Inspector solto no centro (x≈465–1104 px, ~40%) | A janela do Dialog tinha ~320 dp; a `Row` transbordava e o inspector era o último filho fixo | `OverlayHost.kt` (antes: `Dialog(activity)` + `setLayout` só antes do `show`), `EditorOverlay.kt` (antes: `Row` com larguras mínimas) |
| Viewport 3D numa fatia de ~64 px | O root pintava `IllusionTokens.bg` (#0B0B0D) no ecrã inteiro; o peso do viewport colapsava a zero; as gavetas cobriam o resto | `EditorOverlay.kt` (antes: `BoxWithConstraints(...).background(bg)`) |
| Faixas pretas laterais de 64 px | Fundo/inset do Dialog nativo; a janela não cobria o ecrã físico | `OverlayHost.kt` (antes: tema da activity + `setLayout` sem tema não-flutuante) |
| Hierarquia vazia/escura | As duas gavetas abriam ao mesmo tempo; o inspector (344 dp) era mais largo que a janela (320 dp) e tapava a hierarquia | `EditorOverlay.kt` (antes: `hierarchyOpen=true` + `inspectorOpen=wideDefault`) |
| Larguras proporcionais erradas | As medidas nasciam de `LocalConfiguration.screenWidthDp` (800), não do `maxWidth` real (320) | `EditorOverlay.kt` (`EditorLayoutState.remember`) |

A aritmética fecha com o relato do dono: 639 px de inspector a density 2.0 são
~320 dp — exatamente a largura padrão do diálogo da plataforma. O inspector
preenchia a janela porque a gaveta de 344 dp era mais larga do que ela.

---

## 3. As causas raiz, com evidência

### 3.1 A janela do Dialog não era ecrã inteiro

O `OverlayHost` criava `Dialog(activity)`. O construtor resolve o atributo
`dialogTheme` do tema do contexto (AOSP `Dialog.java`, linhas 170–201) — o tema
de diálogo da plataforma, com `windowIsFloating=true` e a
`windowMinWidthMajor/Minor`. O `PhoneWindow` aplicava essa largura; o
`w.setLayout(MATCH_PARENT, MATCH_PARENT)` era chamado **só antes** do `show()`,
e o `show()` pode repor os atributos no `addView`. O resultado é a janela de
~320 dp que o dono mediu.

**Evidência:** a largura do inspector no screenshot (639 px = 320 dp a density
2.0) coincide com a largura padrão do diálogo. O `maxWidth` do
`BoxWithConstraints` era 320 dp, enquanto o `LocalConfiguration` dizia 800 dp.

**Correção:** tema `Theme.Illusion.Overlay` não-flutuante (`windowIsFloating=false`,
fundo transparente, sem dim, `windowLayoutInScreen=true`, cutout `shortEdges`
na v27) + `forceFullscreenWindow` **antes** do `show`, no `onShow`, **depois** do
`show` e depois do layout (`MATCH_PARENT`, `decorFitsSystemWindows(false)` na
API 30+ ou flags legados, padding do decor a zero, `LayoutParams` do pai).

### 3.2 As larguras proporcionais eram calculadas sobre a largura errada

O `EditorLayoutState.remember` lia `LocalConfiguration.current.screenWidthDp`
(o ecrã, 800 dp) para nascerem a hierarquia (21%) e o inspector (26%). O
`BoxWithConstraints` media a janela real (320 dp). As duas fontes divergiam.

**Evidência:** no fonte antigo, `sw = cfg.screenWidthDp` alimentava
`hierWidth` e `inspWidth`; o `maxWidth` do `BoxWithConstraints` nunca entrava
nas medidas.

**Correção:** as medidas nascem do `contentW = maxWidth - safeLeft - safeRight`
(o conteúdo real, depois dos insets). Hierarquia 20% (mín. 160 dp), inspector
24% (máx. 280 dp), viewport = `contentW - hier - insp`. As pegas clampeiam
`hier + insp` a 50% do conteúdo: o viewport nunca desce abaixo de 50%.

### 3.3 Os insets eram aplicados duas vezes

O `Column` raiz aplicava `windowInsetsPadding(WindowInsets.safeDrawing)` e o
`Box` das gavetas — **fora** da `Column` — aplicava outra vez o mesmo padding.
O drawer nascia deslocado e o scrim cobria a toolbar.

**Evidência:** no fonte antigo, as duas chamadas a
`windowInsetsPadding(WindowInsets.safeDrawing)` existiam no mesmo ecrã.

**Correção:** uma única aplicação na raiz. As gavetas passam a viver **dentro**
do corpo (o `Box` com `weight(1f)`), nunca sobre a toolbar.

### 3.4 O root era opaco

O `BoxWithConstraints` raiz tinha `.background(IllusionTokens.bg)` (#0B0B0D).
O fundo cobria o ecrã inteiro, incluindo o buraco do viewport. A cena nativa
nunca aparecia por ele.

**Evidência:** a linha `BoxWithConstraints(modifier = modifier.background(IllusionTokens.bg))`
no fonte antigo.

**Correção:** a raiz é transparente. Só os painéis (toolbar, hierarquia,
inspector, baixo, status, diagnóstico) pintam a sua superfície. O buraco é
um `Box` sem background.

### 3.5 As duas gavetas abriam ao mesmo tempo

No estreito, `hierarchyOpen` nascia `true` e `inspectorOpen` nascia
`wideDefault` — que era `true` porque o `screenWidthDp` era 800. As duas
gavetas eram compostas; o inspector (344 dp) era mais largo que a janela
(320 dp) e tapava a hierarquia. O scrim cobria o viewport.

**Evidência:** o `EditorLayoutState.remember` antigo usava
`mutableStateOf(true)` para a hierarquia e `mutableStateOf(wideDefault)` para o
inspector; o `wideDefault` vinha do ecrã, não da janela.

**Correção:** no estreito, ambas nascem fechadas; o toggle abre **uma** de cada
vez; um `LaunchedEffect` fecha a hierarquia se as duas estiverem abertas.

---

## 4. Instrumentação em runtime

Toda a medição passa a ser logada com a tag `GONI_UI` (UI) e `GONI` (engine).
O mesmo valor aparece no `DiagnosticStrip` do editor, por cima da status bar.

| Log | O que mede | Quando |
|---|---|---|
| `overlay: display=... density=...` | displayMetrics e configuração em dp | attach |
| `overlay: dialog attrs=... type=... flags=...` | `MATCH_PARENT`/`WRAP_CONTENT` do Dialog | antes do show, onShow, depois do show, depois do layout |
| `overlay: decor=... locWindow=... locScreen=... padding=...` | tamanho real da janela do Dialog e a sua origem no ecrã | idem |
| `overlay: visibleFrame=...` | o frame visível que o sistema dá ao conteúdo | idem |
| `overlay: currentWindowMetrics=... systemBars=...` | a janela REAL do WindowManager (API 30+) | idem |
| `overlay: rootInsets systemBars=... cutout=...` | os insets que o Compose recebe | idem |
| `layout: root=... max=... content=... hier=... vp=... insp=... docked=...` | as larguras reais da hierarquia, viewport e inspector | na mudança de tamanho |
| `viewport: buraco WxH posInWindow=... viewInWindow=... viewOnScreen=... → screen=...` | o rect do buraco e os três termos da conversão para coordenadas de ecrã | na mudança de rect |
| `viewport: ENVIADO x,y WxH` | o `viewportRect` enviado pelo Compose | na mudança |
| `viewport: ECO ok=... x,y WxH` | o rect recebido/aceite pela engine | na mudança do snapshot |
| `viewport: REPUBLISH ...` | o re-envio quando a bridge acorda tarde | no eco `ok=false` |
| `viewport: superficie WxH · insets L/T/R/B` | a superfície e os insets da engine | na mudança |
| `viewport: overlay Compose ON/OFF` | o estado do overlay na engine | na mudança |
| `viewport: engine USA WxH em (x,y)` | o rect **depois do clamp** que a engine usa | na mudança |
| `viewport: rect Compose INVALIDO — fallback panelsRect ...` | o fallback quando o rect é inválido | na queda |

Comando para recolher no device:

```bash
adb logcat -c
adb logcat -s GONI_UI GONI | tee overlay.log
```

O `DiagnosticStrip` (16 dp, em cima da status bar) mostra em tempo real:

```
DIAG win 1600x624px · in L0 T0 R0 B48dp · H160 V448 I192dp · DOCK · rect 320,176 896x372 · eco ok 896x372
```

Os números acima são o **formato** com os valores previstos da secção 6; o
device mostra os medidos.

---

## 5. Correções

### 5.1 A janela do overlay

- `Dialog(activity, R.style.Theme_Illusion_Overlay)` — tema não-flutuante,
  fundo transparente, sem dim, `windowLayoutInScreen=true`, `windowFullscreen=true`,
  `windowSoftInputMode=adjustNothing`, cutout `shortEdges` na v27.
- `forceFullscreenWindow` é chamada quatro vezes: antes do `show`, no `onShow`,
  depois do `show` e depois do layout. Repõe `MATCH_PARENT`, o padding do decor
  a zero, os flags `LAYOUT_IN_SCREEN | LAYOUT_NO_LIMITS | LAYOUT_INSET_DECOR`,
  `decorFitsSystemWindows(false)` (API 30+) ou os flags legados
  `LAYOUT_STABLE | LAYOUT_FULLSCREEN | LAYOUT_HIDE_NAVIGATION` (API 24–29).
- `logWindow` nos quatro pontos: display, atributos, decor, frame visível,
  `currentWindowMetrics`, insets da raiz.

### 5.2 Insets e larguras

- Uma única `windowInsetsPadding(WindowInsets.safeDrawing)` na raiz.
- `contentW = maxWidth - safeLeft - safeRight`; todas as proporções e o piso de
  50% usam `contentW`, nunca a janela com as faixas do notch.
- Hierarquia 20% (mín. 160 dp), inspector 24% (máx. 280 dp), viewport
  `contentW - hier - insp`.
- As pegas são **overlay** dentro do painel (não comem largura do viewport) e
  clampeiam `hier + insp` a 50% do conteúdo.

### 5.3 O layout do editor

- Raiz transparente; só os painéis pintam.
- Top bar (46 dp) → corpo (`weight(1f)`) → painel de baixo opcional (teto de
  35% da altura do conteúdo) → `DiagnosticStrip` (16 dp) → status bar (22 dp).
- `docked = contentW >= 620.dp && vpW >= contentW * 0.5f`. Se não couber, os
  painéis passam a gavetas **dentro do corpo**, uma de cada vez.
- A toolbar do viewport é uma **irmã acima do buraco** (nunca o cobre); o
  buraco publica o rect e a cena nativa aparece por ele.
- Nenhum composable opaco por cima do buraco.

### 5.4 O Hub

- Duas colunas: à esquerda a marca + as ações (Criar em cheio; Importar e
  Definições em contorno); à direita a pesquisa + a lista de projetos.
- O olho é 30% da menor dimensão (~108 dp num C33 de 360 dp), centrado na
  coluna da esquerda, com a íris inteira visível (o corte agressivo de
  1.15× a dimensão maior morreu).
- O texto da marca vive sobre um scrim de vidro escuro; as ações num painel
  de vidro.
- A lista é uma `LazyVerticalGrid` em `weight(1f)` com `contentPadding` de
  fundo: tem scroll próprio e o último cartão nunca é cortado.

### 5.5 O diagnóstico visível

- `DiagnosticStrip` com a janela em px, os insets em dp, as larguras reais da
  hierarquia/viewport/inspector, o rect publicado e o eco da engine.
- Os mesmos valores no logcat.

---

## 6. Valores previstos para o C33 (NÃO MEDIDOS)

Cálculo sobre 1600×720 px, density 2.0 (800×360 dp), com insets de navegação
de 48 dp e sem status bar (o tema é fullscreen). Os valores reais dependem dos
insets do device; o `DiagnosticStrip` e o logcat mostram-nos.

| Grandeza | Previsto | Observação |
|---|---|---|
| Janela do Dialog | 1600×720 px = 800×360 dp | `dialog attrs=MATCH_PARENTxMATCH_PARENT`, `decor=1600x720` |
| Conteúdo (depois dos insets) | 800×312 dp = 1600×624 px | com navegação de 48 dp |
| Hierarquia | 160 dp = 320 px | 20% de 800, mínimo 160 |
| Inspector | 192 dp = 384 px | 24% de 800, máximo 280 |
| Viewport | 448 dp = 896 px | 56% de 800 — acima do piso de 50% |
| Buraco do viewport | 896×372 px em (320, 176) px | topo: 46 (toolbar) + 42 (toolbar do viewport); fundo: 22 (status) + 16 (diag) |
| Eco da engine | `ok=true`, 896×372 | depois do clamp à superfície 1600×720 |

Se o log mostrar `dialog attrs=320x...` ou `decor=640x...`, a janela ainda
não está em ecrã inteiro: o tema/`forceFullscreenWindow` é o sítio a inspecionar.
Se mostrar `MATCH_PARENT` e `decor=1600x720`, a janela está correta e o
diagnóstico segue para o rect publicado.

---

## 7. Verificação

| Requisito | Estado | Como verificar |
|---|---|---|
| Screenshot real do Hub | **NÃO VERIFICADO** | instalar o APK, abrir o Hub, capturar o ecrã |
| Screenshot real do Editor com hierarquia + viewport + inspector | **NÃO VERIFICADO** | abrir um projeto, capturar |
| Viewport ≥ 50% da largura | **NÃO VERIFICADO** | ler `H/V/I` no `DiagnosticStrip` |
| Sem faixas pretas laterais | **NÃO VERIFICADO** | capturar o ecrã inteiro |
| Inspector ancorado à direita | **NÃO VERIFICADO** | capturar e comparar com o diagrama |
| Hierarquia visível e legível | **NÃO VERIFICADO** | capturar com o painel aberto |
| Lista do Hub sem corte em baixo | **NÃO VERIFICADO** | rolar a lista até ao último cartão |
| Valores de runtime no relatório | **NÃO VERIFICADO** | colar as linhas `overlay:`, `layout:`, `viewport:` |

> **NÃO VERIFICADO — não marcado como concluído.** Sem screenshots reais, a
> correção não é dada como verificada.

Passos para o dono:

1. Construir o APK (`./gradlew assembleRelease` ou o artifact do CI).
2. Instalar no C33: `adb install -r <apk>`.
3. `adb logcat -c && adb logcat -s GONI_UI GONI | tee overlay.log`.
4. Abrir o Hub e capturar; abrir o Editor e capturar; rodar e capturar.
5. Colar as linhas `overlay:`, `layout:` e `viewport:` neste relatório e
   comparar com a secção 6.
6. Ler o `DiagnosticStrip` no ecrã: `DIAG win ... · H160 V448 I192dp · DOCK ·
   rect ... · eco ok ...`.

---

## 8. Ficheiros alterados

- `app/src/main/java/vv/goni/editor/OverlayHost.kt` — a janela em ecrã inteiro,
  o tema, os quatro pontos de força e o `logWindow`.
- `app/src/main/java/vv/goni/editor/EditorOverlay.kt` — a raiz transparente, as
  larguras sobre o conteúdo, o piso de 50%, as gavetas uma de cada vez, o
  `DiagnosticStrip` e os logs do rect.
- `app/src/main/java/vv/goni/editor/EditorClient.kt` — o log do eco do viewport.
- `app/src/main/java/vv/goni/ProjectManagerActivity.kt` — o Hub em duas colunas.
- `app/src/main/java/vv/goni/hub/EyeBackground.kt` — o olho menor e centrado.
- `app/src/main/res/values/styles.xml` — o tema do overlay.
- `app/src/main/res/values-v27/styles.xml` — o cutout em `shortEdges`.
- `app/src/main/cpp/platform/main.cpp` — os logs do rect usado pela engine.
- `docs/RELATORIO-1.2.1-HOTFIX-OVERLAY.md` — este relatório.

---

## 9. Próximos passos

1. Construir o APK no CI e instalar no C33.
2. Capturar o Hub e o Editor e colar as linhas de log.
3. Comparar os valores medidos com a secção 6; se a janela ainda reportar
   320 dp, inspecionar o tema e o `forceFullscreenWindow`.
4. Com os screenshots reais, atualizar o estado de **NÃO VERIFICADO** para
   **VERIFICADO** e anexar as imagens.
5. Antes do release, esconder o `DiagnosticStrip` atrás de um flag de debug
   (ele é uma ferramenta de diagnóstico, não UI de produto).
