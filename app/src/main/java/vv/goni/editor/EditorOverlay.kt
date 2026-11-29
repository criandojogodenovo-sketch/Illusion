package vv.goni.editor

// ILLUSION 1.2.1 — O ESPAÇO DE TRABALHO DO EDITOR (v3 — o repair do C33).
//
// O DONO VIU A 1.2.0 FALHAR no Realme C33 (1600×720 px, landscape 800×360
// dp): o Inspector SOLTO NO CENTRO, a viewport 3D em FATIA de ~64px, as
// faixas pretas laterais e a Hierarquia escura. O AUDIT 1.2.1 (com
// ficheiro:linha no RELATORIO-1.2.1.md §1) achou a CADEIA de causas:
//
//   1. A JANELA: o Dialog nascia com o tema POR DEFEITO — FLUTUANTE
//      (apertada à largura-padrão dos diálogos) e com o decor a CONSUMIR
//      os insets; a raiz Compose aplicava-os UMA SEGUNDA vez → painéis
//      desancorados das bordas (a cura vive no OverlayHost 1.2.1 + no
//      styles.xml: tema NÃO-flutuante + decorFitsSystemWindows=false +
//      cutout shortEdges);
//   2. A DECISÃO DO LAYOUT MISTURAVA DUAS LARGURAS: os defaults liam
//      cfg.screenWidthDp (a configuração da ACTIVITY) mas a decisão
//      dock/gaveta media o maxWidth do DIÁLOGO — quando a janela era
//      apertada, os defaults diziam «largo» e o layout desenhava
//      «gavetas»: o drawer do inspector cobria tudo com o scrim e a
//      hierarquia ficava ESCURA (a «hierarquia vazia» do dono);
//   3. O INVARIANTE DA VIEWPORT NÃO EXISTIA: as pegas deixavam os painéis
//      comer o corpo (hier 180-340 + insp 210-380 num ecrã de 800dp
//      podia deixar ~216dp de buraco — a 1.1.0 outra vez).
//
// O MODELO DE MEDIDA 1.2.1 (o briefing do dono, em fórmulas):
//   · BARRA DE TOPO em cima, BARRA DE ESTADO fina em baixo;
//   · HIERARQUIA à esquerda: ~20% do corpo, piso 160dp;
//   · INSPECTOR à direita: ~24% do corpo, teto 280dp;
//   · VIEWPORT ao centro: TODO o espaço restante e NUNCA < 50% da
//     largura — as pegas clampeiam contra o invariante; se nem os pisos
//     couberem (corpo < 720dp), os painéis passam a GAVETAS sobre a
//     viewport (ancoradas às bordas, SEM scrim: o toque na viewport é da
//     engine, nenhum composable opaco cobre o buraco).
//
// A INSTRUMENTAÇÃO (o diagnóstico com evidência) viaja NO MESMO código:
// OverlayDiag publica — SEMPRE NA MUDANÇA — a janela, os insets, o rect
// enviado, o eco da engine e as larguras REAIS dos painéis
// (adb logcat -s ILLUSION/OVERLAY).

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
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
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Size
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInWindow
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

/** A aba do conjunto de baixo (NONE = recolhido). */
enum class BottomTab { NONE, ASSETS, CONSOLE, ANIMATION }

/** O MODELO DE MEDIDA 1.2.1 — os números do briefing, num sítio só. */
object EditorMeasure {
    /** a Hierarquia: ~20% do corpo, piso 160dp (o briefing do dono). */
    const val HIER_PCT = 0.20f
    const val HIER_MIN = 160f
    const val HIER_MAX = 300f

    /** o Inspector: ~24% do corpo, teto 280dp (o briefing do dono). */
    const val INSP_PCT = 0.24f
    const val INSP_MIN = 180f
    const val INSP_MAX = 280f

    /** a viewport: TODO o resto, NUNCA abaixo de 50% da largura. */
    const val VIEWPORT_MIN_PCT = 0.50f

    /** as duas pegas de arrasto (10dp cada). */
    const val HANDLES_DP = 20f

    /** a largura INICIAL da Hierarquia para um corpo de screenW dp. */
    fun hierDefault(screenW: Float): Float =
        (screenW * HIER_PCT).coerceIn(HIER_MIN, HIER_MAX)

    /** a largura INICIAL do Inspector para um corpo de screenW dp. */
    fun inspDefault(screenW: Float): Float =
        (screenW * INSP_PCT).coerceIn(INSP_MIN, INSP_MAX)

    /** o TESTE DO DOCK: com os defaults, a viewport ainda honra os 50%? */
    fun dockFits(screenW: Float): Boolean =
        screenW - hierDefault(screenW) - inspDefault(screenW) -
            HANDLES_DP >= VIEWPORT_MIN_PCT * screenW

    /** o TETO dinâmico da Hierarquia (preserva o invariante da viewport). */
    fun hierCeil(screenW: Float, inspW: Float): Float =
        (screenW - inspW - HANDLES_DP - VIEWPORT_MIN_PCT * screenW)
            .coerceAtLeast(HIER_MIN).coerceAtMost(HIER_MAX)

    /** o TETO dinâmico do Inspector (preserva o invariante da viewport). */
    fun inspCeil(screenW: Float, hierW: Float): Float =
        (screenW - hierW - HANDLES_DP - VIEWPORT_MIN_PCT * screenW)
            .coerceAtLeast(INSP_MIN).coerceAtMost(INSP_MAX)

    /** a largura da gaveta da Hierarquia (≤ metade do corpo). */
    fun drawerHier(screenW: Float): Float =
        (screenW * 0.50f).coerceAtMost(320f).coerceAtLeast(HIER_MIN)

    /** a largura da gaveta do Inspector (≤ metade do corpo). */
    fun drawerInsp(screenW: Float): Float =
        (screenW * 0.50f).coerceAtMost(300f).coerceAtLeast(INSP_MIN)
}

/**
 * O PUBLISHER do rect do viewport — o ÚLTIMO rect fica AQUI porque a
 * bridge pode acordar DEPOIS do primeiro layout (o boot da engine é
 * assíncrono): o 1.º comando morre no vazio e a engine seguiria no rect
 * LEGADO do editor C++. O eco do snapshot (viewportEcho.ok=false) dispara
 * o REPUBLISH — a engine nunca fica presa ao fallback por um comando
 * perdido no arranque.
 *
 * 1.2.1 — cada ENVIO é LOGADO (o par comando→eco da medida: o
 * «viewport-enviado» aqui, o «bridge: viewport Compose» NA ENGINE e o
 * «viewport USADO» pós-clamp no main.cpp — a cadeia inteira no logcat).
 */
internal object ViewportGeometry {
    @Volatile
    private var last: IntArray? = null

    fun publish(x: Int, y: Int, w: Int, h: Int) {
        if (w < 1 || h < 1) return
        val r = intArrayOf(x, y, w, h)
        last?.let { if (it contentEquals r) return }
        last = r
        OverlayDiag.viewportSent(x, y, w, h, again = false)
        EditorClient.send(
            "viewportRect",
            "x" to x.toFloat(), "y" to y.toFloat(),
            "w" to w.toFloat(), "h" to h.toFloat(),
        )
    }

    /** re-publica o ÚLTIMO rect (a bridge acordou tarde / reconectou). */
    fun republish() {
        last?.let { r ->
            OverlayDiag.viewportSent(r[0], r[1], r[2], r[3], again = true)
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
 * 1.2.1 — UMA SÓ LARGURA: os DEFAULTS nascem do CORPO REAL (o maxWidth
 * da BoxWithConstraints — a largura que o DIALOG deu), nunca da
 * configuração da activity (a 1.2.0 misturava as duas e os defaults
 * «largo» caíam num layout de gavetas apertado). Se nem os pisos
 * couberem, o inspector nasce FECHADO (a gaveta da hierarquia deixa de
 * nascer escondida).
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
         * o construtor saveable — os defaults vêm do CORPO REAL (dp) e da
         * decisão de dock que O MESMO corpo produz (uma só fonte de
         * verdade; a rotação não perde NADA).
         */
        @Composable
        fun remember(bodyWidthDp: Float): EditorLayoutState {
            val docked = EditorMeasure.dockFits(bodyWidthDp)
            return EditorLayoutState(
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(true) },
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(docked) },
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(BottomTab.NONE) },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(EditorMeasure.hierDefault(bodyWidthDp))
                },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(EditorMeasure.inspDefault(bodyWidthDp))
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
 * dela) e o esqueleto de painéis por cima — DOCK (largo) ou GAVETAS
 * (estreito), UMA decisão, UMA largura, UM sítio de insets.
 */
@Composable
fun EditorOverlayScreen(activity: android.app.Activity, modifier: Modifier = Modifier) {
    val snap by EditorClient.snapshot.collectAsState()
    val bridgeOk by EditorClient.bridgeOk.collectAsState()
    val density = LocalDensity.current
    val layoutDir = LocalLayoutDirection.current

    val insTop = WindowInsets.safeDrawing.getTop(density)
    val insBottom = WindowInsets.safeDrawing.getBottom(density)
    val insLeft = WindowInsets.safeDrawing.getLeft(density, layoutDir)
    val insRight = WindowInsets.safeDrawing.getRight(density, layoutDir)
    SideEffect { OverlayDiag.composeInsets("raiz", insTop, insBottom, insLeft, insRight) }
    BoxWithConstraints(
        modifier = modifier.drawBehind {
            // Pinta só as faixas reservadas; o centro revela a superfície nativa.
            val l = insLeft.toFloat().coerceIn(0f, size.width)
            val r = insRight.toFloat().coerceIn(0f, size.width - l)
            val t = insTop.toFloat().coerceIn(0f, size.height)
            val b = insBottom.toFloat().coerceIn(0f, size.height - t)
            val color = IllusionTokens.bg
            drawRect(color, size = Size(l, size.height))
            drawRect(color, Offset(size.width - r, 0f), Size(r, size.height))
            drawRect(color, Offset(l, 0f), Size(size.width - l - r, t))
            drawRect(color, Offset(l, size.height - b), Size(size.width - l - r, b))
        }.windowInsetsPadding(WindowInsets.safeDrawing),
    ) {
        // ---- O MODELO DE MEDIDA sobre o CORPO REAL ------------------------
        val maxW = maxWidth.value
        val maxH = maxHeight.value
        val layout = EditorLayoutState.remember(maxW)

        // os TETOS dinâmicos preservam o INVARIANTE (viewport ≥ 50%):
        // as pegas NUNCA deixam os painéis comer o corpo
        val hierW = layout.hierWidth.coerceIn(
            EditorMeasure.HIER_MIN,
            EditorMeasure.hierCeil(maxW, layout.inspWidth),
        )
        val inspW = layout.inspWidth.coerceIn(
            EditorMeasure.INSP_MIN,
            EditorMeasure.inspCeil(maxW, hierW),
        )
        val viewportW = maxW - hierW - inspW - EditorMeasure.HANDLES_DP
        // o DOCK só quando a viewport HONRA os 50% — senão GAVETAS (as
        // gavetas por cima da viewport: o espaço 3D é sagrado, o dono
        // nunca o perde de vista)
        val wide = viewportW >= EditorMeasure.VIEWPORT_MIN_PCT * maxW

        // A INSTRUMENTAÇÃO do layout (on-change): o corpo, a decisão e as
        // larguras REAIS — o modelo de medida em números no logcat
        SideEffect {
            OverlayDiag.layout(
                maxW, maxH, wide, hierW, inspW, viewportW,
                layout.hierarchyOpen, layout.inspectorOpen,
            )
        }

        // A DEFESA do comando perdido: a bridge acorda DEPOIS do primeiro
        // layout (o boot da engine é assíncrono) — o 1.º viewportRect
        // morre no vazio e a engine seguiria no rect LEGADO. O eco diz
        // ok=false → REPUBLICA o último rect (o par comando→eco da bridge)
        LaunchedEffect(snap.viewportEcho) {
            val e = snap.viewportEcho
            OverlayDiag.viewportEcho(e.ok, e.x, e.y, e.w, e.h)
            if (!e.ok) {
                kotlinx.coroutines.delay(150)
                ViewportGeometry.republish()
            }
        }

        val usefulPx = with(density) { maxHeight.roundToPx() }
        val budget = with(density) {
            editorHeightBudget(usefulPx, IllusionDims.topBarH.roundToPx(), IllusionDims.statusH.roundToPx(),
                120.dp.roundToPx(), layout.bottomHeight.dp.roundToPx(), layout.bottomTab != BottomTab.NONE)
        }
        SideEffect {
            OverlayDiag.heightBudget(usefulPx, usefulPx - budget.toolbar - budget.status - budget.docked,
                budget.docked + budget.drawer, budget.drawer > 0)
        }
        Box(Modifier.fillMaxSize()) {
            Column(Modifier.fillMaxSize()) {
                // ---- A TOOLBAR (a sua PRÓPRIA região, com o divisor) -----
                Box(Modifier.fillMaxWidth().height(with(density) { budget.toolbar.toDp() })) {
                    EditorTopBar(
                        snap = snap,
                        bridgeOk = bridgeOk,
                        layout = layout,
                        wide = wide,
                        onExitEditor = {
                            activity.finish()
                        },
                        onClassicUi = {
                            // o FALLBACK da UI clássica C++ (o briefing: «do
                            // not remove the classic editor fallback»): os painéis
                            // C++ voltam e o overlay DESLIGA-SE (a janela morre
                            // para os toques chegarem ao editor C++; voltar =
                            // reabrir a app — o onResume religa)
                            EditorClient.send("setOverlay", "on" to false)
                            OverlayHost.detach(activity)
                        },
                    )
                }

                // ---- O CORPO: dock OU gavetas, UMA decisão -----------------
                Box(Modifier.weight(1f).fillMaxWidth()) {
                    Row(Modifier.fillMaxSize()) {
                        if (wide && layout.hierarchyOpen) {
                            // 1. a HIERARQUIA À ESQUERDA — ANCORADA à borda
                            Box(
                                Modifier
                                    .width(hierW.dp)
                                    .fillMaxHeight()
                                    .background(IllusionTokens.panel),
                            ) {
                                HierarchyPanel(snap = snap, modifier = Modifier.fillMaxSize())
                            }
                            // a PEGA da largura (o teto preserva os 50%)
                            VDragHandle { delta ->
                                layout.hierWidth =
                                    (layout.hierWidth + delta).coerceIn(
                                        EditorMeasure.HIER_MIN,
                                        EditorMeasure.hierCeil(maxW, inspW),
                                    )
                            }
                        }

                        // 2. o VIEWPORT AO CENTRO — TODO o espaço restante
                        //    (weight 1f); o rect é PUBLICADO à engine e as
                        //    ferramentas flutuam na borda de CIMA do buraco
                        Box(Modifier.weight(1f).fillMaxHeight()) {
                            ViewportHole(activity, Modifier.fillMaxSize())
                            ViewportToolbar(snap = snap)
                        }

                        if (wide && layout.inspectorOpen) {
                            // 3. o INSPECTOR À DIREITA — ANCORADO à borda
                            VDragHandle { delta ->
                                layout.inspWidth =
                                    (layout.inspWidth - delta).coerceIn(
                                        EditorMeasure.INSP_MIN,
                                        EditorMeasure.inspCeil(maxW, hierW),
                                    )
                            }
                            Box(
                                Modifier
                                    .width(inspW.dp)
                                    .fillMaxHeight()
                                    .background(IllusionTokens.panel),
                            ) {
                                InspectorPanel(snap = snap, modifier = Modifier.fillMaxSize())
                            }
                        }
                    }

                    // ---- AS GAVETAS do estreito (1.2.1: SEM scrim — o
                    //      toque na viewport é da ENGINE, nenhum composable
                    //      opaco cobre o buraco; fecha-se pelo toggle da
                    //      toolbar, sempre visível no alto) -----------------
                    if (!wide && layout.hierarchyOpen) {
                        Box(
                            Modifier
                                .align(Alignment.CenterStart)
                                .fillMaxHeight()
                                .width(EditorMeasure.drawerHier(maxW).dp)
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
                    if (!wide && layout.inspectorOpen) {
                        Box(
                            Modifier
                                .align(Alignment.CenterEnd)
                                .fillMaxHeight()
                                .width(EditorMeasure.drawerInsp(maxW).dp)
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
                    if (budget.drawer > 0) {
                        BottomWorkspace(snap, layout, null, Modifier.align(Alignment.BottomCenter)
                            .height(with(density) { budget.drawer.toDp() })
                            // Participa no hit-test por cima do ViewportHole.
                            .pointerInput(Unit) { awaitPointerEventScope { while (true) awaitPointerEvent() } })
                    }
                }
                if (budget.docked > 0) {
                    BottomWorkspace(snap, layout, { delta ->
                        val visible = with(density) { budget.docked.toDp().value }
                        layout.bottomHeight = (visible - delta).coerceAtLeast(0f)
                    }, Modifier.height(with(density) { budget.docked.toDp() }))
                }

                // a BARRA DE ESTADO (a barra inferior fina do briefing)
                Box(Modifier.fillMaxWidth().height(with(density) { budget.status.toDp() })) {
                    StatusBar(snap = snap)
                }
            }
        }
    }
}

@Composable
private fun BottomWorkspace(
    snap: EditorSnapshot, layout: EditorLayoutState, onResize: ((Float) -> Unit)?,
    modifier: Modifier = Modifier,
) {
    Column(modifier.fillMaxWidth().background(IllusionTokens.panel)) {
        if (onResize != null) HDragHandle(onResize)
        BottomTabsHeader(layout)
        when (layout.bottomTab) {
            BottomTab.ASSETS -> AssetsPanel(snap, modifier = Modifier.weight(1f))
            BottomTab.CONSOLE -> ConsolePanel(snap, modifier = Modifier.weight(1f))
            BottomTab.ANIMATION -> AnimationPanel(snap, modifier = Modifier.weight(1f))
            BottomTab.NONE -> Unit
        }
    }
}

/**
 * O cabeçalho de abas do conjunto de baixo (o desenho da 1.2.0: a região
 * do baixo tem PRÓPRIO cabeçalho — Assets | Consola | Animação + o
 * fechar; a 1.1.0 só abria pelas toutras da toolbar, que no C33 ficavam
 * FORA do ecrã na barra scrollable).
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
// DELTA em dp ao dono do painel; os TETOS dinâmicos preservam o
// invariante da viewport — 1.2.1)
// ---------------------------------------------------------------------------
@Composable
private fun VDragHandle(onDrag: (Float) -> Unit) {
    Box(
        Modifier
            .width(10.dp)
            .fillMaxHeight()
            .background(IllusionTokens.bg)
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
    val drag by rememberUpdatedState(onDrag)
    Box(
        Modifier
            .fillMaxWidth()
            .height(10.dp)
            .background(IllusionTokens.bg)
            .pointerInput(Unit) {
                detectDragGestures { change, dragAmount ->
                    change.consume()
                    drag(dragAmount.y / density)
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
 * AInputQueue; o orbit, o pinch e o gizmo funcionam por baixo). Os ids de
 * ponteiro do Compose mapeiam a slots 0..7 (o teto do InputState).
 *
 * O MODELO DE MEDIDA AUTORITATIVO em DOIS atos:
 *   · o RECT do buraco é PUBLICADO à engine (`viewportRect`, px, coords
 *     da SUPERFÍCIE) a CADA mudança de layout — a engine recorta o pass
 *     3D/o aspect/o gizmo/o orbit/o pick por ELE;
 *   · os TOQUES viajam em coords da SUPERFÍCIE: a posição do buraco NA
 *     JANELA + a origem da janela NO ECRÃ (getLocationOnScreen) a CADA
 *     evento (1.2.1 LOGA a origem — a prova de que a soma bate certo).
 */
@Composable
private fun ViewportHole(activity: android.app.Activity, modifier: Modifier = Modifier) {
    val view = LocalView.current
    var originInSurface by remember { mutableStateOf<Offset?>(null) }

    Box(
        modifier = modifier
            .onGloballyPositioned { coords ->
                // a posição do buraco NA JANELA do diálogo + a origem do
                // diálogo NO ECRÃ = a posição NO ECRÃ (o espaço da engine)
                val posInWindow = coords.positionInWindow()
                val viewInWindow = IntArray(2)
                val viewOnScreen = IntArray(2)
                view.getLocationInWindow(viewInWindow)
                view.getLocationOnScreen(viewOnScreen)
                val originOnScreen = Offset(
                    posInWindow.x - viewInWindow[0] + viewOnScreen[0],
                    posInWindow.y - viewInWindow[1] + viewOnScreen[1],
                )
                // 1.2.1 — A ORIGEM LOGADA (a soma que produziu o rect)
                OverlayDiag.viewportOrigin(
                    posInWindow.x, posInWindow.y,
                    viewInWindow[0], viewInWindow[1],
                    viewOnScreen[0], viewOnScreen[1],
                    originOnScreen.x, originOnScreen.y,
                )
                val native = (activity as? vv.goni.VvActivity)?.nativeContentOriginOnScreen()
                    ?: return@onGloballyPositioned
                val surface = Offset(originOnScreen.x - native[0], originOnScreen.y - native[1])
                originInSurface = surface
                ViewportGeometry.publish(
                    surface.x.roundToInt(),
                    surface.y.roundToInt(),
                    coords.size.width,
                    coords.size.height,
                )
            }
            .pointerInput(Unit) {
                val slots = HashMap<PointerId, Int>()
                awaitEachGesture {
                    val first = awaitFirstDown(requireUnconsumed = false)
                    val origin = originInSurface ?: return@awaitEachGesture
                    val slot = slots.getOrPut(first.id) { slots.size % 8 }
                    val ox = origin.x
                    val oy = origin.y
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
