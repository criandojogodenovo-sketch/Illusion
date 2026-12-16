package vv.goni.editor

/**
 * 1.3.8 (F1 · ESTUDO-UI-CANVA §3.1-13) — os handles do uiTree SEM
 * COLISÃO. A causa provada do print «2.º elemento em conflito»: a bridge
 * publicava os handles como NUMBER (Json.h:366 — jnum com %.9g) e o
 * arredondamento COLIDIA os slots vizinhos — a geração 1, slots 0..5,
 * viravam TODOS 4294967300 no Kotlin ⇒ dois elementos acesos como
 * «seleccionados» (dois quadros, dois conjuntos de pegas, o «nome» a
 * apontar ao primeiro — UiWorkspace.kt:1013-1035 do estudo). O fix é o
 * MESMO da hierarquia/inspector: a STRING exacta (handleJson na bridge —
 * EditorBridge.cpp:212-215) e o TicHandleWire.decode deste lado.
 *
 * O contrato provado AQUI (o arame, sem Android):
 *   · a COLISÃO do %.9g é real: os 6 handles distintos da geração 1
 *     arredondam TODOS a 4294967300 no formato antigo;
 *   · a STRING exacta faz a ida-e-volta SEM colisão (6 dos 6 distintos);
 *   · o guard rejeita o repetido — mesmo que um número arredondado
 *     escapasse para o fio, UM só item nasce (nunca dois acesos).
 */
internal fun exerciseUiTreeHandles() {
    // A COLISÃO PROVADA: geração 1, slots 0..5 (o print do dono nasceu
    // destes handles — dois elementos criados seguidos)
    val handles = (0..5).map { slot -> (1L shl 32) or slot.toLong() }
    check(handles.toSet().size == 6) { "os 6 handles têm de ser distintos" }

    // o formato ANTIGO (o jnum %.9g da Json.h:366): os 6 TODOS viram
    // 4294967300 — dois elementos vizinhos acendiam «em conflito»
    val rounded = handles.map { h ->
        String.format("%.9g", h.toDouble()).toDouble().toLong()
    }
    check(rounded.toSet() == setOf(4294967300L)) {
        "a colisão do %.9g deixou de se reproduzir: $rounded"
    }

    // A STRING EXACTA: ida-e-volta SEM colisão (o fix da bridge — o
    // handleJson em vez do jnum; o encode NUNCA produz «e» nem «.»)
    val onWire = handles.map { TicHandleWire.encode(it) }
    check(onWire.zip(handles).all { (w, h) ->
        TicHandleWire.decode(w) == h
    }) { "a ida-e-volta da string exacta perdeu um handle" }
    check(onWire.all { it.none { c -> c == 'e' || c == '.' || c == '+' } }) {
        "o fio tem de ser DÍGITOS puros (o %.9g de novo?)"
    }
    val back = onWire.mapNotNull { TicHandleWire.decode(it) }
    check(back.toSet().size == 6) { "a string exacta ainda colide" }

    // o GUARD: os 6 pela string entram TODOS; o ARREDONDADO repetido só o
    // 1.º passa (o «2.º em conflito» morre mesmo que um número escape)
    val guard = HierarchyHandleGuard()
    check(handles.mapNotNull { guard.accept(TicHandleWire.encode(it)) }.size == 6) {
        "o guard rejeitou um handle VÁLIDO do uiTree"
    }
    val guardRounded = HierarchyHandleGuard()
    check(listOf(4294967300L, 4294967300L, 4294967300L)
        .mapNotNull { guardRounded.accept(it) } == listOf(4294967300L)) {
        "o guard deixou passar o handle colidido mais que uma vez"
    }

    // o ROOT do uiTree também viaja pelo MESMO arame (a bridge publica
    // handleJson(tv.root) — nunca o jnum)
    val root = (1L shl 32) or 0L
    check(TicHandleWire.decode(TicHandleWire.encode(root)) == root)

    // VÁRIAS GERAÇÕES: a 2.ª geração (slots 0..5) NÃO colide com a 1.ª
    // nem consigo (o arame exacto aguenta as gerações a rodar — o slot
    // volta a usar-se e o handle NOVO é OUTRO)
    val gen2 = (0..5).map { slot -> (2L shl 32) or slot.toLong() }
    check(gen2.mapNotNull { TicHandleWire.decode(TicHandleWire.encode(it)) }
        .toSet().size == 6) { "a 2.ª geração colide consigo" }
    check((handles + gen2).map { TicHandleWire.encode(it) }.toSet().size == 12) {
        "as duas gerações colidem entre si"
    }

    println("UiTreeHandles: 12 handles de 2 gerações SEM colisão (a string exacta; o %.9g colidia)")
}
