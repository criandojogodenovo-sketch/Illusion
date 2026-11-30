package vv.goni.editor

internal data class ViewportTouchRect(val x: Int, val y: Int, val w: Int, val h: Int)

internal enum class ViewportTouchAction(val command: String) {
    Down("touchDown"), Move("touchMove"), Up("touchUp"), Cancel("touchCancel"),
}

internal data class ViewportTouch(
    val id: Long, val slot: Int, val action: ViewportTouchAction,
    val localX: Float, val localY: Float, val surfaceX: Float, val surfaceY: Float,
)

/** Maps independently hit-tested Compose pointer IDs to unique native slots. */
internal class ViewportTouchTracker(private val capacity: Int = 8) {
    private val active = mutableMapOf<Long, ViewportTouch>()

    fun change(
        id: Long, wasDown: Boolean, isDown: Boolean, consumed: Boolean,
        x: Float, y: Float, rect: ViewportTouchRect?,
    ): ViewportTouch? {
        val previous = active[id]
        if (previous != null && (consumed || rect == null || !x.isFinite() || !y.isFinite())) {
            active.remove(id)
            return previous.copy(action = ViewportTouchAction.Cancel)
        }
        if (consumed || rect == null || !x.isFinite() || !y.isFinite()) return null
        val slot = previous?.slot ?: run {
            // A pointer whose down was never delivered cannot join via a move.
            if (wasDown || !isDown || x < 0f || y < 0f || x >= rect.w || y >= rect.h) return null
            (0 until capacity).firstOrNull { slot -> active.values.none { it.slot == slot } }
                ?: return null
        }
        val action = when {
            previous == null -> ViewportTouchAction.Down
            !isDown -> ViewportTouchAction.Up
            else -> ViewportTouchAction.Move
        }
        val touch = ViewportTouch(id, slot, action, x, y, rect.x + x, rect.y + y)
        if (action == ViewportTouchAction.Up) active.remove(id) else active[id] = touch
        if (action == ViewportTouchAction.Move && previous != null && touch.surfaceX == previous.surfaceX &&
            touch.surfaceY == previous.surfaceY) return null
        return touch
    }

    fun cancelAll(): List<ViewportTouch> = active.values.map { it.copy(action = ViewportTouchAction.Cancel) }
        .also { active.clear() }
}
