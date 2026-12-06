package vv.goni.editor

import androidx.compose.foundation.background
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.SideEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import androidx.compose.ui.window.DialogWindowProvider
import vv.goni.hub.HubIconButton

/**
 * A separate modal window; opening it never remeasures the underlying 3D viewport.
 *
 * 1.2.17 (Bloco E · a fase de paridade): o Assets e a Consola SAÍRAM daqui
 * — vivem NO DOCK INFERIOR do EditorOverlay (os separadores recolhíveis que
 * NUNCA tapam a viewport; o print do dono 1.2.9 «a Consola tapa o jogo»
 * morre no dock). Ficam só as janelas que PRECISAM de altura quase inteira:
 * o INSPECTOR aberto (o «expandir» do painel dokado) e a ANIMAÇÃO expandida
 * (a timeline pede espaço — o mesmo corpo da aba do dock, em grande).
 */
@Composable
internal fun WorkspaceFloatingWindow(
    snap: EditorSnapshot, window: WorkspaceWindow, available: WorkspaceSize,
    scripts: ScriptWorkspaceState, onClose: () -> Unit, onAnimation: () -> Unit,
) {
    if (window == WorkspaceWindow.NONE) return
    val size = workspaceSize(window, available)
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
            } else if (window == WorkspaceWindow.AUDIO) {
                // 1.2.23 (Bloco D · o print 1.2.19 «o áudio sem janela
                // própria»): o MESMO corpo da aba do dock em GRANDE — o
                // import/pré-escuta/mixer com o espaço que o dock não dá
                Column(Modifier.fillMaxSize()) {
                    Row(
                        Modifier.fillMaxWidth().height(48.dp).background(IllusionTokens.glass),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text("Áudio", Modifier.weight(1f).padding(start = 14.dp),
                            style = MaterialTheme.typography.titleSmall, color = IllusionTokens.textPrimary)
                        HubIconButton(IllusionIcons.close, "Fechar Áudio", onClick = close)
                    }
                    AudioTabBody(snap, Modifier.weight(1f).fillMaxWidth())
                }
            } else {
                // a ANIMAÇÃO expandida: o cabeçalho com o fecho + a timeline
                Column(Modifier.fillMaxSize()) {
                    Row(
                        Modifier.fillMaxWidth().height(48.dp).background(IllusionTokens.glass),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text("Animação", Modifier.weight(1f).padding(start = 14.dp),
                            style = MaterialTheme.typography.titleSmall, color = IllusionTokens.textPrimary)
                        HubIconButton(IllusionIcons.close, "Fechar Animação", onClick = close)
                    }
                    AnimationPanel(snap, Modifier.weight(1f).fillMaxWidth())
                }
            }
        }
    }
}
