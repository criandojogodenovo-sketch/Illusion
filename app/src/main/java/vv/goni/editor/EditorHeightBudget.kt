package vv.goni.editor

internal data class EditorHeightBudget(val toolbar: Int, val status: Int, val viewport: Int)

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
 * é sagrado, a regra da casa). */
internal fun dockClamp(bodyDp: Float, screenDp: Float): ClosedFloatingPointRange<Float> {
    val max = bodyDp * 0.50f
    val min = maxOf(96f, screenDp * 0.35f).coerceAtMost(max)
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
