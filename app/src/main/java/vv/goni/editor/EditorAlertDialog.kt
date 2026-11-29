package vv.goni.editor

import androidx.compose.material3.AlertDialog
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.layout
import androidx.compose.ui.unit.dp

/** Mantém título e ações fixos; só o corpo com listas rola dentro da janela. */
@Composable
internal fun EditorAlertDialog(
    onDismissRequest: () -> Unit,
    confirmButton: @Composable () -> Unit,
    containerColor: Color = IllusionTokens.elevated,
    dismissButton: (@Composable () -> Unit)? = null,
    title: (@Composable () -> Unit)? = null,
    text: (@Composable () -> Unit)? = null,
) {
    AlertDialog(
        onDismissRequest = onDismissRequest,
        modifier = Modifier.layout { measurable, constraints ->
            if (!constraints.hasBoundedHeight) {
                val dialog = measurable.measure(constraints)
                layout(dialog.width, dialog.height) { dialog.placeRelative(0, 0) }
            } else {
                // O diálogo já é centrado pelo Android na área útil. Reserva
                // espaço no topo do layout para centrar a folha abaixo da barra.
                val titleSpace = (IllusionDims.topBarH + 1.dp).roundToPx()
                    .coerceAtMost(constraints.maxHeight)
                val bodyHeight = constraints.maxHeight - titleSpace
                val dialogMaxHeight = minOf(bodyHeight, (constraints.maxHeight * 0.80f).toInt())
                val dialog = measurable.measure(
                    constraints.copy(minHeight = 0, maxHeight = dialogMaxHeight),
                )
                layout(dialog.width, (titleSpace + dialog.height).coerceAtLeast(constraints.minHeight)) {
                    dialog.placeRelative(0, titleSpace)
                }
            }
        },
        title = title,
        text = text,
        confirmButton = confirmButton,
        dismissButton = dismissButton,
        containerColor = containerColor,
    )
}
