package vv.goni.editor

import androidx.compose.material3.AlertDialog
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.layout

/**
 * Share the height/placement rule without replacing the existing modal hosts.
 * Android centers the measured block (clearance + sheet) in the visible
 * window, so the sheet itself is centered in the area below the editor bar.
 */
internal fun Modifier.editorFloatingHeight(): Modifier = layout { measurable, constraints ->
    if (!constraints.hasBoundedHeight) {
        val sheet = measurable.measure(constraints)
        layout(sheet.width, sheet.height) { sheet.placeRelative(0, 0) }
    } else {
        val bounds = editorFloatingBounds(constraints.maxHeight, IllusionDims.topBarH.roundToPx())
        val sheet = measurable.measure(constraints.copy(minHeight = 0, maxHeight = bounds.sheetMax))
        val height = (bounds.clearance + sheet.height).coerceAtLeast(constraints.minHeight)
        layout(sheet.width, height) {
            sheet.placeRelative(0, bounds.clearance + (height - bounds.clearance - sheet.height) / 2)
        }
    }
}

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
        modifier = Modifier.editorFloatingHeight(),
        title = title,
        text = text,
        confirmButton = confirmButton,
        dismissButton = dismissButton,
        containerColor = containerColor,
    )
}
