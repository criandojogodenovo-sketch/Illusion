package vv.goni.editor

internal fun exerciseHeightBudget() {
    check(editorHeightBudget(720, 92, 44) == EditorHeightBudget(92, 44, 584))
    check(editorHeightBudget(420, 92, 44) == EditorHeightBudget(92, 44, 284))
    for (height in 0..1600) for (density in 1..4) {
        val b = editorHeightBudget(height, 46 * density, 22 * density)
        check(b.viewport * 100 >= height * 45)
        check(b.toolbar + b.status + b.viewport == height)
        val floating = editorFloatingBounds(height, 46 * density)
        check(floating.sheetMax * 100 <= height * 80)
        val visibleTop = (height - floating.clearance - floating.sheetMax) / 2 + floating.clearance
        check(visibleTop >= floating.clearance && visibleTop + floating.sheetMax <= height)
        check(kotlin.math.abs((visibleTop - floating.clearance) -
            (height - visibleTop - floating.sheetMax)) <= 1)
    }
    check(editorFloatingBounds(720, 92) == EditorFloatingBounds(92, 576))
    check(editorFloatingBounds(180, 92) == EditorFloatingBounds(92, 88))
    val c33 = WorkspaceSize(800f, 360f)
    for (window in WorkspaceWindow.entries.filter { it != WorkspaceWindow.NONE }) {
        val normal = workspaceSize(window, c33)
        check(kotlin.math.abs(normal.height - 288f) < .01f)
    }
    check(workspaceSize(WorkspaceWindow.INSPECTOR, c33).width > 500f)
    check(workspaceSize(WorkspaceWindow.ANIMATION, c33).width in 500f..800f)
    // 1.2.17 (Bloco E): o Assets e a Consola SAÍRAM das janelas flutuantes
    // — vivem no DOCK INFERIOR (o enum não os lista MAIS; o checape do loop
    // acima cobre as duas que ficaram: Animação e Inspector)
    for (w in 0..1000 step 25) for (h in 0..500 step 10) for (window in WorkspaceWindow.entries) {
        val measured = workspaceSize(window, WorkspaceSize(w.toFloat(), h.toFloat()))
        check(measured.width in 0f..w.toFloat() && measured.height in 0f..h.toFloat())
    }
    println("Altura: viewport independente, janelas no limite e o Assets/Consola no dock")
}
