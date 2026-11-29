package vv.goni.editor

internal data class EditorHeightBudget(val toolbar: Int, val status: Int, val docked: Int, val drawer: Int)

/** Physical pixels after safe insets. Round the cap down and the viewport floor up. */
internal fun editorHeightBudget(
    useful: Int, toolbarPreferred: Int, statusPreferred: Int,
    bottomMinimum: Int, bottomRequested: Int, bottomOpen: Boolean,
): EditorHeightBudget {
    val height = useful.coerceAtLeast(0)
    val minViewport = ((height.toLong() * 45 + 99) / 100).toInt()
    val cap = (height.toLong() * 35 / 100).toInt()
    val toolbar = toolbarPreferred.coerceIn(0, height - minViewport)
    val status = statusPreferred.coerceIn(0, height - minViewport - toolbar)
    if (!bottomOpen) return EditorHeightBudget(toolbar, status, 0, 0)
    val dockCap = minOf(cap, height - minViewport - toolbar - status)
    return if (dockCap >= bottomMinimum) {
        EditorHeightBudget(toolbar, status, bottomRequested.coerceIn(bottomMinimum, dockCap), 0)
    } else {
        val drawerCap = minOf(cap, height - toolbar - status)
        EditorHeightBudget(toolbar, status, 0, bottomRequested.coerceIn(minOf(bottomMinimum, drawerCap), drawerCap))
    }
}
