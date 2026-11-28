package vv.goni.editor

// ILLUSION 1.1.0 (STAGE 1.1) — O ESPAÇO DE TRABALHO DO EDITOR.
//
// O LAYOUT PROFISSIONAL (o pedido do dono: «o viewport tem de ter espaço;
// a hierarquia à esquerda, o inspector à direita, o conjunto de baixo»):
//
//   ECRÃS LARGOS (≥700dp — o landscape do C33 e os tablets): os painéis
//   DOCKADOS E SIMULTÂNEOS — hierarquia À ESQUERDA (largura ajustável
//   pela pega), o VIEWPORT ao CENTRO (o espaço que sobra — o espaço de
//   trabalho PRIMÁRIO), o INSPECTOR À DIREITA (ajustável) e o CONJUNTO
//   DE BAIXO em ABAS (Consola | Assets | Animação, altura ajustável).
//   Cada painel COLAPSA pelo botão da toolbar — o viewport cresce.
//
//   ECRÃS ESTREITOS (o portrait): o viewport OCUPA o centro e os painéis
//   vivem em DRAWERS sobrepostos (hierarquia da esquerda, inspector da
//   direita, um de cada vez) + a folha de baixo em abas.
//
// A ZONA DO VIEWPORT encaminha os toques à engine pela bridge
// (touchDown/Move/Up por pointer) COM O OFFSET DA JANELA (o buraco nem
// sempre nasce em 0,0 — as coordenadas da engine são as da JANELA; o
// orbit, o pinch e o gizmo seguem a funcionar por baixo).

import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.width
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
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.dp

/** A aba do conjunto de baixo (NONE = recolhido). */
enum class BottomTab { NONE, ASSETS, CONSOLE, ANIMATION }

/**
 * O estado de layout — as escolhas do dono (painéis abertos + as medidas
 * das pegas) SOBREVIVEM à rotação (os rememberSaveable do chamador).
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
        fun remember(): EditorLayoutState = EditorLayoutState(
            androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(true) },
            androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(true) },
            androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(BottomTab.NONE) },
            androidx.compose.runtime.saveable.rememberSaveable { mutableFloatStateOf(264f) },
            androidx.compose.runtime.saveable.rememberSaveable { mutableFloatStateOf(300f) },
            androidx.compose.runtime.saveable.rememberSaveable { mutableFloatStateOf(244f) },
        )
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
    // a altura REAL da toolbar (os drawers de baixo começam POR BAIXO dela)
    var topInsetPx by remember { mutableStateOf(0) }

    BoxWithConstraints(modifier = modifier.background(IllusionTokens.bg)) {
        val wide = maxWidth >= 700.dp

        Column(Modifier.fillMaxSize()) {
            // ---- A TOOLBAR (as ações do editor — ver EditorTopBar) -------
            Box(Modifier.onGloballyPositioned {
                topInsetPx = it.size.height
            }) {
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
                        // not remove the classic editor fallback»): os
                        // painéis C++ voltam e o overlay DESLIGA-SE (a
                        // janela morre para os toques chegarem ao editor
                        // C++; voltar = reabrir a app — o onResume religa)
                        EditorClient.send("setOverlay", "on" to false)
                        (view.context as? android.app.Activity)?.let { act ->
                            OverlayHost.detach(act)
                        }
                    },
                )
            }

            // ---- O CORPO: o espaço de trabalho --------------------------------
            if (wide) {
                Row(Modifier.weight(1f)) {
                    // 1. a HIERARQUIA À ESQUERDA (dockada + ajustável)
                    if (layout.hierarchyOpen) {
                        Box(
                            Modifier
                                .width(layout.hierWidth.dp)
                                .fillMaxHeight()
                                .background(IllusionTokens.panel),
                        ) {
                            HierarchyPanel(
                                snap = snap,
                                modifier = Modifier.fillMaxSize(),
                            )
                        }
                        // a PEGA da largura (o arrasto redimensiona 200..400)
                        VDragHandle { delta ->
                            layout.hierWidth =
                                (layout.hierWidth + delta).coerceIn(200f, 400f)
                        }
                    }

                    // 2. o VIEWPORT AO CENTRO — o espaço de trabalho PRIMÁRIO
                    ViewportHole(
                        Modifier
                            .weight(1f)
                            .fillMaxHeight(),
                    )

                    // 3. o INSPECTOR À DIREITA (dockado + ajustável)
                    if (layout.inspectorOpen) {
                        VDragHandle { delta ->
                            layout.inspWidth =
                                (layout.inspWidth - delta).coerceIn(232f, 440f)
                        }
                        Box(
                            Modifier
                                .width(layout.inspWidth.dp)
                                .fillMaxHeight()
                                .background(IllusionTokens.panel),
                        ) {
                            InspectorPanel(
                                snap = snap,
                                modifier = Modifier.fillMaxSize(),
                            )
                        }
                    }
                }
            } else {
                // o ESTREITO: o viewport ocupa o corpo; os painéis vivem em
                // DRAWERS (desenhados À FRENTE, lá em baixo no Box)
                Box(Modifier.weight(1f)) {
                    ViewportHole(Modifier.fillMaxSize())
                }
            }

            // ---- o CONJUNTO DE BAIXO em ABAS (altura ajustável) ------------
            if (layout.bottomTab != BottomTab.NONE) {
                Column(
                    Modifier
                        .fillMaxWidth()
                        .height(layout.bottomHeight.dp)
                        .background(IllusionTokens.panel.copy(alpha = 0.99f)),
                ) {
                    HDragHandle { delta ->
                        layout.bottomHeight =
                            (layout.bottomHeight - delta).coerceIn(150f, 430f)
                    }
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
            // a hierarquia em drawer da ESQUERDA
            if (layout.hierarchyOpen && !layout.inspectorOpen) {
                Column(Modifier.fillMaxSize()) {
                    Spacer(Modifier.height(with(LocalDensity.current) {
                        topInsetPx.toDp()
                    }))
                    Box(
                        Modifier
                            .fillMaxHeight()
                            .width(330.dp)
                            .background(IllusionTokens.panel.copy(alpha = 0.99f)),
                    ) {
                        HierarchyPanel(snap = snap, modifier = Modifier.fillMaxSize())
                        VerticalDivider(
                            Modifier
                                .align(Alignment.CenterEnd)
                                .fillMaxHeight(),
                        )
                    }
                }
            }
            // o inspector em drawer da DIREITA
            if (layout.inspectorOpen) {
                Column(
                    Modifier.fillMaxSize(),
                    horizontalAlignment = Alignment.End,
                ) {
                    Spacer(Modifier.height(with(LocalDensity.current) {
                        topInsetPx.toDp()
                    }))
                    Box(
                        Modifier
                            .fillMaxHeight()
                            .width(344.dp)
                            .background(IllusionTokens.panel.copy(alpha = 0.99f)),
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

// ---------------------------------------------------------------------------
// AS PEGAS de redimensionamento (a 1.1.0: os painéis são AJUSTÁVEIS — a
// faixa de 10dp; o arrasto devolve o DELTA em dp ao dono do painel)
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
 * O OFFSET DA JANELA (1.1.0): no modo largo o buraco vive num box central
 * — as coordenadas que a engine espera são as da JANELA dela (o surface
 * inteiro); o onGloballyPositioned apanha a origem do box e os toques
 * viajam SOMADOS (no modo estreito a origem é ~0,0 — o mesmo código).
 */
@Composable
fun ViewportHole(modifier: Modifier = Modifier) {
    var origin by remember { mutableStateOf(Offset.Zero) }
    Box(
        modifier = modifier
            .onGloballyPositioned { origin = it.positionInWindow() }
            .pointerInput(Unit) {
                val slots = HashMap<PointerId, Int>()
                awaitEachGesture {
                    val first = awaitFirstDown(requireUnconsumed = false)
                    val slot = slots.getOrPut(first.id) { slots.size % 8 }
                    EditorClient.send(
                        "touchDown",
                        "x" to first.position.x + origin.x,
                        "y" to first.position.y + origin.y,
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
                                    "x" to change.position.x + origin.x,
                                    "y" to change.position.y + origin.y,
                                    "pointerId" to s,
                                )
                            } else if (slots.containsKey(change.id)) {
                                EditorClient.send(
                                    "touchUp",
                                    "x" to change.position.x + origin.x,
                                    "y" to change.position.y + origin.y,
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
