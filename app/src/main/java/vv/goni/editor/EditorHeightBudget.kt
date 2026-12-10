package vv.goni.editor

internal data class EditorHeightBudget(val toolbar: Int, val status: Int, val viewport: Int)

/** 1.2.28 (R-086 · o print do dono 1.2.27): o chão da CONSOLA aberto —
 * a pega (10dp) + a fila (30dp) + o filtro (~52dp) + 6 LINHAS de log
 * (~108dp) ≈ 204dp. O pedido do dono no hotfix: «a Consola mostra ≥6
 * linhas (altura mínima)». 1.2.30: o chão SOBREVIVE só quando CABE sob o
 * teto (a viewport mínima manda — ver dockClamp). */
internal const val CONSOLE_DOCK_MIN_DP = 204f

/** 1.2.29 (o print do dono: os painéis de baixo CORTADOS a 1600×720 px
 * / 800×360 dp): o CHROME do dock aberto — a pega (12dp) + a fila de
 * separadores (30dp). */
internal const val DOCK_CHROME_DP = 42f

/** 1.2.30 (R-088 · o print do dono 1.2.29): A VIEWPORT MÍNIMA (a ordem
 * expressa: «viewport mínima de ~160dp») — o teto do dock nasce DELA
 * (corpo − 160); o espaço 3D é sagrado, a regra da casa. */
internal const val VIEWPORT_MIN_DP = 160f

/** 1.2.30 (R-088): O DEFAULT do dock = 38% do CORPO (a ordem expressa:
 * «~38% da altura por defeito» — no C33 ≈ 103dp com o corpo a 272dp;
 * a viewport fica com ~169dp ≥ 160). */
internal const val DOCK_DEFAULT_PCT = 0.38f

/** 1.2.30 (R-088): o DEFAULT do dock (dp) — o ESPELHO exato do
 * dockbudget::defaultFor do C++ (o harness cruza os dois). */
internal fun dockDefaultFor(bodyDp: Float): Float =
    if (bodyDp > 0f) bodyDp * DOCK_DEFAULT_PCT else 0f

/** 1.2.21 (Bloco B · o print do C33 1.2.19: «Animação/Assets/Áudio
 * mostram 1-2 linhas»): o CLAMP da altura do DOCK inferior (a pega e a
 * altura aplicada consomem ESTA função — a MESMA fonte).
 *
 * 1.2.30 (R-088 · O PRINT DO DONO 1.2.29 — «a viewport fica numa faixa
 * de ~100px e a Hierarquia sem lista»): o clamp ANTIGO tinha o CHÃO
 * ACIMA do TETO no C33 — o chão (35% do ecrã + chrome ≈ 161dp; a Consola
 * 204dp) PASSAVA o teto (50% do corpo ≈ 136dp) e o range DEGENERAVA num
 * ponto fixo: o dock comia o corpo (viewport ~68dp) e as colunas laterais
 * espremidas ficavam sem lista. AS REGRAS NOVAS:
 *   · o TETO = corpo − 160dp (a VIEWPORT MÍNIMA manda), limitado a 80%
 *     do corpo (o precedente das janelas fica nos ecrãs altos);
 *   · o CHÃO = chrome (42) + 2 linhas (56) = 98dp — o chão de 35% do
 *     ECRÃ MORRE (era metade da causa);
 *   · o CHÃO da CONSOLA (204 · R-086) sobrevive SÓ quando cabe sob o
 *     teto (corpo ≥ 364dp); no C33 CEDE à viewport mínima (a ordem
 *     nova é explícita; a leitura do log é o diagnóstico, o dock
 *     recolhe-se a um toque);
 *   · o chão Cede ao teto, nunca o contrário (a viewport é sagrada).
 * O ESPELHO C++ é o dockbudget::clamp do ui/DockBudget.h — o harness
 * pina os DOIS lados (o pin cruza-os). */
internal fun dockClamp(
    bodyDp: Float,
    @Suppress("UNUSED_PARAMETER") screenDp: Float = 0f,
    console: Boolean = false,
): ClosedFloatingPointRange<Float> {
    if (bodyDp <= 0f) return 0f..0f
    val max = minOf(bodyDp * 0.80f, bodyDp - VIEWPORT_MIN_DP).coerceAtLeast(0f)
    var min = if (console) maxOf(98f, CONSOLE_DOCK_MIN_DP) else 98f
    // o chão da Consola CEDE ao teto: tenta o chão COMUM (98) e, se nem
    // ele couber, o teto (a viewport é sagrada — o ESPELHO do C++)
    if (console && min > max) min = if (98f > max) max else 98f
    if (min > max) min = max
    return min..max
}

/** 1.2.30 (R-088): a ALTURA APLICADA do dock — o valor GRAVADO nas
 * definições (>= 0; -1 = «o dono ainda não escolheu») coerido ao range,
 * ou o DEFAULT. O ESPELHO do dockbudget::applied do C++. */
internal fun dockApplied(savedDp: Float, bodyDp: Float, console: Boolean): Float {
    val range = dockClamp(bodyDp, console = console)
    val base = if (savedDp >= 0f) savedDp else dockDefaultFor(bodyDp)
    return base.coerceIn(range.start, range.endInclusive)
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

/** 1.2.30 (R-088 · o print do dono 1.2.29): AS FAIXAS DO SCRIM da janela
 * de Play — o ESPELHO exato do playwin::scrimBands do C++ (o harness pina
 * os DOIS lados). O scrim que pausa o editor são 4 FAIXAS que cobrem o
 * ecrã MENOS o rect do buraco (o MESMO modelo das faixas de insets da
 * raiz: «pinta só as faixas; o centro revela a superfície nativa» — o
 * jogo da engine vê-se pelo buraco; o scrim de antes tapava TUDO e a
 * Column da janela pintava `panel` POR CIMA — o interior azul-escuro do
 * print).
 *
 * Devolve 16 floats (4 faixas × x,y,w,h — topo, fundo, esquerda,
 * direita) ou null quando o rect é degenerado/engole o ecrã (o chamador
 * pinta o scrim CHEIO: o Play clássico «auto» de ecrã inteiro). */
internal fun playScrimBands(
    screenW: Float, screenH: Float,
    holeX: Float, holeY: Float, holeW: Float, holeH: Float,
): FloatArray? {
    if (screenW < 2f || screenH < 2f ||
        !holeW.isFinite() || !holeH.isFinite() ||
        !holeX.isFinite() || !holeY.isFinite() || holeW < 1f || holeH < 1f
    ) return null
    var bx = holeX; var by = holeY; var bw = holeW; var bh = holeH
    if (bx < 0f) { bw += bx; bx = 0f }
    if (by < 0f) { bh += by; by = 0f }
    if (bx + bw > screenW) bw = screenW - bx
    if (by + bh > screenH) bh = screenH - by
    if (bw < 2f || bh < 2f) return null
    return floatArrayOf(
        0f, 0f, screenW, by,                                   // topo
        0f, by + bh, screenW, screenH - (by + bh),             // fundo
        0f, by, bx, bh,                                       // esquerda
        bx + bw, by, screenW - (bx + bw), bh,                  // direita
    )
}
