package vv.goni.editor

import android.util.Log
import android.content.Context
import android.content.ContextWrapper
import vv.goni.VvActivity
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
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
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
import androidx.compose.ui.platform.LocalContext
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
import kotlin.math.roundToInt

private const val MaxTimelineSeconds = 86_400f
private const val MaxKeyValue = 1_000_000f
private val TimelineShape = RoundedCornerShape(10.dp)
private val LabelWidth = 88.dp
private fun seconds(t: Float): String = String.format(Locale.ROOT, "%.2f s", t)

private data class Lane(val target: AnimationTarget, val element: String, val track: AnimationTrack?)
private data class KeyPick(val track: Int, val key: Int, val time: Float)
private data class KeyForm(val lane: Lane, val point: AnimationKey?, val move: Boolean)

// F4: o rótulo PT do modo de playback (a wire viaja em inglês — once/loop/pingpong)
private fun modeLabel(mode: String): String = when (mode) {
    "once" -> "único"; "pingpong" -> "ping-pong"; else -> "loop"
}

// F4: o nome do clip pelo índice (a lista de transições fala NOMES, não números)
private fun clipLabel(state: AnimationState, index: Int): String =
    state.clips.firstOrNull { it.index == index }?.name?.ifBlank { "Clip ${index + 1}" } ?: "Clip ${index + 1}"

/** The timeline is fed by the selected TIC's AnimationPlayer, never by demo data. */

// 1.2.16 (Bloco D): o IMPORT da animação — o seletor de ficheiros do
// projeto (o MESMO molde do AssetsPanel). 1.2.19 (Bloco G): INTERNAL —
// o heightmap do TerrenoComp (InspectorPanel) usa O MESMO caminho.
internal tailrec fun Context.animEditorActivity(): VvActivity? = when (this) {
    is VvActivity -> this
    is ContextWrapper -> baseContext?.takeUnless { it === this }?.animEditorActivity()
    else -> null
}

@Composable
fun AnimationPanel(snap: EditorSnapshot, modifier: Modifier = Modifier, compact: Boolean = false) {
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
        // 1.2.10 (FASE 3.2) — `compact` é o modo DO DOCK inferior (o layout
        // apertado dos separadores); a JANELA FLUTUANTE segue como está
        else -> AnimationTimeline(insp, animation, snap.play.mode, modifier, compact, snap)
    }
}

@Composable
private fun AnimationTimeline(
    insp: InspectorState,
    state: AnimationState,
    inPlay: Boolean,
    modifier: Modifier,
    compact: Boolean = false,
    snap: EditorSnapshot? = null,   // 1.2.16: o importState do import
) {
    val clip = state.clips.firstOrNull { it.index == state.active }
    val scope = rememberCoroutineScope()
    var busy by remember(insp.handle) { mutableStateOf(false) }
    var error by remember(insp.handle) { mutableStateOf<String?>(null) }
    var form by remember(insp.handle, state.active, inPlay) { mutableStateOf<KeyForm?>(null) }
    var selected by remember(insp.handle, state.active) { mutableStateOf<KeyPick?>(null) }
    var clipMenu by remember(insp.handle) { mutableStateOf(false) }
    // 1.2.16 (Bloco D · a fase de paridade): o IMPORT da animação — o
    // seletor → o fsImport (o conversor faz o .gm) → o animAttachGm no
    // TIC selecionado (o MESMO attachGAnim do apply do C++: o
    // retargeting por nome; o AnimationPlayer nasce se faltar)
    var animImportPend by remember(insp.handle) { mutableStateOf<String?>(null) }
    var animImportMsg by remember(insp.handle) { mutableStateOf<String?>(null) }
    val animCtx = LocalContext.current
    var wasImportingAnim by remember(insp.handle) { mutableStateOf(false) }
    // F4: os menus e escolhas das secções novas (playback/mistura/esqueleto/transições)
    var modeMenu by remember(insp.handle) { mutableStateOf(false) }
    var jointMenu by remember(insp.handle) { mutableStateOf(false) }
    var blendMenu by remember(insp.handle) { mutableStateOf(false) }
    var crossfadeMenu by remember(insp.handle) { mutableStateOf(false) }
    var fromMenu by remember(insp.handle) { mutableStateOf(false) }
    var toMenu by remember(insp.handle) { mutableStateOf(false) }
    var transDurMenu by remember(insp.handle) { mutableStateOf(false) }
    var jointPick by remember(insp.handle, state.active) { mutableStateOf<AnimationJoint?>(null) }
    var blendPick by remember(insp.handle, state.active) { mutableStateOf<Int?>(null) }
    var fromPick by remember(insp.handle, state.active) { mutableStateOf<Int?>(null) }
    var toPick by remember(insp.handle, state.active) { mutableStateOf<Int?>(null) }
    var transDur by remember(insp.handle, state.active) { mutableFloatStateOf(0.3f) }
    // 1.2.31 — A GRAVAÇÃO POR CANAIS (o pedido do dono: «ao gravar, o dono
    // escolhe quais canais gravar (P/R/E)»): a máscara P/R/E persiste
    // nas definições (default 7 = os três, o comportamento de sempre)
    val appCtx = LocalContext.current.applicationContext
    // (o tipo EXPLÍCITO Int: o `and`/`xor` da máscara resolvem contra a
    // DECLARAÇÃO — sem depender da inferência do delegado)
    var recMask: Int by remember {
        mutableStateOf(vv.goni.settings.AppSettingsStore.animChannels(appCtx))
    }
    fun persistRecMask() {
        runCatching {
            vv.goni.settings.AppSettingsStore.setAnimChannels(appCtx, recMask)
        }
    }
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

    // 1.2.16 (Bloco D): o FIM do import dispara o anexo — o .gm irmão
    // do ficheiro importado entra no TIC selecionado pelo animAttachGm
    // (o MESMO attachGAnim do apply do C++: retargeting por nome)
    LaunchedEffect(snap?.importState?.active, animImportPend) {
        val pend = animImportPend ?: return@LaunchedEffect
        val activeNow = snap?.importState?.active ?: return@LaunchedEffect
        if (wasImportingAnim && !activeNow) {
            wasImportingAnim = false
            val r = runCatching {
                EditorClient.requestFs(
                    "animAttachGm", "handle" to insp.handle,
                    "gm" to "assets/$pend.gm")
            }.getOrNull()
            animImportPend = null
            animImportMsg = if (r != null && r.ok) {
                val clips = r.data?.optInt("clips") ?: 0
                val unmapped = r.data?.optInt("unmapped") ?: 0
                if (unmapped > 0) {
                    "$clips clip(s) — $unmapped joint(s) sem correspondência (engine.log)"
                } else {
                    "$clips clip(s) importados (timeline)"
                }
            } else {
                r?.err ?: "O anexo da animação falhou."
            }
        } else if (activeNow) {
            wasImportingAnim = true
        }
    }

    val lanes = remember(state.tracks) {
        listOf(AnimationTarget.POSITION, AnimationTarget.ROTATION, AnimationTarget.SCALE).flatMap { target ->
            state.tracks.filter { it.target == target && it.element.isBlank() }.map { Lane(target, "", it) }
                .ifEmpty { listOf(Lane(target, "", null)) }
        }
    }
    // F4: as faixas de JOINT do esqueleto — as do joint ESCOLHIDO no menu
    // (um rig real tem dezenas; as faixas mostram-se UMA joint de cada vez)
    val jointLanes = remember(jointPick, state.tracks) {
        jointPick?.let { joint ->
            listOf(AnimationTarget.JOINT_POS, AnimationTarget.JOINT_ROT, AnimationTarget.JOINT_SCALE).map { target ->
                Lane(target, joint.name,
                    state.tracks.firstOrNull { it.target == target && it.element == joint.name })
            }
        } ?: emptyList()
    }
    val allLanes = lanes + jointLanes
    val selectedLane = allLanes.firstOrNull { it.track?.index == selected?.track && it.track != null }
    val selectedKey = selectedLane?.track?.keys?.firstOrNull { it.index == selected?.key && it.time == selected?.time }
    val duration = clip?.duration ?: 0f
    val span = ceil((duration + 1f).coerceAtLeast(5f)).coerceAtMost(MaxTimelineSeconds)
    val canEdit = !inPlay && !busy
    val canPreview = canEdit && clip?.previewable == true && duration > 0f
    val activeForm = form

    // F4: o prefill do «+ Chave» por faixa — o TRS do Inspector ou o TRS
    // LOCAL corrente do joint (graus na rotação, como o resto do editor)
    fun prefillOf(lane: Lane): List<Float> {
        val joint = state.joints.firstOrNull { it.name == lane.element }
        return when (lane.target) {
            AnimationTarget.POSITION -> listOf(insp.px, insp.py, insp.pz)
            AnimationTarget.ROTATION -> listOf(insp.rx, insp.ry, insp.rz)
            AnimationTarget.SCALE -> listOf(insp.sx, insp.sy, insp.sz)
            AnimationTarget.JOINT_POS -> joint?.pos ?: listOf(0f, 0f, 0f)
            AnimationTarget.JOINT_ROT -> joint?.rot ?: listOf(0f, 0f, 0f)
            AnimationTarget.JOINT_SCALE -> joint?.scale ?: listOf(1f, 1f, 1f)
        }
    }

    fun move(lane: Lane, point: AnimationKey, to: Float) {
        val track = lane.track ?: return
        dispatch("moveKey", "clip" to state.active, "track" to track.index, "target" to lane.target.wire,
            "element" to lane.element, "key" to point.index, "from" to point.time, "time" to to, onSuccess = {
                form = null
                selected = null
            })
    }

    if (activeForm != null) {
        val initial = activeForm.point?.xyz ?: prefillOf(activeForm.lane)
        AnimationKeyForm(
            activeForm, activeForm.point?.time ?: state.cursor, initial,
            busy, error, { guard { form = null; error = null } }, modifier,
        ) { time, xyz ->
            if (activeForm.move && activeForm.point != null) {
                move(activeForm.lane, activeForm.point, time)
            } else {
                val values = JSONArray().apply { xyz.forEach { put(it.toDouble()) } }
                dispatch("addKey", "clip" to state.active, "track" to activeForm.lane.track?.index,
                    "target" to activeForm.lane.target.wire, "element" to activeForm.lane.element,
                    "time" to time, "value" to values,
                    onSuccess = { form = null })
            }
        }
        return
    }

    Column(
        modifier.verticalScroll(rememberScrollState()).padding(
            // 1.2.10 (FASE 3.2) — o modo compacto do dock inferior: o MESMO
            // corpo com o chão mais curto (o scroll vertical continua a
            // mandar; nada se corta)
            horizontal = if (compact) 8.dp else 12.dp,
            vertical = if (compact) 2.dp else 6.dp,
        ),
        verticalArrangement = Arrangement.spacedBy(if (compact) 3.dp else 4.dp),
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
            // 1.2.16: o IMPORT EXPLÍCITO (o pedido do dono «importar
            // animação» — o .gm do glb/fbx anexa ao TIC selecionado)
            TimelineButton("Importar…", canEdit) {
                runCatching {
                    val activity = animCtx.animEditorActivity()
                    if (activity == null) {
                        animImportMsg = "Não foi possível abrir o seletor de ficheiros."
                    } else {
                        activity.pickProjectImport { path, name, failure ->
                            when {
                                failure != null -> animImportMsg = failure
                                path != null && name != null -> {
                                    val stem = name.substringBeforeLast('.')
                                    scope.launch {
                                        val r = EditorClient.requestFs(
                                            "fsImport", "src" to path, "name" to name)
                                        if (r.ok) {
                                            animImportPend = stem
                                            animImportMsg = "A importar $name…"
                                        } else {
                                            animImportMsg = r.err
                                                ?: "A importação não arrancou."
                                        }
                                    }
                                }
                            }
                        }
                    }
                }.onFailure {
                    animImportMsg = "Não foi possível abrir o seletor."
                    runCatching { Log.w("EditorAnimation", "importar", it) }
                }
            }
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
        // F4: PLAYBACK — o modo e a velocidade do clip (dados da CENA,
        // gravados no .goni; a mesma linguagem do player)
        Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            Box {
                TimelineButton("Modo: ${modeLabel(state.mode)} ▾", canEdit) { guard { modeMenu = true } }
                DropdownMenu(expanded = modeMenu, onDismissRequest = { guard { modeMenu = false } }) {
                    listOf("once" to "único", "loop" to "loop", "pingpong" to "ping-pong").forEach { (wire, label) ->
                        key(wire) {
                            DropdownMenuItem(text = {
                                Text(if (state.mode == wire) "✓  $label" else label)
                            }, enabled = canEdit, onClick = {
                                guard { modeMenu = false; dispatch("setMode", "mode" to wire) }
                            })
                        }
                    }
                }
            }
            val speedDown = (((state.speed - 0.1f).coerceAtLeast(0.05f) * 10f).roundToInt()) / 10f
            val speedUp = (((state.speed + 0.1f).coerceAtMost(3f) * 10f).roundToInt()) / 10f
            TimelineButton("-", canEdit && speedDown < state.speed) { dispatch("setSpeed", "speed" to speedDown) }
            Text(String.format(Locale.ROOT, "%.1f×", state.speed), Modifier.padding(horizontal = 2.dp),
                style = MaterialTheme.typography.labelMedium.copy(fontFamily = FontFamily.Monospace),
                color = IllusionTokens.sapphireSoft)
            TimelineButton("+", canEdit && speedUp > state.speed) { dispatch("setSpeed", "speed" to speedUp) }
        }
        // 1.2.31 — A GRAVAÇÃO POR CANAIS (o pedido do dono: «o keyframe
        // passa a ser POR CANAL — ao gravar, o dono escolhe quais canais
        // gravar (P/R/E) e vê pistas separadas na timeline»). A POSA vem
        // do Inspector (o TRS corrente do TIC — o MESMO prefill do «+
        // Chave»); cada canal marcado grava UMA chave NA SUA pista ao
        // tempo do cursor (o addKey da engine é POR ALVO: cria a pista se
        // faltar e ATUALIZA a chave no mesmo tempo — a interpolação é por
        // canal desde sempre, os tracks são independentes). Os chips P/R/E
        // persistem nas definições; os canais DESMARCADOS NÃO MEXEM (o
        // pin do harness: gravar só Posição deixa Rotação/Escala intactas).
        Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
            Text("Gravar:", style = MaterialTheme.typography.labelMedium, color = IllusionTokens.sapphireSoft)
            TimelineButton(
                if (recMask and 0b001 != 0) "✓ Posição" else "Posição",
                canEdit,
            ) {
                recMask = recMask xor 0b001; persistRecMask()
            }
            TimelineButton(
                if (recMask and 0b010 != 0) "✓ Rotação" else "Rotação",
                canEdit,
            ) {
                recMask = recMask xor 0b010; persistRecMask()
            }
            TimelineButton(
                if (recMask and 0b100 != 0) "✓ Escala" else "Escala",
                canEdit,
            ) {
                recMask = recMask xor 0b100; persistRecMask()
            }
            val canRecord = canEdit && insp.hasTransform && recMask != 0 && clip != null
            TimelineButton("Gravar chave", canRecord) {
                if (busy || inPlay) return@TimelineButton
                busy = true
                error = null
                scope.launch {
                    try {
                        // os canais marcados, EM SEQUÊNCIA (o protocolo da
                        // bridge é um pedido→um eco; o dispatch comum
                        // bloqueia — aqui os addKey viajam um a um)
                        val canais = buildList {
                            if (recMask and 0b001 != 0) add(AnimationTarget.POSITION)
                            if (recMask and 0b010 != 0) add(AnimationTarget.ROTATION)
                            if (recMask and 0b100 != 0) add(AnimationTarget.SCALE)
                        }
                        for (alvo in canais) {
                            val valores = when (alvo) {
                                AnimationTarget.POSITION -> listOf(insp.px, insp.py, insp.pz)
                                AnimationTarget.ROTATION -> listOf(insp.rx, insp.ry, insp.rz)
                                else -> listOf(insp.sx, insp.sy, insp.sz)
                            }
                            val arr = JSONArray().apply {
                                valores.forEach { put(it.toDouble()) }
                            }
                            val pista = state.tracks.firstOrNull {
                                it.target == alvo && it.element.isBlank()
                            }?.index
                            error = AnimationWire.command(
                                "addKey", insp.handle,
                                "clip" to state.active, "track" to pista,
                                "target" to alvo.wire, "element" to "",
                                "time" to state.cursor, "value" to arr,
                            )
                            if (error != null) break
                        }
                    } catch (cancelled: CancellationException) {
                        throw cancelled
                    } catch (falha: Exception) {
                        error = "Não foi possível comunicar com a engine."
                        runCatching { Log.w("EditorAnimation", "gravar por canais", falha) }
                    } finally {
                        busy = false
                    }
                }
            }
        }
        error?.let { Text(it, color = IllusionTokens.danger, style = MaterialTheme.typography.labelMedium) }
        animImportMsg?.let {
            Text(it, color = IllusionTokens.ok, style = MaterialTheme.typography.labelMedium)
        }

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
                    TimelineLaneRow(lane, span, state.cursor, selected, canSeek, canEdit && insp.hasTransform,
                        canEdit && insp.hasTransform, Modifier.fillMaxWidth(),
                        onTap = { point, t ->
                            guard {
                                selected = if (point == null || lane.track == null) null
                                else KeyPick(lane.track.index, point.index, point.time)
                                dispatch("seek", "clip" to state.active, "time" to t)
                            }
                        },
                        onMove = { point, t -> guard { move(lane, point, t) } },
                        onKey = { guard { error = null; form = KeyForm(lane, null, false) } })
                }
            }
            if (selectedLane != null && selectedKey != null) {
                Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()), verticalAlignment = Alignment.CenterVertically) {
                    Text("${selectedLane.target.title}${if (selectedLane.element.isNotBlank()) " · ${selectedLane.element}" else ""} · ${seconds(selectedKey.time)}",
                        color = IllusionTokens.sapphireSoft)
                    TimelineButton("Mover para…", canEdit && (insp.hasTransform || selectedLane.element.isNotBlank())) {
                        guard { form = KeyForm(selectedLane, selectedKey, true) }
                    }
                    TimelineButton("Editar XYZ", canEdit && (insp.hasTransform || selectedLane.element.isNotBlank())) {
                        guard { form = KeyForm(selectedLane, selectedKey, false) }
                    }
                }
            } else {
                Text(if (insp.hasTransform) "Toque na régua para explorar. Arraste um losango para mover a chave."
                    else "Sem Transform3D: as chaves de posição, rotação e escala não são editáveis.",
                    color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
            }
            if (state.otherTracks > 0) Text("${state.otherTracks} faixas de UI não editáveis aqui · em breve. Antevisão apenas 3D.",
                color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
            if (allLanes.any { it.track?.let { t -> t.keyCount > t.keys.size } == true }) {
                Text("Algumas chaves não foram publicadas pela engine.", color = IllusionTokens.warn,
                    style = MaterialTheme.typography.labelSmall)
            }

            // ---- F4: o ESQUELETO — as faixas de joint (TRS local, por nome) ----
            if (state.jointCount > 0) {
                Text("Esqueleto · ${state.jointCount} joints", color = IllusionTokens.textPrimary,
                    style = MaterialTheme.typography.titleSmall)
                Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                    Box {
                        TimelineButton("Joint: ${jointPick?.name ?: "escolher"} ▾", canEdit) { guard { jointMenu = true } }
                        DropdownMenu(expanded = jointMenu, onDismissRequest = { guard { jointMenu = false } }) {
                            state.joints.forEach { item ->
                                key(item.index) {
                                    DropdownMenuItem(text = { Text(item.name) }, enabled = canEdit, onClick = {
                                        guard { jointMenu = false; jointPick = item }
                                    })
                                }
                            }
                        }
                    }
                }
                if (state.jointCount > state.joints.size) {
                    Text("E mais ${state.jointCount - state.joints.size} joints não publicados (teto de 256).",
                        color = IllusionTokens.warn, style = MaterialTheme.typography.labelSmall)
                }
                if (jointPick != null) {
                    jointLanes.forEach { lane ->
                        key(lane.target, lane.element) {
                            TimelineLaneRow(lane, span, state.cursor, selected, canSeek, canEdit,
                                canEdit, Modifier.fillMaxWidth(),
                                onTap = { point, t ->
                                    guard {
                                        selected = if (point == null || lane.track == null) null
                                        else KeyPick(lane.track.index, point.index, point.time)
                                        dispatch("seek", "clip" to state.active, "time" to t)
                                    }
                                },
                                onMove = { point, t -> guard { move(lane, point, t) } },
                                onKey = { guard { error = null; form = KeyForm(lane, null, false) } })
                        }
                    }
                    Text("Os valores são os TRS LOCAIS do joint (a rotação em graus).",
                        color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
                } else {
                    Text("Escolha um joint para gravar chaves nele.",
                        color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
                }
            } else if (state.tracks.any { it.element.isNotBlank() }) {
                Text("Este TIC não tem esqueleto: as faixas de joint importadas não se aplicam (aplicam-se por nome ao esqueleto do TIC).",
                    color = IllusionTokens.warn, style = MaterialTheme.typography.labelSmall)
            }

            // ---- F4: a MISTURA — manual na antevisão; crossfade no Play ----
            if (state.clips.size >= 2) {
                Text("Mistura", color = IllusionTokens.textPrimary, style = MaterialTheme.typography.titleSmall)
                val blendCandidates = state.clips.filter { it.index != state.active }
                var crossfadeDur by remember(insp.handle) { mutableFloatStateOf(0.4f) }
                Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                    Box {
                        val chosenLabel = blendPick?.let { clipLabel(state, it) }
                            ?: state.blend?.takeIf { it.active }?.let { clipLabel(state, it.clip) }
                        TimelineButton("Clip: ${chosenLabel ?: "escolher"} ▾", canEdit) { guard { blendMenu = true } }
                        DropdownMenu(expanded = blendMenu, onDismissRequest = { guard { blendMenu = false } }) {
                            blendCandidates.forEach { item ->
                                key(item.index) {
                                    DropdownMenuItem(text = {
                                        Text("${item.name.ifBlank { "Clip ${item.index + 1}" }} · ${seconds(item.duration)}")
                                    }, enabled = canEdit, onClick = {
                                        guard {
                                            blendMenu = false
                                            blendPick = item.index
                                            dispatch("setBlend", "clip" to item.index,
                                                "weight" to ((state.blend?.weight ?: 0.5f).coerceIn(0.05f, 1f)))
                                        }
                                    })
                                }
                            }
                        }
                    }
                    Box {
                        TimelineButton("Crossfade ${seconds(crossfadeDur)} ▾", canEdit && blendPick != null) {
                            guard { crossfadeMenu = true }
                        }
                        DropdownMenu(expanded = crossfadeMenu, onDismissRequest = { guard { crossfadeMenu = false } }) {
                            listOf(0.2f, 0.3f, 0.5f, 1.0f).forEach { preset ->
                                key(preset) {
                                    DropdownMenuItem(text = { Text(seconds(preset)) }, enabled = canEdit, onClick = {
                                        guard { crossfadeMenu = false; crossfadeDur = preset }
                                    })
                                }
                            }
                        }
                    }
                    TimelineButton("Crossfade", canEdit && blendPick != null) {
                        dispatch("crossfade", "clip" to blendPick, "dur" to crossfadeDur)
                    }
                    TimelineButton("Parar mistura", canEdit && (state.blend?.clip ?: -1) >= 0) { dispatch("stopBlend") }
                }
                val chosen = blendPick ?: state.blend?.takeIf { it.clip >= 0 }?.clip
                val sliderWeight = state.blend?.weight ?: 0f
                var weightDraft by remember(sliderWeight) { mutableFloatStateOf(sliderWeight) }
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text("peso", Modifier.width(LabelWidth), color = IllusionTokens.sapphireSoft,
                        style = MaterialTheme.typography.labelMedium)
                    Slider(value = weightDraft, onValueChange = { weightDraft = it },
                        enabled = canEdit && chosen != null, modifier = Modifier.weight(1f),
                        onValueChangeFinished = {
                            if (chosen != null) dispatch("setBlend", "clip" to chosen, "weight" to weightDraft)
                        })
                    Text(String.format(Locale.ROOT, "%.0f%%", weightDraft * 100f), Modifier.width(48.dp),
                        color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelMedium.copy(fontFamily = FontFamily.Monospace))
                }
                if (state.blend?.active == true) {
                    Text("A misturar ${clipLabel(state, state.blend?.clip ?: state.active)} ao peso " +
                        String.format(Locale.ROOT, "%.2f", state.blend?.weight ?: 0f) +
                        if ((state.blend?.duration ?: 0f) > 0f) " · crossfade ${seconds(state.blend?.duration ?: 0f)}" else "",
                        color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
                }
                Text("A mistura manual aparece na antevisão; o crossfade anima o peso no Play.",
                    color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
            } else {
                Text("Mistura e máquina de estados precisam de mais clips (há ${state.clips.size}).",
                    color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
            }

            // ---- F4: a MÁQUINA DE ESTADOS — transições do fim do clip ----
            Text("Máquina de estados", color = IllusionTokens.textPrimary, style = MaterialTheme.typography.titleSmall)
            state.transitions.forEachIndexed { index, transition ->
                key(index, transition.from, transition.to, transition.dur) {
                    Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                        Text("${clipLabel(state, transition.from)} → ${clipLabel(state, transition.to)} · ${seconds(transition.dur)}",
                            color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelMedium)
                        TimelineButton("Remover", canEdit) { dispatch("removeTransition", "index" to index) }
                    }
                }
            }
            if (state.transitions.isEmpty()) {
                Text("Sem transições. O clip «único» para no fim; adicione uma para ligar clips.",
                    color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
            }
            if (state.clips.size >= 2) {
                Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                    Box {
                        TimelineButton("De: ${fromPick?.let { clipLabel(state, it) } ?: "clip"} ▾", canEdit) { guard { fromMenu = true } }
                        DropdownMenu(expanded = fromMenu, onDismissRequest = { guard { fromMenu = false } }) {
                            state.clips.forEach { item ->
                                key(item.index) {
                                    DropdownMenuItem(text = { Text(item.name.ifBlank { "Clip ${item.index + 1}" }) },
                                        enabled = canEdit, onClick = { guard { fromMenu = false; fromPick = item.index } })
                                }
                            }
                        }
                    }
                    Box {
                        TimelineButton("Para: ${toPick?.let { clipLabel(state, it) } ?: "clip"} ▾", canEdit) { guard { toMenu = true } }
                        DropdownMenu(expanded = toMenu, onDismissRequest = { guard { toMenu = false } }) {
                            state.clips.forEach { item ->
                                key(item.index) {
                                    DropdownMenuItem(text = { Text(item.name.ifBlank { "Clip ${item.index + 1}" }) },
                                        enabled = canEdit, onClick = { guard { toMenu = false; toPick = item.index } })
                                }
                            }
                        }
                    }
                    Box {
                        TimelineButton("${seconds(transDur)} ▾", canEdit) { guard { transDurMenu = true } }
                        DropdownMenu(expanded = transDurMenu, onDismissRequest = { guard { transDurMenu = false } }) {
                            listOf(0.2f, 0.3f, 0.5f, 1.0f).forEach { preset ->
                                key(preset) {
                                    DropdownMenuItem(text = { Text(seconds(preset)) }, enabled = canEdit, onClick = {
                                        guard { transDurMenu = false; transDur = preset }
                                    })
                                }
                            }
                        }
                    }
                    TimelineButton("Adicionar", canEdit && fromPick != null && toPick != null && fromPick != toPick) {
                        dispatch("addTransition", "from" to fromPick, "to" to toPick, "dur" to transDur)
                    }
                }
            }
            Text("As transições disparam no FIM do clip (modo único), em Play — a primeira da lista ganha.",
                color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
            Text("Condições e parâmetros de estado · em breve", color = IllusionTokens.textDisabled,
                style = MaterialTheme.typography.labelSmall)
        }
    }
}

/** F4: a linha de UMA faixa (TRS do TIC ou joint do esqueleto) — a mesma régua/losangos em ambas. */
@Composable
private fun TimelineLaneRow(
    lane: Lane, span: Float, cursor: Float, selected: KeyPick?, enabled: Boolean, canMove: Boolean,
    canKey: Boolean, modifier: Modifier, onTap: (AnimationKey?, Float) -> Unit,
    onMove: (AnimationKey, Float) -> Unit, onKey: () -> Unit,
) {
    Row(modifier.height(48.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.width(LabelWidth).padding(end = 6.dp)) {
            Text(lane.target.title, color = IllusionTokens.textPrimary, style = MaterialTheme.typography.labelLarge)
            Text(lane.track?.let { "${it.curve} · ${it.keys.size}/${it.keyCount}" } ?: "sem faixa",
                color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelSmall)
        }
        TrackLane(lane, span, cursor, selected, enabled, canMove,
            Modifier.weight(1f), onTap = onTap, onMove = onMove)
        TimelineButton("+ Chave", canKey, Modifier.width(76.dp)) { onKey() }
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
        if (!form.move) Text(when {
            form.lane.target == AnimationTarget.ROTATION -> "Ângulos em graus."
            form.lane.target == AnimationTarget.JOINT_ROT -> "Ângulos em graus (TRS local do joint)."
            form.lane.element.isNotBlank() -> "Os valores são os TRS LOCAIS do joint."
            else -> "Os valores são locais ao TIC."
        }, color = IllusionTokens.sapphireSoft, style = MaterialTheme.typography.labelMedium)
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
