package vv.goni.editor

internal data class EditorHeightBudget(val toolbar: Int, val status: Int, val viewport: Int)

// 1.2.17 (Bloco E · a fase de paridade): o Assets e a Consola VIVEM NO
// DOCK INFERIOR (os separadores do EditorOverlay — nunca mais janelas
// flutuantes que tapam a viewport); o enum fica só com as janelas que
// PRECISAM de altura quase inteira — a Animação expandida (a timeline
// pede espaço) e o Inspector aberto (o «expandir» do painel dokado).
enum class WorkspaceWindow { NONE, ANIMATION, INSPECTOR }

/** Physical pixels after safe insets. Round the cap down and the viewport floor up. */
internal fun editorHeightBudget(
    useful: Int, toolbarPreferred: Int, statusPreferred: Int,
): EditorHeightBudget {
    val height = useful.coerceAtLeast(0)
    val minViewport = ((height.toLong() * 45 + 99) / 100).toInt()
    val toolbar = toolbarPreferred.coerceIn(0, height - minViewport)
    val status = statusPreferred.coerceIn(0, height - minViewport - toolbar)
    return EditorHeightBudget(toolbar, status, height - toolbar - status)
}

internal data class WorkspaceSize(val width: Float, val height: Float)

private const val FLOATING_HEIGHT_PERCENT = 80

internal data class EditorFloatingBounds(val clearance: Int, val sheetMax: Int)

/** Physical pixels of a fitted dialog window, independent of viewport layout. */
internal fun editorFloatingBounds(useful: Int, toolbar: Int): EditorFloatingBounds {
    val height = useful.coerceAtLeast(0)
    val clearance = toolbar.coerceIn(0, height)
    val sheetMax = minOf(height - clearance, (height.toLong() * FLOATING_HEIGHT_PERCENT / 100).toInt())
    return EditorFloatingBounds(clearance, sheetMax)
}

/** Window dimensions in dp. These never participate in the viewport budget. */
internal fun workspaceSize(
    window: WorkspaceWindow, available: WorkspaceSize,
): WorkspaceSize {
    val w = available.width.coerceAtLeast(0f)
    val maxH = available.height.coerceAtLeast(0f) * (FLOATING_HEIGHT_PERCENT / 100f)
    return when (window) {
        WorkspaceWindow.NONE -> WorkspaceSize(0f, 0f)
        WorkspaceWindow.ANIMATION -> WorkspaceSize(minOf(900f, w * .92f), maxH)
        WorkspaceWindow.INSPECTOR -> WorkspaceSize(minOf(720f, w * .92f), maxH)
    }
}
