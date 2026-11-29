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

/** Window dimensions in dp. These never participate in the viewport budget. */
internal fun workspaceSize(
    window: WorkspaceWindow, available: WorkspaceSize, assetRequested: WorkspaceSize? = null,
): WorkspaceSize {
    val w = available.width.coerceAtLeast(0f)
    val h = available.height.coerceAtLeast(0f)
    return when (window) {
        WorkspaceWindow.NONE -> WorkspaceSize(0f, 0f)
        WorkspaceWindow.ASSETS -> {
            val maxW = minOf(1120f, w * .96f)
            val maxH = h * .94f
            WorkspaceSize(
                (assetRequested?.width ?: minOf(960f, w * .92f)).coerceIn(minOf(320f, maxW), maxW),
                (assetRequested?.height ?: h * .85f).coerceIn(minOf(220f, maxH), maxH),
            )
        }
        WorkspaceWindow.CONSOLE, WorkspaceWindow.ANIMATION -> WorkspaceSize(minOf(900f, w * .92f), h * .85f)
        WorkspaceWindow.INSPECTOR -> WorkspaceSize(minOf(720f, w * .92f), h * .90f)
    }
}
