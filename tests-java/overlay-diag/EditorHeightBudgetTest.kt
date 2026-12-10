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
    // 1.2.30 (R-088 · o print do dono 1.2.29 — «a viewport fica numa
    // faixa de ~100px e a Hierarquia sem lista»): o clamp REFEITO — o
    // chão de 35% do ECRÃ MORRE (era a causa: no C33 o chão 161-204dp
    // PASSAVA o teto 136dp e o range DEGENERAVA num ponto fixo que
    // comia o corpo). AS REGRAS NOVAS: o TETO = corpo − 160dp (a
    // VIEWPORT MÍNIMA manda), capped a 80% do corpo; o CHÃO = 98dp
    // (o chrome 42 + 2 linhas 56); o chão da CONSOLA (204 · R-086)
    // CEDE quando não cabe; o DEFAULT = 38% do corpo.
    val c33Dock = dockClamp(292f, 360f)
    check(kotlin.math.abs(c33Dock.start - 98f) < 0.01f)   // o chão comum (chrome + 2 linhas)
    check(kotlin.math.abs(c33Dock.endInclusive - 132f) < 0.01f)   // 292 − 160 (a viewport mínima manda)
    // O INVARIANTE NOVO: o dock NUNCA deixa a viewport abaixo de 160dp
    check(292f - c33Dock.endInclusive >= VIEWPORT_MIN_DP - 0.01f)
    check(c33Dock.endInclusive <= 292f * 0.80f + 0.01f)   // o teto absoluto dos 80% segue
    // o DEFAULT de 38% CABE no range (a viewport fica com 62% ≥ 160)
    check(kotlin.math.abs(dockDefaultFor(292f) - 292f * 0.38f) < 0.01f)
    check(dockDefaultFor(292f) in c33Dock)
    check(dockApplied(-1f, 292f, false) == dockDefaultFor(292f))   // o sentinel → o default
    check(kotlin.math.abs(dockApplied(500f, 292f, false) - 132f) < 0.01f)   // o guardado CORTA no teto
    check(kotlin.math.abs(dockApplied(20f, 292f, false) - 98f) < 0.01f)     // ...e no chão
    // os corpos baixos: o chão CEDE ao teto (nunca o contrário — a
    // viewport é sagrada; a faixa continua VÁLIDA em QUALQUER entrada)
    for (body in 40..700 step 20) for (screen in 40..900 step 20) {
        val c = dockClamp(body.toFloat(), screen.toFloat())
        check(c.start <= c.endInclusive)
        check(body - c.endInclusive >= kotlin.math.min(body * 0.2f, VIEWPORT_MIN_DP) - 0.01f)
        check(c.endInclusive <= body * 0.80f + 0.01f)
        if (body >= 258) {   // cabe o chão COMUM + a viewport mínima
            check(c.start >= DOCK_CHROME_DP)
            check(body - c.endInclusive >= VIEWPORT_MIN_DP - 0.01f)
        }
    }
    // 1.2.28 (R-086 · o chão das 6 LINHAS da Consola) + 1.2.30 (o
    // CEDE): no C33 (corpo 292) o chão de 204 NÃO CABE sob o teto 132
    // → CEDE (a ordem nova: a viewport mínima manda; a leitura do log
    // recolhe-se a um toque); nos ecrãs ALTOS o 204 VIVE (corpo 500:
    // teto 340 ≥ 204 → a Consola é RESIZÁVEL com o chão das 6 linhas)
    val c33Console = dockClamp(292f, 360f, console = true)
    check(kotlin.math.abs(c33Console.start - 98f) < 0.01f)   // o 204 CEDE ao chão comum
    check(kotlin.math.abs(c33Console.endInclusive - 132f) < 0.01f)
    val larga = dockClamp(500f, 568f, console = true)
    check(kotlin.math.abs(larga.start - CONSOLE_DOCK_MIN_DP) < 0.01f)   // o 204 VIVE (cabe)
    check(kotlin.math.abs(larga.endInclusive - 340f) < 0.01f)   // 500 − 160
    // a Consola NUNCA quebra o invariante da viewport mínima
    for (body in 40..700 step 20) for (screen in 40..900 step 20) {
        val c = dockClamp(body.toFloat(), screen.toFloat(), console = true)
        check(c.start <= c.endInclusive)
        check(c.endInclusive <= body * 0.80f + 0.01f)
        if (body >= 258) {
            check(body - c.endInclusive >= VIEWPORT_MIN_DP - 0.01f)
        }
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
    // -----------------------------------------------------------------
    // 1.2.30 (R-088) — AS FAIXAS DO SCRIM da janela de Play (o espelho
    // do playwin::scrimBands do C++ — o pin AQUI cruza as duas margens
    // com os MESMOS números do test_fix1230)
    // -----------------------------------------------------------------
    // o caso do C33: as 4 faixas cobrem o ecrã MENOS o buraco
    val bandsC33 = playScrimBands(800f, 360f, 220f, 50f, 360f, 202.5f)
    check(bandsC33 != null && bandsC33.size == 16)
    if (bandsC33 != null) {
        var soma = 0f
        for (i in 0 until 4) {
            check(bandsC33[i * 4 + 2] >= 0f && bandsC33[i * 4 + 3] >= 0f)
            soma += bandsC33[i * 4 + 2] * bandsC33[i * 4 + 3]
        }
        check(kotlin.math.abs(soma - (800f * 360f - 360f * 202.5f)) < 1f)
        // NENHUMA faixa interseta o INTERIOR do buraco (o jogo vê-se)
        for (i in 0 until 4) {
            val x0 = bandsC33[i * 4]; val y0 = bandsC33[i * 4 + 1]
            val x1 = x0 + bandsC33[i * 4 + 2]; val y1 = y0 + bandsC33[i * 4 + 3]
            check(!(x0 < 220f + 360f && x1 > 220f && y0 < 50f + 202.5f && y1 > 50f))
        }
    }
    // o rect fora do ecrã é CLAMPADO; o buraco que engole o ecrã e o
    // rect degenerado devolvem null OU faixas zero (as defesas)
    check(playScrimBands(800f, 360f, 900f, 0f, 100f, 100f) == null)
    check(playScrimBands(800f, 360f, 0f, 0f, 800f, 360f) != null)
    check(playScrimBands(800f, 360f, Float.NaN, 0f, 100f, 100f) == null)
    check(playScrimBands(800f, 360f, 10f, 10f, 0f, 0f) == null)
    println("Altura: viewport independente, janelas no limite e o Assets/Consola no dock")
}
