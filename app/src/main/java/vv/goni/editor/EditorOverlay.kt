package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — O EDITOR COMPLETO EM COMPOSE.
//
// O LAYOUT é ANDROID-PRIMEIRO (não um desktop comprimido): o viewport
// ocupa o ecrã inteiro POR TRÁS (a engine renderiza no fundo) e os painéis
// vivem em DRAWERS sobrepostos — hierarquia à esquerda, inspector à
// direita, o conjunto de baixo (assets/consola/animação) como folha
// expansível, a barra de ferramentas no topo e a de estado no fundo. Em
// ecrãs largos (o landscape do C33) o painel lateral e a folha abrem
// SIMULTANEAMENTE; o estado de cada um é lembrado (rememberSaveable).
//
// A ZONA DO VIEWPORT (o buraco entre os painéis) encaminha os toques à
// engine pela bridge (touchDown/Move/Up por pointer) — o orbit, o pinch e
// o gizmo da engine seguem a funcionar POR BAIXO do overlay.

import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.width
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.VerticalDivider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp

/** O estado de layout do editor (qual painel está aberto). */
enum class SidePanel { NONE, HIERARCHY, INSPECTOR }
enum class BottomPanel { CLOSED, ASSETS, CONSOLE, ANIMATION }

/**
 * A RAIZ do editor reconstruído. Um Box fullscreen com:
 *   1. o BURACO do viewport (encaminha os toques à engine);
 *   2. a toolbar (topo);
 *   3. os painéis laterais (drawers);
 *   4. a folha de baixo (assets/consola/animação);
 *   5. a barra de estado (fundo).
 */
@Composable
fun EditorOverlayScreen(modifier: Modifier = Modifier) {
    val snap by EditorClient.snapshot.collectAsState()
    val bridgeOk by EditorClient.bridgeOk.collectAsState()

    var side by rememberSaveable { mutableStateOf(SidePanel.HIERARCHY) }
    var bottom by rememberSaveable { mutableStateOf(BottomPanel.CLOSED) }
    val viewportSizeState = remember { mutableStateOf(IntSize(1, 1)) }
    // o LocalView lê-se NO CORPO composable (o lambda do clique NÃO é
    // composable — a captura é o padrão)
    val view = LocalView.current

    Box(modifier = modifier.background(IllusionTokens.bg)) {

        // ---- 1. o BURACO do viewport: os toques vão à engine ----------
        ViewportHole(
            Modifier
                .fillMaxSize()
                .onSizeChanged { viewportSizeState.value = it },
        )

        // ---- o esqueleto de cima a baixo -------------------------------
        Column(Modifier.fillMaxSize()) {

            // 2. a TOOLBAR
            EditorTopBar(
                snap = snap,
                bridgeOk = bridgeOk,
                side = side,
                bottom = bottom,
                onToggleSide = { s ->
                    side = if (side == s) SidePanel.NONE else s
                },
                onToggleBottom = { b ->
                    bottom = if (bottom == b) BottomPanel.CLOSED else b
                },
                onExitEditor = {
                    (view.context as? android.app.Activity)?.finish()
                },
            )

            // 3. o CORPO: drawers laterais sobre o viewport
            Row(Modifier.weight(1f)) {

                // hierarquia (esquerda)
                if (side == SidePanel.HIERARCHY) {
                    Box(
                        Modifier
                            .width(IllusionDims.drawerW)
                            .fillMaxHeight()
                            .background(IllusionTokens.panel.copy(alpha = 0.97f)),
                    ) {
                        HierarchyPanel(
                            snap = snap,
                            modifier = Modifier.fillMaxSize(),
                        )
                        VerticalDivider(
                            Modifier
                                .align(Alignment.CenterEnd)
                                .fillMaxHeight(),
                        )
                    }
                }

                // o centro: LIVRE (o viewport aparece por trás)
                Box(Modifier.weight(1f))

                // inspector (direita)
                if (side == SidePanel.INSPECTOR) {
                    Box(
                        Modifier
                            .width(IllusionDims.drawerW)
                            .fillMaxHeight()
                            .background(IllusionTokens.panel.copy(alpha = 0.97f)),
                    ) {
                        InspectorPanel(
                            snap = snap,
                            modifier = Modifier.fillMaxSize(),
                        )
                        VerticalDivider(
                            Modifier
                                .align(Alignment.CenterStart)
                                .fillMaxHeight(),
                        )
                    }
                }
            }

            // 4. a FOLHA DE BAIXO (assets/consola/animação)
            if (bottom != BottomPanel.CLOSED) {
                val height = if (bottom == BottomPanel.ASSETS) 320.dp else 240.dp
                Column(
                    Modifier
                        .fillMaxWidth()
                        .height(height)
                        .background(IllusionTokens.panel.copy(alpha = 0.98f)),
                ) {
                    HorizontalDivider(color = IllusionTokens.border)
                    when (bottom) {
                        BottomPanel.ASSETS -> AssetsPanel(
                            snap = snap,
                            modifier = Modifier.weight(1f),
                        )
                        BottomPanel.CONSOLE -> ConsolePanel(
                            snap = snap,
                            modifier = Modifier.weight(1f),
                        )
                        BottomPanel.ANIMATION -> AnimationPanel(
                            snap = snap,
                            modifier = Modifier.weight(1f),
                        )
                        BottomPanel.CLOSED -> {}
                    }
                }
            }

            // 5. a BARRA DE ESTADO
            StatusBar(snap = snap)
        }
    }
}

/**
 * O BURACO do viewport: transparente, encaminha CADA evento de CADA
 * ponteiro à engine pela bridge (o InputState puro — o mesmo caminho do
 * AInputQueue; o orbit, o pinch e o gizmo funcionam por baixo). Os ids de
 * ponteiro do Compose mapeiam a slots 0..7 (o teto do InputState).
 */
@Composable
private fun ViewportHole(modifier: Modifier = Modifier) {
    Box(
        modifier = modifier.pointerInput(Unit) {
            val slots = HashMap<PointerId, Int>()
            awaitEachGesture {
                val first = awaitFirstDown(requireUnconsumed = false)
                val slot = slots.getOrPut(first.id) { slots.size % 8 }
                EditorClient.send(
                    "touchDown",
                    "x" to first.position.x,
                    "y" to first.position.y,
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
                                "x" to change.position.x,
                                "y" to change.position.y,
                                "pointerId" to s,
                            )
                        } else if (slots.containsKey(change.id)) {
                            EditorClient.send(
                                "touchUp",
                                "x" to change.position.x,
                                "y" to change.position.y,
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
