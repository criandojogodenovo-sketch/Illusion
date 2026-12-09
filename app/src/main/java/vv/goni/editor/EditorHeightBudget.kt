package vv.goni.editor

internal data class EditorHeightBudget(val toolbar: Int, val status: Int, val viewport: Int)

/** 1.2.28 (R-086 · o print do dono 1.2.27): o orçamento do separador
 * CONSOLA aberto — a pega (10dp) + a fila (30dp) + o filtro (~52dp) +
 * 6 LINHAS de log (~108dp) ≈ 204dp. O pedido do dono no hotfix: «a
 * Consola mostra ≥6 linhas (altura mínima)» — no C33 paisagem o chão
 * de sempre (126dp) dava ~2 linhas com o filtro a comer o resto. */
internal const val CONSOLE_DOCK_MIN_DP = 204f

/** 1.2.21 (Bloco B · o print do C33 1.2.19: «Animação/Assets/Áudio
 * mostram 1-2 linhas»): o CLAMP da altura do DOCK inferior (a pega e a
 * altura aplicada consomem ESTA função — a MESMA fonte).
 *
 * O TETO: 50% do CORPO para TODOS os separadores (a viewport fica SEMPRE
 * com ≥50% do corpo — o invariante da 1.2.16; os «outros» separadores
 * ganham o que a Animação já tinha: o teto antigo ~35% do corpo dava
 * ~102dp no C33 ≈ 1-2 linhas de conteúdo com a fila+pega a comer 40dp).
 *
 * O CHÃO: ≥35% do ECRÃ ÚTIL (no C33 ≈ 126dp ≈ 4+ linhas; o piso de 96dp
 * de sempre sobrevive nos ecrãs baixos) — mas NUNCA acima do TETO: nos
 * ecrãs MUITO baixos o chão CEDE ao invariante da viewport (o espaço 3D
 * é sagrado, a regra da casa).
 *
 * 1.2.28 (R-086): o separador CONSOLA (`console = true`) ganha o CHÃO
 * das 6 LINHAS (CONSOLE_DOCK_MIN_DP — o pedido do dono no hotfix) e o
 * teto CEDE a esse chão até aos 80% do corpo (o teto das janelas
 * flutuantes da casa): a leitura do LOG é o diagnóstico do boot — o
 * dono ABRE a Consola para LER, o dock recolhe-se a um toque; os
 * RESTANTES separadores seguem o clamp de sempre byte a byte. */
internal fun dockClamp(
    bodyDp: Float,
    screenDp: Float,
    console: Boolean = false,
): ClosedFloatingPointRange<Float> {
    val max = if (console) {
        maxOf(bodyDp * 0.50f, CONSOLE_DOCK_MIN_DP).coerceAtMost(bodyDp * 0.80f)
    } else {
        bodyDp * 0.50f
    }
    val base = maxOf(96f, screenDp * 0.35f)
    val min = (if (console) maxOf(base, CONSOLE_DOCK_MIN_DP) else base)
        .coerceAtMost(max)
    return min..max
}

// 1.2.17 (Bloco E · a fase de paridade): o Assets e a Consola VIVEM NO
// DOCK INFERIOR (os separadores do EditorOverlay — nunca mais janelas
// flutuantes que tapam a viewport); o enum fica só com as janelas que
// PRECISAM de altura quase inteira — a Animação expandida (a timeline
// pede espaço) e o Inspector aberto (o «expandir» do painel dokado).
enum class WorkspaceWindow { NONE, ANIMATION, INSPECTOR, AUDIO }

/** Physical pixels after safe insets. Round the cap down and the viewport floor up. */
internal fun editorHeightBudget(
    useful: Int, toolbarPreferred: Int, statusPreferred: Int,
): EditorHeightBudget {
    val height = useful.coerceAtLeast(0)
    val minViewport = ((height.toLong() * 45 + 99) / 100).toInt()
    val toolbar = toolbarPreferred.coerceIn(0, height - minViewport)
    val status = statusPreferred.coerceIn(0, height - minViewport - toolbar)
    return EditorHeightBudget(toolbar, status, height - toolbar - status)
}

internal data class WorkspaceSize(val width: Float, val height: Float)

private const val FLOATING_HEIGHT_PERCENT = 80

internal data class EditorFloatingBounds(val clearance: Int, val sheetMax: Int)

/** Physical pixels of a fitted dialog window, independent of viewport layout. */
internal fun editorFloatingBounds(useful: Int, toolbar: Int): EditorFloatingBounds {
    val height = useful.coerceAtLeast(0)
    val clearance = toolbar.coerceIn(0, height)
    val sheetMax = minOf(height - clearance, (height.toLong() * FLOATING_HEIGHT_PERCENT / 100).toInt())
    return EditorFloatingBounds(clearance, sheetMax)
}

/** Window dimensions in dp. These never participate in the viewport budget. */
internal fun workspaceSize(
    window: WorkspaceWindow, available: WorkspaceSize,
): WorkspaceSize {
    val w = available.width.coerceAtLeast(0f)
    val maxH = available.height.coerceAtLeast(0f) * (FLOATING_HEIGHT_PERCENT / 100f)
    return when (window) {
        WorkspaceWindow.NONE -> WorkspaceSize(0f, 0f)
        WorkspaceWindow.ANIMATION -> WorkspaceSize(minOf(900f, w * .92f), maxH)
        WorkspaceWindow.INSPECTOR -> WorkspaceSize(minOf(720f, w * .92f), maxH)
        // 1.2.23 (Bloco D · o print do dono 1.2.19: «o áudio sem janela
        // própria»): a janela do ÁUDIO (o MESMO corpo da aba do dock em
        // GRANDE — o import/pré-escuta/mixer com o espaço que o dock não dá)
        WorkspaceWindow.AUDIO -> WorkspaceSize(minOf(900f, w * .92f), maxH)
    }
}
