package vv.goni.editor

internal fun exerciseHeightBudget() {
    check(editorHeightBudget(720, 92, 44) == EditorHeightBudget(92, 44, 584))
    check(editorHeightBudget(420, 92, 44) == EditorHeightBudget(92, 44, 284))
    for (height in 0..1600) for (density in 1..4) {
        val b = editorHeightBudget(height, 46 * density, 22 * density)
        check(b.viewport * 100 >= height * 45)
        check(b.toolbar + b.status + b.viewport == height)
    }
    val c33 = WorkspaceSize(800f, 360f)
    for (window in listOf(WorkspaceWindow.ASSETS, WorkspaceWindow.CONSOLE, WorkspaceWindow.ANIMATION)) {
        val normal = workspaceSize(window, c33)
        check(kotlin.math.abs(normal.height - 306f) < .01f)
    }
    check(workspaceSize(WorkspaceWindow.INSPECTOR, c33).width > 500f)
    check(workspaceSize(WorkspaceWindow.ASSETS, c33, WorkspaceSize(0f, 0f)) == WorkspaceSize(320f, 220f))
    val oversize = workspaceSize(WorkspaceWindow.ASSETS, c33, WorkspaceSize(900f, 900f))
    check(oversize.width < c33.width && oversize.height < c33.height)
    for (w in 0..1000 step 25) for (h in 0..500 step 10) for (window in WorkspaceWindow.entries) {
        val measured = workspaceSize(window, WorkspaceSize(w.toFloat(), h.toFloat()))
        check(measured.width in 0f..w.toFloat() && measured.height in 0f..h.toFloat())
    }
    println("Altura: viewport independente, janelas no limite e Assets redimensionável")
}
