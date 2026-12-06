package vv.goni.editor

// ILLUSION 1.2.18 (a fase de paridade · Bloco F) — A MATEMÁTICA DA COR.
//
// O print do dono (C33 1.2.9): «os campos RGBA são GIGANTES e não há
// seletor de cor» — os 4 campos de texto cheios de largura morrem no
// SELETOR COMPACTO (a amostra + os sliders Matiz/Saturação/Luminosidade/
// Opacidade + o campo hex). As conversões vivem AQUI como FUNÇÕES PURAS
// (zero Compose, zero android) porque o gate test_overlay_diag.sh as
// compila e CORRE na JVM do CI — os pins aferram os round-trips.
//
// O ESPAÇO dos sliders é o sRGB de EXIBIÇÃO (o que o olho vê na amostra);
// a prop `linear` do protocolo (a 1.2.13) diz que a ENGINE guarda LINEAR
// — as duas portas (srgbToLinear/linearToSrgb) fazem a ponte com a
// curva sRGB exata (a peça a peça, a MESMA do ColorSpaces do Compose).
//
// Tudo CLAMPADO à gama [0,1] (a defesa de sempre — a UI nunca manda à
// engine um número fora da tabela de reflexão).

/** rgb (0..1) → [h 0..360, s 0..1, l 0..1] — o HSL clássico. */
internal fun rgbToHsl(r: Float, g: Float, b: Float): FloatArray {
    val cr = r.coerceIn(0f, 1f)
    val cg = g.coerceIn(0f, 1f)
    val cb = b.coerceIn(0f, 1f)
    val max = maxOf(cr, cg, cb)
    val min = minOf(cr, cg, cb)
    val l = (max + min) / 2f
    if (max == min) return floatArrayOf(0f, 0f, l)   // acinzentado: matiz irrelevante
    val d = max - min
    val s = if (l > 0.5f) d / (2f - max - min) else d / (max + min)
    val h = when (max) {
        cr -> ((cg - cb) / d + (if (cg < cb) 6f else 0f))
        cg -> ((cb - cr) / d + 2f)
        else -> ((cr - cg) / d + 4f)
    } * 60f
    return floatArrayOf(h, s, l)
}

/** [h 0..360, s 0..1, l 0..1] → rgb (0..1) — a inversa exata. */
internal fun hslToRgb(h: Float, s: Float, l: Float): FloatArray {
    val ch = ((h % 360f) + 360f) % 360f
    val cs = s.coerceIn(0f, 1f)
    val cl = l.coerceIn(0f, 1f)
    if (cs == 0f) return floatArrayOf(cl, cl, cl)   // sem saturação: o cinza
    val q = if (cl < 0.5f) cl * (1f + cs) else cl + cs - cl * cs
    val p = 2f * cl - q
    fun channel(tIn: Float): Float {
        var t = tIn
        if (t < 0f) t += 1f
        if (t > 1f) t -= 1f
        return when {
            t < 1f / 6f -> p + (q - p) * 6f * t
            t < 0.5f -> q
            t < 2f / 3f -> p + (q - p) * (2f / 3f - t) * 6f
            else -> p
        }
    }
    return floatArrayOf(
        channel(ch / 360f + 1f / 3f),
        channel(ch / 360f),
        channel(ch / 360f - 1f / 3f),
    ).map { it.coerceIn(0f, 1f) }.toFloatArray()
}

/** "#RRGGBB" | "#RRGGBBAA" (também sem #) → [r,g,b,a] 0..1; null = inválido. */
internal fun parseHexColor(text: String): FloatArray? {
    var t = text.trim()
    if (t.isEmpty()) return null
    if (t[0] == '#') t = t.substring(1)
    if (t.length != 6 && t.length != 8) return null
    val v = IntArray(t.length / 2)
    for (i in v.indices) {
        val hi = t[i * 2].digitToIntOrNull(16) ?: return null
        val lo = t[i * 2 + 1].digitToIntOrNull(16) ?: return null
        v[i] = hi * 16 + lo
    }
    return floatArrayOf(
        v[0] / 255f, v[1] / 255f, v[2] / 255f,
        if (v.size > 3) v[3] / 255f else 1f,
    )
}

/** [r,g,b,a] → "#RRGGBB" (a=1) ou "#RRGGBBAA" (a<1) — o campo compacto. */
internal fun formatHexColor(r: Float, g: Float, b: Float, a: Float): String {
    fun b2(c: Float): String {
        val v = (c.coerceIn(0f, 1f) * 255f + 0.5f).toInt().coerceIn(0, 255)
        return v.toString(16).padStart(2, '0').uppercase()
    }
    val alpha = a.coerceIn(0f, 1f)
    val body = b2(r) + b2(g) + b2(b)
    return if (alpha >= 0.999f) "#$body" else "#$body" + b2(alpha)
}

/** a curva sRGB EXATA (a peça a peço — a MESMA do ColorSpaces do Compose). */
internal fun srgbToLinear(c: Float): Float {
    val v = c.coerceIn(0f, 1f)
    return if (v <= 0.04045f) v / 12.92f
    else ((v + 0.055f) / 1.055f).pow2_2_4()
}

internal fun linearToSrgb(c: Float): Float {
    val v = c.coerceIn(0f, 1f)
    return if (v <= 0.0031308f) v * 12.92f
    else 1.055f * v.pow(1f / 2.4f) - 0.055f
}

// pow(x, 2.4) sem o import java.lang.Math na casa do gate (a JVM tem; o
// keep é só legibilidade — o nome diz a EXPOENTE da curva)
private fun Float.pow2_2_4(): Float = this.pow(2.4f)
private fun Float.pow(e: Float): Float = Math.pow(this.toDouble(), e.toDouble()).toFloat()
