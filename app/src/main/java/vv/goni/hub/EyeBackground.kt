package vv.goni.hub

// ILLUSION 1.2.0 (STAGE 1.2 §B/§C) — O OLHO ANIMADO DO HUB.
//
// O sistema de animação do fundo do Project Hub: o OLHO HIPER-REALISTA
// em ECRÃ INTEIRO com a energia do buraco negro. A ARQUITETURA é a
// cláusula de performance do briefing («avoid expensive per-frame
// bitmap generation»): as camadas vêm PRÉ-RENDERIZADAS (o gerador
// scripts/illusion_eye_hub_gen.py assou os PNGs) e o runtime só faz
// TRANSFORMAÇÕES GPU — as rotações/escalas/translações vivem nos
// graphicsLayer (a FASE DE DESENHO, sem recomposição) e o loop de frames
// escreve APENAS em FloatState que essas lambdas leem.
//
// AS ANIMAÇÕES (a Parte C do briefing):
//   A. A ROTAÇÃO DA ÍRIS — contínua e LENTA (0.40°/s: uma volta em 15
//      min — viva sem distrair); as correntes rodam a velocidades
//      PRÓPRIAS e em SENTIDOS opostos (as 3 profundidades).
//   B. AS CORRENTES ELÉTRICAS — 3 camadas independentes.
//   C. A PULSAÇÃO DA PUPILA — subtil (±3%, dois harmónicos lentos).
//   D. O PISCAR OCASIONAL — intervalos IRREGULARES (3.5–7 s), o fechar
//      rápido (~110 ms), a paragem (~40 ms), a abertura suave (~160 ms);
//      o piscar DUPLO em ~12% das vezes; NUNCA constante.
//   E. O PARALAXE — o toque (observado SEM consumir: os botões do hub
//      seguem a funcionar) e o GIROSCÓPIO quando existe; as camadas
//      movem-se por FATORES DE PROFUNDIDADE distintos (o fundo 5px, o
//      olho 16px, os reflexos +6px, as partículas 24px — o olho está
//      ADIANTE); movimento CONTIDO.
//   F. AS PARTÍCULAS — 36 grãos de poeira de energia (posições
//      pré-alocadas, ZERO alocação por frame).
//   G. O BLOOM — COZIDO nos assets (os realces nascem com o halo; o
//      runtime NÃO faz blur por frame — a cláusula low-end).
//
// O MODO DE MOVIMENTO REDUZIDO (a cláusula low-power): desenha SÓ o
// composto estático (um único asset, ZERO loop, ZERO sensores) — o
// toggle vive nas Definições do hub e persiste. O loop PARA quando o
// ecrã não está visível (ON_PAUSE/ON_RESUME — «pause or reduce animation
// when the screen is not visible»).

import android.content.Context
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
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
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLifecycleOwner
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import kotlinx.coroutines.isActive
import kotlin.math.exp
import kotlin.math.sin
import kotlin.random.Random
import vv.goni.R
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

/** o envelope do piscar: fecha rápido, para, abre suave (ease suave). */
private fun blinkEase(x: Float): Float {
    val s = x.coerceIn(0f, 1f)
    return s * s * (3f - 2f * s)
}

/**
 * O fundo animado do hub (1.2.1 — o olho REDUZIDO e CENTRADO: a íris
 * INTEIRA visível, sem corte agressivo). O quadrado das camadas nasce
 * de `eyeScale` × a dimensão MENOR do ecrã (1.8× por defeito): a íris
 * ocupa ~44% do quadrado do asset (medido: 287..736 de 1024 — o gerador
 * illusion_eye_hub_gen.py), logo 1.8×360dp ≈ 648dp de quadrado põe a
 * íris a ~285dp — INTEIRA numa tela de 360dp, com margem para o
 * paralaxe. A 1.2.0 usava 1.15× a dimensão MAIOR (920dp de quadrado): a
 * íris cortava nas bordas. A UI do hub vive POR CIMA (duas colunas + o
 * scrim de legibilidade no ProjectManagerActivity).
 */
@Composable
fun EyeBackground(
    modifier: Modifier = Modifier,
    reducedMotion: Boolean = HubMotion.reduced(LocalContext.current),
    eyeScale: Float = 1.8f,
) {
    Box(modifier.fillMaxSize().clipToBounds().background(IllusionTokens.hubEyeBack)) {
        if (reducedMotion) {
            // o modo LOW-POWER: o composto estático (UM asset, zero loop)
            // no MESMO quadrado do olho vivo — a íris INTEIRA também aqui
            val cfgS = androidx.compose.ui.platform.LocalConfiguration.current
            val squareS = (minOf(cfgS.screenWidthDp, cfgS.screenHeightDp) * eyeScale)
            Image(
                painter = painterResource(R.drawable.hub_eye_static),
                contentDescription = null,
                contentScale = ContentScale.Crop,
                modifier = Modifier
                    .align(Alignment.Center)
                    .size(squareS.dp),
            )
            return@Box
        }

        val context = LocalContext.current
        val density = LocalDensity.current
        // o quadrado das camadas: eyeScale × a dimensão MENOR (1.8× por
        // defeito — a íris inteira com margem; o corte agressivo da 1.2.0
        // era 1.15× a MAIOR)
        val cfg = androidx.compose.ui.platform.LocalConfiguration.current
        val squareDp: Dp = with(density) {
            (minOf(cfg.screenWidthDp, cfg.screenHeightDp) * eyeScale).dp
        }

        // ---- O ESTADO da animação (só a FASE DE DESENHO lê) ---------------
        val irisRot = remember { mutableFloatStateOf(0f) }
        val streamARot = remember { mutableFloatStateOf(90f) }
        val streamBRot = remember { mutableFloatStateOf(210f) }
        val streamCRot = remember { mutableFloatStateOf(0f) }
        val pupilScale = remember { mutableFloatStateOf(1f) }
        val lidClose = remember { mutableFloatStateOf(0f) }   // 0=aberto 1=fechado
        val time = remember { mutableFloatStateOf(0f) }
        val targetX = remember { mutableFloatStateOf(0f) }    // o alvo -1..1
        val targetY = remember { mutableFloatStateOf(0f) }
        val smoothX = remember { mutableFloatStateOf(0f) }    // o suavizado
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

        // ---- O PISCAR e a pulsação: o loop de frames (UMA corotina que
        //      escreve SÓ nos FloatState — a recomposição fica FORA) --------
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
            var blinkAt = 2.8f                    // o 1.º piscar acorda cedo
            var blinking = false
            var blinkT = 0f
            var doubleBlink = false
            while (isActive) {
                val nanos = withFrameNanos { it }
                if (lastNanos < 0) lastNanos = nanos
                val dt = ((nanos - lastNanos) / 1_000_000_000f)
                    .coerceIn(0f, 0.05f)
                lastNanos = nanos
                t += dt
                time.floatValue = t

                // A/B — a rotação LENTA + as correntes independentes
                irisRot.floatValue = (irisRot.floatValue + 0.40f * dt) % 360f
                streamARot.floatValue = (streamARot.floatValue + 2.6f * dt) % 360f
                streamBRot.floatValue =
                    (streamBRot.floatValue - 1.3f * dt + 360f) % 360f
                streamCRot.floatValue = (streamCRot.floatValue + 0.55f * dt) % 360f
                // C — a pulsação SUBTIL da pupila (dois harmónicos lentos)
                pupilScale.floatValue = 1f +
                    0.030f * sin(t * 0.55f) + 0.012f * sin(t * 1.31f + 1.2f)
                // E — o paralaxe suavizado (o alvo vem do toque/giroscópio)
                val follow = 1f - exp(-dt * 3.2f)
                smoothX.floatValue += (targetX.floatValue - smoothX.floatValue) * follow
                smoothY.floatValue += (targetY.floatValue - smoothY.floatValue) * follow

                // D — o piscar OCASIONAL (irregular; nunca constante)
                if (!blinking && t >= blinkAt) {
                    blinking = true
                    blinkT = 0f
                    doubleBlink = Random.nextFloat() < 0.12f
                }
                if (blinking) {
                    blinkT += dt
                    val closeT = 0.110f
                    val holdT = 0.040f
                    val openT = 0.160f
                    val total = closeT + holdT + openT
                    lidClose.floatValue = when {
                        blinkT < closeT -> blinkEase(blinkT / closeT)
                        blinkT < closeT + holdT -> 1f
                        blinkT < total -> 1f - blinkEase((blinkT - closeT - holdT) / openT)
                        else -> 0f
                    }
                    if (blinkT >= total) {
                        lidClose.floatValue = 0f
                        blinking = false
                        // o próximo piscar IRREGULAR (o duplo acorda logo)
                        blinkAt = t + (if (doubleBlink) 0.28f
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
        //      a receber tudo — o olho apenas OLHA para o dedo) -------------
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

        // ---- O GIROSCÓPIO (quando existe): a inclinação do aparelho mira
        //      o olho — SÓ quando o dedo está quieto há >1.5 s (o dedo manda)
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

        // ---- AS CAMADAS (da traseira para a frontal) -----------------------
        // O FUNDO: acompanha MUITO pouco (está longe) — 5px
        Image(
            painterResource(R.drawable.hub_eye_bg),
            contentDescription = null,
            contentScale = ContentScale.Crop,
            modifier = Modifier
                .fillMaxSize()
                .graphicsLayer {
                    translationX = smoothX.floatValue * 5f
                    translationY = smoothY.floatValue * 5f
                    scaleX = 1.04f
                    scaleY = 1.04f
                },
        )

        // O OLHO (o quadrado inteiro): a profundidade PRÓPRIA — 16px
        Box(
            Modifier
                .align(Alignment.Center)
                .size(squareDp)
                .graphicsLayer {
                    translationX = smoothX.floatValue * 16f
                    translationY = smoothY.floatValue * 16f
                },
        ) {
            Image(
                painterResource(R.drawable.hub_eye_stream_c),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.size(squareDp).graphicsLayer {
                    rotationZ = streamCRot.floatValue
                },
            )
            Image(
                painterResource(R.drawable.hub_eye_stream_b),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.size(squareDp).graphicsLayer {
                    rotationZ = streamBRot.floatValue
                },
            )
            Image(
                painterResource(R.drawable.hub_eye_iris),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.size(squareDp).graphicsLayer {
                    rotationZ = irisRot.floatValue
                },
            )
            Image(
                painterResource(R.drawable.hub_eye_stream_a),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.size(squareDp).graphicsLayer {
                    rotationZ = streamARot.floatValue
                },
            )
            Image(
                painterResource(R.drawable.hub_eye_pupil),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.size(squareDp).graphicsLayer {
                    scaleX = pupilScale.floatValue
                    scaleY = pupilScale.floatValue
                },
            )
            // os REFLEXOS são do AMBIENTE: não rodam e movem-se MAIS que o
            // olho (+6px — estão na superfície da córnea, a frente de tudo)
            Image(
                painterResource(R.drawable.hub_eye_specular),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier
                    .size(squareDp)
                    .graphicsLayer {
                        translationX = smoothX.floatValue * 6f
                        translationY = smoothY.floatValue * 6f
                    },
            )

            // ---- O PISCAR: a pálpebra de CIMA + a MESMA espelhada em baixo
            // (aberto: retraídas para fora do olho; o fechar desce 45%)
            val lidH = squareDp / 2f
            Image(
                painterResource(R.drawable.hub_eye_lid),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier
                    .align(Alignment.TopCenter)
                    .width(squareDp)
                    .height(lidH)
                    .graphicsLayer {
                        val travel = lidH.toPx()
                        translationY = -travel * 0.98f +
                            blinkEase(lidClose.floatValue) * travel * 1.44f
                    },
            )
            Image(
                painterResource(R.drawable.hub_eye_lid),
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier
                    .align(Alignment.BottomCenter)
                    .width(squareDp)
                    .height(lidH)
                    .graphicsLayer {
                        scaleY = -1f   // a pálpebra de BAIXO é a mesma espelhada
                        val travel = lidH.toPx()
                        translationY = travel * 0.98f -
                            blinkEase(lidClose.floatValue) * travel * 0.76f
                    },
            )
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
