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
    // 1.2.21 (Bloco B · o print do C33 1.2.19: «Animação/Assets/Áudio
    // mostram 1-2 linhas»): o CLAMP do dock — o CHÃO ≥35% do ECRÃ ÚTIL e
    // o TETO 50% do corpo PARA TODOS os separadores. No C33 (corpo 292dp
    // · ecrã útil 360dp) o ANTES dava max ~102dp (~35% do corpo) e a
    // fila+pega comiam 40dp → 1-2 linhas de conteúdo; o AGORA dá
    // 126..146dp (4+ linhas úteis com a mesma chrome)
    val c33Dock = dockClamp(292f, 360f)
    check(kotlin.math.abs(c33Dock.start - 126f) < 0.01f)   // 35% do ecrã útil
    check(kotlin.math.abs(c33Dock.endInclusive - 146f) < 0.01f)   // 50% do corpo
    // o CHÃO de 96dp de sempre sobrevive nos ecrãs baixos
    check(dockClamp(200f, 240f).start == 96f)
    // o TETO nunca deixa a viewport < 50% do corpo (o invariante 1.2.16)
    // — a relação REAL: o ecrã útil = corpo + 68dp (a toolbar 46 + o
    // estado 22); NOS ECRÃS MUITO BAIXOS o chão CEDE (o espaço 3D é sagrado)
    for (body in 40..700 step 20) {
        val c = dockClamp(body.toFloat(), (body + 68).toFloat())
        check(c.start <= c.endInclusive)
        check(body - c.endInclusive >= body * 0.5f - 0.01f)
        if (body >= 280f) {
            // os ecrãs comuns (o C33 incluído): o chão HONRA os 35% do ecrã
            check(c.start >= (body + 68) * 0.35f - 0.01f)
        }
    }
    // combinações ARBITRÁRIAS (as defesas): a faixa é válida E o teto
    // honra a viewport em QUALQUER par de entradas
    for (body in 40..700 step 20) for (screen in 40..900 step 20) {
        val c = dockClamp(body.toFloat(), screen.toFloat())
        check(c.start <= c.endInclusive)
        check(body - c.endInclusive >= body * 0.5f - 0.01f)
    }
    // 1.2.28 (R-086 · o pedido do dono no hotfix: «a Consola mostra ≥6
    // linhas»): o separador CONSOLA ganha o CHÃO das 6 linhas
    // (CONSOLE_DOCK_MIN_DP) — no C33 paisagem (corpo 292 · ecrã 360) o
    // dock da Consola fica FIXO a 204dp (o filtro + 6 linhas cabem); os
    // RESTANTES separadores seguem o clamp de sempre (126..146)
    val c33Console = dockClamp(292f, 360f, console = true)
    check(kotlin.math.abs(c33Console.start - CONSOLE_DOCK_MIN_DP) < 0.01f)
    check(kotlin.math.abs(c33Console.endInclusive - CONSOLE_DOCK_MIN_DP) < 0.01f)
    check(c33Console.start >= 204f)   // as 6 LINHAS garantidas
    // os ecrãs generosos: a Consola volta a ser RESIZÁVEL (o teto 50%
    // do corpo supera o chão das 6 linhas)
    val larga = dockClamp(500f, 568f, console = true)
    check(larga.start == CONSOLE_DOCK_MIN_DP && larga.endInclusive == 250f)
    // os ecrãs MUITO baixos: o chão CEDE ao teto dos 80% do corpo (o 3D
    // nunca desaparece — a mesma honra dos outros separadores)
    for (body in 40..700 step 20) for (screen in 40..900 step 20) {
        val c = dockClamp(body.toFloat(), screen.toFloat(), console = true)
        check(c.start <= c.endInclusive)
        check(c.endInclusive <= body * 0.80f + 0.01f)
    }
    val c33 = WorkspaceSize(800f, 360f)
    for (window in WorkspaceWindow.entries.filter { it != WorkspaceWindow.NONE }) {
        val normal = workspaceSize(window, c33)
        check(kotlin.math.abs(normal.height - 288f) < .01f)
    }
    check(workspaceSize(WorkspaceWindow.INSPECTOR, c33).width > 500f)
    check(workspaceSize(WorkspaceWindow.ANIMATION, c33).width in 500f..800f)
    // 1.2.23 (Bloco D · o print 1.2.19 «o áudio sem janela própria»): a
    // janela de ÁUDIO — o MESMO corpo da aba do dock em GRANDE (a MESMA
    // medida da Animação; no C33 736dp de largura útil)
    check(workspaceSize(WorkspaceWindow.AUDIO, c33).width in 500f..900f)
    // 1.2.17 (Bloco E): o Assets e a Consola SAÍRAM das janelas flutuantes
    // — vivem no DOCK INFERIOR (o enum não os lista MAIS; o checape do loop
    // acima cobre as que ficaram: Animação, Inspector e Áudio)
    for (w in 0..1000 step 25) for (h in 0..500 step 10) for (window in WorkspaceWindow.entries) {
        val measured = workspaceSize(window, WorkspaceSize(w.toFloat(), h.toFloat()))
        check(measured.width in 0f..w.toFloat() && measured.height in 0f..h.toFloat())
    }
    println("Altura: viewport independente, janelas no limite e o Assets/Consola no dock")
}
