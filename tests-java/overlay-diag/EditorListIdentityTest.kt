package vv.goni.editor

internal fun exerciseEditorListIdentity() {
    val guard = HierarchyHandleGuard()
    val wire = listOf("4294967299", "4294967300", "4294967301", "9007199254740993",
        "18446744073709551614")
    val handles = wire.map { checkNotNull(guard.accept(it)) }
    check(handles.map(TicHandleWire::encode) == wire)
    check(guard.accept("4294967300") == null) // second occurrence, even under a different parent
    check(guard.accept(4294967300L) == null)
    check(guard.accept("0") == null)
    check(guard.accept("4294967295") == null)
    check(guard.accept("18446744073709551615") == null) // reserved slot
    check(TicHandleWire.decode(0) == 0L) // selection / no parent
    check(TicHandleWire.decode(4294967300.0) == null)
    check(TicHandleWire.decode("18446744073709551616") == null)
    check(TicHandleWire.decode(" 4294967300") == null)
    check(TicHandleWire.decode("4.2949673e+09") == null)

    val chrome = listOf("header", "search", "empty").map(EditorRowType.HierarchyChrome::key)
    val ticKeys = handles.map(EditorRowType.Tic::ticKey)
    check((chrome + ticKeys).toSet().size == chrome.size + handles.size)
    check(handles.reversed().map(EditorRowType.Tic::ticKey) == ticKeys.reversed())
    check(EditorRowType.Tic.ticKey(4294967300L) != EditorRowType.Tic.ticKey(8589934596L))
    // Same identifier in different row kinds cannot collide (including category and item).
    val adversarialId = "4294967300"
    check(EditorRowType.entries.map { it.key(adversarialId) }.toSet().size == EditorRowType.entries.size)
    println("EditorListIdentity: u64 exato, duplicados rejeitados e chaves estáveis")
}
