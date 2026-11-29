package vv.goni.hub

import android.content.Context
import androidx.compose.animation.core.AnimationVector3D
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.TwoWayConverter
import androidx.compose.animation.core.animateValueAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.MotionDurationScale
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalLifecycleOwner
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import kotlinx.coroutines.isActive
import kotlin.math.sin
import kotlin.random.Random
import vv.goni.R
import vv.goni.editor.IllusionTokens

/** A preferência do Hub persiste entre sessões. */
object HubMotion {
    private const val PREFS = "illusion_hub"
    private const val KEY_REDUCED = "movimento_reduzido"

    fun reduced(ctx: Context): Boolean =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean(KEY_REDUCED, false)

    fun setReduced(ctx: Context, v: Boolean) {
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            .edit().putBoolean(KEY_REDUCED, v).apply()
    }

    /** O Compose acompanha a escala de animação do sistema (zero = desativada). */
    @Composable
    fun systemReduced(): Boolean =
        rememberCoroutineScope().coroutineContext[MotionDurationScale]?.scaleFactor == 0f
}

/** Centro do botão no espaço do fundo: (0, 0) no topo esquerdo, (1, 1) em baixo à direita. */
@Immutable
data class HubEyeTarget(val x: Float, val y: Float)

private const val FocusedPupil = 0.66f
private data class EyePose(val x: Float, val y: Float, val pupil: Float)
private val EyePoseVector = TwoWayConverter<EyePose, AnimationVector3D>(
    convertToVector = { AnimationVector3D(it.x, it.y, it.pupil) },
    convertFromVector = { EyePose(it.v1, it.v2, it.v3) },
)

private fun gazeCoordinate(value: Float): Float =
    if (value.isFinite()) value.coerceIn(0f, 1f) * 2f - 1f else 0f

/** Fundo do Hub. Um [target] nulo volta ao centro; o fundo não consome toques. */
@Composable
fun EyeBackground(
    modifier: Modifier = Modifier,
    reducedMotion: Boolean = HubMotion.reduced(LocalContext.current),
    eyeScale: Float = 1.8f,
    target: HubEyeTarget? = null,
) {
    val systemReduced = HubMotion.systemReduced()
    val snap = reducedMotion || systemReduced
    val goal = if (target == null) EyePose(0f, 0f, 1f) else EyePose(
        gazeCoordinate(target.x), gazeCoordinate(target.y), FocusedPupil,
    )
    // O estado animado é lido apenas em graphicsLayer. Com movimento reduzido não há
    // sequer um relógio para a transição: a mesma arte passa logo ao novo estado.
    val pose = if (snap) rememberUpdatedState(goal) else animateValueAsState(
        targetValue = goal,
        typeConverter = EyePoseVector,
        animationSpec = tween(if (target == null) 340 else 235, easing = FastOutSlowInEasing),
        label = "Hub eye pose",
    )
    val irisRot = remember { mutableFloatStateOf(0f) }
    val streamARot = remember { mutableFloatStateOf(0f) }
    val streamBRot = remember { mutableFloatStateOf(0f) }
    val streamCRot = remember { mutableFloatStateOf(0f) }
    val pulse = remember { mutableFloatStateOf(0f) }
    val blink = remember { mutableFloatStateOf(0f) }
    if (!snap) {
        val focused by rememberUpdatedState(target != null)
        val owner = LocalLifecycleOwner.current
        var resumed by remember(owner) { mutableStateOf(false) }
        DisposableEffect(owner) {
            val lifecycle = owner.lifecycle
            val observer = LifecycleEventObserver { _, _ ->
                resumed = lifecycle.currentState.isAtLeast(Lifecycle.State.RESUMED)
            }
            lifecycle.addObserver(observer)
            resumed = lifecycle.currentState.isAtLeast(Lifecycle.State.RESUMED)
            onDispose { lifecycle.removeObserver(observer) }
        }
        LaunchedEffect(resumed) {
            if (!resumed) return@LaunchedEffect
            var previous = withFrameNanos { it }
            var time = 0f
            var blinkIn = 2.8f
            var blinkTime = 0f
            while (isActive) {
                val frame = withFrameNanos { it }
                val dt = ((frame - previous) / 1_000_000_000f).coerceIn(0f, 0.05f)
                previous = frame
                time += dt
                irisRot.floatValue = (irisRot.floatValue + 0.40f * dt) % 360f
                streamARot.floatValue = (streamARot.floatValue + 2.6f * dt) % 360f
                streamBRot.floatValue = (streamBRot.floatValue - 1.3f * dt + 360f) % 360f
                streamCRot.floatValue = (streamCRot.floatValue + 0.55f * dt) % 360f
                pulse.floatValue = 0.030f * sin(time * 0.55f) + 0.012f * sin(time * 1.31f)
                // A pupila tem de ficar visível enquanto o visitante usa um painel.
                if (focused) {
                    blinkTime = 0f
                    blinkIn = 2.2f
                    blink.floatValue = (blink.floatValue - dt / 0.12f).coerceAtLeast(0f)
                } else if (blinkIn > 0f) {
                    blinkIn -= dt
                    blink.floatValue = 0f
                } else {
                    blinkTime += dt
                    blink.floatValue = when {
                        blinkTime < 0.11f -> smoothStep(blinkTime / 0.11f)
                        blinkTime < 0.15f -> 1f
                        blinkTime < 0.31f -> smoothStep((0.31f - blinkTime) / 0.16f)
                        else -> {
                            blinkTime = 0f
                            blinkIn = 3.5f + Random.nextFloat() * 3.5f
                            0f
                        }
                    }
                }
            }
        }
    }

    BoxWithConstraints(modifier.fillMaxSize().clipToBounds().background(IllusionTokens.hubEyeBack)) {
        val shortSide = minOf(maxWidth, maxHeight)
        val scale = if (eyeScale.isFinite()) eyeScale.coerceIn(1f, 2f) else 1.8f
        val side = shortSide * scale
        // O raio visível da íris é 22,1% do asset. Reserva espaço para olhar sem
        // cortar a íris/pupila; só o espaço, arcos exteriores e pálpebras sangram.
        val irisRadius = side * 0.221f
        val travelX = minOf(side * 0.084f, (maxWidth / 2f - irisRadius - 4.dp).coerceAtLeast(0.dp))
        val travelY = minOf(side * 0.041f, (maxHeight / 2f - irisRadius - 4.dp).coerceAtLeast(0.dp))

        Image(
            painterResource(R.drawable.hub_eye_bg),
            contentDescription = null,
            contentScale = ContentScale.FillBounds,
            modifier = Modifier.align(Alignment.Center)
                .requiredSize(maxOf(maxWidth, side), maxOf(maxHeight, side)),
        )
        Image(
            painterResource(R.drawable.hub_eye_stream_c),
            contentDescription = null,
            contentScale = ContentScale.FillBounds,
            modifier = Modifier.align(Alignment.Center).requiredSize(side).graphicsLayer {
                translationX = pose.value.x * travelX.toPx() * 0.32f
                translationY = pose.value.y * travelY.toPx() * 0.32f
                rotationZ = if (snap) 0f else streamCRot.floatValue
            },
        )
        Box(
            Modifier.align(Alignment.Center).requiredSize(side).graphicsLayer {
                translationX = pose.value.x * travelX.toPx()
                translationY = pose.value.y * travelY.toPx()
            },
        ) {
            EyeLayer(R.drawable.hub_eye_stream_b, Modifier.size(side).graphicsLayer {
                rotationZ = if (snap) 0f else streamBRot.floatValue
            })
            EyeLayer(R.drawable.hub_eye_iris, Modifier.size(side).graphicsLayer {
                rotationZ = if (snap) 0f else irisRot.floatValue
            })
            EyeLayer(R.drawable.hub_eye_stream_a, Modifier.size(side).graphicsLayer {
                rotationZ = if (snap) 0f else streamARot.floatValue
            })
            EyeLayer(R.drawable.hub_eye_pupil, Modifier.size(side).graphicsLayer {
                val pupil = pose.value.pupil
                val breathing = if (snap) 0f else pulse.floatValue
                val relaxed = ((pupil - FocusedPupil) / (1f - FocusedPupil)).coerceIn(0f, 1f)
                val size = pupil * (1f + breathing * relaxed)
                scaleX = size
                scaleY = size
            })
            // A luz reflete na córnea, não roda solidária com o desenho da íris.
            EyeLayer(R.drawable.hub_eye_specular, Modifier.size(side).graphicsLayer {
                translationX = -pose.value.x * travelX.toPx() * 0.18f
                translationY = -pose.value.y * travelY.toPx() * 0.18f
            })
        }
        if (!snap) {
            // As pálpebras ficam na órbita e não são arrastadas pelo olhar.
            Box(Modifier.align(Alignment.Center).requiredSize(side)) {
                val half = side / 2f
                EyeLayer(R.drawable.hub_eye_lid, Modifier.align(Alignment.TopCenter)
                    .width(side).height(half).graphicsLayer {
                        translationY = half.toPx() * (1.37f * blink.floatValue - 0.98f)
                    })
                EyeLayer(R.drawable.hub_eye_lid, Modifier.align(Alignment.BottomCenter)
                    .width(side).height(half).graphicsLayer {
                        scaleY = -1f
                        translationY = half.toPx() * (0.98f - 1.37f * blink.floatValue)
                    })
            }
        }

        // Campo fixo (sem redesenhar círculos a cada frame); só a camada acompanha o olhar.
        val dust = remember {
            val random = Random(20261129)
            List(36) {
                Dust(random.nextFloat(), random.nextFloat(), 0.55f + random.nextFloat(),
                    0.08f + 0.19f * random.nextFloat())
            }
        }
        Canvas(Modifier.fillMaxSize().graphicsLayer {
            translationX = pose.value.x * travelX.toPx() * 0.22f
            translationY = pose.value.y * travelY.toPx() * 0.22f
        }) {
            for (point in dust) {
                drawCircle(
                    color = if (point.alpha > 0.22f) IllusionTokens.sapphireSoft else IllusionTokens.electric,
                    radius = point.radius.dp.toPx(),
                    center = Offset(point.x * size.width, point.y * size.height),
                    alpha = point.alpha,
                )
            }
        }
    }
}

private fun smoothStep(x: Float): Float = x * x * (3f - 2f * x)
private data class Dust(val x: Float, val y: Float, val radius: Float, val alpha: Float)

@Composable
private fun EyeLayer(drawable: Int, modifier: Modifier) {
    Image(
        painterResource(drawable),
        contentDescription = null,
        modifier = modifier,
        contentScale = ContentScale.FillBounds,
    )
}
