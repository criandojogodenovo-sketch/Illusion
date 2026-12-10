package vv.goni.editor

internal data class EditorHeightBudget(val toolbar: Int, val status: Int, val viewport: Int)

/** 1.2.28 (R-086 · o print do dono 1.2.27): o orçamento do separador
 * CONSOLA aberto — a pega (10dp) + a fila (30dp) + o filtro (~52dp) +
 * 6 LINHAS de log (~108dp) ≈ 204dp. O pedido do dono no hotfix: «a
 * Consola mostra ≥6 linhas (altura mínima)» — no C33 paisagem o chão
 * de sempre (126dp) dava ~2 linhas com o filtro a comer o resto. */
internal const val CONSOLE_DOCK_MIN_DP = 204f

/** 1.2.29 (o print do dono: os painéis de baixo CORTADOS a 1600×720 px
 * / 800×360 dp): o CHROME do dock aberto — a pega (12dp) + a fila de
 * separadores (30dp). O chão do dock passa a garantir o CONTEÚDO (o
 * chão de sempre passava a valer para o dock INTEIRO e o chrome comia
 * 42dp dele: a 800×360 o corpo útil do separador ficava em ~84dp ≈
 * 1-2 linhas — o MESMO sintoma do print 1.2.19). */
internal const val DOCK_CHROME_DP = 42f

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
 * RESTANTES separadores seguem o clamp de sempre byte a byte.
 *
 * 1.2.29 — O CHÃO PASSA A SER DO CONTEÚDO: o chão de sempre (35% do
 * ecrã) soma o CHROME (DOCK_CHROME_DP) — o corpo do separador é que
 * garante as linhas, não a moldura. Nos ecrãs GRANDES nada muda (o
 * teto de 50% do corpo continua a mandar); a 800×360 o conteúdo sobe
 * de ~84dp para ~126dp (+50%) e o teto CEDE ao chão até aos 80% do
 * corpo (o MESMO precedente da Consola da 1.2.28 — painel de baixo é
 * de LER, o dock recolhe-se a um toque). */
internal fun dockClamp(
    bodyDp: Float,
    screenDp: Float,
    console: Boolean = false,
): ClosedFloatingPointRange<Float> {
    val contentFloor = maxOf(96f, screenDp * 0.35f) + DOCK_CHROME_DP
    val min = if (console) maxOf(contentFloor, CONSOLE_DOCK_MIN_DP) else contentFloor
    val max = maxOf(bodyDp * 0.50f, min).coerceAtMost(bodyDp * 0.80f)
    return min.coerceAtMost(max)..max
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

// ---------------------------------------------------------------------------
// 1.2.29 — A JANELA DE PLAY SOBREPOSTA (o pedido do dono: o Play abre o
// jogo NUMA JANELA por cima do editor; o editor por baixo fica PAUSADO;
// o Stop repõe TUDO). A matemática PURA vive AQUI (o molde do dockClamp
// — o EditorHeightBudgetTest aferra no CI; o ESPELHO C++ é o
// ui/PlayWindow.h pinado pelo harness: os dois lados têm de bater certo).
// ---------------------------------------------------------------------------

/** A tabela das proporções (o rótulo é o contrato da bridge; a UI NUNCA
 * inventa valores — «auto» = o ecrã inteiro, o comportamento de sempre). */
internal val PLAY_ASPECTS = listOf("auto", "4:3", "16:9", "18:9", "1:1")

internal fun playAspectValue(label: String): Float = when (label) {
    "4:3" -> 4f / 3f
    "16:9" -> 16f / 9f
    "18:9" -> 2f
    "1:1" -> 1f
    else -> 0f   // «auto» e desconhecidos
}

/** O maior rect com a proporção pedida dentro da área útil (dp). O
 * ESPHELHO exato do playwin::fit do C++ (a janela publicada à engine TEM
 * a proporção das Definições do Projecto — o pin do harness cruza os
 * dois). aspect <= 0 («auto») = a área útil inteira. */
internal fun playWindowFit(aspect: Float, availW: Float, availH: Float): WorkspaceSize {
    val aw = availW.coerceAtLeast(0f)
    val ah = availH.coerceAtLeast(0f)
    if (aspect <= 0f || aw <= 1f || ah <= 1f) return WorkspaceSize(aw, ah)
    var w = aw
    var h = w / aspect
    if (h > ah) {
        h = ah
        w = h * aspect
    }
    return WorkspaceSize(w, h)
}
