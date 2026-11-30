package vv.goni.editor

import android.util.Log
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border

import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import java.util.Locale
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch
import org.json.JSONArray
import kotlin.math.abs
import kotlin.math.ceil

private const val MaxTimelineSeconds = 86_400f
private const val MaxKeyValue = 1_000_000f
private val TimelineShape = RoundedCornerShape(10.dp)
private val LabelWidth = 88.dp
private fun seconds(t: Float): String = String.format(Locale.ROOT, "%.2f s", t)

private data class Lane(val target: AnimationTarget, val track: AnimationTrack?)
private data class KeyPick(val track: Int, val key: Int, val time: Float)
private data class KeyForm(val lane: Lane, val point: AnimationKey?, val move: Boolean)

/** The timeline is fed by the selected TIC's AnimationPlayer, never by demo data. */
@Composable
fun AnimationPanel(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    val insp = snap.inspector
    val animation = snap.animation
    when {
        insp == null -> EmptyState(IllusionIcons.timeline, "Sem seleção", "Escolha um TIC com AnimationPlayer", modifier)
        animation == null -> {
            val exists = insp.components.any { it.name == "AnimationPlayer" }
            EmptyState(
                IllusionIcons.timeline,
                if (exists) "Timeline indisponível" else "${insp.name} não tem AnimationPlayer",
                if (exists) "Selecione um TIC ativo" else "Adicione o componente no Inspector",
                modifier,
            )
        }
        else -> AnimationTimeline(insp, animation, snap.play.mode, modifier)
    }
}

@Composable
private fun AnimationTimeline(insp: InspectorState, state: AnimationState, inPlay: Boolean, modifier: Modifier) {
    val clip = state.clips.firstOrNull { it.index == state.active }
    val scope = rememberCoroutineScope()
    var busy by remember(insp.handle) { mutableStateOf(false) }
    var error by remember(insp.handle) { mutableStateOf<String?>(null) }
    var form by remember(insp.handle, state.active, inPlay) { mutableStateOf<KeyForm?>(null) }
    var selected by remember(insp.handle, state.active) { mutableStateOf<KeyPick?>(null) }
    var clipMenu by remember(insp.handle) { mutableStateOf(false) }
    DisposableEffect(insp.handle) {
        onDispose { runCatching { AnimationWire.stop(insp.handle) } }
    }

    fun guard(block: () -> Unit) {
        runCatching(block).onFailure {
            error = "Não foi possível executar a ação."
            runCatching { Log.w("EditorAnimation", "ação de timeline", it) }
        }
    }

    fun dispatch(action: String, vararg args: Pair<String, Any?>, onSuccess: () -> Unit = {}) = guard {
        if (busy || inPlay) return@guard
        busy = true
        error = null
        scope.launch {
            try {
                error = AnimationWire.command(action, insp.handle, *args)
                if (error == null) guard(onSuccess)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (failure: Exception) {
                error = "Não foi possível comunicar com a engine."
                runCatching { Log.w("EditorAnimation", action, failure) }
            } finally {
                busy = false
            }
        }
    }

    val lanes = remember(state.tracks) {
        AnimationTarget.entries.flatMap { target ->
            state.tracks.filter { it.target == target }.map { Lane(target, it) }
                .ifEmpty { listOf(Lane(target, null)) }
        }
    }
    val selectedLane = lanes.firstOrNull { it.track?.index == selected?.track && it.track != null }
    val selectedKey = selectedLane?.track?.keys?.firstOrNull { it.index == selected?.key && it.time == selected?.time }
    val duration = clip?.duration ?: 0f
    val span = ceil((duration + 1f).coerceAtLeast(5f)).coerceAtMost(MaxTimelineSeconds)
    val canEdit = !inPlay && !busy
    val canPreview = canEdit && clip?.previewable == true && duration > 0f
    val activeForm = form

    fun move(lane: Lane, point: AnimationKey, to: Float) {
        val track = lane.track ?: return
        dispatch("moveKey", "clip" to state.active, "track" to track.index, "target" to lane.target.wire,
            "key" to point.index, "from" to point.time, "time" to to, onSuccess = {
                form = null
                selected = null
            })
    }

    if (activeForm != null) {
        val initial = activeForm.point?.xyz ?: when (activeForm.lane.target) {
            AnimationTarget.POSITION -> listOf(insp.px, insp.py, insp.pz)
            AnimationTarget.ROTATION -> listOf(insp.rx, insp.ry, insp.rz)
            AnimationTarget.SCALE -> listOf(insp.sx, insp.sy, insp.sz)
        }
        AnimationKeyForm(
            activeForm, activeForm.point?.time ?: state.cursor, initial,
            busy, error, { guard { form = null; error = null } }, modifier,
        ) { time, xyz ->
            if (activeForm.move && activeForm.point != null) {
                move(activeForm.lane, activeForm.point, time)
            } else {
                val values = JSONArray().apply { xyz.forEach { put(it.toDouble()) } }
                dispatch("addKey", "clip" to state.active, "track" to activeForm.lane.track?.index,
                    "target" to activeForm.lane.target.wire, "time" to time, "value" to values,
                    onSuccess = { form = null })
            }
        }
        return
    }

    Column(
        modifier.verticalScroll(rememberScrollState()).padding(horizontal = 12.dp, vertical = 6.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            Box {
                TimelineButton(if (clip == null) "Clips (${state.clips.size})" else "Clips (${state.clips.size}) ▾",
                    state.clips.isNotEmpty()) { guard { clipMenu = true } }
                DropdownMenu(expanded = clipMenu, onDismissRequest = { guard { clipMenu = false } }) {
                    state.clips.forEach { item ->
                        key(item.index) {
                            DropdownMenuItem(text = {
                                Text("${if (item.index == state.active) "✓  " else ""}${item.name.ifBlank { "Clip ${item.index + 1}" }} · ${seconds(item.duration)}")
                            }, enabled = canEdit, onClick = {
                                guard { clipMenu = false; dispatch("selectClip", "clip" to item.index) }
                            })
                        }
                    }
                }
            }
            TimelineButton("Novo clip", canEdit) { dispatch("newClip") }
            TimelineButton(if (state.playing) "Pausar" else "Reproduzir", canPreview || (state.playing && canEdit)) {
                dispatch(if (state.playing) "pause" else "play", "clip" to state.active)
            }
            TimelineButton("Parar", canEdit && state.preview) { dispatch("stop") }
            Text(
                "${seconds(state.cursor)} / ${seconds(duration)}",
                Modifier.padding(horizontal = 5.dp), style = MaterialTheme.typography.labelMedium.copy(fontFamily = FontFamily.Monospace),
                color = IllusionTokens.sapphireSoft,
            )
        }
        error?.let { Text(it, color = IllusionTokens.danger, style = MaterialTheme.typography.labelMedium) }

        if (inPlay) Text("Termine o Play da cena para editar a animação.", color = IllusionTokens.warn)
        if (clip == null) {
            Text("Crie ou selecione um clip para adicionar chaves.", color = IllusionTokens.textPrimary)
        } else {
            Text("${insp.name} · ${clip.name.ifBlank { "Clip ${clip.index + 1}" }} · duração ${seconds(duration)}",
                color = IllusionTokens.textPrimary, style = MaterialTheme.typography.titleSmall)
            val canSeek = canEdit && (insp.hasTransform || clip.previewable)
            Row(Modifier.fillMaxWidth().height(28.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("Tempo", Modifier.width(LabelWidth), color = IllusionTokens.sapphireSoft,
                    style = MaterialTheme.typography.labelMedium)
                Ruler(span, state.cursor, canSeek, Modifier.weight(1f)) { t ->
                    guard { selected = null; dispatch("seek", "clip" to state.active, "time" to t) }
                }
                Text("+ chave", Modifier.width(76.dp), color = IllusionTokens.sapphireSoft,
                    textAlign = TextAlign.Center, style = MaterialTheme.typography.labelMedium)
            }
            lanes.forEach { lane ->
                key(lane.target, lane.track?.index) {
                    Row(Modifier.fillMaxWidth().height(48.dp), verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.width(LabelWidth).padding(end = 6.dp)) {
                            Text(lane.target.title, color = IllusionTokens.textPrimary, style = MaterialTheme.typography.labelLarge)
                            Text(lane.track?.let { "${it.curve} · ${it.keys.size}/${it.keyCount}" } ?: "sem faixa",
                                color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
                        }
                        TrackLane(lane, span, state.cursor, selected, canSeek, canEdit && insp.hasTransform,
                            Modifier.weight(1f), onTap = { point, t ->
                                guard {
                                    selected = if (point == null || lane.track == null) null
                                    else KeyPick(lane.track.index, point.index, point.time)
                                    dispatch("seek", "clip" to state.active, "time" to t)
                                }
                            }, onMove = { point, t -> guard { move(lane, point, t) } })
                        TimelineButton("+ Chave", canEdit && insp.hasTransform, Modifier.width(76.dp)) {
                            guard { error = null; form = KeyForm(lane, null, false) }
                        }
                    }
                }
            }
            if (selectedLane != null && selectedKey != null) {
                Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()), verticalAlignment = Alignment.CenterVertically) {
                    Text("${selectedLane.target.title} · ${seconds(selectedKey.time)}", color = IllusionTokens.sapphireSoft)
                    TimelineButton("Mover para…", canEdit && insp.hasTransform) {
                        guard { form = KeyForm(selectedLane, selectedKey, true) }
                    }
                    TimelineButton("Editar XYZ", canEdit && insp.hasTransform) {
                        guard { form = KeyForm(selectedLane, selectedKey, false) }
                    }
                }
            } else {
                Text(if (insp.hasTransform) "Toque na régua para explorar. Arraste um losango para mover a chave."
                    else "Sem Transform3D: as chaves de posição, rotação e escala não são editáveis.",
                    color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
            }
            if (state.otherTracks > 0) Text("${state.otherTracks} faixas de esqueleto/UI não editáveis aqui. Antevisão apenas 3D.",
                color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
            if (lanes.any { it.track?.let { t -> t.keyCount > t.keys.size } == true }) {
                Text("Algumas chaves não foram publicadas pela engine.", color = IllusionTokens.warn,
                    style = MaterialTheme.typography.labelSmall)
            }
        }
    }
}

@Composable
private fun TimelineButton(text: String, enabled: Boolean, modifier: Modifier = Modifier, action: () -> Unit) {
    TextButton(
        onClick = action, enabled = enabled, modifier = modifier.heightIn(min = 48.dp),
        contentPadding = PaddingValues(horizontal = 8.dp),
    ) {
        Text(text, color = if (enabled) IllusionTokens.sapphireSoft else IllusionTokens.textDisabled,
            style = MaterialTheme.typography.labelLarge, softWrap = false)
    }
}

@Composable
private fun Ruler(span: Float, cursor: Float, enabled: Boolean, modifier: Modifier, onSeek: (Float) -> Unit) {
    val seek by rememberUpdatedState(onSeek)
    BoxWithConstraints(modifier.height(28.dp).background(IllusionTokens.glass, TimelineShape)
        .border(1.dp, IllusionTokens.glassBorder, TimelineShape)
        .semantics { contentDescription = "Régua da timeline: ${seconds(cursor)}" }
        .pointerInput(span, enabled) {
            if (!enabled) return@pointerInput
            awaitEachGesture {
                val down = awaitFirstDown()
                // Tap on the ruler; vertical motion remains available to the scroller.
                while (true) {
                    val change = awaitPointerEvent().changes.firstOrNull { it.id == down.id } ?: break
                    if (change.isConsumed || (change.position - down.position).getDistance() > viewConfiguration.touchSlop) break
                    if (!change.pressed) {
                        seek(timelineTime(change.position.x, size.width.toFloat(), 8.dp.toPx(), span))
                        change.consume()
                        break
                    }
                }
            }
        }) {
        val divisions = when {
            maxWidth >= 280.dp -> 4
            maxWidth >= 170.dp -> 2
            else -> 1
        }
        Row(Modifier.fillMaxSize().padding(horizontal = 8.dp), horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically) {
            for (tick in 0..divisions) {
                val label = seconds(span * tick / divisions)
                Text(label, color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall,
                    softWrap = false)
            }
        }
    }
}

private fun timelineTime(x: Float, width: Float, pad: Float, span: Float): Float =
    ((x - pad) / (width - 2 * pad).coerceAtLeast(1f)).coerceIn(0f, 1f) * span

private fun timelineX(time: Float, width: Float, pad: Float, span: Float): Float =
    pad + (width - 2 * pad).coerceAtLeast(1f) * (time / span).coerceIn(0f, 1f)

@Composable
private fun TrackLane(
    lane: Lane, span: Float, cursor: Float, selected: KeyPick?, enabled: Boolean, canMove: Boolean,
    modifier: Modifier, onTap: (AnimationKey?, Float) -> Unit, onMove: (AnimationKey, Float) -> Unit,
) {
    val keys = lane.track?.keys.orEmpty()
    var moving by remember(keys) { mutableStateOf<AnimationKey?>(null) }
    var localTime by remember(keys) { mutableFloatStateOf(0f) }
    val tap by rememberUpdatedState(onTap)
    val move by rememberUpdatedState(onMove)
    Canvas(modifier.height(44.dp).background(IllusionTokens.glass, TimelineShape)
        .border(1.dp, IllusionTokens.glassBorder, TimelineShape)
        .semantics { contentDescription = "Faixa ${lane.target.title}: ${keys.size} chaves" }
        .pointerInput(keys, span, enabled, canMove) {
            if (!enabled) return@pointerInput
            try {
                awaitEachGesture {
                    val down = awaitFirstDown()
                    val pad = 8.dp.toPx()
                    val width = size.width.toFloat()
                    val nearest = keys.minByOrNull { abs(timelineX(it.time, width, pad, span) - down.position.x) }
                        ?.takeIf { abs(timelineX(it.time, width, pad, span) - down.position.x) <= 14.dp.toPx() }
                    while (true) {
                        val change = awaitPointerEvent().changes.firstOrNull { it.id == down.id } ?: break
                        if (change.isConsumed) break
                        val delta = change.position - down.position
                        val t = timelineTime(change.position.x, width, pad, span)
                        if (!change.pressed) {
                            if (moving != null && nearest != null) {
                                move(nearest, t)
                            } else if (delta.getDistance() <= viewConfiguration.touchSlop) {
                                tap(nearest, nearest?.time ?: t)
                            }
                            change.consume()
                            break
                        }
                        if (moving == null && abs(delta.y) > viewConfiguration.touchSlop && abs(delta.y) > abs(delta.x)) break
                        if (canMove && nearest != null && (moving != null || abs(delta.x) > viewConfiguration.touchSlop)) {
                            moving = nearest
                            localTime = t
                            change.consume()
                        }
                    }
                    moving = null
                }
            } finally {
                moving = null
            }
        }) {
        val pad = 8.dp.toPx()
        val middle = center.y
        val themeLine = IllusionTokens.electric.copy(alpha = .23f)
        drawLine(themeLine, Offset(pad, middle), Offset(size.width - pad, middle), 1.dp.toPx())
        for (i in 0..4) {
            val x = timelineX(span * i / 4f, size.width, pad, span)
            drawLine(themeLine, Offset(x, 4.dp.toPx()), Offset(x, size.height - 4.dp.toPx()))
        }
        val playhead = timelineX(cursor, size.width, pad, span)
        drawLine(IllusionTokens.sapphire, Offset(playhead, 1.dp.toPx()), Offset(playhead, size.height - 1.dp.toPx()), 1.5.dp.toPx())
        keys.forEach { point ->
            val highlighted = moving == point || (selected != null &&
                selected.track == lane.track?.index && selected.key == point.index && selected.time == point.time)
            val time = if (moving == point) localTime else point.time
            val x = timelineX(time, size.width, pad, span)
            val radius = if (highlighted) 7.dp.toPx() else 5.dp.toPx()
            val path = Path().apply {
                moveTo(x, middle - radius)
                lineTo(x + radius, middle)
                lineTo(x, middle + radius)
                lineTo(x - radius, middle)
                close()
            }
            drawPath(path, if (highlighted) IllusionTokens.sapphireSoft else IllusionTokens.electric)
        }
    }
}

@Composable
private fun AnimationKeyForm(
    form: KeyForm, start: Float, xyz: List<Float>, busy: Boolean, error: String?,
    back: () -> Unit, modifier: Modifier, submit: (Float, List<Float>) -> Unit,
) {
    var time by remember(form) { mutableStateOf(start.toString()) }
    var x by remember(form) { mutableStateOf(xyz[0].toString()) }
    var y by remember(form) { mutableStateOf(xyz[1].toString()) }
    var z by remember(form) { mutableStateOf(xyz[2].toString()) }
    var inputError by remember(form) { mutableStateOf<String?>(null) }
    fun number(raw: String): Float? = raw.trim().replace(',', '.').toFloatOrNull()?.takeIf { it.isFinite() }

    Column(modifier.verticalScroll(rememberScrollState()).padding(12.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
        Text("${if (form.move) "Mover chave" else "Gravar chave"} · ${form.lane.target.title}",
            color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.titleSmall)
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            TimelineNumber("Tempo (s)", time, Modifier.weight(1.3f), !busy) { time = it }
            if (!form.move) {
                TimelineNumber("X", x, Modifier.weight(1f), !busy) { x = it }
                TimelineNumber("Y", y, Modifier.weight(1f), !busy) { y = it }
                TimelineNumber("Z", z, Modifier.weight(1f), !busy) { z = it }
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            TimelineButton("Voltar", !busy, action = back)
            TimelineButton(if (form.move) "Mover" else "Gravar", !busy) {
                runCatching {
                    val t = number(time)
                    val values = if (form.move) xyz else listOf(x, y, z).mapNotNull(::number)
                    inputError = when {
                        t == null || t !in 0f..MaxTimelineSeconds -> "Indique um tempo entre 0 e 86400 segundos."
                        values.size != 3 || values.any { abs(it) > MaxKeyValue } -> "Indique X, Y e Z válidos (±1 000 000)."
                        else -> null
                    }
                    if (inputError == null && t != null) submit(t, values)
                }.onFailure { inputError = "Não foi possível preparar a chave." }
            }
        }
        (inputError ?: error)?.let { Text(it, color = IllusionTokens.danger) }
        if (!form.move) Text(if (form.lane.target == AnimationTarget.ROTATION) "Ângulos em graus."
            else "Os valores são locais ao TIC.", color = IllusionTokens.sapphireSoft,
            style = MaterialTheme.typography.labelMedium)
    }
}

@Composable
private fun TimelineNumber(label: String, value: String, modifier: Modifier, enabled: Boolean, change: (String) -> Unit) {
    Column(modifier) {
        Text(label, color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelMedium)
        OutlinedTextField(value, { raw -> runCatching { change(raw.take(32)) } },
            enabled = enabled, singleLine = true, modifier = Modifier.fillMaxWidth().semantics { contentDescription = label },
            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done))
    }
}
