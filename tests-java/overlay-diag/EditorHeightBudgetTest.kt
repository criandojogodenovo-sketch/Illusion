package vv.goni.editor

internal fun exerciseHeightBudget() {
    val c33 = editorHeightBudget(720, 92, 44, 240, 600, true)
    check(c33 == EditorHeightBudget(92, 44, 252, 0))
    val short = editorHeightBudget(420, 92, 44, 240, 600, true)
    check(short == EditorHeightBudget(92, 44, 0, 147))
    for (height in 0..1600) for (density in 1..4) for (open in listOf(false, true)) {
        val b = editorHeightBudget(height, 46 * density, 22 * density, 120 * density, 900, open)
        val viewport = height - b.toolbar - b.status - b.docked
        check(viewport * 100 >= height * 45)
        check((b.docked + b.drawer) * 100 <= height * 35)
        check(!(b.docked > 0 && b.drawer > 0))
        check(b.drawer <= viewport)
        if (!open) check(b.docked + b.drawer == 0)
    }
    println("Altura: 12 808 combinações, com exemplos de dock e gaveta")
}
