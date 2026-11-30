package vv.goni.editor

internal data class EditorHeightBudget(val toolbar: Int, val status: Int, val viewport: Int)

enum class WorkspaceWindow { NONE, ASSETS, CONSOLE, ANIMATION, INSPECTOR }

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
    window: WorkspaceWindow, available: WorkspaceSize, assetRequested: WorkspaceSize? = null,
): WorkspaceSize {
    val w = available.width.coerceAtLeast(0f)
    val maxH = available.height.coerceAtLeast(0f) * (FLOATING_HEIGHT_PERCENT / 100f)
    return when (window) {
        WorkspaceWindow.NONE -> WorkspaceSize(0f, 0f)
        WorkspaceWindow.ASSETS -> {
            val maxW = minOf(1120f, w * .96f)
            WorkspaceSize(
                (assetRequested?.width ?: minOf(960f, w * .92f)).coerceIn(minOf(320f, maxW), maxW),
                (assetRequested?.height ?: maxH).coerceIn(minOf(220f, maxH), maxH),
            )
        }
        WorkspaceWindow.CONSOLE, WorkspaceWindow.ANIMATION -> WorkspaceSize(minOf(900f, w * .92f), maxH)
        WorkspaceWindow.INSPECTOR -> WorkspaceSize(minOf(720f, w * .92f), maxH)
    }
}
