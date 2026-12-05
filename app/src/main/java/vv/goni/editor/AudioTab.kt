package vv.goni.editor

// 1.2.11 (FASE 4 · ADR-005) — A ABA ÁUDIO do dock: os clipes do projeto,
// a IMPORTAÇÃO (.wav/.ogg/.mp3 pelo seletor Android — o MESMO caminho do
// AssetsPanel: o job de import da ENGINE converte para .gi), a
// PRÉ-ESCUTA (a voz única do editor pela bridge), o MISTURADOR
// Música/Efeitos/Interface (o ganho por barramento PERSISTIDO no
// manifesto do projeto — settings.audio) e o 3D do AudioPlayer
// SELECIONADO (posicional + distância mín/máx + barramento + atribuir o
// clip). «Em breve» honesto: a gravação vive no editor clássico (o mic
// tem a sua permissão e UI dedicada — ADR-005 §4).
//
// A LEI DA CASA: tudo pela bridge (audioPreview/audioBus/
// setComponentProp — a engine é a fonte única; o Kotlin nunca toca no
// disco nem no misturador), alvos ≥40dp, runCatching em toda a ação.

import android.content.Context
import android.content.ContextWrapper
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import vv.goni.VvActivity

private tailrec fun audioTabActivity(context: Context): VvActivity? = when (context) {
    is VvActivity -> context
    is ContextWrapper -> context.baseContext?.takeUnless { it === context }
        ?.let { audioTabActivity(it) }
    else -> null
}

// ---------------------------------------------------------------------------
// O CORPO da aba (o separador 4 do dock; o conteúdo faz o SEU scroll)
// ---------------------------------------------------------------------------
@Composable
internal fun AudioTabBody(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    var importFile by remember { mutableStateOf<Pair<String, String>?>(null) }
    var importError by remember { mutableStateOf<String?>(null) }
    val context = androidx.compose.ui.platform.LocalContext.current

    // o IMPORT pelo seletor Android → o job da ENGINE (o MESMO fluxo do
    // AssetsPanel: o fsImport converte .wav/.ogg/.mp3 → .gi)
    fun pickImport() {
        val activity = audioTabActivity(context)
        if (activity == null) {
            importError = "Não foi possível abrir o seletor de ficheiros."
            return
        }
        importError = null
        activity.pickProjectImport { path, name, failure ->
            when {
                failure != null -> importError = failure
                path != null && name != null -> importFile = path to name
                else -> Unit   // o utilizador cancelou
            }
        }
    }
    LaunchedEffect(importFile) {
        val (path, name) = importFile ?: return@LaunchedEffect
        val result = EditorClient.requestFs("fsImport", "src" to path, "name" to name)
        if (!result.ok) {
            importError = "A importação não arrancou (verifica o formato: .wav .ogg .mp3)."
        }
        importFile = null
    }

    Column(
        modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 10.dp, vertical = 4.dp),
        verticalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        // ---- os CLIPES + o importar + a pré-escuta -----------------------
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                "CLIPES",
                style = MaterialTheme.typography.labelMedium,
                color = IllusionTokens.textSecondary,
                modifier = Modifier.weight(1f),
            )
            AudioTabButton("Importar") { pickImport() }
        }
        val clips = snap.audio?.clips.orEmpty()
        val importMsg = importError   // leitura ÚNICA (o delegado não faz smart-cast)
        if (clips.isEmpty()) {
            Text(
                importMsg
                    ?: "Sem clipes — importa .wav, .ogg ou .mp3 (a engine converte para .gi).",
                style = MaterialTheme.typography.bodySmall,
                color = if (importMsg != null) IllusionTokens.danger
                else IllusionTokens.textSecondary,
            )
        } else {
            val previewing = snap.audio?.preview?.clip ?: ""
            clips.take(12).forEach { clip ->
                val isPrev = previewing == clip.rel
                Row(
                    Modifier
                        .fillMaxWidth()
                        .defaultMinSize(minHeight = 40.dp)
                        .background(
                            if (isPrev) IllusionTokens.selectedRow
                            else IllusionTokens.element,
                            RoundedCornerShape(IllusionDims.cornerSm))
                        .clickable(role = Role.Button) {
                            // tocar/parar a pré-escuta (a voz única da engine)
                            runCatching {
                                EditorClient.send(
                                    "audioPreview",
                                    "clip" to if (isPrev) "" else clip.rel)
                            }
                        }
                        .padding(horizontal = 8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Icon(
                        if (isPrev) IllusionIcons.stop else IllusionIcons.play,
                        contentDescription = if (isPrev) "parar ${clip.rel}" else "ouvir ${clip.rel}",
                        tint = if (isPrev) IllusionTokens.electricAccent
                        else IllusionTokens.textSecondary,
                        modifier = Modifier.size(20.dp),
                    )
                    Text(
                        clip.rel.removePrefix("audio/"),
                        style = MaterialTheme.typography.bodySmall,
                        color = IllusionTokens.textPrimary,
                        modifier = Modifier
                            .weight(1f)
                            .padding(start = 8.dp),
                    )
                    Text(
                        "%.1fs · %s".format(clip.secs, clip.codec),
                        style = MaterialTheme.typography.labelSmall,
                        color = IllusionTokens.textSecondary,
                    )
                }
            }
        }

        // ---- o MISTURADOR (3 barramentos; persistido no manifesto) -------
        Text(
            "MISTURADOR",
            style = MaterialTheme.typography.labelMedium,
            color = IllusionTokens.textSecondary,
            modifier = Modifier.padding(top = 4.dp),
        )
        val mix = snap.audio?.mixer
        Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())) {
            BusFader("Música", mix?.musica ?: 1f) { g ->
                EditorClient.send("audioBus", "bus" to "musica", "gain" to g)
            }
            BusFader("Efeitos", mix?.efeitos ?: 1f) { g ->
                EditorClient.send("audioBus", "bus" to "efeitos", "gain" to g)
            }
            BusFader("Interface", mix?.interfaceGanho ?: 1f) { g ->
                EditorClient.send("audioBus", "bus" to "interface", "gain" to g)
            }
        }
        Text(
            "os ganhos ficam guardados no projeto (project.goni)",
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary.copy(alpha = .7f),
        )

        // ---- o 3D do AudioPlayer SELECIONADO (dist. mín/máx + barramento)
        Audio3dSection(snap)
    }
}

// ---------------------------------------------------------------------------
// UM FADER do misturador (o commit no onValueChangeFinished = 1 comando
// por ajuste — o manifesto escreve UMA vez, não por arrasto)
// ---------------------------------------------------------------------------
@Composable
private fun BusFader(label: String, value: Float, onCommit: (Float) -> Unit) {
    var local by remember(value) { mutableStateOf(value) }
    Column(
        Modifier
            .width(148.dp)
            .padding(horizontal = 6.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Text(
            label,
            style = MaterialTheme.typography.labelMedium,
            color = IllusionTokens.textPrimary,
        )
        Slider(
            value = local,
            onValueChange = { local = it },
            onValueChangeFinished = {
                runCatching { onCommit((local * 100).toInt() / 100f) }
            },
            valueRange = 0f..1f,
            modifier = Modifier.defaultMinSize(minHeight = 40.dp),
        )
        Text(
            "${(local * 100).toInt()}%",
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
        )
    }
}

// ---------------------------------------------------------------------------
// O 3D — as props do AudioPlayer do TIC SELECIONADO (o espetro publicado
// pela engine: posicional/rint/rext/bus/clip). A edição é o MESMO
// setComponentProp do Inspector (UM editor de propriedades, a lei da casa)
// ---------------------------------------------------------------------------
@Composable
private fun Audio3dSection(snap: EditorSnapshot) {
    val sel = snap.selection
    if (sel == 0L) return
    val comp = snap.inspector?.components?.firstOrNull { it.name == "AudioPlayer" }
        ?: return   // o TIC selecionado não tem AudioPlayer — a secção cala
    fun prop(id: String) = comp.props.firstOrNull { it.id == id }
    val posicional = prop("posicional")
    val rint = prop("rint")
    val rext = prop("rext")
    val bus = prop("bus")
    val clip = prop("clip")

    Column(Modifier.fillMaxWidth().padding(top = 4.dp)) {
        Text(
            "ÁUDIO DO TIC «${snap.inspector?.name ?: ""}»",
            style = MaterialTheme.typography.labelMedium,
            color = IllusionTokens.textSecondary,
        )
        // o CLIP atribuído (toque = atribuir o clip da pré-escuta em curso?
        // NÃO — a atribuição é EXPLÍCITA: o botão por baixo usa o clip em
        // pré-escuta; aqui mostra-se o estado)
        Row(
            Modifier.fillMaxWidth().defaultMinSize(minHeight = 40.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                "clip",
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textSecondary,
                modifier = Modifier.width(64.dp),
            )
            Text(
                clip?.value?.takeIf { it != "(sem)" } ?: "(sem)",
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textPrimary,
                modifier = Modifier.weight(1f),
            )
            // atribuir o CLIP EM PRÉ-ESCUTA ao AudioPlayer do TIC
            val prevClip = snap.audio?.preview?.clip?.takeIf { it.isNotEmpty() }
            if (prevClip != null) {
                AudioTabButton("Atribuir \"$prevClip\"") {
                    runCatching {
                        EditorClient.setComponentProp(sel, "AudioPlayer", "clip", prevClip)
                    }
                }
            }
        }
        // o 3D: o toggle + as distâncias mín/máx
        if (posicional != null && posicional.writable) {
            Row(
                Modifier.fillMaxWidth().defaultMinSize(minHeight = 40.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    "3D (atenuação por distância)",
                    style = MaterialTheme.typography.bodySmall,
                    color = IllusionTokens.textSecondary,
                    modifier = Modifier.weight(1f),
                )
                Switch(
                    checked = posicional.value == "sim",
                    onCheckedChange = { on ->
                        runCatching {
                            EditorClient.setComponentProp(
                                sel, "AudioPlayer", "posicional", on)
                        }
                    },
                )
            }
            if (posicional.value == "sim") {
                PropSlider("dist. mín", rint, sel)
                PropSlider("dist. máx", rext, sel)
            }
        }
        // o BARRAMENTO (as escolhas publicadas — efeitos/musica/interface)
        if (bus != null && bus.writable && bus.choices.isNotEmpty()) {
            Text(
                "barramento",
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textSecondary,
            )
            Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())) {
                bus.choices.forEach { choice ->
                    val active = choice.id == bus.value
                    Box(
                        Modifier
                            .defaultMinSize(minWidth = 40.dp, minHeight = 40.dp)
                            .background(
                                if (active) IllusionTokens.selectedRow
                                else IllusionTokens.element,
                                RoundedCornerShape(IllusionDims.cornerSm))
                            .clickable(role = Role.Button) {
                                runCatching {
                                    EditorClient.setComponentProp(
                                        sel, "AudioPlayer", "bus", choice.id)
                                }
                            }
                            .padding(horizontal = 12.dp),
                        contentAlignment = Alignment.Center,
                    ) {
                        Text(
                            choice.label,
                            style = MaterialTheme.typography.labelMedium,
                            color = if (active) IllusionTokens.electricAccent
                            else IllusionTokens.textPrimary,
                        )
                    }
                }
            }
        }
    }
}

/** um slider de PROPRIEDADE (o commit com o clamp publicado min..max). */
@Composable
private fun PropSlider(label: String, prop: PropInfo?, handle: Long) {
    if (prop == null || !prop.writable) return
    var local by remember(prop.value) {
        mutableStateOf(prop.value.toFloatOrNull() ?: 0f)
    }
    Column(Modifier.fillMaxWidth()) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                label,
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textSecondary,
                modifier = Modifier.weight(1f),
            )
            Text(
                "%.1f".format(local),
                style = MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textPrimary,
            )
        }
        Slider(
            value = local.coerceIn(prop.min.toFloat(), prop.max.toFloat()),
            onValueChange = {
                local = it.coerceIn(prop.min.toFloat(), prop.max.toFloat())
            },
            onValueChangeFinished = {
                runCatching {
                    EditorClient.setComponentProp(
                        handle, "AudioPlayer", prop.id, local)
                }
            },
            valueRange = prop.min.toFloat()..prop.max.toFloat(),
            modifier = Modifier.defaultMinSize(minHeight = 40.dp),
        )
    }
}

/** o botão de texto da aba (≥40dp; o estilo dos botões do canva). */
@Composable
private fun AudioTabButton(label: String, onClick: () -> Unit) {
    Box(
        Modifier
            .defaultMinSize(minWidth = 40.dp, minHeight = 40.dp)
            .background(IllusionTokens.panelAlt, RoundedCornerShape(IllusionDims.cornerSm))
            .clickable(role = Role.Button) { runCatching(onClick) }
            .padding(horizontal = 10.dp, vertical = 6.dp),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            label,
            style = MaterialTheme.typography.labelMedium,
            color = IllusionTokens.textPrimary,
        )
    }
}
