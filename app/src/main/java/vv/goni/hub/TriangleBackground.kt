package vv.goni.hub

// ILLUSION REDESIGN UX/UI — O TRIÂNGULO ANIMADO DO HUB (a identidade 2.0).
//
// O briefing da identidade é EXPLÍCITO: «preservar o conceito triangular;
// NÃO utilizar um olho como símbolo; não substituir o triângulo por outro
// conceito». O olho hiper-realista da 1.2.0 sai de cena; a MARCA passa a
// ser o TRIÂNGULO — e a arquitectura de animação é a MESMA do olho que
// funcionou bem no C33 (a cláusula «avoid expensive per-frame bitmap
// generation» fica MELHOR: agora nem PNGs existem — o desenho é VECTORIAL
// num Canvas, com o Path do núcleo REUTILIZADO (reset+moveTo por draw) e
// os VÉRTICES em buffers pré-alocados (FASE 15 §3.4: a promessa «zero
// alocação por frame» é REAL — antes a triangleVertices() alojava 4
// FloatArray por frame); o loop escreve APENAS em FloatState lido na
// fase de desenho; zero recomposição, zero assets, APK mais leve).
//
// A ASSINATURA (as animações A..G do molde, adaptadas ao triângulo):
//   A. O ANEL ORBITAL — o contorno triangular EXTERNO roda LENTO
//      (0.40°/s: uma volta em 15 min — o motor está VIVO); o triângulo
//      da MARCA fica ERECTO (a identidade é estável — o que roda é a
//      órbita à volta).
//   B. O CONTRA-GIRO — o triângulo INTERNO roda em sentido oposto
//      (−1.3°/s): as duas profundidades em sentido inverso — a geometria
//      impossível que dá o nome à engine (a «ilusão»).
//   C. A PULSAÇÃO DO NÚCLEO — o triângulo cheio pequeno respira subtil
//      (±3%, dois harmónicos lentos — o coração do motor).
//   D. O CINTILAR OCASIONAL — as arestas ACORDAM em intervalos
//      IRREGULARES (3.5–7 s; o duplo em ~12% — nunca constante).
//   E. O PARALAXE — o toque (observado SEM consumir: os botões do hub
//      seguem a funcionar) e o GIROSCÓPIO quando o dedo está quieto
//      >1.5 s; os factores de profundidade: o fundo 5px, a marca 16px,
//      as partículas 24px — movimento CONTIDO.
//   F. AS PARTÍCULAS — 36 grãos de poeira de energia (posições
//      pré-alocadas, ZERO alocação por frame).
//   G. O HALO — um ÚNICO brilho radial subtil por trás (nada de blur por
//      frame; a luz serve a marca, não decora).
//
// O MODO DE MOVIMENTO REDUZIDO (a cláusula low-power): desenha o composto
// estático UMA vez (zero loop, zero sensores) — o toggle vive nas
// Definições do hub e persiste (o MESMO HubMotion do olho: a preferência
// do dono SOBREVIVE à troca da identidade). O loop PARA quando o ecrã
// não está visível (ON_PAUSE/ON_RESUME).

import android.content.Context
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLifecycleOwner
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import kotlinx.coroutines.isActive
import kotlin.math.exp
import kotlin.math.sin
import kotlin.random.Random
import vv.goni.editor.IllusionTokens

/** o registo do modo de movimento reduzido (persiste entre sessões). */
object HubMotion {
    private const val PREFS = "illusion_hub"
    private const val KEY_REDUCED = "movimento_reduzido"

    fun reduced(ctx: Context): Boolean =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            .getBoolean(KEY_REDUCED, false)

    fun setReduced(ctx: Context, v: Boolean) {
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            .edit().putBoolean(KEY_REDUCED, v).apply()
    }
}

/** o envelope do cintilar: acorda rápido, para, adormece suave (ease). */
private fun blinkEase(x: Float): Float {
    val s = x.coerceIn(0f, 1f)
    return s * s * (3f - 2f * s)
}

// a geometria do equilátero ERECTO (ponta para CIMA): os três vértices
// com centroide em (cx, cy) e semi-altura r — UMA fonte para o anel, a
// marca e o núcleo (o sin60/cos60 da matemática do triângulo).
private const val SIN60 = 0.8660254f
private const val COS60 = 0.5f

/**
 * FASE 15 (§3.4) — os vértices ESCRITOS NO BUFFER dado (zero alocação por
 * frame): a `triangleVertices()` da 1.ª versão devolvia um FloatArray NOVO
 * a cada chamada — 4 por frame no Canvas animado (anel+marca+contra-giro+
 * núcleo) — e o cabeçalho PROMETIA «zero alocação por frame». A geometria
 * é a MESMA (os mesmos sin60/cos60, os mesmos vértices); só o destino
 * muda (os buffers pré-alocados no remember do composable).
 */
private fun fillTriangleVerts(
    out: FloatArray, cx: Float, cy: Float, r: Float,
): FloatArray {
    out[0] = cx
    out[1] = cy - r                          // o topo (a ponta da marca)
    out[2] = cx + r * SIN60
    out[3] = cy + r * COS60                  // o canto inferior DIREITO
    out[4] = cx - r * SIN60
    out[5] = cy + r * COS60                  // o canto inferior ESQUERDO
    return out
}

/** as três arestas por LINHAS (cap redondo — sem Path, sem alocação). */
private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawTriangleLines(
    v: FloatArray,
    color: Color,
    width: Float,
) {
    for (i in 0 until 3) {
        val x0 = v[i * 2]
        val y0 = v[i * 2 + 1]
        val x1 = v[((i + 1) % 3) * 2]
        val y1 = v[((i + 1) % 3) * 2 + 1]
        drawLine(
            color = color,
            start = Offset(x0, y0),
            end = Offset(x1, y1),
            strokeWidth = width,
            cap = StrokeCap.Round,
        )
    }
}

/** o preenchimento por um Path REUTILIZADO (reset+moveTo — zero alloc). */
private fun fillTriangle(
    path: Path,
    v: FloatArray,
) {
    path.reset()
    path.moveTo(v[0], v[1])
    path.lineTo(v[2], v[3])
    path.lineTo(v[4], v[5])
    path.close()
}

/**
 * o HALO por ANÉIS concêntricos (a aproximação SEM alocação do radial:
 * NENHUM Brush nasce por frame — 14 círculos com a queda quadrática do
 * alfa; a ~10% de intensidade a leitura é a mesma do gradiente suave).
 */
private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawHalo(
    cx: Float,
    cy: Float,
    radius: Float,
    color: Color,
    peakAlpha: Float,
) {
    val rings = 14
    for (i in rings downTo 1) {
        val f = i.toFloat() / rings
        drawCircle(
            color = color,
            radius = radius * f,
            center = Offset(cx, cy),
            alpha = peakAlpha * (1f - f) * (1f - f),
        )
    }
}

/**
 * O fundo animado do hub — o TRIÂNGULO em ecrã inteiro. O quadrado da
 * marca nasce de `triangleScale` × a dimensão MENOR do ecrã (1.8× por
 * defeito — a marca INTEIRA visível numa tela de 360dp com margem para
 * o paralaxe; a mesma matemática do olho 1.2.1). A UI do hub vive POR
 * CIMA (as duas colunas + o scrim de legibilidade no ProjectManager).
 */
@Composable
fun TriangleBackground(
    modifier: Modifier = Modifier,
    reducedMotion: Boolean = HubMotion.reduced(LocalContext.current),
    triangleScale: Float = 1.8f,
) {
    Box(
        modifier
            .fillMaxSize()
            .clipToBounds()
            .background(IllusionTokens.hubEyeBack),
    ) {
        val context = LocalContext.current
        val density = LocalDensity.current
        // o quadrado da marca: triangleScale × a dimensão MENOR
        val cfg = androidx.compose.ui.platform.LocalConfiguration.current
        val squareDp: Dp = with(density) {
            (minOf(cfg.screenWidthDp, cfg.screenHeightDp) * triangleScale).dp
        }
        // o Path do núcleo (REUTILIZADO por draw — zero alocação por frame)
        val corePath = remember { Path() }
        // FASE 15 (§3.4): os VÉRTICES pré-alocados (o anel · a marca · o
        // contra-giro · o núcleo — UM FloatArray(6) cada, reescrito por
        // frame; antes a triangleVertices() alojava 4 arrays por frame)
        val vRing = remember { FloatArray(6) }
        val vMark = remember { FloatArray(6) }
        val vInner = remember { FloatArray(6) }
        val vCore = remember { FloatArray(6) }
        val mark = IllusionTokens.sapphire
        val deep = IllusionTokens.sapphireDeep
        val soft = IllusionTokens.sapphireSoft
        val glowBase = IllusionTokens.electric

        if (reducedMotion) {
            // ---- o LOW-POWER: o composto estático UMA vez, zero loop,
            //      zero sensores, paralaxe ZERO (nada mexe) ---------------
            Canvas(Modifier.fillMaxSize()) {
                drawStaticMark(
                    squareDp, mark, deep, soft, glowBase, corePath,
                    vRing, vMark, vInner, vCore,
                )
            }
            return@Box
        }

        // ---- O ESTADO da animação (só a FASE DE DESENHO lê) ---------------
        val orbitRot = remember { mutableFloatStateOf(0f) }
        val innerRot = remember { mutableFloatStateOf(180f) }
        val coreScale = remember { mutableFloatStateOf(1f) }
        val shimmer = remember { mutableFloatStateOf(0f) }   // 0=quieto 1=aceso
        val time = remember { mutableFloatStateOf(0f) }
        val targetX = remember { mutableFloatStateOf(0f) }  // o alvo -1..1
        val targetY = remember { mutableFloatStateOf(0f) }
        val smoothX = remember { mutableFloatStateOf(0f) }   // o suavizado
        val smoothY = remember { mutableFloatStateOf(0f) }
        val lastPointerMs = remember { mutableLongStateOf(0L) }

        // as partículas (pré-alocadas — ZERO alocação por frame)
        val particles = remember {
            val rng = Random(20261129)
            Array(36) {
                floatArrayOf(
                    rng.nextFloat(), rng.nextFloat(),           // x, y (0..1)
                    (rng.nextFloat() - 0.5f) * 0.010f,          // vx
                    (rng.nextFloat() - 0.5f) * 0.014f,          // vy
                    1.2f + rng.nextFloat() * 2.6f,              // raio px
                    0.10f + rng.nextFloat() * 0.30f,            // alpha
                    rng.nextFloat() * 6.28f,                    // a fase do cintilar
                )
            }
        }

        // ---- o loop de frames (UMA corotina que escreve SÓ nos FloatState;
        //      a recomposição fica FORA — o molde do olho) -------------------
        var screenOn by remember { mutableStateOf(true) }
        val lifecycleOwner = LocalLifecycleOwner.current
        DisposableEffect(lifecycleOwner) {
            val obs = LifecycleEventObserver { _, e ->
                if (e == Lifecycle.Event.ON_PAUSE) screenOn = false
                if (e == Lifecycle.Event.ON_RESUME) screenOn = true
            }
            lifecycleOwner.lifecycle.addObserver(obs)
            onDispose { lifecycleOwner.lifecycle.removeObserver(obs) }
        }
        LaunchedEffect(screenOn) {
            if (!screenOn) return@LaunchedEffect  // o ecrã fora = ZERO trabalho
            var lastNanos = -1L
            var t = 0f
            var shimmerAt = 2.8f                // o 1.º cintilar acorda cedo
            var shimmering = false
            var shimmerT = 0f
            var doubleShimmer = false
            while (isActive) {
                val nanos = withFrameNanos { it }
                if (lastNanos < 0) lastNanos = nanos
                val dt = ((nanos - lastNanos) / 1_000_000_000f)
                    .coerceIn(0f, 0.05f)
                lastNanos = nanos
                t += dt
                time.floatValue = t

                // A/B — o anel LENTO + o contra-giro INTERNO
                orbitRot.floatValue = (orbitRot.floatValue + 0.40f * dt) % 360f
                innerRot.floatValue = (innerRot.floatValue - 1.3f * dt + 360f) % 360f
                // C — a pulsação SUBTIL do núcleo (dois harmónicos lentos)
                coreScale.floatValue = 1f +
                    0.030f * sin(t * 0.55f) + 0.012f * sin(t * 1.31f + 1.2f)
                // E — o paralaxe suavizado (o alvo vem do toque/giroscópio)
                val follow = 1f - exp(-dt * 3.2f)
                smoothX.floatValue += (targetX.floatValue - smoothX.floatValue) * follow
                smoothY.floatValue += (targetY.floatValue - smoothY.floatValue) * follow

                // D — o cintilar OCASIONAL (irregular; nunca constante)
                if (!shimmering && t >= shimmerAt) {
                    shimmering = true
                    shimmerT = 0f
                    doubleShimmer = Random.nextFloat() < 0.12f
                }
                if (shimmering) {
                    shimmerT += dt
                    val riseT = 0.110f
                    val holdT = 0.040f
                    val fallT = 0.160f
                    val total = riseT + holdT + fallT
                    shimmer.floatValue = when {
                        shimmerT < riseT -> blinkEase(shimmerT / riseT)
                        shimmerT < riseT + holdT -> 1f
                        shimmerT < total ->
                            1f - blinkEase((shimmerT - riseT - holdT) / fallT)
                        else -> 0f
                    }
                    if (shimmerT >= total) {
                        shimmer.floatValue = 0f
                        shimmering = false
                        // o próximo cintilar IRREGULAR (o duplo acorda logo)
                        shimmerAt = t + (if (doubleShimmer) 0.28f
                        else 3.5f + Random.nextFloat() * 3.5f)
                    }
                }

                // F — as partículas (o campo pré-alocado anda e faz wrap)
                for (p in particles) {
                    p[0] += p[2] * dt * 6f
                    p[1] += p[3] * dt * 6f
                    if (p[0] < 0f) p[0] += 1f
                    if (p[0] > 1f) p[0] -= 1f
                    if (p[1] < 0f) p[1] += 1f
                    if (p[1] > 1f) p[1] -= 1f
                }
            }
        }

        // ---- O PARALAXE pela POESIA do dedo: os eventos observados no
        //      passe INITIAL sem CONSUMIR (os botões do hub por cima seguem
        //      a receber tudo — a marca apenas OLHA para o dedo) -------------
        Box(
            Modifier
                .fillMaxSize()
                .pointerInput(Unit) {
                    awaitEachGesture {
                        while (true) {
                            val event = awaitPointerEvent(PointerEventPass.Initial)
                            val change = event.changes.firstOrNull() ?: continue
                            targetX.floatValue =
                                ((change.position.x / size.width) - 0.5f) * 2f
                            targetY.floatValue =
                                ((change.position.y / size.height) - 0.5f) * 2f
                            lastPointerMs.longValue = System.currentTimeMillis()
                        }
                    }
                },
        ) {}

        // ---- O GIROSCÓPIO (quando existe): a inclinação do aparelho
        //      inclina a marca — SÓ quando o dedo está quieto há >1.5 s -----
        DisposableEffect(context) {
            val sm = context.getSystemService(Context.SENSOR_SERVICE)
                as? SensorManager
            val sensor = sm?.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR)
            var listener: SensorEventListener? = null
            if (sm != null && sensor != null) {
                listener = object : SensorEventListener {
                    override fun onSensorChanged(e: SensorEvent) {
                        // o giroscópio só fala quando o dedo está quieto
                        if (System.currentTimeMillis() - lastPointerMs.longValue < 1500)
                            return
                        // valores[1]/[2]: a inclinação suave do aparelho
                        targetX.floatValue =
                            (e.values.getOrNull(2) ?: 0f).coerceIn(-0.6f, 0.6f)
                        targetY.floatValue =
                            (e.values.getOrNull(1) ?: 0f).coerceIn(-0.6f, 0.6f)
                    }

                    override fun onAccuracyChanged(s: Sensor?, a: Int) {}
                }
                sm.registerListener(listener, sensor, SensorManager.SENSOR_DELAY_NORMAL)
            }
            onDispose { listener?.let { sm?.unregisterListener(it) } }
        }

        // ---- A CAMADA ANIMADA (a marca + o anel + o núcleo: desenho
        //      VECTORIAL num Canvas — a profundidade PRÓPRIA: 16px) ---------
        Canvas(
            Modifier
                .fillMaxSize()
                .graphicsLayer {
                    translationX = smoothX.floatValue * 16f
                    translationY = smoothY.floatValue * 16f
                },
        ) {
            val w = size.width
            val h = size.height
            val cx = w / 2f
            val cy = h / 2f
            val squarePx = squareDp.toPx()
            // o raio da marca: o triângulo EXTERNO fica a ~46% do quadrado
            // (a marca inteira + a margem de paralaxe na tela menor)
            val markR = squarePx * 0.46f * 2f / 3f

            // G — o HALO de ANÉIS por trás (a luz; o cintilar D acorda a
            //      intensidade — zero alocação por frame, zero blur)
            val haloR = squarePx * 0.55f
            val haloAlpha = 0.10f + 0.10f * shimmer.floatValue
            drawHalo(cx, cy, haloR, glowBase, haloAlpha)

            // A — o ANEL ORBITAL (roda LENTO; a marca erecta fica estável)
            rotate(degrees = orbitRot.floatValue, pivot = Offset(cx, cy)) {
                drawTriangleLines(
                    fillTriangleVerts(vRing, cx, cy, markR * 1.22f),
                    deep.copy(alpha = 0.55f),
                    2f,
                )
            }

            // a MARCA (erecta; o cintilar D engrossa o traço por instantes)
            fillTriangleVerts(vMark, cx, cy, markR)
            drawTriangleLines(
                vMark,
                mark,
                4f + 3f * shimmer.floatValue,
            )

            // B — o CONTRA-GIRO: o triângulo interno roda ao contrário
            rotate(degrees = innerRot.floatValue, pivot = Offset(cx, cy)) {
                drawTriangleLines(
                    fillTriangleVerts(vInner, cx, cy, markR * 0.62f),
                    soft.copy(alpha = 0.45f),
                    2f,
                )
            }

            // C — o NÚCLEO cheio que respira (±3%; o Path reutilizado)
            fillTriangleVerts(
                vCore, cx, cy, markR * 0.34f * coreScale.floatValue,
            )
            fillTriangle(corePath, vCore)
            drawPath(corePath, deep.copy(alpha = 0.85f))

            // os TRÊS vértices: os pontos de luz da marca
            for (i in 0 until 3) {
                drawCircle(
                    color = soft.copy(alpha = 0.75f + 0.25f * shimmer.floatValue),
                    radius = 3.5f + 1.5f * shimmer.floatValue,
                    center = Offset(vMark[i * 2], vMark[i * 2 + 1]),
                )
            }
        }

        // ---- AS PARTÍCULAS (a poeira de energia — a frente, 24px) ----------
        val dustCold = IllusionTokens.electric
        val dustHot = IllusionTokens.sapphireSoft
        Canvas(
            Modifier
                .fillMaxSize()
                .graphicsLayer {
                    translationX = smoothX.floatValue * 24f
                    translationY = smoothY.floatValue * 24f
                },
        ) {
            val w = size.width
            val h = size.height
            val t = time.floatValue
            for (p in particles) {
                val tw = 0.55f + 0.45f * sin(t * 0.9f + p[6])
                drawCircle(
                    color = if (p[5] > 0.28f) dustHot else dustCold,
                    radius = p[4],
                    center = Offset(p[0] * w, p[1] * h),
                    alpha = p[5] * tw,
                )
            }
        }
    }
}

/** o composto estático da marca (o modo reduzido): halo+anel+marca+núcleo. */
private fun androidx.compose.ui.graphics.drawscope.DrawScope.drawStaticMark(
    squareDp: Dp,
    mark: Color,
    deep: Color,
    soft: Color,
    glowBase: Color,
    corePath: Path,
    vRing: FloatArray,
    vMark: FloatArray,
    vInner: FloatArray,
    vCore: FloatArray,
) {
    val w = size.width
    val h = size.height
    val cx = w / 2f
    val cy = h / 2f
    val squarePx = squareDp.toPx()
    val markR = squarePx * 0.46f * 2f / 3f

    val haloR = squarePx * 0.55f
    drawHalo(cx, cy, haloR, glowBase, 0.10f)
    drawTriangleLines(
        fillTriangleVerts(vRing, cx, cy, markR * 1.22f),
        deep.copy(alpha = 0.55f),
        2f,
    )
    fillTriangleVerts(vMark, cx, cy, markR)
    drawTriangleLines(vMark, mark, 4f)
    drawTriangleLines(
        fillTriangleVerts(vInner, cx, cy, markR * 0.62f),
        soft.copy(alpha = 0.45f),
        2f,
    )
    fillTriangleVerts(vCore, cx, cy, markR * 0.34f)
    fillTriangle(corePath, vCore)
    drawPath(corePath, deep.copy(alpha = 0.85f))
    for (i in 0 until 3) {
        drawCircle(
            color = soft.copy(alpha = 0.75f),
            radius = 3.5f,
            center = Offset(vMark[i * 2], vMark[i * 2 + 1]),
        )
    }
}
