package vv.goni.editor

// 1.2.11 (FASE 4 · ADR-005) — O CANVA DO DONO: a aba UI estilo Canva.
//
// O EDITOR DE UI 2D da engine em painel Compose dedicado (o molde do
// ScriptWorkspace: janela própria — o IME/insets nunca remeasure a
// viewport 3D por trás). A ARQUITETURA é a lei da casa: TODO o layout
// vem da ENGINE (o snapshot "uiTree" publica os rects RESOLVIDOS pelo
// MESMO resolver do Play — âncoras, safe-area, containers; o Kotlin
// desenha o canvas POR ESSES rects e NUNCA replica as fórmulas), e TODA
// a edição viaja pela bridge (uiAddElement para criar pelo MESMO caminho
// do «+» C++; setComponentProp Control x/y/w/h/âncoras/cor/texto/ação —
// o espelho publicado pela engine; select/renameTic/duplicateTic/
// deleteTic — os comandos de TIC de sempre).
//
// O QUE O DONO PEDIU (a lista literal da FASE 4):
//   · os primeiros 4 elementos PONTA A PONTA: botão, texto, imagem,
//     joystick (criar → ver no canvas → arrastar/redimensionar → editar
//     no Inspector → jogar);
//   · a seguir: painel, painel de vidro, ScrollVert, InputText e os
//     botões acao/acao2 (os controlos de toque — aparecem no canvas e
//     NÃO SÓ em Play, o pedido do dono);
//   · ÂNCORAS (o Inspector publica as 9 + esticar), SNAP (o grelhado de
//     8px local — um auxílio de EDIÇÃO, não estado da engine) e CAMADAS
//     (a lista z-order: o último da árvore fica por cima, como no Play);
//   · ESTILOS REUTILIZÁVEIS: o PINCEL DE ESTILO (copiar cor/opacidade/
//     escala de letra/estilo de texto do selecionado → aplicar noutro —
//     os valores viajam pela bridge, nada de novo no .goni);
//   · «em breve» HONESTO: slider, toggle e barra de vida (kinds que a
//     engine ainda não tem — a paleta mostra-os DESLIGADOS com a marca).
//
// O QUE NÃO É DAQUI: as PROPRIEDADES vivem no INSPECTOR de sempre (a
// seleção do Canva seleciona o TIC; o Inspector edita — UM editor de
// propriedades, a lei da casa), e os EVENTOS são as ações declarativas
// do Control (o Inspector escolhe) + o uiPressed() da V.ONI em Play.

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import androidx.compose.ui.window.DialogWindowProvider
import vv.goni.hub.HubIconButton

// ---------------------------------------------------------------------------
// A PALETA — o vocabulário CANÓNICO do uiAddElement (a bridge recusa o que
// não conhece; os kinds aqui são EXATAMENTE os do main.cpp). «em breve» =
// a engine ainda não tem o kind — DESLIGADO e marcado (o padrão honesto).
// ---------------------------------------------------------------------------
private data class PaletteItem(
    val label: String,
    val kind: String?,       // null = «em breve» (desligado)
    val glass: Boolean = false,
)

private val PaletteMain = listOf(
    PaletteItem("Botão", "button"),
    PaletteItem("Texto", "label"),
    PaletteItem("Imagem", "image"),
    PaletteItem("Joystick", "joystick"),
    PaletteItem("Painel", "panel"),
    PaletteItem("Painel de vidro", "panel", glass = true),
    PaletteItem("Coluna", "vbox"),
    PaletteItem("Linha", "hbox"),
    PaletteItem("Menu", "menu"),
    PaletteItem("Cartão", "card"),
    PaletteItem("Artigo", "article"),
    PaletteItem("Campo de texto", "inputtext"),
    PaletteItem("Scroll", "scrollv"),
)

private val PaletteSoon = listOf("Slider", "Toggle", "Barra de vida")

// a COR do glifo por kind (a identidade visual do canvas — TODAS em
// tokens do IllusionTheme, a lei das cores da casa; nomes curtos)
private fun kindColor(kind: String): Color = when (kind) {
    "button" -> IllusionTokens.canvaButton     // o herói do mockup
    "label", "article" -> IllusionTokens.textPrimary
    "image", "menu", "card" -> IllusionTokens.textSecondary
    "panel" -> IllusionTokens.border
    "inputtext", "scrollv" -> IllusionTokens.electricAccent.copy(alpha = .55f)
    "joystick" -> IllusionTokens.canvaJoystick
    "botao" -> IllusionTokens.canvaAction
    else -> IllusionTokens.textSecondary
}

private fun kindGlyph(kind: String): String = when (kind) {
    "button" -> "▭"         // retângulo com texto
    "label" -> "T"
    "image" -> "▣"
    "joystick" -> "✜"
    "panel" -> "▢"
    "vbox" -> "▤"
    "hbox" -> "▥"
    "menu" -> "☰"
    "card" -> "◫"
    "article" -> "≡"
    "inputtext" -> "▁"
    "scrollv" -> "↕"
    "botao" -> "◯"
    else -> "·"
}

// ---------------------------------------------------------------------------
// O ESTADO DO CANVA (lembrado entre aberturas; o pincel de estilo viaja
// aqui — é UI local, não estado do projecto)
// ---------------------------------------------------------------------------
private class CanvaLocalState {
    /** o snap de 8px LOCAL (um auxílio de edição: arredonda x/y/w/h antes
     *  de enviar — nada disto vive na engine nem no .goni). */
    var snapOn by mutableStateOf(true)
    /** o PINCEL DE ESTILO: as props visuais copiadas do último elemento
     *  (null = vazio). Aplicar = enviar cada UMA pela bridge. */
    var styleCor: List<Float>? by mutableStateOf(null)
    var styleOp: Float? by mutableStateOf(null)
    var styleLetra: Float? by mutableStateOf(null)
    var styleEstilo: String? by mutableStateOf(null)
    /** o «painel de vidro» aplica cor translúcida DEPOIS de a engine
     *  selecionar o painel novo (o eco do snapshot traz o handle). */
    var pendingGlass by mutableStateOf(false)

    fun clearStyle() {
        styleCor = null; styleOp = null; styleLetra = null; styleEstilo = null
    }
}

private fun snap(v: Float, on: Boolean): Float =
    if (!on) v else (kotlin.math.round(v / 8f) * 8f)

// ---------------------------------------------------------------------------
// A JANELA — o molde do ScriptWorkspace (fullscreen Dialog, sem dim por
// cima da cena; a viewport 3D por trás NUNCA remeasure)
// ---------------------------------------------------------------------------
@Composable
internal fun UiWorkspace(visible: Boolean, onDismiss: () -> Unit) {
    if (!visible) return
    Dialog(
        onDismissRequest = { runCatching(onDismiss) },
        properties = DialogProperties(
            usePlatformDefaultWidth = false, decorFitsSystemWindows = false,
            dismissOnClickOutside = false,
        ),
    ) {
        val view = LocalView.current
        androidx.compose.runtime.SideEffect {
            runCatching {
                (view.parent as? DialogWindowProvider)?.window?.let { w ->
                    w.clearFlags(
                        android.view.WindowManager.LayoutParams.FLAG_DIM_BEHIND)
                    OverlayHost.styleNavigationBar(w)
                }
            }
        }
        Surface(
            Modifier
                .fillMaxSize()
                .padding(6.dp),
            shape = RoundedCornerShape(IllusionDims.cornerMd),
            color = IllusionTokens.bg,
            border = androidx.compose.foundation.BorderStroke(
                IllusionDims.hairline, IllusionTokens.hairline),
        ) {
            val snap by EditorClient.snapshot.collectAsState()
            CanvaBody(snap, onDismiss)
        }
    }
}

@Composable
private fun CanvaBody(snap: EditorSnapshot, onDismiss: () -> Unit) {
    val st = remember { CanvaLocalState() }
    val tree = snap.uiTree
    val selected = snap.selection

    // o «painel de vidro»: a engine JÁ selecionou o painel novo → aplica a
    // cor translúcida (o glifo do vidro dos mockups: painel + alpha .45)
    LaunchedEffect(st.pendingGlass, selected) {
        if (st.pendingGlass && selected != 0L) {
            runCatching {
                EditorClient.setComponentProp(
                    selected, "Control", "cor", listOf(0.42f, 0.55f, 0.78f, 0.45f))
                EditorClient.setComponentProp(selected, "Control", "op", 0.85f)
            }
            st.pendingGlass = false
        }
    }

    Column(Modifier.fillMaxSize()) {
        // ---- o cabeçalho (56dp; o título + o pincel + fechar) -----------
        Row(
            Modifier
                .fillMaxWidth()
                .height(46.dp)
                .background(IllusionTokens.panelAlt)
                .padding(horizontal = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                "UI — ${snap.projectName}",
                style = MaterialTheme.typography.titleSmall,
                color = IllusionTokens.textPrimary,
                modifier = Modifier
                    .weight(1f)
                    .padding(start = 8.dp),
            )
            // o PINCEL DE ESTILO: copiar/aplicar (estilos reutilizáveis —
            // a cópia viaja da SELEÇÃO atual; aplicar devolve-as à seleção)
            CanvaTextButton(
                if (st.styleCor != null) "Aplicar estilo" else "Copiar estilo",
            ) {
                val props = controlPropsOf(snap, selected)
                if (st.styleCor != null) {
                    // APLICAR no selecionado (cada prop pela bridge)
                    st.styleCor?.let {
                        EditorClient.setComponentProp(selected, "Control", "cor", it)
                    }
                    st.styleOp?.let {
                        EditorClient.setComponentProp(selected, "Control", "op", it)
                    }
                    st.styleLetra?.let {
                        EditorClient.setComponentProp(selected, "Control", "letra", it)
                    }
                    st.styleEstilo?.let {
                        EditorClient.setComponentProp(selected, "Control", "estilo", it)
                    }
                    st.clearStyle()
                } else if (props != null) {
                    // COPIAR do selecionado (lê o ESPETRO publicado)
                    st.styleCor = props.firstOrNull { it.id == "cor" }?.value
                        ?.split(",")?.mapNotNull { it.trim().toFloatOrNull() }
                    st.styleOp = props.firstOrNull { it.id == "op" }?.value?.toFloatOrNull()
                    st.styleLetra = props.firstOrNull { it.id == "letra" }?.value?.toFloatOrNull()
                    st.styleEstilo = props.firstOrNull { it.id == "estilo" }?.value
                }
            }
            HubIconButton(IllusionIcons.close, "Fechar o editor de UI",
                onClick = { runCatching(onDismiss) })
        }

        Row(Modifier.weight(1f).fillMaxWidth()) {
            // ---- o TRILHO DA PALETA (~148dp; os elementos da FASE 4) ----
            Column(
                Modifier
                    .width(148.dp)
                    .fillMaxHeight()
                    .background(IllusionTokens.panel)
                    .verticalScroll(rememberScrollState()),
            ) {
                Text(
                    "ELEMENTOS",
                    style = MaterialTheme.typography.labelMedium,
                    color = IllusionTokens.textSecondary,
                    modifier = Modifier.padding(start = 12.dp, top = 10.dp, bottom = 4.dp),
                )
                PaletteMain.forEach { item ->
                    PaletteRow(item) {
                        if (item.kind == null) return@PaletteRow
                        st.pendingGlass = item.glass && item.kind == "panel"
                        EditorClient.send("uiAddElement", "kind" to item.kind)
                    }
                }
                Text(
                    "EM BREVE",
                    style = MaterialTheme.typography.labelMedium,
                    color = IllusionTokens.textSecondary,
                    modifier = Modifier.padding(start = 12.dp, top = 10.dp, bottom = 4.dp),
                )
                PaletteSoon.forEach { label ->
                    Row(
                        Modifier
                            .fillMaxWidth()
                            .defaultMinSize(minHeight = 40.dp)
                            .padding(horizontal = 10.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text(
                            label,
                            style = MaterialTheme.typography.bodySmall,
                            color = IllusionTokens.textSecondary.copy(alpha = .55f),
                        )
                        Text(
                            "em breve",
                            style = MaterialTheme.typography.labelSmall,
                            color = IllusionTokens.textSecondary.copy(alpha = .45f),
                            modifier = Modifier.padding(start = 6.dp),
                        )
                    }
                }
            }

            // ---- O CANVAS (o centro; o palco escalado + os itens) --------
            CanvaCanvas(
                snap = snap,
                tree = tree,
                selected = selected,
                snapOn = st.snapOn,
                modifier = Modifier.weight(1f).fillMaxHeight(),
            )

            // ---- O TRILHO DAS CAMADAS (~150dp; z-order topo-ganha) -------
            LayersRail(
                snap = snap,
                tree = tree,
                selected = selected,
                snapOnToggle = { st.snapOn = !st.snapOn },
                snapOn = st.snapOn,
                modifier = Modifier
                    .width(150.dp)
                    .fillMaxHeight()
                    .background(IllusionTokens.panel),
            )
        }
    }
}

// ---------------------------------------------------------------------------
// UMA LINHA DA PALETA (≥40dp de alvo; o glifo do kind à esquerda)
// ---------------------------------------------------------------------------
@Composable
private fun PaletteRow(item: PaletteItem, onAdd: () -> Unit) {
    val enabled = item.kind != null
    Row(
        Modifier
            .fillMaxWidth()
            .defaultMinSize(minHeight = 40.dp)
            .clickable(enabled = enabled, role = androidx.compose.ui.semantics.Role.Button) {
                runCatching(onAdd)
            }
            .padding(horizontal = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            if (item.glass) "▢" else kindGlyph(item.kind ?: ""),
            color = if (item.glass) IllusionTokens.electricAccent.copy(alpha = .5f)
            else kindColor(item.kind ?: ""),
            style = MaterialTheme.typography.titleMedium,
        )
        Text(
            item.label,
            style = MaterialTheme.typography.bodySmall,
            color = if (enabled) IllusionTokens.textPrimary
            else IllusionTokens.textSecondary.copy(alpha = .55f),
            modifier = Modifier.padding(start = 8.dp),
        )
    }
}

// ---------------------------------------------------------------------------
// O CANVAS — desenha o PALCO (a resolução do jogo) escalado para caber e
// os ITENS pelos rects da ENGINE; o toque seleciona/arrasta/redimensiona.
// A conversão px↔dp do palco vive AQUI (scale = caber/estágio).
// ---------------------------------------------------------------------------
@Composable
private fun CanvaCanvas(
    snap: EditorSnapshot,
    tree: UiTreeState?,
    selected: Long,
    snapOn: Boolean,
    modifier: Modifier = Modifier,
) {
    val density = LocalDensity.current
    // a escala: o palco (stageW×stageH px de design) cabe no canvas (dp→px)
    var canvasW by remember { mutableStateOf(0f) }
    var canvasH by remember { mutableStateOf(0f) }
    val stageW = tree?.stageW ?: 0f
    val stageH = tree?.stageH ?: 0f
    val scale = if (stageW > 0f && stageH > 0f && canvasW > 0f && canvasH > 0f) {
        minOf(canvasW / stageW, canvasH / stageH)
    } else 1f

    // o arrasto em curso (o item + o modo: move ou resize de canto)
    var dragItem by remember { mutableStateOf<UiTreeItem?>(null) }
    var dragResize by remember { mutableStateOf(false) }
    var dragStart by remember { mutableStateOf(Offset.Zero) }
    var dragOrig by remember { mutableStateOf(listOf(0f, 0f, 0f, 0f)) }

    fun stageToLocal(it: UiTreeItem) = Offset(it.x * scale, it.y * scale)
    fun localToStage(dx: Float) = dx / scale

    fun hit(x: Float, y: Float): UiTreeItem? {
        // TOPO GANHA (o MESMO contrato do hitTestUiTree): procura do fim
        val items = tree?.items ?: return null
        for (i in items.indices.reversed()) {
            val it = items[i]
            if (!it.visible) continue
            val p = stageToLocal(it)
            if (x >= p.x && x <= p.x + it.w * scale &&
                y >= p.y && y <= p.y + it.h * scale
            ) return it
        }
        return null
    }

    fun commitMove(it: UiTreeItem, dxLocal: Float, dyLocal: Float) {
        val dx = localToStage(dxLocal)
        val dy = localToStage(dyLocal)
        when (it.kind) {
            // o joystick/acao2: as FRAÇÕES do TouchControls do TIC dono
            "joystick" -> {
                if (stageW > 0f) {
                    EditorClient.setComponentProp(
                        it.handle, "TouchControls", "relX",
                        ((it.x + it.w / 2f + dx) / stageW).coerceIn(0f, 1f))
                }
                if (stageH > 0f) {
                    EditorClient.setComponentProp(
                        it.handle, "TouchControls", "relY",
                        ((it.y + it.h / 2f + dy) / stageH).coerceIn(0f, 1f))
                }
            }
            "botao" -> {
                if (it.name == "acao2" && stageW > 0f && stageH > 0f) {
                    EditorClient.setComponentProp(
                        it.handle, "TouchControls", "btn2x",
                        ((it.x + it.w / 2f + dx) / stageW).coerceIn(0f, 1f))
                    EditorClient.setComponentProp(
                        it.handle, "TouchControls", "btn2y",
                        ((it.y + it.h / 2f + dy) / stageH).coerceIn(0f, 1f))
                }
                // «acao» (o 1.º botão) é DERIVADO do layout (alinhado ao
                // joystick) — o honesto: não se arrasta (o Inspector manda)
            }
            else -> {
                // os elementos da árvore: o OFFSET da âncora (x/y do Control)
                EditorClient.setComponentProp(
                    it.handle, "Control", "x", snap(it.x + dx, snapOn))
                EditorClient.setComponentProp(
                    it.handle, "Control", "y", snap(it.y + dy, snapOn))
            }
        }
    }

    fun commitResize(it: UiTreeItem, dxLocal: Float, dyLocal: Float) {
        if (it.kind == "joystick" || it.kind == "botao") {
            // o joystick cresce pelo `size` do TouchControls (o raio base
            // 75px; escala 0.2..4) — a partir do delta médio
            val grow = localToStage((dxLocal + dyLocal) / 2f)
            val base = 150f   // o diâmetro base (2×75px)
            EditorClient.setComponentProp(
                it.handle, "TouchControls", "size",
                ((it.w + grow) / base).coerceIn(0.2f, 4f))
            return
        }
        EditorClient.setComponentProp(
            it.handle, "Control", "w", snap((it.w + localToStage(dxLocal)).coerceAtLeast(1f), snapOn))
        EditorClient.setComponentProp(
            it.handle, "Control", "h", snap((it.h + localToStage(dyLocal)).coerceAtLeast(1f), snapOn))
    }

    Box(
        modifier
            .background(IllusionTokens.bg)
            .padding(8.dp),
    ) {
        Canvas(
            Modifier
                .fillMaxSize()
                .pointerInput(tree, scale) {
                    detectTapGestures { pos ->
                        val it = runCatching { hit(pos.x, pos.y) }.getOrNull()
                        if (it != null) {
                            EditorClient.send("select", "handle" to it.handle)
                        }
                    }
                }
                .pointerInput(tree, scale, snapOn) {
                    detectDragGestures(
                        onDragStart = { pos ->
                            val it = runCatching { hit(pos.x, pos.y) }.getOrNull()
                            dragItem = it
                            dragResize = false
                            if (it != null) {
                                val p = stageToLocal(it)
                                // o canto INF-DIR (12dp desenhado; alvo de
                                // toque ~20dp a partir do canto) redimensiona
                                val cr = with(density) { 20.dp.toPx() }
                                dragResize = pos.x > p.x + it.w * scale - cr &&
                                    pos.y > p.y + it.h * scale - cr
                                dragStart = pos
                                dragOrig = listOf(it.x, it.y, it.w, it.h)
                                if (!dragResize) {
                                    EditorClient.send("select", "handle" to it.handle)
                                }
                            }
                        },
                    ) { change, amount ->
                        change.consume()
                        val it = dragItem ?: return@detectDragGestures
                        if (dragResize) {
                            commitResize(it, change.position.x - dragStart.x,
                                change.position.y - dragStart.y)
                        } else {
                            commitMove(it, change.position.x - dragStart.x,
                                change.position.y - dragStart.y)
                        }
                    }
                },
        ) {
            canvasW = size.width
            canvasH = size.height
            if (stageW <= 0f || stageH <= 0f || tree == null) {
                return@Canvas
            }
            val ox = (size.width - stageW * scale) / 2f
            val oy = (size.height - stageH * scale) / 2f
            // O PALCO (o rect do jogo; a borda fina + o fundo 1 tom acima)
            drawRect(
                IllusionTokens.panel,
                topLeft = Offset(ox, oy),
                size = Size(stageW * scale, stageH * scale),
            )
            drawRect(
                IllusionTokens.hairline,
                topLeft = Offset(ox, oy),
                size = Size(stageW * scale, stageH * scale),
                style = Stroke(width = with(density) { IllusionDims.hairline.toPx() }),
            )
            // OS ITENS (pela ordem da árvore = z-order; o último fica por cima)
            tree.items.forEach { it ->
                if (!it.visible) return@forEach
                val p = Offset(ox + it.x * scale, oy + it.y * scale)
                val s = Size(it.w * scale, it.h * scale)
                val isSel = it.handle == selected
                // o corpo: a cor do kind (o painel translúcido nos vidros)
                drawRect(
                    kindColor(it.kind).copy(
                        alpha = if (it.kind == "panel") 0.30f else 0.16f),
                    topLeft = p, size = s,
                )
                drawRect(
                    kindColor(it.kind).copy(alpha = .8f),
                    topLeft = p, size = s,
                    style = Stroke(width = with(density) { 1.dp.toPx() }),
                )
                // a MARCA (o traço do kind) no canto do item
                drawItemMark(it, p)
                // a SELEÇÃO: a moldura elétrica + os 2 cantos de resize
                if (isSel) {
                    drawRect(
                        IllusionTokens.electricAccent,
                        topLeft = p, size = s,
                        style = Stroke(width = with(density) { 2.dp.toPx() }),
                    )
                    val hs = with(density) { 12.dp.toPx() }
                    drawRect(
                        IllusionTokens.electricAccent,
                        topLeft = Offset(p.x + s.width - hs, p.y + s.height - hs),
                        size = Size(hs, hs),
                    )
                }
            }
        }
        if (tree == null || tree.items.isEmpty()) {
            Text(
                "Sem elementos — cria um botão, um texto, uma imagem ou um joystick na paleta",
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textSecondary,
                modifier = Modifier.align(Alignment.Center),
            )
        }
    }
}

// a MARCA do item: o traço de acento 2×10dp à esquerda na cor do kind
// (a identidade à distância; o nome vive na lista de camadas)
private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawItemMark(
    it: UiTreeItem,
    p: Offset,
) {
    drawRect(
        kindColor(it.kind),
        topLeft = p,
        size = Size(2.dp.toPx(), 10.dp.toPx()),
    )
}

// ---------------------------------------------------------------------------
// O TRILHO DAS CAMADAS — a lista z-order (TOPO primeiro; a ordem é a do
// snapshot INVERTIDA), o olho da visibilidade e o toggle do snap
// ---------------------------------------------------------------------------
@Composable
private fun LayersRail(
    snap: EditorSnapshot,
    tree: UiTreeState?,
    selected: Long,
    snapOn: Boolean,
    snapOnToggle: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Column(modifier) {
        // o cabeçalho + o SNAP (o toggle local de 8px)
        Row(
            Modifier
                .fillMaxWidth()
                .height(32.dp)
                .padding(horizontal = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                "CAMADAS",
                style = MaterialTheme.typography.labelMedium,
                color = IllusionTokens.textSecondary,
                modifier = Modifier.weight(1f),
            )
            Text(
                if (snapOn) "snap 8px" else "snap off",
                style = MaterialTheme.typography.labelSmall,
                color = if (snapOn) IllusionTokens.electricAccent
                else IllusionTokens.textSecondary,
                modifier = Modifier
                    .clickable(role = androidx.compose.ui.semantics.Role.Button) {
                        runCatching(snapOnToggle)
                    }
                    .padding(horizontal = 6.dp, vertical = 6.dp)
                    .semantics { contentDescription = "alternar o snap de 8 pixels" },
            )
        }
        val items = tree?.items ?: emptyList()
        if (items.isEmpty()) {
            Text(
                "(vazio)",
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textSecondary,
                modifier = Modifier.padding(horizontal = 12.dp, vertical = 6.dp),
            )
        } else {
            Column(
                Modifier
                    .weight(1f)
                    .fillMaxWidth()
                    .verticalScroll(rememberScrollState()),
            ) {
                // TOPO PRIMEIRO: a lista invertida (a árvore é bottom-up)
                items.asReversed().forEach { it ->
                    val isSel = it.handle == selected
                    Row(
                        Modifier
                            .fillMaxWidth()
                            .defaultMinSize(minHeight = 40.dp)
                            .background(
                                if (isSel) IllusionTokens.selectedRow
                                else androidx.compose.ui.graphics.Color.Transparent)
                            .clickable(role = androidx.compose.ui.semantics.Role.Button) {
                                runCatching {
                                    EditorClient.send("select", "handle" to it.handle)
                                }
                            }
                            .padding(horizontal = 8.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text(
                            kindGlyph(it.kind),
                            color = kindColor(it.kind),
                            style = MaterialTheme.typography.titleSmall,
                        )
                        Text(
                            it.name,
                            style = MaterialTheme.typography.bodySmall,
                            color = if (isSel) IllusionTokens.electricAccent
                            else IllusionTokens.textPrimary,
                            modifier = Modifier
                                .weight(1f)
                                .padding(start = 6.dp),
                        )
                        // o OLHO: a visibilidade do ELEMENTO (Control visivel)
                        Icon(
                            if (it.visible) IllusionIcons.eye else IllusionIcons.eyeOff,
                            contentDescription = if (it.visible) "esconder ${it.name}" else "mostrar ${it.name}",
                            tint = if (it.visible) IllusionTokens.textSecondary
                            else IllusionTokens.textSecondary.copy(alpha = .5f),
                            modifier = Modifier
                                .size(24.dp)
                                .clickable(role = androidx.compose.ui.semantics.Role.Button) {
                                    runCatching {
                                        if (it.kind == "joystick" || it.kind == "botao") {
                                            EditorClient.send(
                                                "setTicVisible",
                                                "handle" to it.handle, "visible" to !it.visible)
                                        } else {
                                            EditorClient.setComponentProp(
                                                it.handle, "Control", "visivel", !it.visible)
                                        }
                                    }
                                }
                                .padding(4.dp),
                        )
                    }
                }
            }
        }
        // a barra das ações do SELECIONADO (renomear/duplicar/apagar — os
        // comandos de TIC de sempre; 40dp cada)
        if (selected != 0L) {
            var rename by remember(selected) {
                mutableStateOf(tree?.items?.firstOrNull { it.handle == selected }?.name ?: "")
            }
            Column(Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 4.dp)) {
                OutlinedTextField(
                    value = rename,
                    onValueChange = { rename = it.take(28) },
                    singleLine = true,
                    textStyle = MaterialTheme.typography.bodySmall,
                    placeholder = { Text("nome", style = MaterialTheme.typography.bodySmall) },
                    modifier = Modifier.fillMaxWidth().defaultMinSize(minHeight = 40.dp),
                )
                Row(
                    Modifier.fillMaxWidth().padding(top = 4.dp),
                    horizontalArrangement = Arrangement.spacedBy(4.dp),
                ) {
                    CanvaTextButton("Renomear", modifier = Modifier.weight(1f)) {
                        EditorClient.send("renameTic", "handle" to selected, "name" to rename)
                    }
                    CanvaTextButton("Duplicar", modifier = Modifier.weight(1f)) {
                        EditorClient.send("duplicateTic", "handle" to selected)
                    }
                    CanvaTextButton("Apagar", modifier = Modifier.weight(1f)) {
                        EditorClient.send("deleteTic", "handle" to selected)
                    }
                }
            }
        }
    }
}

/** um botão de texto compacto (≥40dp de alvo; o estilo discreto do canva). */
@Composable
private fun CanvaTextButton(
    label: String,
    modifier: Modifier = Modifier,
    onClick: () -> Unit,
) {
    Box(
        modifier
            .defaultMinSize(minWidth = 40.dp, minHeight = 40.dp)
            .background(IllusionTokens.panelAlt, RoundedCornerShape(IllusionDims.cornerSm))
            .border(IllusionDims.hairline, IllusionTokens.hairline,
                RoundedCornerShape(IllusionDims.cornerSm))
            .clickable(role = androidx.compose.ui.semantics.Role.Button) {
                runCatching(onClick)
            }
            .padding(horizontal = 10.dp, vertical = 6.dp),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            label,
            style = MaterialTheme.typography.labelMedium,
            color = IllusionTokens.textPrimary,
        )
    }
}

/** as props do Control da SELEÇÃO (o espetro publicado — o pincel lê daqui). */
private fun controlPropsOf(snap: EditorSnapshot, handle: Long): List<PropInfo>? {
    val comps = snap.inspector?.components ?: return null
    return comps.firstOrNull { c -> c.name == "Control" }?.props
}
