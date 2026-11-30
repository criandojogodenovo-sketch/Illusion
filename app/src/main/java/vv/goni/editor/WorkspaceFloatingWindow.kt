package vv.goni.editor

import androidx.compose.foundation.background
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import androidx.compose.ui.window.DialogWindowProvider
import vv.goni.hub.HubIconButton

/** A separate modal window; opening it never remeasures the underlying 3D viewport. */
@Composable
internal fun WorkspaceFloatingWindow(
    snap: EditorSnapshot, window: WorkspaceWindow, available: WorkspaceSize,
    scripts: ScriptWorkspaceState, onClose: () -> Unit, onAnimation: () -> Unit,
) {
    var assetWidth by rememberSaveable { mutableFloatStateOf(0f) }
    var assetHeight by rememberSaveable { mutableFloatStateOf(0f) }
    if (window == WorkspaceWindow.NONE) return
    val size = workspaceSize(window, available,
        if (assetWidth > 0f && assetHeight > 0f) WorkspaceSize(assetWidth, assetHeight) else null)
    if (size.width <= 0f || size.height <= 0f) return

    val close = { runCatching(onClose); Unit }
    Dialog(onDismissRequest = close, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        val dialogWindow = (LocalView.current.parent as? DialogWindowProvider)?.window
        SideEffect { runCatching { dialogWindow?.setDimAmount(.22f) } }
        Surface(
            modifier = Modifier.editorFloatingHeight().size(size.width.dp, size.height.dp),
            shape = RoundedCornerShape(14.dp),
            color = IllusionTokens.glassStrong,
            border = BorderStroke(1.dp, IllusionTokens.glassBorder),
        ) {
            if (window == WorkspaceWindow.INSPECTOR) {
                InspectorPanel(snap, Modifier.fillMaxSize(), onCollapse = close, scripts = scripts,
                    onAnimation = onAnimation)
            } else {
                Column(Modifier.fillMaxSize()) {
                    val title = when (window) {
                        WorkspaceWindow.ASSETS -> "Assets"
                        WorkspaceWindow.CONSOLE -> "Consola"
                        else -> "Animação"
                    }
                    Row(
                        Modifier.fillMaxWidth().height(48.dp).background(IllusionTokens.glass),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text(title, Modifier.weight(1f).padding(start = 14.dp),
                            style = MaterialTheme.typography.titleSmall, color = IllusionTokens.textPrimary)
                        HubIconButton(IllusionIcons.close, "Fechar $title", onClick = close)
                    }
                    when (window) {
                        WorkspaceWindow.ASSETS -> {
                            AssetsPanel(
                                snap, Modifier.weight(1f).fillMaxWidth(),
                                onChooseScript = { dir ->
                                    if (!scripts.busy) {
                                        scripts.choose(dir = dir)
                                        close()
                                    }
                                },
                                onOpenScript = { rel ->
                                    if (!scripts.busy) {
                                        scripts.openFile(rel)
                                        close()
                                    }
                                },
                            )
                            AssetResizeGrip { dx, dy ->
                                // Read the last saved drag sample, not the dimensions
                                // captured by the last composition.
                                val width = assetWidth.takeIf { it > 0f } ?: size.width
                                val height = assetHeight.takeIf { it > 0f } ?: size.height
                                val current = workspaceSize(window, available, WorkspaceSize(width, height))
                                val next = workspaceSize(window, available,
                                    WorkspaceSize(current.width + dx, current.height + dy))
                                assetWidth = next.width
                                assetHeight = next.height
                            }
                        }
                        WorkspaceWindow.CONSOLE -> ConsolePanel(snap, Modifier.weight(1f).fillMaxWidth())
                        WorkspaceWindow.ANIMATION -> AnimationPanel(snap, Modifier.weight(1f).fillMaxWidth())
                        else -> Unit
                    }
                }
            }
        }
    }
}

@Composable
private fun AssetResizeGrip(onResize: (Float, Float) -> Unit) {
    val resize by rememberUpdatedState(onResize)
    Box(Modifier.fillMaxWidth().height(24.dp).background(IllusionTokens.panelAlt),
        contentAlignment = Alignment.CenterEnd) {
        Box(
            Modifier.size(48.dp, 24.dp)
                .semantics { contentDescription = "Redimensionar a janela de Assets" }
                .pointerInput(Unit) {
                    detectDragGestures { change, delta ->
                        runCatching {
                            change.consume()
                            resize(delta.x / density, delta.y / density)
                        }
                    }
                },
            contentAlignment = Alignment.Center,
        ) {
            Icon(IllusionIcons.resize, contentDescription = null, tint = IllusionTokens.textSecondary,
                modifier = Modifier.size(18.dp))
        }
    }
}
