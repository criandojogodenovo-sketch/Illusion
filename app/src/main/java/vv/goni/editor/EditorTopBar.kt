package vv.goni.editor

// ILLUSION 1.2.0 (STAGE 1.2) — A TOOLBAR E A BARRA DE ESTADO DO EDITOR.
//
// O REPAIR DA REGRESSÃO (a 1.1.0 mandava TODOS os ~24 botões numa linha
// scrollable de 40dp — no C33 de 800dp os TOGGLES DOS PAINÉIS e as abas
// do baixo ficavam FORA DO ECRÃ no fim do scroll: o dono não tinha onde
// abrir a hierarquia nem o conjunto de baixo):
//
//   A TOOLBAR DE TOPO é GLOBAL: as ações prioritárias ficam na barra e as
//   restantes passam para «mais ações», sem scroll nem botões cortados.
//   A largura é a que a raiz realmente oferece, já descontados os insets.
//
//   A TOOLBAR DO VIEWPORT (ViewportToolbar, NOVA) = as FERRAMENTAS DA
//   VISTA, flutuando na borda de CIMA do buraco (o padrão dos editores
//   profissionais — o vpchrome do editor C++ é o molde): [▶︎/⏸/■] |
//   [mover/rodar/escalar] [o snap com o valor] [repor câmara].
//
// A BARRA DE ESTADO: fps · TICs · verts · draw calls · instâncias — a
// FONTE ÚNICA DrawStats da engine (os MESMOS números da barra C++).

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp

private val topBarButtonSize = 40.dp
private val topBarSpacing = 2.dp

private class TopBarAction(
    val icon: ImageVector,
    val label: String,
    val tint: Color = IllusionTokens.textSecondary,
    val enabled: Boolean = true,
    val onClick: () -> Unit,
)

/** A toolbar do editor — o GLOBAL (todas as ações são reais). */
@Composable
fun EditorTopBar(
    snap: EditorSnapshot,
    bridgeOk: Boolean,
    layout: EditorLayoutState,
    wide: Boolean,
    onScriptEditor: () -> Unit,
    onSettings: () -> Unit,
    onExitEditor: () -> Unit,
    onClassicUi: () -> Unit,
) {
    fun activeTint(active: Boolean) =
        if (active) IllusionTokens.sapphire else IllusionTokens.textSecondary
    fun historyTint(enabled: Boolean) =
        if (enabled) IllusionTokens.textPrimary else IllusionTokens.textDisabled
    fun toggleWindow(window: WorkspaceWindow) {
        layout.window = if (layout.window == window) WorkspaceWindow.NONE else window
    }

    val projects = TopBarAction(IllusionIcons.home, "projetos", IllusionTokens.textPrimary, onClick = onExitEditor)
    // Ordem de prioridade: painéis principais e guardar, navegação e histórico,
    // janelas de ferramentas, e o fallback para a UI C++.
    val actions = listOf(
        TopBarAction(IllusionIcons.hierarchy, "hierarquia", activeTint(layout.hierarchyOpen)) {
            layout.hierarchyOpen = !layout.hierarchyOpen
            if (!wide && layout.hierarchyOpen) layout.inspectorOpen = false
        },
        TopBarAction(IllusionIcons.inspector, "inspector", activeTint(layout.inspectorOpen)) {
            layout.inspectorOpen = !layout.inspectorOpen
            if (!wide && layout.inspectorOpen) layout.hierarchyOpen = false
        },
        TopBarAction(IllusionIcons.save, "guardar", activeTint(snap.dirty)) {
            EditorClient.send("saveScene")
        },
        TopBarAction(IllusionIcons.script, "editor de script", onClick = onScriptEditor),
        TopBarAction(IllusionIcons.settings, "definições", onClick = { runCatching(onSettings) }),
        projects,
        TopBarAction(IllusionIcons.undo, "desfazer", historyTint(snap.editor.canUndo), snap.editor.canUndo) {
            EditorClient.send("undo")
        },
        TopBarAction(IllusionIcons.redo, "refazer", historyTint(snap.editor.canRedo), snap.editor.canRedo) {
            EditorClient.send("redo")
        },
        TopBarAction(IllusionIcons.console, "consola", activeTint(layout.window == WorkspaceWindow.CONSOLE)) {
            toggleWindow(WorkspaceWindow.CONSOLE)
        },
        TopBarAction(IllusionIcons.assets, "assets", activeTint(layout.window == WorkspaceWindow.ASSETS)) {
            toggleWindow(WorkspaceWindow.ASSETS)
        },
        TopBarAction(IllusionIcons.timeline, "animação", activeTint(layout.window == WorkspaceWindow.ANIMATION)) {
            toggleWindow(WorkspaceWindow.ANIMATION)
        },
        TopBarAction(IllusionIcons.classicUi, "UI clássica C++", onClick = onClassicUi),
    )

    Column(
        Modifier
            .fillMaxWidth()
            .background(IllusionTokens.toolbarBg.copy(alpha = 0.99f)),
    ) {
        BoxWithConstraints(
            Modifier
                .fillMaxWidth()
                .height(IllusionDims.topBarH - 1.dp)
                .padding(horizontal = 4.dp),
        ) {
            // Orçamento em pixels com o mesmo arredondamento usado pelo Row.
            // O título cede espaço num ecrã muito estreito, mas nunca tira
            // espaço ao botão de overflow. Cada slot inclui o seu espaçamento
            // porque o título é mais um filho do Row.
            val availablePx = constraints.maxWidth
            val density = LocalDensity.current
            val slotPx = with(density) { topBarButtonSize.roundToPx() + topBarSpacing.roundToPx() }
            val minTitlePx = with(density) { 20.dp.roundToPx() }
            val preferredTitlePx = with(density) { 112.dp.roundToPx() }
            val showTitle = availablePx >= slotPx + minTitlePx
            val slots = if (showTitle) {
                // Dá preferência a três slots (dois atalhos e o menu)
                // quando o título e todos os atalhos não cabem juntos.
                val titlePx = (availablePx - 3 * slotPx).coerceIn(minTitlePx, preferredTitlePx)
                (availablePx - titlePx) / slotPx
            } else {
                1 // Só o menu cabe.
            }
            val directCount = if (slots >= actions.size) actions.size else slots - 1
            val direct = actions.take(directCount)
            val overflow = actions.drop(directCount)

            Row(
                Modifier.fillMaxWidth().height(IllusionDims.topBarH - 1.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(topBarSpacing),
            ) {
                // O atalho para os projetos mantém a sua posição à esquerda.
                if (projects in direct) TopBarButton(projects)
                if (showTitle) {
                    TopBarIdentity(snap, bridgeOk, Modifier.weight(1f))
                }
                direct.forEach { action ->
                    if (action !== projects) TopBarButton(action)
                }
                if (overflow.isNotEmpty()) TopBarOverflow(overflow)
            }
        }

        // O divisor distingue a toolbar dos painéis logo abaixo.
        Box(
            Modifier
                .fillMaxWidth()
                .height(1.dp)
                .background(IllusionTokens.borderActive.copy(alpha = 0.35f)),
        )
    }
}

@Composable
private fun TopBarIdentity(snap: EditorSnapshot, bridgeOk: Boolean, modifier: Modifier) {
    Row(modifier, verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f).padding(horizontal = 6.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = "ILLUSION",
                    style = MaterialTheme.typography.labelMedium,
                    color = IllusionTokens.sapphire,
                    modifier = Modifier.weight(1f, fill = false),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                if (snap.dirty) {
                    Box(
                        Modifier
                            .padding(start = 5.dp)
                            .size(5.dp)
                            .clip(CircleShape)
                            .background(IllusionTokens.warn),
                    )
                }
            }
            Text(
                text = projectLine(snap),
                style = MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textSecondary,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        // O indicador da bridge nunca usa verde quando a bridge não responde.
        Box(
            Modifier
                .padding(end = 4.dp)
                .size(8.dp)
                .clip(CircleShape)
                .background(
                    when {
                        !bridgeOk -> IllusionTokens.warn
                        snap.consoleErrors > 0 -> IllusionTokens.danger
                        else -> IllusionTokens.ok
                    },
                ),
        )
    }
}

@Composable
private fun TopBarButton(action: TopBarAction) {
    ToolIcon(action.icon, action.label, action.tint, enabled = action.enabled, onClick = action.onClick)
}

@Composable
private fun TopBarOverflow(actions: List<TopBarAction>) {
    var expanded by remember { mutableStateOf(false) }
    Box {
        Canvas(
            Modifier
                .size(topBarButtonSize)
                .clip(CircleShape)
                .clickable(role = Role.Button) { expanded = true }
                .semantics { contentDescription = "mais ações" },
        ) {
            for (dot in -1..1) {
                drawCircle(
                    IllusionTokens.textPrimary,
                    radius = 1.5.dp.toPx(),
                    center = center + Offset(0f, dot * 6.dp.toPx()),
                )
            }
        }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            actions.forEach { action ->
                DropdownMenuItem(
                    text = { Text(action.label) },
                    leadingIcon = { Icon(action.icon, contentDescription = null, tint = action.tint) },
                    enabled = action.enabled,
                    onClick = {
                        expanded = false
                        action.onClick()
                    },
                )
            }
        }
    }
}

/**
 * A TOOLBAR DO VIEWPORT (1.2.0 — NOVA): as ferramentas da VISTA flutuam
 * na borda de CIMA do buraco (o molde é o vpchrome do editor C++ — o
 * padrão dos editores profissionais). O play/pause/stop, o modo do gizmo,
 * o snap e o repor câmara vivem AQUI — a barra de topo fica LIMPA e os
 * botões deixam de ficar fora do ecrã no C33.
 */
@Composable
fun ViewportToolbar(snap: EditorSnapshot) {
    Row(
        Modifier
            .padding(top = 6.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(IllusionTokens.elevated.copy(alpha = 0.92f))
            .horizontalScroll(rememberScrollState())
            .padding(horizontal = 4.dp, vertical = 2.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        // play / pause / stop (os MESMOS modos da engine)
        PlayControls(snap)

        ToolDivider()

        // os gizmos (mover/rodar/escalar) — o modo vive NA ENGINE
        ToolIcon(
            IllusionIcons.gizmoMove, "mover",
            tint = if (snap.gizmoMode == 0) IllusionTokens.sapphire
            else IllusionTokens.textSecondary,
            size = 32.dp,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 0)
        }
        ToolIcon(
            IllusionIcons.gizmoRotate, "rodar",
            tint = if (snap.gizmoMode == 1) IllusionTokens.sapphire
            else IllusionTokens.textSecondary,
            size = 32.dp,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 1)
        }
        ToolIcon(
            IllusionIcons.gizmoScale, "escalar",
            tint = if (snap.gizmoMode == 2) IllusionTokens.sapphire
            else IllusionTokens.textSecondary,
            size = 32.dp,
        ) {
            EditorClient.send("setGizmoMode", "mode" to 2)
        }

        // o SNAP (o chip [snap: N] da barra C++ — o valor real da engine)
        ToolIcon(
            IllusionIcons.snap, "íman de posição",
            tint = if (snap.editor.snap > 0f) IllusionTokens.sapphire
            else IllusionTokens.textSecondary,
            size = 32.dp,
        ) {
            EditorClient.send(
                "setSnap",
                "value" to if (snap.editor.snap > 0f) 0.0 else 0.5,
            )
        }
        if (snap.editor.snap > 0f) {
            Text(
                snap.editor.snap.toString(),
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textSecondary,
            )
        }

        // repor câmara (o «Repor câmara» da 0.12-Z2 F2)
        ToolIcon(
            IllusionIcons.resetCam, "repor câmara",
            tint = IllusionTokens.textSecondary,
            size = 32.dp,
        ) {
            EditorClient.send("resetCamera")
        }
    }
}

private fun projectLine(snap: EditorSnapshot): String {
    if (snap.projectName.isEmpty()) return "a engine a arrancar…"
    return if (snap.sceneName.isEmpty()) {
        snap.projectName
    } else {
        "${snap.projectName} · ${snap.sceneName}"
    }
}

@Composable
private fun ToolDivider() {
    Box(
        Modifier
            .padding(horizontal = 4.dp)
            .width(1.dp)
            .height(22.dp)
            .background(IllusionTokens.border),
    )
}

/** Um botão-ícone (40dp de alvo por defeito — a lei do toque da casa). */
@Composable
private fun ToolIcon(
    icon: ImageVector,
    label: String,
    tint: Color = IllusionTokens.textSecondary,
    size: Dp = topBarButtonSize,
    enabled: Boolean = true,
    onClick: () -> Unit,
) {
    Icon(
        imageVector = icon,
        contentDescription = label,
        modifier = Modifier
            .size(size)
            .clip(CircleShape)
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(8.dp),
        tint = tint,
    )
}

/** O trio ▶︎/⏸/■ — o estado vem do snapshot (a fonte é a engine). */
@Composable
private fun PlayControls(snap: EditorSnapshot) {
    if (!snap.play.mode) {
        ToolIcon(IllusionIcons.play, "play", tint = IllusionTokens.ok, size = 32.dp) {
            EditorClient.send("play")
        }
    } else {
        ToolIcon(
            if (snap.play.paused) IllusionIcons.play else IllusionIcons.pause,
            if (snap.play.paused) "retomar" else "pausa",
            tint = IllusionTokens.warn,
            size = 32.dp,
        ) {
            EditorClient.send("pause")
        }
        ToolIcon(
            IllusionIcons.stop, "stop",
            tint = IllusionTokens.danger,
            size = 32.dp,
        ) {
            EditorClient.send("stop")
        }
    }
}

/** A barra de estado (a FONTE ÚNICA DrawStats — os números da engine). */
@Composable
fun StatusBar(snap: EditorSnapshot) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(IllusionDims.statusH)
            .background(IllusionTokens.bg.copy(alpha = 0.96f))
            .padding(horizontal = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        StatusItem("fps", if (snap.stats.fps > 0f) "${snap.stats.fps.toInt()}" else "—")
        StatusItem("tics", "${snap.stats.tics}")
        StatusItem("verts", formatCount(snap.stats.verts))
        StatusItem("draws", "${snap.stats.drawCalls}")
        if (snap.stats.instances > 0) {
            StatusItem("inst.", "${snap.stats.instances}")
        }
        if (snap.play.mode) {
            Text(
                if (snap.play.paused) "EM PAUSA" else "A CORRER",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = if (snap.play.paused) IllusionTokens.warn else IllusionTokens.ok,
            )
        }
        if (snap.dirty) {
            Text(
                "não guardado",
                style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
                color = IllusionTokens.warn,
            )
        }
    }
}

private fun formatCount(n: Int): String =
    if (n >= 1000) "%.1fk".format(n / 1000.0) else "$n"

@Composable
private fun StatusItem(label: String, value: String) {
    Text(
        text = "$label $value",
        style = androidx.compose.material3.MaterialTheme.typography.labelSmall,
        color = IllusionTokens.textSecondary,
    )
}
