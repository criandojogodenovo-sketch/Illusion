package vv.goni.editor

// ILLUSION 1.2.1 (HOTFIX DO OVERLAY) — O ESPAÇO DE TRABALHO DO EDITOR (v3).
//
// A REGRESSÃO DO C33 (1600×720 px, 800×360 dp) e as quatro causas que o
// dono suspeitou, confirmadas no fonte:
//
//   1. A JANELA DO DIALOG NÃO ERA ECRÃ INTEIRO. O Dialog nativo nascia com
//      a largura padrão da plataforma (~320 dp) — o conteúdo Compose era
//      medido nessa janela, mas o `wide` era decidido pelo
//      LocalConfiguration.screenWidthDp (800 dp). Resultado: a Row
//      transbordava, o inspector (o último filho fixo) ficava solto no
//      centro, a hierarquia desaparecia e o viewport era uma fatia.
//      Cura no OverlayHost: tema NÃO-flutuante + MATCH_PARENT antes e
//      depois do show() + decorFitsSystemWindows(false).
//   2. AS LARGURAS PROPORCIONAIS ERAM CALCULADAS SOBRE A LARGURA ERRADA.
//      O EditorLayoutState nascia de `screenWidthDp` (o ecrã) e não do
//      `maxWidth` REAL do BoxWithConstraints (a janela). Cura: as medidas
//      nascem do `maxWidth` da janela e são clampeadas no uso.
//   3. OS INSETS ERAM APLICADOS DUAS VEZES. A raiz aplicava safeDrawing e
//      o Box dos drawers (FORA da Column) aplicava OUTRA vez — o drawer
//      nascia deslocado e o scrim cobria a toolbar. Cura: UMA aplicação
//      na raiz; os drawers vivem DENTRO do corpo (o mesmo frame).
//   4. O ROOT ERA OPACO. O BoxWithConstraints raiz pintava IllusionTokens.bg
//      (#0B0B0D) por cima do ecrã inteiro — o buraco do viewport nunca
//      mostrava a cena nativa. Cura: a raiz é TRANSPARENTE; só os painéis
//      (toolbar/hierarquia/inspector/baixo/status) pintam a sua superfície.
//
// O LAYOUT ALVO (landscape 800×360 dp):
//   · toolbar no topo (46 dp) + status bar fina em baixo (22 dp);
//   · hierarquia À ESQUERDA (20%, mínimo 160 dp);
//   · inspector À DIREITA (24%, máximo 280 dp);
//   · viewport 3D ao CENTRO com TODO o espaço restante — NUNCA menos de
//     50% da largura (as pegas clampeiam hier+insp a 50% da janela);
//   · as pegas são OVERLAY dentro do painel (não comem largura do viewport);
//   · ecrã estreito (<620 dp ou viewport <50%): os painéis passam a GAVETAS
//     sobre a viewport, uma de cada vez, dentro do corpo (nunca sobre a
//     toolbar);
//   · NENHUM composable opaco por cima do buraco: a toolbar do viewport é
//     uma irmÃ ACIMA do buraco (não flutua sobre ele) e a raiz não pinta.
//
// O DIAGNÓSTICO: o DiagnosticStrip (16 dp, em cima da status bar) mostra
// em tempo real a janela em px, os insets em dp, as larguras reais da
// hierarquia/viewport/inspector, o rect publicado e o eco da engine. Os
// mesmos valores vão para o logcat (tag GONI_UI).

import android.util.Log
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.asPaddingValues
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.material3.VerticalDivider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInWindow
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt

private const val UI_TAG = "GONI_UI"

/** A aba do conjunto de baixo (NONE = recolhido). */
enum class BottomTab { NONE, ASSETS, CONSOLE, ANIMATION }

/**
 * O PUBLISHER do rect do viewport — o ÚLTIMO rect fica AQUI porque a
 * bridge pode acordar DEPOIS do primeiro layout (o boot da engine é
 * assíncrono): o 1.º comando morre no vazio e a engine seguiria no rect
 * LEGADO do editor C++. O eco do snapshot (viewportEcho.ok=false) dispara
 * o REPUBLISH — a engine nunca fica presa ao fallback por um comando
 * perdido no arranque.
 *
 * 1.2.1 — o rect é também UM ESTADO: o DiagnosticStrip lê-o para mostrar
 * no ecrã o valor exato que foi enviado à engine (a prova do screenshot).
 */
internal object ViewportGeometry {
    @Volatile
    private var last: IntArray? = null

    /** o último rect publicado (px, coords do ecrã/superfície). */
    var lastRect by mutableStateOf<IntArray?>(null)
        private set

    /** o último eco da engine (ok + o rect que ela ACEITOU). */
    var echo by mutableStateOf<ViewportEcho?>(null)

    fun publish(x: Int, y: Int, w: Int, h: Int) {
        if (w < 1 || h < 1) return
        val r = intArrayOf(x, y, w, h)
        val prev = last
        if (prev != null && prev contentEquals r) return
        last = r
        lastRect = r
        Log.i(UI_TAG, "viewport: ENVIADO $x,$y ${w}x${h}px")
        EditorClient.send(
            "viewportRect",
            "x" to x.toFloat(), "y" to y.toFloat(),
            "w" to w.toFloat(), "h" to h.toFloat(),
        )
    }

    /** re-publica o ÚLTIMO rect (a bridge acordou tarde / reconectou). */
    fun republish() {
        last?.let { r ->
            Log.i(UI_TAG, "viewport: REPUBLISH ${r[0]},${r[1]} ${r[2]}x${r[3]}px")
            EditorClient.send(
                "viewportRect",
                "x" to r[0].toFloat(), "y" to r[1].toFloat(),
                "w" to r[2].toFloat(), "h" to r[3].toFloat(),
            )
        }
    }
}

/**
 * O estado de layout — as escolhas do dono (painéis abertos + as medidas
 * das pegas) SOBREVIVEM à rotação (os rememberSaveable do chamador).
 *
 * 1.2.1 — as MEDIDAS NASCEM DA JANELA REAL (o `widthDp` do
 * BoxWithConstraints), NUNCA do LocalConfiguration: a janela do overlay é
 * a fonte da verdade. No C33 800 dp: hierarquia 160 dp (20%), inspector
 * 192 dp (24%) e viewport 448 dp (56% — acima do piso de 50%).
 */
class EditorLayoutState(
    hierarchyOpen: androidx.compose.runtime.MutableState<Boolean>,
    inspectorOpen: androidx.compose.runtime.MutableState<Boolean>,
    bottomTab: androidx.compose.runtime.MutableState<BottomTab>,
    hierWidth: androidx.compose.runtime.MutableFloatState,
    inspWidth: androidx.compose.runtime.MutableFloatState,
    bottomHeight: androidx.compose.runtime.MutableFloatState,
) {
    var hierarchyOpen by hierarchyOpen
    var inspectorOpen by inspectorOpen
    var bottomTab by bottomTab
    // as medidas ajustáveis pelas pegas (dp)
    var hierWidth by hierWidth
    var inspWidth by inspWidth
    var bottomHeight by bottomHeight

    companion object {
        /**
         * O construtor saveable. As medidas nascem da JANELA REAL (dp), não
         * do ecrã: é a cura da largura errada do C33. O inspector abre por
         * defeito só quando há espaço para os DOIS painéis + o viewport de
         * 50% (o estreito fica com a hierarquia e o inspector em gavetas).
         */
        @Composable
        fun remember(widthDp: Float, heightDp: Float): EditorLayoutState {
            val w = widthDp.coerceAtLeast(320f)
            val docked = widthDp >= 620f
            val hierDefault = (w * 0.20f).coerceIn(160f, (w * 0.38f).coerceAtLeast(160f))
            val inspDefault = (w * 0.24f).coerceIn(140f, 280f)
            return EditorLayoutState(
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(docked) },
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(docked) },
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(BottomTab.NONE) },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(hierDefault)
                },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(inspDefault)
                },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(150f)
                },
            )
        }
    }
}

/**
 * A RAIZ do editor: o viewport NATIVO da engine por trás (o surface é
 * dela) e o esqueleto de painéis por cima — SEM FUNDO NA RAIZ. Só os
 * painéis pintam; o buraco do viewport é transparente e a cena nativa
 * aparece por ele.
 */
@Composable
fun EditorOverlayScreen(modifier: Modifier = Modifier) {
    val snap by EditorClient.snapshot.collectAsState()
    val bridgeOk by EditorClient.bridgeOk.collectAsState()
    val view = LocalView.current
    val density = LocalDensity.current
    val layoutDir = LocalLayoutDirection.current

    BoxWithConstraints(modifier = modifier) {
        val maxW = maxWidth
        val maxH = maxHeight
        // a JANELA inclui os insets; o CONTEÚDO (onde os painéis vivem) é a
        // janela menos o safeDrawing. As proporções e o piso de 50% do
        // viewport são calculados sobre o CONTEÚTO — nunca sobre a janela
        // com as faixas do notch/system bars (a largura errada do C33).
        val safe = WindowInsets.safeDrawing
        val safePad = safe.asPaddingValues()
        val safeLeft = safePad.calculateLeftPadding(layoutDir)
        val safeRight = safePad.calculateRightPadding(layoutDir)
        val safeTop = safePad.calculateTopPadding()
        val safeBottom = safePad.calculateBottomPadding()
        val contentW = maxW - safeLeft - safeRight
        val contentH = maxH - safeTop - safeBottom
        val layout = EditorLayoutState.remember(contentW.value, contentH.value)

        // ---- AS LARGURAS REAIS (o CONTEÚTO é a fonte) ----------------------
        // as pegas clampeiam hier+insp a 50% do conteúdo: o viewport NUNCA
        // desce abaixo de 50% da largura (a regra do dono).
        val maxHierW = (contentW.value * 0.38f).coerceAtLeast(160f)
        val rawInsp = layout.inspWidth.coerceIn(140f, 280f)
        val maxHierByVp = (contentW.value * 0.50f - rawInsp).coerceAtLeast(160f)
        val hierW = layout.hierWidth
            .coerceIn(160f, minOf(maxHierW, maxHierByVp))
            .dp
        val rawHier = hierW.value
        val maxInspByVp = (contentW.value * 0.50f - rawHier).coerceAtLeast(140f)
        val inspW = layout.inspWidth
            .coerceIn(140f, minOf(280f, maxInspByVp))
            .dp
        val vpW = contentW - hierW - inspW
        val docked = contentW >= 620.dp && vpW >= contentW * 0.5f

        // o ESTREITO: UMA gaveta de cada vez (a 1.2.0 abria as duas e o
        // inspector tapava a hierarquia — o «inspector solto» do C33)
        LaunchedEffect(docked, layout.hierarchyOpen, layout.inspectorOpen) {
            if (!docked && layout.hierarchyOpen && layout.inspectorOpen) {
                layout.hierarchyOpen = false
            }
        }

        // o eco da engine → o estado do diagnóstico + o log
        LaunchedEffect(snap.viewportEcho) {
            val e = snap.viewportEcho
            if (e != ViewportGeometry.echo) {
                ViewportGeometry.echo = e
                Log.i(
                    UI_TAG,
                    "viewport: ECO ok=${e.ok} ${e.x},${e.y} ${e.w}x${e.h}",
                )
            }
        }

        // A DEFESA do comando perdido: a bridge acorda DEPOIS do primeiro
        // layout (o boot da engine é assíncrono) — o 1.º viewportRect morre
        // no vazio e a engine seguiria no rect LEGADO. O eco diz ok=false →
        // REPUBLICA o último rect (o par comando→eco da bridge)
        LaunchedEffect(snap.viewportEcho.ok) {
            if (!snap.viewportEcho.ok) {
                kotlinx.coroutines.delay(150)
                ViewportGeometry.republish()
            }
        }

        // ---- O FRAME DO ESPAÇO DE TRABALHO ---------------------------------
        // OS INSETS UMA VEZ SÓ (safeDrawing na raiz): nenhum painel volta a
        // aplicar insets por dentro. A raiz é TRANSPARENTE — a área dos
        // insets deixa ver a cena nativa; os painéis é que pintam.
        var rootPx by remember { mutableStateOf(IntSize.Zero) }
        Column(
            Modifier
                .fillMaxSize()
                .windowInsetsPadding(WindowInsets.safeDrawing)
                .onGloballyPositioned { coords ->
                    val w = coords.size.width.roundToInt()
                    val h = coords.size.height.roundToInt()
                    val changed = rootPx.width != w || rootPx.height != h
                    rootPx = IntSize(w, h)
                    if (changed) {
                        Log.i(
                            UI_TAG,
                            "layout: root=${w}x${h}px " +
                                "(${(w / density.density).roundToInt()}x" +
                                "${(h / density.density).roundToInt()}dp) " +
                                "max=${maxW.value.roundToInt()}x${maxH.value.roundToInt()}dp " +
                                "content=${contentW.value.roundToInt()}x" +
                                "${contentH.value.roundToInt()}dp " +
                                "hier=${hierW.value.roundToInt()}dp " +
                                "vp=${vpW.value.roundToInt()}dp " +
                                "insp=${inspW.value.roundToInt()}dp " +
                                "docked=$docked",
                        )
                    }
                },
        ) {
            // ---- A TOOLBAR (a sua PRÓPRIA região, com o divisor) ---------
            EditorTopBar(
                snap = snap,
                bridgeOk = bridgeOk,
                layout = layout,
                wide = docked,
                onExitEditor = {
                    (view.context as? android.app.Activity)?.finish()
                },
                onClassicUi = {
                    // o FALLBACK da UI clássica C++ (o briefing: «do
                    // not remove the classic editor fallback»): os painéis
                    // C++ voltam e o overlay DESLIGA-SE
                    EditorClient.send("setOverlay", "on" to false)
                    (view.context as? android.app.Activity)?.let { act ->
                        OverlayHost.detach(act)
                    }
                },
            )

            // ---- O CORPO: o espaço de trabalho ----------------------------
            Box(Modifier.weight(1f).fillMaxWidth()) {
                if (docked) {
                    Row(Modifier.fillMaxSize()) {
                        // 1. a HIERARQUIA À ESQUERDA (20%, mín. 160 dp)
                        if (layout.hierarchyOpen) {
                            PanelPane(
                                width = hierW,
                                handleAtStart = false,
                                onDrag = { delta ->
                                    val maxByVp =
                                        (contentW.value * 0.50f - inspW.value)
                                            .coerceAtLeast(160f)
                                    layout.hierWidth =
                                        (layout.hierWidth + delta)
                                            .coerceIn(160f, minOf(maxHierW, maxByVp))
                                },
                            ) {
                                HierarchyPanel(
                                    snap = snap,
                                    modifier = Modifier
                                        .fillMaxSize()
                                        .padding(end = 10.dp),
                                )
                            }
                        }

                        // 2. o VIEWPORT AO CENTRO — o espaço PRIMÁRIO. A
                        //    toolbar é uma IRMÃ acima do buraco (nunca o
                        //    cobre); o buraco é o resto e publica o rect.
                        Box(Modifier.weight(1f).fillMaxHeight()) {
                            ViewportColumn(snap = snap, modifier = Modifier.fillMaxSize())
                        }

                        // 3. o INSPECTOR À DIREITA (24%, máx. 280 dp)
                        if (layout.inspectorOpen) {
                            PanelPane(
                                width = inspW,
                                handleAtStart = true,
                                onDrag = { delta ->
                                    val maxByVp =
                                        (contentW.value * 0.50f - hierW.value)
                                            .coerceAtLeast(140f)
                                    layout.inspWidth =
                                        (layout.inspWidth - delta)
                                            .coerceIn(140f, minOf(280f, maxByVp))
                                },
                            ) {
                                InspectorPanel(
                                    snap = snap,
                                    modifier = Modifier
                                        .fillMaxSize()
                                        .padding(start = 10.dp),
                                )
                            }
                        }
                    }
                } else {
                    // o ESTREITO: o viewport ocupa o corpo; os painéis vivem
                    // em GAVETAS sobre ele, uma de cada vez
                    ViewportColumn(snap = snap, modifier = Modifier.fillMaxSize())
                    if (layout.hierarchyOpen || layout.inspectorOpen) {
                        Box(
                            Modifier
                                .fillMaxSize()
                                .background(IllusionTokens.scrim)
                                .clickable(
                                    interactionSource = remember {
                                        androidx.compose.foundation.interaction.MutableInteractionSource()
                                    },
                                    indication = null,
                                ) {
                                    layout.hierarchyOpen = false
                                    layout.inspectorOpen = false
                                },
                        )
                    }
                    val drawerW = (maxW.value * 0.86f).coerceAtMost(340f).dp
                    if (layout.hierarchyOpen && !layout.inspectorOpen) {
                        Box(
                            Modifier
                                .fillMaxHeight()
                                .width(drawerW)
                                .background(IllusionTokens.panel),
                        ) {
                            HierarchyPanel(snap = snap, modifier = Modifier.fillMaxSize())
                            VerticalDivider(
                                Modifier
                                    .align(Alignment.CenterEnd)
                                    .fillMaxHeight(),
                            )
                        }
                    }
                    if (layout.inspectorOpen) {
                        Box(
                            Modifier
                                .fillMaxHeight()
                                .width(drawerW)
                                .align(Alignment.CenterEnd)
                                .background(IllusionTokens.panel),
                        ) {
                            InspectorPanel(snap = snap, modifier = Modifier.fillMaxSize())
                            VerticalDivider(
                                Modifier
                                    .align(Alignment.CenterStart)
                                    .fillMaxHeight(),
                            )
                        }
                    }
                }
            }

            // ---- o CONJUNTO DE BAIXO (região PRÓPRIA) --------------------
            // o teto é 35% da ALTURA REAL (nunca 150 dp fixos: no C33 de
            // 360 dp o painel de baixo comia o viewport). O viewport fica
            // sempre visível (o corpo é weight(1f)).
            if (layout.bottomTab != BottomTab.NONE) {
                val maxBottomH = (contentH.value * 0.35f).coerceIn(80f, 150f)
                val bottomH = layout.bottomHeight.coerceIn(80f, maxBottomH).dp
                Column(
                    Modifier
                        .fillMaxWidth()
                        .height(bottomH)
                        .background(IllusionTokens.panel),
                ) {
                    HDragHandle { delta ->
                        layout.bottomHeight =
                            (layout.bottomHeight - delta).coerceIn(80f, maxBottomH)
                    }
                    BottomTabsHeader(layout)
                    when (layout.bottomTab) {
                        BottomTab.ASSETS -> AssetsPanel(
                            snap = snap,
                            modifier = Modifier.weight(1f),
                        )
                        BottomTab.CONSOLE -> ConsolePanel(
                            snap = snap,
                            modifier = Modifier.weight(1f),
                        )
                        BottomTab.ANIMATION -> AnimationPanel(
                            snap = snap,
                            modifier = Modifier.weight(1f),
                        )
                        BottomTab.NONE -> {}
                    }
                }
            }

            // ---- O DIAGNÓSTICO VISÍVEL (a prova no screenshot) -------------
            DiagnosticStrip(
                winPx = rootPx,
                safePad = safePad,
                hierW = hierW,
                vpW = vpW,
                inspW = inspW,
                docked = docked,
                layoutDir = layoutDir,
            )

            // a BARRA DE ESTADO
            StatusBar(snap = snap)
        }
    }
}

/**
 * O PAINEL DOCKADO: a superfície + a PEGA em OVERLAY na borda interior.
 * A pega NÃO consome largura do viewport (é desenhada por cima do painel)
 * — a largura do viewport é exatamente `janela - hier - insp`.
 */
@Composable
private fun PanelPane(
    width: Dp,
    handleAtStart: Boolean,
    onDrag: (Float) -> Unit,
    content: @Composable () -> Unit,
) {
    Box(
        Modifier
            .width(width)
            .fillMaxHeight()
            .background(IllusionTokens.panel),
    ) {
        content()
        VDragHandle(
            modifier = Modifier.align(
                if (handleAtStart) Alignment.CenterStart else Alignment.CenterEnd,
            ),
            onDrag = onDrag,
        )
    }
}

/** a toolbar do viewport + O BURACO (irmãos — o buraco nunca é coberto). */
@Composable
private fun ViewportColumn(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    Column(modifier) {
        // a faixa da toolbar do viewport é OPACA mas é uma IRMÃ do buraco
        // (nunca o cobre) — o buraco começa por baixo dela
        Box(
            Modifier
                .fillMaxWidth()
                .background(IllusionTokens.panelAlt),
        ) {
            ViewportToolbar(snap = snap)
        }
        ViewportHole(
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth(),
        )
    }
}

/**
 * O DIAGNÓSTICO VISÍVEL — a linha fina em cima da status bar com os
 * valores REAIS da medição. É a prova que o dono consegue ler no
 * screenshot do device (além do logcat).
 */
@Composable
private fun DiagnosticStrip(
    winPx: IntSize,
    safePad: PaddingValues,
    hierW: Dp,
    vpW: Dp,
    inspW: Dp,
    docked: Boolean,
    layoutDir: LayoutDirection,
) {
    val rect = ViewportGeometry.lastRect
    val echo = ViewportGeometry.echo
    val text = buildString {
        append("DIAG ")
        append("win ${winPx.width}x${winPx.height}px")
        append(
            " · in L${safePad.calculateLeftPadding(layoutDir).value.roundToInt()} " +
                "T${safePad.calculateTopPadding().value.roundToInt()} " +
                "R${safePad.calculateRightPadding(layoutDir).value.roundToInt()} " +
                "B${safePad.calculateBottomPadding().value.roundToInt()}dp",
        )
        append(" · H${hierW.value.roundToInt()} V${vpW.value.roundToInt()} I${inspW.value.roundToInt()}dp")
        append(" · ${if (docked) "DOCK" else "DRAWER"}")
        rect?.let { append(" · rect ${it[0]},${it[1]} ${it[2]}x${it[3]}") }
        echo?.let {
            append(" · eco ${if (it.ok) "ok" else "OFF"} ${it.w.toInt()}x${it.h.toInt()}")
        }
    }
    Row(
        Modifier
            .fillMaxWidth()
            .height(16.dp)
            .background(IllusionTokens.bg.copy(alpha = 0.96f))
            .padding(horizontal = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        androidx.compose.material3.Text(
            text = text,
            style = androidx.compose.material3.MaterialTheme.typography.labelSmall
                .copy(fontSize = 8.sp, fontFamily = FontFamily.Monospace),
            color = IllusionTokens.textSecondary,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

/**
 * O cabeçalho de abas do conjunto de baixo (o desenho da 1.2.0: a região
 * do baixo tem PRÓPRIO cabeçalho — Assets | Consola | Animação + o
 * fechar).
 */
@Composable
private fun BottomTabsHeader(layout: EditorLayoutState) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(IllusionDims.rowH)
            .background(IllusionTokens.panelAlt)
            .padding(horizontal = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        TabLabel("Assets", layout.bottomTab == BottomTab.ASSETS) {
            layout.bottomTab = BottomTab.ASSETS
        }
        TabLabel("Consola", layout.bottomTab == BottomTab.CONSOLE) {
            layout.bottomTab = BottomTab.CONSOLE
        }
        TabLabel("Animação", layout.bottomTab == BottomTab.ANIMATION) {
            layout.bottomTab = BottomTab.ANIMATION
        }
        Spacer(Modifier.weight(1f))
        androidx.compose.material3.Icon(
            IllusionIcons.classicUi,
            contentDescription = "fechar o painel de baixo",
            tint = IllusionTokens.textSecondary,
            modifier = Modifier
                .size(32.dp)
                .clickable { layout.bottomTab = BottomTab.NONE }
                .padding(6.dp),
        )
    }
}

@Composable
private fun TabLabel(text: String, active: Boolean, onClick: () -> Unit) {
    androidx.compose.material3.Text(
        text,
        style = androidx.compose.material3.MaterialTheme.typography.labelMedium,
        color = if (active) IllusionTokens.sapphire else IllusionTokens.textSecondary,
        modifier = Modifier
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 8.dp),
    )
}

// ---------------------------------------------------------------------------
// AS PEGAS de redimensionamento (a faixa de 10dp; o arrasto devolve o
// DELTA em dp ao dono do painel; os TETOS são proporcionais ao ecrã)
// ---------------------------------------------------------------------------
@Composable
private fun VDragHandle(
    modifier: Modifier = Modifier,
    onDrag: (Float) -> Unit,
) {
    Box(
        modifier
            .width(10.dp)
            .fillMaxHeight()
            .background(IllusionTokens.panel)
            .pointerInput(Unit) {
                detectDragGestures { change, dragAmount ->
                    change.consume()
                    onDrag(dragAmount.x / density)
                }
            },
    ) {
        Box(
            Modifier
                .width(2.dp)
                .height(44.dp)
                .align(Alignment.Center)
                .background(IllusionTokens.border),
        )
    }
}

@Composable
private fun HDragHandle(onDrag: (Float) -> Unit) {
    Box(
        Modifier
            .fillMaxWidth()
            .height(10.dp)
            .background(IllusionTokens.bg)
            .pointerInput(Unit) {
                detectDragGestures { change, dragAmount ->
                    change.consume()
                    onDrag(dragAmount.y / density)
                }
            },
    ) {
        Box(
            Modifier
                .width(44.dp)
                .height(2.dp)
                .align(Alignment.Center)
                .background(IllusionTokens.border),
        )
    }
}

/**
 * O BURACO do viewport: transparente, encaminha CADA evento de CADA
 * ponteiro à engine pela bridge (o InputState puro — o mesmo caminho do
 * AInputQueue; o orbit, o pinch e o gizmo funcionam por baixo).
 *
 * O RECT é publicado em px da SUPERFÍCIE (o ecrã — a engine nasce em 0,0):
 * `positionInWindow` (a posição na janela do diálogo) - a posição do
 * ComposeView nessa janela + a origem do ComposeView NO ECRÃ. O log
 * imprime os três termos para o relatório do dono.
 */
@Composable
fun ViewportHole(modifier: Modifier = Modifier) {
    val view = LocalView.current
    val density = LocalDensity.current
    var originOnScreen by remember { mutableStateOf(Offset.Zero) }

    Box(
        modifier = modifier
            .onGloballyPositioned { coords ->
                val posInWindow = coords.positionInWindow()
                val viewInWindow = IntArray(2)
                val viewOnScreen = IntArray(2)
                view.getLocationInWindow(viewInWindow)
                view.getLocationOnScreen(viewOnScreen)
                originOnScreen = Offset(
                    posInWindow.x - viewInWindow[0] + viewOnScreen[0],
                    posInWindow.y - viewInWindow[1] + viewOnScreen[1],
                )
                val w = coords.size.width.roundToInt()
                val h = coords.size.height.roundToInt()
                val x = originOnScreen.x.roundToInt()
                val y = originOnScreen.y.roundToInt()
                val prev = ViewportGeometry.lastRect
                val changed = prev == null ||
                    prev[0] != x || prev[1] != y ||
                    prev[2] != w || prev[3] != h
                if (changed) {
                    Log.i(
                        UI_TAG,
                        "viewport: buraco ${w}x${h}px " +
                            "posInWindow=(${posInWindow.x.roundToInt()}," +
                            "${posInWindow.y.roundToInt()}) " +
                            "viewInWindow=(${viewInWindow[0]},${viewInWindow[1]}) " +
                            "viewOnScreen=(${viewOnScreen[0]},${viewOnScreen[1]}) " +
                            "→ screen=($x,$y) " +
                            "raiz=${view.rootView.width}x${view.rootView.height}",
                    )
                }
                ViewportGeometry.publish(x, y, w, h)
            }
            .pointerInput(Unit) {
                val slots = HashMap<PointerId, Int>()
                awaitEachGesture {
                    val first = awaitFirstDown(requireUnconsumed = false)
                    val slot = slots.getOrPut(first.id) { slots.size % 8 }
                    val ox = originOnScreen.x
                    val oy = originOnScreen.y
                    EditorClient.send(
                        "touchDown",
                        "x" to first.position.x + ox,
                        "y" to first.position.y + oy,
                        "pointerId" to slot,
                    )
                    while (true) {
                        val event = awaitPointerEvent()
                        var anyPressed = false
                        for (change in event.changes) {
                            val s = slots[change.id] ?: continue
                            if (change.pressed) {
                                anyPressed = true
                                EditorClient.send(
                                    "touchMove",
                                    "x" to change.position.x + ox,
                                    "y" to change.position.y + oy,
                                    "pointerId" to s,
                                )
                            } else if (slots.containsKey(change.id)) {
                                EditorClient.send(
                                    "touchUp",
                                    "x" to change.position.x + ox,
                                    "y" to change.position.y + oy,
                                    "pointerId" to s,
                                )
                                slots.remove(change.id)
                            }
                        }
                        if (!anyPressed) break
                    }
                }
            },
    )
}
