package vv.goni.editor

import android.util.Log
import android.view.View
import android.view.WindowInsets

private fun exerciseAll(offset: Int) {
    val source = "test-$offset"
    OverlayDiag.windowFrame(source, View(1600, 720))
    OverlayDiag.windowAttrs(source, -1, -1, 17, 2)
    OverlayDiag.decorInsets(source, WindowInsets())
    OverlayDiag.composeInsets(source, 24, 32, 16, 0)
    OverlayDiag.viewportOrigin(80.25f + offset, 40.75f, 2, 3, 16, 24, 94.25f + offset, 61.75f)
    OverlayDiag.viewportSent(94 + offset, 62, 1024, 530, again = false)
    OverlayDiag.viewportEcho(true, 94.25f + offset, 61.75f, 1024f, 530f)
    OverlayDiag.layout(800f + offset, 360f, true, 160f, 192f, 428f, true, false)
    OverlayDiag.heightBudget(720 + offset, 360, 252, false)
}

fun main() {
    exerciseAll(0)
    check(Log.lines.size == 9)
    check(Log.lines[4] == "viewport-origem: posNaJanela(80,41) + janelaNoEcra(16,24)-(2,3) = origem(94,62)")

    OverlayDiag.viewportSent(94, 62, 1024, 530, again = false)
    check(Log.lines.size == 9) { "Duplicado não foi filtrado" }
    OverlayDiag.viewportSent(94, 62, 1024, 530, again = true)
    check(Log.lines.last().startsWith("viewport-enviado(re-publicado)"))

    val beforeFailure = Log.attempts
    Log.fail = true
    exerciseAll(1)
    check(Log.attempts == beforeFailure + 9)
    Log.fail = false

    val beforeBadInput = Log.attempts
    OverlayDiag.windowFrame("falha", object : View(1600, 720) {
        override fun getLocationOnScreen(out: IntArray) = error("View indisponível")
    })
    OverlayDiag.decorInsets("falha", object : WindowInsets() {
        override fun getSystemWindowInsetTop(): Int = error("Insets indisponíveis")
    })
    OverlayDiag.viewportOrigin(Float.NaN, 40.75f, 2, 3, 16, 24, 94.25f, 61.75f)
    check(Log.attempts == beforeBadInput)
    exerciseHeightBudget()
    println("OverlayDiag: 9 funções emitiram; falhas de Log, View, insets e arredondamento não escaparam")
}
