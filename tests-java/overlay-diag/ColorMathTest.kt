package vv.goni.editor

/**
 * 1.2.18 (a fase de paridade · Bloco F) — os pins da MATEMÁTICA DA COR
 * (o seletor compacto do Inspector): os round-trips HSL↔RGB, o hex
 * parse/format, a ponte linear↔sRGB e os CLAMPS de defesa. Corre na JVM
 * pelo gate test_overlay_diag.sh (o MESMO molde do EditorHeightBudgetTest).
 */
internal fun exerciseColorMath() {
    // ---- os casos CANÓNICOS (a tabela que o olho conhece) ------------------
    // vermelho puro: H=0 S=1 L=0.5
    run {
        val h = rgbToHsl(1f, 0f, 0f)
        check(kotlin.math.abs(h[0]) < .01f && kotlin.math.abs(h[1] - 1f) < .01f &&
            kotlin.math.abs(h[2] - 0.5f) < .01f)
        val r = hslToRgb(0f, 1f, 0.5f)
        check(kotlin.math.abs(r[0] - 1f) < .001f && r[1] < .001f && r[2] < .001f)
    }
    // verde puro: H=120
    run {
        val r = hslToRgb(120f, 1f, 0.5f)
        check(r[0] < .001f && kotlin.math.abs(r[1] - 1f) < .001f && r[2] < .001f)
    }
    // azul puro: H=240
    run {
        val r = hslToRgb(240f, 1f, 0.5f)
        check(r[0] < .001f && r[1] < .001f && kotlin.math.abs(r[2] - 1f) < .001f)
    }
    // branco/preto/cinza: S=0 em qualquer matiz
    check(hslToRgb(210f, 0f, 1f).all { kotlin.math.abs(it - 1f) < .001f })
    check(hslToRgb(210f, 0f, 0f).all { it < .001f })
    check(hslToRgb(210f, 0f, 0.5f).all { kotlin.math.abs(it - 0.5f) < .001f })

    // ---- os ROUND-TRIPS (o slider nunca perde a cor) -----------------------
    // NOTA: nos PÓLOS preto/branco (L=0/L=1) a saturação é IRRECUPERÁVEL por
    // definição (rgbToHsl de (0,0,0)/(1,1,1) devolve S=0) — os polos saem da
    // aferição do S/L como nos outros seletores da casa.
    for (h in 0..360 step 7) for (s in 0..10) for (l in 1..9) {
        val hs = h.toFloat(); val ss = s / 10f; val ls = l / 10f
        val rgb = hslToRgb(hs, ss, ls)
        val back = rgbToHsl(rgb[0], rgb[1], rgb[2])
        if (ss > 0.001f) {   // S=0: o matiz é irrelevante por definição
            val dh = kotlin.math.abs(((back[0] - hs + 180f) % 360f + 360f) % 360f - 180f)
            check(dh < 0.6f)
        }
        check(kotlin.math.abs(back[1] - ss) < 0.002f)
        check(kotlin.math.abs(back[2] - ls) < 0.002f)
    }
    // o ciclo do matiz: 360 == 0 (o slider dá a volta)
    check(hslToRgb(360f, 1f, 0.5f)[0] > 0.999f)
    check(hslToRgb(-120f, 1f, 0.5f).contentEquals(hslToRgb(240f, 1f, 0.5f)))

    // ---- o HEX (o campo compacto) ------------------------------------------
    val parsed = parseHexColor("#FF8040")
    check(parsed != null && parsed[0] > 0.999f &&
        kotlin.math.abs(parsed[1] - 0x80 / 255f) < .001f &&
        kotlin.math.abs(parsed[2] - 0x40 / 255f) < .001f && parsed[3] > 0.999f)
    val parsedA = parseHexColor("#FF804080")
    check(parsedA != null && kotlin.math.abs(parsedA[3] - 0x80 / 255f) < .001f)
    check(parseHexColor("FF8040") != null)          // sem # também serve
    check(parseHexColor("#FF80") == null)           // 4 dígitos: não
    check(parseHexColor("#GG8040") == null)         // não-hex: não
    check(parseHexColor("") == null && parseHexColor("  ") == null)
    // o format (a=1 omite o alfa; a<1 escreve #RRGGBBAA)
    check(formatHexColor(1f, 0f, 0f, 1f) == "#FF0000")
    check(formatHexColor(1f, 0.5019608f, 0.2509804f, 1f) == "#FF8040")
    check(formatHexColor(1f, 0f, 0f, 0.5019608f) == "#FF000080")
    // o round-trip do hex (o que o dono escreve é o que entra)
    run {
        val v = parseHexColor("#336699")!!
        val f = formatHexColor(v[0], v[1], v[2], v[3])
        check(f == "#336699")
    }
    // os CLAMPS (a defesa — nunca um byte fora da gama)
    check(formatHexColor(2f, -1f, 0.5f, 1f) == "#FF0080")
    check(hslToRgb(990f, 2f, 0.5f).all { it in 0f..1f })

    // ---- a PONTE LINEAR (a prop linear da 1.2.13) --------------------------
    check(srgbToLinear(0f) < 1e-6f && kotlin.math.abs(srgbToLinear(1f) - 1f) < 1e-6f)
    check(linearToSrgb(0f) < 1e-6f && kotlin.math.abs(linearToSrgb(1f) - 1f) < 1e-6f)
    // 0.5 sRGB ≈ 0.214 linear (a tabela clássica)
    check(kotlin.math.abs(srgbToLinear(0.5f) - 0.21404114f) < 0.0005f)
    // o round-trip pela curva (o slider ida-e-volta não derrete a cor)
    for (i in 0..64) {
        val c = i / 64f
        val back = linearToSrgb(srgbToLinear(c))
        check(kotlin.math.abs(back - c) < 0.0005f)
    }
    println("ColorMath: HSL↔RGB, hex, clamps e a ponte linear aferrados")
}
