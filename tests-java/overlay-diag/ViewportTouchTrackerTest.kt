package vv.goni.editor

internal fun exerciseTouchTracker() {
    val rect = ViewportTouchRect(404, 190, 720, 486)
    val track = ViewportTouchTracker()
    fun event(id: Long, before: Boolean, now: Boolean, x: Float, y: Float, consumed: Boolean = false) =
        track.change(id, before, now, consumed, x, y, rect)

    // A toolbar, drawers and points outside the viewport cannot start a gesture.
    check(event(90, false, true, 30f, 20f, consumed = true) == null)
    check(event(90, true, true, 30f, 20f) == null)
    check(event(91, false, true, 720f, 30f) == null)

    val first = event(44, false, true, 20f, 30f)!!
    check(first == ViewportTouch(44, 0, ViewportTouchAction.Down, 20f, 30f, 424f, 220f))
    check(event(44, true, true, 20f, 30f) == null)
    check(event(44, true, true, 32f, 30f)?.surfaceX == 436f) // horizontal orbit
    check(event(44, true, true, 32f, 49f)?.surfaceY == 239f) // vertical orbit
    val second = event(815, false, true, 80f, 49f)!!
    check(second.action == ViewportTouchAction.Down && second.slot == 1)
    val pinchA = event(44, true, true, 28f, 49f)!!
    val pinchB = event(815, true, true, 88f, 49f)!!
    check(pinchB.surfaceX - pinchA.surfaceX == 60f)
    val panA = event(44, true, true, 36f, 51f)!!
    val panB = event(815, true, true, 96f, 51f)!!
    check(panA.surfaceX - pinchA.surfaceX == 8f && panB.surfaceX - pinchB.surfaceX == 8f)
    val up = event(44, true, false, 38f, 53f)!!
    check(up.action == ViewportTouchAction.Up && up.slot == 0 && up.surfaceX == 442f)
    check(event(999, false, true, 80f, 49f)?.slot == 0)
    check(event(999, true, true, 81f, 50f, consumed = true)?.action == ViewportTouchAction.Cancel)
    check(track.cancelAll().single().let { it.id == 815L && it.action == ViewportTouchAction.Cancel })
    check(track.cancelAll().isEmpty())
    check(event(22, false, true, 22f, 40f)?.slot == 0)
    check(event(22, true, false, 22f, 40f)?.action == ViewportTouchAction.Up)
    println("ViewportTouch: x/y, dois ponteiros, Up/Cancel, slots e consumo verificados")
}
