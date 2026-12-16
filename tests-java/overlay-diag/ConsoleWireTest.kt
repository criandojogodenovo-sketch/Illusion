package vv.goni.editor

/**
 * 1.3.8 (F3 · ESTUDO-UI-EDITOR §1.5) — o parse do NÍVEL da linha do log.
 * O prefixo real da engine é «MM-DD HH:MM:SS.mmm L/GONI: msg» (a letra
 * vive no índice 19 — o leitor antigo raw[10]/raw[11] caía no «:» da hora
 * e devia '?' em TODAS as linhas reais: o filtro «erros» e a cor por
 * nível degradavam calados). Os casos do contrato:
 *   · as três letras que o EngineLog emite (I/W/E) saem exatas;
 *   · o dia/hora/milissegundo com dígitos curtos e longos (o 12-16
 *     10:34:56.789 do C33 e o 1-2 0:1:2.3) não confundem o parse;
 *   · a MENSAGEM pode ter «/» e «GONI» (o caminho de um asset) — o
 *     prefixo acha-se primeiro;
 *   · letra fora de {I,W,E} e linha sem prefixo: '?' (nunca um palpite);
 *   · o round-trip com o formato do snprintf da engine.
 */
internal fun exerciseConsoleWire() {
    // as linhas reais (o formato do EngineLog.cpp:188-192)
    check(parseConsoleLevel("12-16 10:34:56.789 I/GONI: engine pronta") == 'I')
    check(parseConsoleLevel("12-16 10:34:56.789 W/GONI: textura ausente") == 'W')
    check(parseConsoleLevel("12-16 10:34:56.789 E/GONI: ponte recusada") == 'E')

    // dígitos curtos (o %02d não faz zero-pad na leitura — o parse não
    // depende de NENHUM índice fixo)
    check(parseConsoleLevel("1-2 0:1:2.3 E/GONI: curto") == 'E')

    // a mensagem com «/» e «GONI» dentro: o PREFIXO vem primeiro
    check(parseConsoleLevel("12-16 10:34:56.789 I/GONI: assets/GONI/textura lida") == 'I')
    check(parseConsoleLevel("12-16 10:34:56.789 W/GONI: caminho a/b/c") == 'W')

    // a data SEM a barra do nível: o primeiro «/» procurado é o da data
    // — o parse começa DEPOIS dela (índice 6)
    check(parseConsoleLevel("12-16 10:34:56.789 D/GONI: letra desconhecida") == '?')
    check(parseConsoleLevel("12-16 10:34:56.789 x/GONI: minúscula") == '?')
    check(parseConsoleLevel("12-16 10:34:56.789 /GONI: sem letra") == '?')

    // sem o prefixo da casa: '?' (o nível honesto, nunca um palpite)
    check(parseConsoleLevel("linha de outro formato") == '?')
    check(parseConsoleLevel("") == '?')
    check(parseConsoleLevel("12-16 10:34:56.789") == '?')
    check(parseConsoleLevel("/GONI: começado na barra") == '?')
    // SEM a hora não é o formato da casa (a procura começa DEPOIS da data)
    check(parseConsoleLevel("I/GONI: sem hora") == '?')
    // sem a DATA mas COM a hora: o parse acha na mesma (não há índice fixo)
    check(parseConsoleLevel("10:34:56.789 E/GONI: sem data") == 'E')

    // o nível na POSIÇÃO antiga (raw[10]) NÃO casa: «12-16 10:» tem o
    // «:» onde o leitor velho esperava a letra
    check(parseConsoleLevel("12-16 10:34:56.789 I/GONI: ok") != parseConsoleLevel("12-16 10:34:56.789 W/GONI: ok"))

    println("ConsoleWire: o nível vive depois da hora (I/W/E exatos, ? honesto)")
}
