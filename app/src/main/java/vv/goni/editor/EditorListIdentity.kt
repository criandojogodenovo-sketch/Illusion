package vv.goni.editor

/** Handles are unsigned on the wire; Long preserves their bits on the UI side. */
internal object TicHandleWire {
    fun encode(handle: Long): String = handle.toULong().toString()

    fun decode(value: Any?): Long? = when (value) {
        is String -> value.takeIf { it.isNotEmpty() && it.all { c -> c in '0'..'9' } }
            ?.toULongOrNull()?.toLong()
        // Compatibility with old JSON integer tokens; do not accept rounded Double values.
        is Long -> value.takeIf { it in 0..9_007_199_254_740_991L }
        is Int -> value.toLong().takeIf { it >= 0 }
        else -> null
    }

    fun decodeLive(value: Any?): Long? = decode(value)?.takeIf {
        (it ushr 32) != 0L && (it and 0xffff_ffffL) != 0xffff_ffffL
    }
}

internal enum class EditorRowType(val prefix: String) {
    HierarchyChrome("hierarchy/chrome"), Tic("hierarchy/tic"),
    Asset("assets/project"), PublicAsset("assets/public"), Console("console/line"),
    PresetCategory("presets/category"), Preset("presets/item"),
    ComponentCategory("components/category"), Component("components/item"),
}

internal fun EditorRowType.key(id: String): String = "$prefix:$id"
internal fun EditorRowType.ticKey(handle: Long): String = key(TicHandleWire.encode(handle))

/** One guard for the whole tree, not one per parent. */
internal class HierarchyHandleGuard {
    private val seen = mutableSetOf<Long>()

    fun accept(value: Any?): Long? {
        val handle = TicHandleWire.decodeLive(value) ?: return null
        if (!seen.add(handle)) return null
        return handle
    }
}
