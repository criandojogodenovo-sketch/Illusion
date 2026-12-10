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
    //
    // 1.2.29 (o print do dono: os painéis CORTADOS a 1600×720/800×360):
    // o CHÃO passou a ser do CONTEÚDO — o chrome (DOCK_CHROME_DP=42:
    // a pega 12 + a fila 30) SOMA ao chão de sempre e o teto CEDE ao
    // chão até aos 80% do corpo (o precedente da Consola da 1.2.28): a
    // 800×360 o CORPO do separador sobe de ~84dp para ~126dp (+50%);
    // nos ecrãs GRANDES o teto de 50% do corpo continua a mandar.
    val c33Dock = dockClamp(292f, 360f)
    check(kotlin.math.abs(c33Dock.start - 168f) < 0.01f)   // 35% do ecrã + o chrome 42
    check(kotlin.math.abs(c33Dock.endInclusive - 168f) < 0.01f)   // o teto Cede ao chão (≤80% do corpo)
    // o CORPO do separador (o dock menos o chrome) honra os 35% do ecrã
    check(c33Dock.start - DOCK_CHROME_DP >= 360f * 0.35f - 0.01f)
    // o CHÃO de 96dp de CONTEÚDO de sempre sobrevive nos ecrãs baixos
    check(dockClamp(200f, 240f).start == 96f + DOCK_CHROME_DP)
    // o TETO nunca deixa a viewport < 20% do corpo (o ceder dos 80% — o
    // espaço 3D é sagrado) e a faixa é válida em QUALQUER par de entradas
    for (body in 40..700 step 20) for (screen in 40..900 step 20) {
        val c = dockClamp(body.toFloat(), screen.toFloat())
        check(c.start <= c.endInclusive)
        check(body - c.endInclusive >= body * 0.2f - 0.01f)
        check(c.endInclusive <= body * 0.80f + 0.01f)
        // o CONTEÚDO nunca é negativo nos corpos REAIS (nos degenerados
        // < 80dp o próprio teto dos 80% já é menor que o chrome — a
        // defesa de sempre: a faixa continua válida)
        if (body >= 80) {
            check(c.start >= DOCK_CHROME_DP)
        }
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
    // os ecrãs generosos: a Consola volta a ser RESIZÁVEL (o teto 50% do
    // corpo supera o chão); o chão da Consola é o MAIOR entre as 6
    // linhas (204) e o chão de CONTEÚDO de sempre (35% do ecrã + chrome)
    val larga = dockClamp(500f, 568f, console = true)
    check(kotlin.math.abs(larga.start - 240.8f) < 0.01f)   // max(204, 198.8+42)
    check(kotlin.math.abs(larga.endInclusive - 250f) < 0.01f)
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
    // -----------------------------------------------------------------
    // 1.2.29 — A JANELA DE PLAY SOBREPOSTA (o pedido do dono): o FIT da
    // proporção (o espelho do playwin::fit do C++ — os DOIS lados têm
    // de bater certo; o harness c33_virtual cruza com o pin lá)
    // -----------------------------------------------------------------
    // «auto»: a área útil inteira
    check(playWindowFit(0f, 768f, 260f) == WorkspaceSize(768f, 260f))
    // 16:9 num corpo paisagem: a ALTURA manda (460×260 aprox.) — o
    // RÁCIO é o invariante (o WYSIWYG do palco do Canva)
    val fit169 = playWindowFit(16f / 9f, 768f, 260f)
    check(kotlin.math.abs(fit169.width / fit169.height - 16f / 9f) < 0.001f)
    check(fit169.width <= 768f + 0.01f && fit169.height <= 260f + 0.01f)
    // a 1:1 num corpo RETRATO: limitado pela LARGURA
    val fit11 = playWindowFit(1f, 260f, 768f)
    check(kotlin.math.abs(fit11.width - 260f) < 0.01f &&
          kotlin.math.abs(fit11.height - 260f) < 0.01f)
    // 18:9 (2.0) num corpo paisagem C33: a altura manda
    val fit189 = playWindowFit(2f, 768f, 260f)
    check(kotlin.math.abs(fit189.height - 260f) < 0.01f &&
          kotlin.math.abs(fit189.width - 520f) < 0.01f)
    // as defesas: áreas degeneradas e aspecto lixo → a área útil (auto)
    check(playWindowFit(-1f, 100f, 50f) == WorkspaceSize(100f, 50f))
    check(playWindowFit(16f / 9f, 0f, 0f) == WorkspaceSize(0f, 0f))
    check(playWindowFit(16f / 9f, -50f, -50f) == WorkspaceSize(0f, 0f))
    // o RÁCIO mantém-se em QUALQUER par (o invariante do WYSIWYG — o
    // palco do Canva usa o MESMO fit)
    for (aw in 40..1000 step 40) for (ah in 40..500 step 20) {
        for (aspect in listOf(4f / 3f, 16f / 9f, 2f, 1f)) {
            val fit = playWindowFit(aspect, aw.toFloat(), ah.toFloat())
            check(fit.width <= aw + 0.01f && fit.height <= ah + 0.01f)
            if (fit.width > 1f && fit.height > 1f) {
                check(kotlin.math.abs(fit.width / fit.height - aspect) < 0.001f)
            }
        }
    }
    // a tabela dos rótulos (o contrato da bridge — a UI NUNCA inventa)
    check(PLAY_ASPECTS == listOf("auto", "4:3", "16:9", "18:9", "1:1"))
    check(playAspectValue("auto") == 0f)
    check(playAspectValue("16:9") == 16f / 9f)
    check(playAspectValue("4:3") == 4f / 3f)
    check(playAspectValue("18:9") == 2f)
    check(playAspectValue("1:1") == 1f)
    check(playAspectValue("21:9") == 0f)   // fora da tabela = auto
    println("Altura: viewport independente, janelas no limite e o Assets/Consola no dock")
}
