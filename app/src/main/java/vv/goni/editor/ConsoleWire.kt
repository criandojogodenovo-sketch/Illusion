package vv.goni.editor

/**
 * 1.3.8 (F3 · ESTUDO-UI-EDITOR §1.5) — o nível REAL de uma linha do
 * engine.log. O formato da engine é «MM-DD HH:MM:SS.mmm L/GONI: msg»
 * (app/src/main/cpp/platform/EngineLog.cpp:188-192 — o nível vive DEPOIS
 * da hora, antes do «/GONI»); o leitor antigo usava o índice FIXO
 * raw[10]/raw[11], que cai NO MEIO da hora («:» do HH:MM) e devia '?' em
 * TODAS as linhas reais — o filtro «erros» da Consola e a cor por nível
 * (ConsolePanel.kt:129-134/259-263) degradavam calados.
 *
 * O parse é ROBUSTO e SEM índice fixo: procura DEPOIS da data a primeira
 * «X/GONI» com X em {I, W, E} (as letras que o EngineLog emite — info/
 * warn/error); a mensagem pode conter «/» e «GONI» que o prefixo já foi
 * achado primeiro. Linha sem o prefixo (ou com letra desconhecida):
 * '?' — o nível honesto de sempre, nunca um palpite.
 */
internal fun parseConsoleLevel(raw: String): Char {
    var slash = raw.indexOf('/', 6)   // 6 = a data «MM-DD » já passou
    while (slash > 0) {
        val letter = raw[slash - 1]
        if ((letter == 'I' || letter == 'W' || letter == 'E') &&
            raw.startsWith("GONI", slash + 1)
        ) {
            return letter
        }
        slash = raw.indexOf('/', slash + 1)
    }
    return '?'
}
