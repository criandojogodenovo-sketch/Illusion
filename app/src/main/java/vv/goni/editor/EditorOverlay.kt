package vv.goni.editor

// ILLUSION 1.2.0 (STAGE 1.2) — O ESPAÇO DE TRABALHO DO EDITOR (v2).
//
// O REPAIR DA REGRESSÃO DE LANDSCAPE (o dono viu a 1.1.0 com os painéis a
// tapar o viewport no C33 800×360dp). O AUDIT achou 4 causas raiz e a
// cura é UMA arquitetura de medida:
//
//   1. O MODELO DE MEDIDA AUTORITÁTIVO: a UI Compose é quem SABE onde
//      está o buraco do viewport — ela PUBLICA o rect (px, coords da
//      SUPERFÍCIE da engine) pela bridge (`viewportRect`) e a engine
//      recorta o pass 3D/o aspect/o gizmo/o orbit/o pick por ELE. A
//      1.1.0 desenhava o 3D no rect LEGADO do editor C++ (a barra de
//      40dp + a tab de 32dp que não existem na UI nova) — a cena ficava
//      RECORTADA atrás dos painéis, com o aspect do ecrã inteiro.
//   2. OS INSETS UMA VEZ SÓ: o frame do espaço de trabalho aplica o
//      safeDrawing UMA vez na raiz (a 1.1.0 aplicava statusBars na
//      toolbar e NADA no fundo — o painel de baixo nascia por baixo da
//      navigation bar). Nenhum painel aplica insets por dentro.
//   3. AS LARGURAS PROPORCIONAIS: hierarquia/inspector/baixo nascem
//      PERCENTAGEM do ecrã com pisos/tetos (a 1.1.0 usava 264+300dp
//      FIXOS — 73% de um ecrã de 800dp deixava um buraco de 216dp; o
//      baixo de 430dp no ecrã de 360dp EMPURRAVA a status bar para fora).
//   4. OS TOQUES EM COORDENADAS DA SUPERFÍCIE: o overlay vive numa
//      JANELA PRÓPRIA (diálogo) que NÃO nasce em (0,0) do ecrã — o
//      mapeamento soma a origem DO DIÁLOGO NO ECRÃ (getLocationOnScreen)
//      a CADA evento (a 1.1.0 mandava coords da janela do diálogo: o
//      gizmo e o pick ficavam DESLOCADOS pela origem).
//
//   ECRÃS LARGOS (≥700dp — o landscape): os painéis DOCKADOS E
//   SIMULTÂNEOS — hierarquia À ESQUERDA + o VIEWPORT AO CENTRO (o
//   espaço PRIMÁRIO) + o INSPECTOR À DIREITA + o conjunto DE BAIXO em
//   abas com cabeçalho PRÓPRIO. Cada painel colapsa pelo toggle da
//   toolbar; as pegas de arrasto ajustam as medidas (proporcionais).
//
//   ECRÃS ESTREITOS: o viewport no corpo; os painéis em DRAWERS (um
//   lado de cada vez — o espaço do viewport é sagrado) + o baixo.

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
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInWindow
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

/** A aba do conjunto de baixo (NONE = recolhido). */
enum class BottomTab { NONE, ASSETS, CONSOLE, ANIMATION }

/**
 * O PUBLISHER do rect do viewport — o ÚLTIMO rect fica AQUI porque a
 * bridge pode acordar DEPOIS do primeiro layout (o boot da engine é
 * assíncrono): o 1.º comando morre no vazio e a engine seguiria no rect
 * LEGADO do editor C++. O eco do snapshot (viewportEcho.ok=false) dispara
 * o REPUBLISH — a engine nunca fica presa ao fallback por um comando
 * perdido no arranque.
 */
internal object ViewportGeometry {
    @Volatile
    private var last: IntArray? = null

    fun publish(x: Int, y: Int, w: Int, h: Int) {
        if (w < 1 || h < 1) return
        val r = intArrayOf(x, y, w, h)
        last?.let { if (it contentEquals r) return }
        last = r
        EditorClient.send(
            "viewportRect",
            "x" to x.toFloat(), "y" to y.toFloat(),
            "w" to w.toFloat(), "h" to h.toFloat(),
        )
    }

    /** re-publica o ÚLTIMO rect (a bridge acordou tarde / reconectou). */
    fun republish() {
        last?.let { r ->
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
 * 1.2.0 — as MEDIDAS NÃO SÃO FIXAS: nascem PROPORCIONAIS ao ecrã (a
 * 1.1.0 abria com 264+300dp que comiam 73% de um telefone de 800dp) e os
 * tetos das pegas são igualmente proporcionais (o baixo nunca empurra a
 * status bar para fora do ecrã).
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
        /** o construtor saveable (a rotação não perde NADA). */
        @Composable
        fun remember(): EditorLayoutState {
            val cfg = androidx.compose.ui.platform.LocalConfiguration.current
            val sw = cfg.screenWidthDp.toFloat().coerceAtLeast(320f)
            // a decisão do layout (ver EditorOverlayScreen): no ESTREITO o
            // inspector nasce FECHADO (a 1.1.0 abria os DOIS e o drawer da
            // hierarquia ficava ESCONDIDO pelo que só UM lado se desenha)
            val wideDefault = cfg.screenWidthDp >= 700
            return EditorLayoutState(
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(true) },
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(wideDefault) },
                androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(BottomTab.NONE) },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf((sw * 0.21f).coerceIn(180f, 340f))
                },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf((sw * 0.26f).coerceIn(210f, 380f))
                },
                androidx.compose.runtime.saveable.rememberSaveable {
                    mutableFloatStateOf(150f)
                },
            )
        }
    }
}

/**
 * A RAIZ do editor reconstruído: o viewport NATIVO da engine por trás (o
 * surface é dela) e o esqueleto de painéis por cima — largo (dockado) ou
 * estreito (drawers), pela BoxWithConstraints.
 */
@Composable
fun EditorOverlayScreen(modifier: Modifier = Modifier) {
    val snap by EditorClient.snapshot.collectAsState()
    val bridgeOk by EditorClient.bridgeOk.collectAsState()

    // o layout (as larguras/aberturas/abas SOBREVIVEM à rotação)
    val layout = EditorLayoutState.remember()
    val view = LocalView.current

    BoxWithConstraints(modifier = modifier.background(IllusionTokens.bg)) {
        val wide = maxWidth >= 700.dp
        // os TETOS proporcionais do ecrã REAL (as pegas clampeiam contra
        // ISTO — um ecrã pequeno nunca perde a status bar por Overflow)
        val maxHierW = (maxWidth.value * 0.38f).coerceAtLeast(160f)
        val maxInspW = (maxWidth.value * 0.42f).coerceAtLeast(180f)
        val bodyH = maxHeight.value
        val maxBottomH = (bodyH * 0.55f).coerceAtLeast(120f)

        // A DEFESA do comando perdido: a bridge acorda DEPOIS do primeiro
        // layout (o boot da engine é assíncrono) — o 1.º viewportRect
        // morre no vazio e a engine seguiria no rect LEGADO. O eco diz
        // ok=false → REPUBLICA o último rect (o par comando→eco da bridge)
        androidx.compose.runtime.LaunchedEffect(snap.viewportEcho.ok) {
            if (!snap.viewportEcho.ok) {
                kotlinx.coroutines.delay(150)
                ViewportGeometry.republish()
            }
        }

        // ---- O FRAME DO ESPAÇO DE TRABALHO ---------------------------------
        // OS INSETS UMA VEZ SÓ (safeDrawing na raiz): nenhum painel volta
        // a aplicar insets por dentro — a 1.1.0 não tratava o FUNDO e o
        // conjunto de baixo nascia por baixo da navigation bar.
        Column(
            Modifier
                .fillMaxSize()
                .windowInsetsPadding(WindowInsets.safeDrawing),
        ) {
            // ---- A TOOLBAR (a sua PRÓPRIA região, com o divisor) ---------
            EditorTopBar(
                snap = snap,
                bridgeOk = bridgeOk,
                layout = layout,
                wide = wide,
                onExitEditor = {
                    (view.context as? android.app.Activity)?.finish()
                },
                onClassicUi = {
                    // o FALLBACK da UI clássica C++ (o briefing: «do
                    // not remove the classic editor fallback»): os painéis
                    // C++ voltam e o overlay DESLIGA-SE (a janela morre
                    // para os toques chegarem ao editor C++; voltar =
                    // reabrir a app — o onResume religa)
                    EditorClient.send("setOverlay", "on" to false)
                    (view.context as? android.app.Activity)?.let { act ->
                        OverlayHost.detach(act)
                    }
                },
            )

            // ---- O CORPO: o espaço de trabalho ----------------------------
            Row(Modifier.weight(1f)) {
                if (wide) {
                    // 1. a HIERARQUIA À ESQUERDA (dockada + ajustável)
                    if (layout.hierarchyOpen) {
                        Box(
                            Modifier
                                .width(layout.hierWidth.coerceIn(160f, maxHierW).dp)
                                .fillMaxHeight()
                                .background(IllusionTokens.panel),
                        ) {
                            HierarchyPanel(snap = snap, modifier = Modifier.fillMaxSize())
                        }
                        // a PEGA da largura
                        VDragHandle { delta ->
                            layout.hierWidth =
                                (layout.hierWidth + delta).coerceIn(160f, maxHierW)
                        }
                    }

                    // 2. o VIEWPORT AO CENTRO (o espaço PRIMÁRIO — o rect é
                    //    PUBLICADO à engine; as ferramentas flutuam por cima)
                    Box(Modifier.weight(1f).fillMaxHeight()) {
                        ViewportHole(Modifier.fillMaxSize())
                        ViewportToolbar(snap = snap)
                    }

                    // 3. o INSPECTOR À DIREITA (dockado + ajustável)
                    if (layout.inspectorOpen) {
                        VDragHandle { delta ->
                            layout.inspWidth =
                                (layout.inspWidth - delta).coerceIn(180f, maxInspW)
                        }
                        Box(
                            Modifier
                                .width(layout.inspWidth.coerceIn(180f, maxInspW).dp)
                                .fillMaxHeight()
                                .background(IllusionTokens.panel),
                        ) {
                            InspectorPanel(snap = snap, modifier = Modifier.fillMaxSize())
                        }
                    }
                } else {
                    // o ESTREITO: o viewport ocupa o corpo; os painéis vivem
                    // em DRAWERS (em baixo, por cima do corpo)
                    Box(Modifier.weight(1f).fillMaxHeight()) {
                        ViewportHole(Modifier.fillMaxSize())
                        ViewportToolbar(snap = snap)
                    }
                }
            }

            // ---- o CONJUNTO DE BAIXO (região PRÓPRIA com o cabeçalho) -----
            if (layout.bottomTab != BottomTab.NONE) {
                Column(
                    Modifier
                        .fillMaxWidth()
                        .height(layout.bottomHeight.coerceIn(120f, maxBottomH).dp)
                        .background(IllusionTokens.panel),
                ) {
                    HDragHandle { delta ->
                        layout.bottomHeight =
                            (layout.bottomHeight - delta).coerceIn(120f, maxBottomH)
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

            // a BARRA DE ESTADO
            StatusBar(snap = snap)
        }

            // ---- os DRAWERS do modo estreito (por cima do corpo) -------------
        if (!wide) {
            // o MESMO frame de insets dos painéis dockados (o drawer não
            // nasce por baixo da navigation bar — o modelo é UM só)
            Box(
                Modifier
                    .fillMaxSize()
                    .windowInsetsPadding(WindowInsets.safeDrawing),
            ) {
                // o SCRIM: tocar fora fecha (um painel de cada vez)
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
                // a hierarquia em drawer da ESQUERDA
                if (layout.hierarchyOpen && !layout.inspectorOpen) {
                    Box(
                        Modifier
                            .fillMaxHeight()
                            .width(330.dp)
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
                // o inspector em drawer da DIREITA
                if (layout.inspectorOpen) {
                    Box(
                        Modifier
                            .fillMaxHeight()
                            .width(344.dp)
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
// DELTA em dp ao dono do painel; os TETOS são proporcionais ao ecrã)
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
 * AInputQueue; o orbit, o pinch e o gizmo funcionam por baixo). Os ids de
 * ponteiro do Compose mapeiam a slots 0..7 (o teto do InputState).
 *
 * 1.2.0 — O MODELO DE MEDIDA AUTORITÁTIVO em DOIS atos:
 *   · o RECT do buraco é PUBLICADO à engine (`viewportRect`, px, coords
 *     da SUPERFÍCIE) a CADA mudança de layout — a engine recorta o pass
 *     3D/o aspect/o gizmo/o orbit/o pick por ELE (a 1.1.0 desenhava no
 *     rect LEGADO do editor C++ e a cena ficava recortada atrás dos
 *     painéis);
 *   · os TOQUES viajam em coords da SUPERFÍCIE: o overlay vive numa
 *     JANELA de diálogo que NÃO nasce em (0,0) do ecrã — o mapeamento
 *     soma a origem do diálogo NO ECRÃ (getLocationOnScreen) a CADA
 *     evento (a 1.1.0 mandava coords da janela: o gizmo e o pick
 *     ficavam deslocados).
 */
@Composable
fun ViewportHole(modifier: Modifier = Modifier) {
    val view = LocalView.current
    // a origem do buraco NO ECRÃ (a superfície da engine nasce em 0,0 —
    // o ecrã É o espaço dela); o PUBLISH passa pelo ViewportGeometry (o
    // dedup + o re-publish do eco vivem LÁ)
    var originOnScreen by remember { mutableStateOf(Offset.Zero) }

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
                originOnScreen = Offset(
                    posInWindow.x - viewInWindow[0] + viewOnScreen[0],
                    posInWindow.y - viewInWindow[1] + viewOnScreen[1],
                )
                ViewportGeometry.publish(
                    originOnScreen.x.roundToInt(),
                    originOnScreen.y.roundToInt(),
                    coords.size.width,
                    coords.size.height,
                )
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
