# AUDITORIA-UIJOGO-5-EDITORES-a — O CANVA COMPOSE (UiWorkspace.kt + EditorClient.kt) e a bridge (v1.3.8)

HEAD auditado: e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f (tag v1.3.8-C33). A parte «b» cobre o editor C++ clássico e a matriz de paridade.

## 5.1 O CANVA — funções/composables função a função (UiWorkspace.kt, 1223 linhas)

|ID| função/composable | papel (estado/gestos/alvos) | citação |
|---|---|---|---|
| 1 | PaletteItem/PaletteMain | a paleta: 16 tipos (botão…barra de vida) + «Painel de vidro» (glass) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:132` «PaletteItem("Barra de vida", "healthbar"),» |
| 2 | kindColor/kindGlyph | a cor/glifo por tipo (tokens do tema) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:149` «"joystick" -> IllusionTokens.canvaJoystick» |
| 3 | CanvaLocalState | snap 8px, pincel de estilo (cor/op/letra/estilo), pendingGlass — lembrado entre aberturas | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:182` «var snapOn by mutableStateOf(true)» |
| 4 | snap(v,on) | arredonda x/y/w/h a 8px LOCAL antes de enviar | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:199` «(kotlin.math.round(v / 8f) * 8f)» |
| 5 | UiWorkspace(visible,onDismiss) | a janela: Dialog fullscreen sem dim; limpa flags da barra de navegação | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:206` «internal fun UiWorkspace(visible: Boolean, onDismiss: () -> Unit) {» |
| 6 | CanvaBody | o corpo: cabeçalho 46dp + (paleta 148dp \| canvas \| camadas 150dp) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:293` «.height(46.dp)» |
| 7 | previewBitmap/LaunchedEffect | cache do bitmap por VERSÃO {v,png}; pede o 1.º render ao abrir (raiz nova) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:253` «LaunchedEffect(snap.uiPreview) {» |
| 8 | pendingGlass | «painel de vidro»: após a engine selecionar o painel novo, aplica cor 0.42/0.55/0.78/0.45 + op 0.85 | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:280` «"Control", "cor", listOf(0.42f, 0.55f, 0.78f, 0.45f))» |
| 9 | CanvaCanvas | o canvas: escala = caber(stageW×stageH); ox/oy centrados; hit do TOPO ganha | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:480` «val scale = if (stageW > 0f && stageH > 0f && canvasW > 0f && canvasH > 0f) {» |
| 10 | commitMove | joystick→relX/relY (frações); acao2→btn2x/btn2y; resto→Control x/y com snap | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:536` «"TouchControls", "relX",» |
| 11 | commitResize | 4 cantos (0=TL 1=TR 2=BL 3=BR); joystick cresce pelo size (base 150px, clamp 0.2..4) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:578` «"TouchControls", "size",» |
| 12 | rotação | pega círculo 16dp acima do topo-centro; ângulo dedo↔centro + rot original; snap 15° a ±3° | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:696` «val ang = kotlin.math.atan2(» |
| 13 | drag de canto | o canto mais próximo dentro de 20dp redimensiona; dragStart/dragOrig | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:655` «val cr = with(density) { 20.dp.toPx() }» |
| 14 | onDragEnd/Cancel | ao largar: pede «uiPreview» (o render é a pedido, nunca por frame) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:684` «onDragEnd = {» |
| 15 | desenho | palco rect + fundo; bitmap blitado; moldura hairline; fallback rect translúcido + rotação do corpo | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:741` «drawImage(» |
| 16 | desenho do item | a MARCA 2×10dp + o corpo translúcido (α.16/panel.30) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:781` «drawItemMark(it, p)» |
| 17 | seleção | moldura elétrica 2dp + 4 cantos 12dp + cruz de âncora (7dp, 1.5dp) no ponto publicado | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:729` «drawRect(» |
| 18 | pega de rotação | linha 2dp + círculo 7dp + ponto 3dp a 18dp acima do topo-centro | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:838` «drawCircle(» |
| 19 | LayersRail | camadas TOPO-primeiro (lista invertida); olho (visivel); snap toggle | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:954` «items.asReversed().forEach { it ->» |
| 20 | ações do selecionado | nome (CanvaField 28 chars) + ícones rename/copy/trash 40dp | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1050` «"duplicateTic", "handle" to selected)» |
| 21 | PROPRIEDADES | campos numéricos (x/y/w/h/rot/vmin/vmax/valor) + «texto» (string) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1098` «private val kCanvaNumProps = setOf("x", "y", "w", "h", "rot",» |
| 22 | CanvaField | rótulo 52dp + BasicTextField 36dp no vidro; commit no Done | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1130` «.height(36.dp)» |
| 23 | CanvaIconButton/CanvaTextButton | ≥40dp de alvo | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1174` «defaultMinSize(minWidth = 40.dp, minHeight = 40.dp)» |
| 24 | controlPropsOf | as props do Control da seleção (o espetro publicado) | `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1220` «private fun controlPropsOf(snap: EditorSnapshot, handle: Long): List<PropInfo>?» |

## 5.2 O FLUXO ACTUAL COMPLETO (E5) — número de toques por operação (Canva Compose)

1. ABRIR o Canva: 1 toque no botão do editor de UI (onUiEditor liga uiWorkspaceOpen) — `app/src/main/java/vv/goni/editor/EditorOverlay.kt:461` «onUiEditor = { uiWorkspaceOpen = true },».
2. CRIAR: 1 toque na linha da paleta (envia uiAddElement + uiPreview; nasce selecionado e em cascata) — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:361` «"uiAddElement", "kind" to item.kind)».
3. SELECCIONAR: 1 toque no corpo do item no canvas (topo ganha) — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:616` «"select", "handle" to it.handle)».
4. EDITAR TEXTO de um elemento existente: 1 toque de seleção + 1 toque no campo «texto» das PROPRIEDADES + escrever + 1 toque no Done do IME = 3 toques + a escrita — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1069` «val txtCampo = p.type == "s" && p.id == "texto"». O print E5 («cada toque em Texto cria um novo») nasce de a paleta ter a linha «Texto» com o MESMO rótulo do conteúdo — o dono toca na PALETA (que CRIA) em vez do campo de PROPRIEDADES (que EDITA): `app/src/main/java/vv/goni/editor/UiWorkspace.kt:115` «PaletteItem("Texto", "label"),».
5. APAGAR: 1 seleção + 1 toque no ícone de lixo — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1054` «"deleteTic", "handle" to selected)».
6. DUPLICAR: 1 seleção + 1 toque no ícone de cópia — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1050` «"duplicateTic", "handle" to selected)».
7. RENOMEAR: 1 seleção + editar o campo nome + 1 toque em rename — `app/src/main/java/vv/goni/editor/UiWorkspace.kt:1045` «"renameTic",».
8. REORDENAR (z-order): NÃO EXISTE no Canva — a lista de camadas não tem arrasto de reordenação; a ordem é a ordem dos TICs. Pesquisa negativa: `grep -rn "reordenar\|reorder\|agrupar" app/src/main/java/vv/goni/editor/UiWorkspace.kt` → (sem saída). A bridge TEM reparentTic (mudar o pai — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1779` «if (op == "reparentTic") {») usado pela Hierarquia, não pelo Canva.
9. AGRUPAR: NÃO EXISTE em nenhum dos editores (a hierarquia de TICs é o único agrupamento; sem op de grupo).
10. RODAR/ESCALAR: 1 seleção + 1 arrasto na pega de rotação ou num canto (§5.1 #12/#13).

## 5.3 O EditorClient (o canal) — o essencial da UI de jogo

|ID| peça | papel | citação |
|---|---|---|---|
| 1 | poll 10 Hz | ping + snapshot JSON → EditorSnapshot imutável | `app/src/main/java/vv/goni/editor/EditorClient.kt:607` «while (isActive) {» |
| 2 | send | enfileira comandos assíncronos | `app/src/main/java/vv/goni/editor/EditorClient.kt:710` «fun send(op: String, vararg args: Pair<String, Any?>) {» |
| 3 | setComponentProp | escreve UMA prop (List vira JSONArray) | `app/src/main/java/vv/goni/editor/EditorClient.kt:775` «"setComponentProp",» |
| 4 | TicHandleWire | handles viajam como STRING exacta (o fix F1 da 1.3.8) | `app/src/main/java/vv/goni/editor/EditorClient.kt:701` «val value = if ((k == "handle"» |
| 5 | uiTree decode | UiTreeItem x/y/w/ht/rot/vis/op/parent/ax/ay com guard de duplicados | `app/src/main/java/vv/goni/editor/EditorClient.kt:1041` «val handle = guard.accept(it.opt("h"))» |
| 6 | uiPreview decode | {v, png} — png só quando muda | `app/src/main/java/vv/goni/editor/EditorClient.kt:1069` «png = p.optString("png", "").ifEmpty { null },» |
| 7 | consoleAck | o BASELINE F2: o 1.º snapshot fixa o ack; «novos» desde aí | `app/src/main/java/vv/goni/editor/EditorClient.kt:624` «if (_consoleAck.value == -1L) {» |

## 5.4 O FLUXO DO PNG (uiPreview) com custos

1. A UI pede (abrir o Canva, largar o arrasto, aplicar estilo/vidro) — nunca por frame: `app/src/main/java/vv/goni/editor/UiWorkspace.kt:684` «onDragEnd = {».
2. A engine renderiza no frameTick da bridge: viewport (0,0,pw,ph) com alvo 480 default — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1405` «? static_cast<f32>(mw->number) : 480.0f;»; árvore + joysticks; readback glReadPixels + flip + PNG + base64 — `app/src/main/cpp/platform/main.cpp:2408` «glReadPixels(0, 0, static_cast<GLsizei>(pw), static_cast<GLsizei>(ph),» e `:2412` «thumb::encodePngRgba(rgba.data(), pw, ph);».
3. O PNG viaja SÓ quando a versão avança (a UI cacheia por v) — `app/src/main/cpp/editor-bridge/EditorBridge.cpp:2918-2924` «S.uiPreviewSent = S.uiPreviewVersion;».
4. Custo por render: 480×270 RGBA = 518400 bytes lidos por glReadPixels + PNG encodado + base64 (~4/3 do PNG); o decode BitmapFactory no LaunchedEffect. O preview é um RASCUNHO no canto do framebuffer que o frame seguinte repinta: `app/src/main/cpp/platform/main.cpp:2334` «o canto (0,0,pw,ph) do framebuffer é rascunho».

## 5.5 AS OPERAÇÕES DA BRIDGE SOBRE A UI (payloads)

|ID| op | payload | efeito | citação |
|---|---|---|---|---|
| 1 | select | handle | muda a seleção única | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1190` «if (op == "select") {» |
| 2 | uiAddElement | kind ("button"…) | cria o TIC filho (árvore) | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1377` «if (op == "uiAddElement") {» |
| 3 | uiPreview | maxW? | render + PNG {v,png} | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1398` «if (op == "uiPreview") {» |
| 4 | setComponentProp | handle, component, prop, value | escreve pela lista branca | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1838` «if (op == "setComponentProp") {» |
| 5 | renameTic | handle, name | renomeia TIC + elem.name | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1247` «if (op == "renameTic") {» |
| 6 | setTicVisible | handle, visible | olho da camada (joystick/botões) | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1261` «if (op == "setTicVisible") {» |
| 7 | duplicateTic | handle | duplica e SELECIONA o novo | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1607` «if (op == "duplicateTic") {» |
| 8 | deleteTic | handle | apaga o TIC | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1285` «if (op == "deleteTic") {» |
| 9 | reparentTic | handle, parent | move na árvore (a Hierarquia) | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1779` «if (op == "reparentTic") {» |
| 10 | playWindowRect | x,y,w,h,aspect | publica a janela de Play | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1137` «if (op == "playWindowRect") {» |
| 11 | play/pause/stop | (a play bar do Compose) | entra/pausa/sai do Play | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1298` «if (op == "play") {» |
| 12 | touchDown/Move/Up | a injeção de toque da bridge para o jogo | toques do Compose → engine | `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1323` «if (op == "touchDown"» |

Contagem cruzada (P5): a bridge tem 61 ops — comando `grep -c 'if (op == "' app/src/main/cpp/editor-bridge/EditorBridge.cpp` → 61. As 12 desta tabela são as que o Canva/Play UI usa directamente; as do Inspector passam por setComponentProp (34 props do Control + 14 do TouchControls — doc 2).
