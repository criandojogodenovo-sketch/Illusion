package vv.goni.settings

import android.app.ActivityManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.Settings
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.paneTitle
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import java.util.Locale
import vv.goni.editor.AuthoredLighting
import vv.goni.editor.EditorClient
import vv.goni.editor.IllusionIcons
import vv.goni.editor.IllusionTokens as Tokens
import vv.goni.editor.ViewportRender
import vv.goni.hub.HubPill
import vv.goni.hub.hubAttempt
import vv.goni.hub.hubFailure
import vv.goni.hub.hubGlass

/** Open as the last child of the editor's root Box, above the workspace. */
@Composable
fun EditorSettingsWindow(onClose: () -> Unit) {
    val context = LocalContext.current
    fun close() {
        hubAttempt("fechar definições", onClose).onFailure { hubFailure(context) }
    }
    BackHandler(onBack = ::close)
    // Same Android window and measure path: no dialog-induced inset changes,
    // and the workspace rect continues to be published behind the settings.
    Box(
        Modifier.fillMaxSize().background(Tokens.hubScrimFade)
            .semantics { paneTitle = "Definições" }
            .pointerInput(Unit) {
                // Occupy this z-layer's hit path without consuming child controls.
                awaitPointerEventScope { while (true) awaitPointerEvent() }
            },
        contentAlignment = Alignment.Center,
    ) {
        // 1.2.10 (FASE 3.2) — o corpo vive em ProjectSettingsBody: a janela
        // flutuante E o separador «Definições do Projeto» do dock inferior
        // usam O MESMO corpo (a fonte única).
        ProjectSettingsBody(
            onClose = ::close,
            modifier = Modifier.padding(8.dp).widthIn(max = 760.dp).fillMaxWidth(0.96f).fillMaxHeight(0.94f),
        )
    }
}

/**
 * 1.2.10 (FASE 3.2) — O CORPO das definições do projeto: a janela
 * flutuante do editor E o separador «Definições do Projeto» do dock
 * inferior invocam ESTE corpo (a telemetria live vem do snapshot — o
 * mesmo `live` dos dois lados).
 */
@Composable
fun ProjectSettingsBody(onClose: () -> Unit, modifier: Modifier = Modifier) {
    val snapshot by EditorClient.snapshot.collectAsState()
    val bridgeOk by EditorClient.bridgeOk.collectAsState()
    val live = bridgeOk && snapshot.ok && snapshot.overlay && !snapshot.play.mode
    SettingsPage(onClose = onClose, inEditor = true,
        telemetry = snapshot.viewportRender.takeIf { live },
        lighting = snapshot.authoredLighting.takeIf { live },
        // 1.2.29 — a PROPORÇÃO da janela de jogo (o eco da engine: a fonte
        // é o settings.goni do projeto — a UI realça o pill que a ENGINE
        // tem, nunca o que ela própria mandou)
        playAspect = snapshot.play.aspect,
        modifier = modifier)
}

@Composable
internal fun SettingsPage(
    onClose: () -> Unit,
    modifier: Modifier = Modifier,
    inEditor: Boolean = false,
    telemetry: ViewportRender? = null,
    lighting: AuthoredLighting? = null,
    playAspect: String = "auto",
) {
    val context = LocalContext.current
    val state by rememberAppSettings()
    val weakDevice = remember(context) {
        hubAttempt("ler classe de memória") {
            val am = context.getSystemService(ActivityManager::class.java) ?: return@hubAttempt false
            val mi = ActivityManager.MemoryInfo()
            am.getMemoryInfo(mi)
            am.isLowRamDevice || mi.totalMem in 1L..(3L * 1024 * 1024 * 1024)
        }.getOrDefault(false)
    }
    Column(modifier.hubGlass(strong = true).padding(horizontal = 12.dp, vertical = 8.dp)) {
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text("Definições", Modifier.weight(1f), style = MaterialTheme.typography.titleLarge, color = Tokens.textPrimary)
            HubPill("Fechar", IllusionIcons.close, onClick = onClose)
        }
        BoxWithConstraints(Modifier.fillMaxWidth().weight(1f)) {
            val wide = maxWidth >= 610.dp
            if (wide) {
                Row(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(vertical = 6.dp),
                    horizontalArrangement = Arrangement.spacedBy(20.dp),
                ) {
                    Column(Modifier.weight(1.1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        RenderSettings(state.render, inEditor, telemetry, weakDevice)
                        PlayWindowSettings(playAspect)
                    }
                    Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        QualitySettings(inEditor, lighting)
                        GeneralSettings()
                    }
                }
            } else {
                Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(vertical = 6.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    RenderSettings(state.render, inEditor, telemetry, weakDevice)
                    PlayWindowSettings(playAspect)
                    QualitySettings(inEditor, lighting)
                    GeneralSettings()
                }
            }
        }
    }
}

/** 1.2.29 — A JANELA DE JOGO (o pedido do dono: a proporção do Play
 * em janela vem das DEFINIÇÕES DO PROJECTO). O pill ativo é o ECO da
 * engine (o settings.goni do projeto — persiste entre sessões); o toque
 * manda o setPlayAspect e o realce SÓ muda quando a engine confirmar
 * (a UI nunca assume o que ela própria mandou). A recusa honesta: um
 * rótulo fora da tabela nunca chega a sair daqui (a lista É a tabela). */
@Composable
private fun PlayWindowSettings(playAspect: String) {
    Section("Janela de jogo")
    Note("A proporção da janela ao tocar em Play. «Ecrã» usa o ecrã inteiro.")
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        vv.goni.editor.PLAY_ASPECTS.forEach { label ->
            androidx.compose.runtime.key(label) {
                HubPill(
                    if (label == "auto") "Ecrã" else label,
                    active = label == playAspect,
                    modifier = Modifier.weight(1f),
                ) {
                    EditorClient.send("setPlayAspect", "aspect" to label)
                }
            }
        }
    }
    if (playAspect !in vv.goni.editor.PLAY_ASPECTS) {
        Note("Proporção desconhecida ('$playAspect') — a engine decide.", warning = true)
    }
}

@Composable
private fun RenderSettings(render: RenderMode, inEditor: Boolean, telemetry: ViewportRender?, weak: Boolean) {
    val context = LocalContext.current
    Section("Resolução de render")
    Note("Apenas a cena 3D da viewport do editor. 1K = 1080 px e 2K = 1440 px de altura alvo.")
    RenderMode.entries.chunked(4).forEach { modes ->
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            modes.forEach { mode ->
                key(mode.wire) {
                    HubPill(mode.label, active = mode == render, modifier = Modifier.weight(1f)) {
                        AppSettingsStore.setRender(context, mode)
                    }
                }
            }
        }
    }
    val current = telemetry?.takeIf {
        it.requested == render.wire && it.mode == render.wire && it.width > 0 && it.height > 0
    }
    when {
        !inEditor -> Note("Resolução efetiva e FPS: abra um projeto para medir na viewport.")
        current == null -> Note("A aguardar a viewport e uma amostra do motor…")
        else -> {
            val destArea = current.viewportW.toDouble() * current.viewportH
            val pixelRatio = if (destArea > 0) (current.width.toDouble() * current.height / destArea) else 1.0
            val path = if (current.offscreen) "FBO" else "superfície"
            Note("Efetiva: ${current.width} × ${current.height} px · $path · ${decimal(pixelRatio)}× píxeis",
                prominent = true)
            if (current.fallback) {
                Note("FBO indisponível: a cena foi desenhada diretamente à resolução da viewport.", warning = true)
            } else if (current.limited) {
                Note("Escala limitada pelo orçamento de memória ou pela GPU.", warning = true)
            }
            Note(if (current.fps > 0) "FPS observado: ${decimal(current.fps.toDouble())}" else "FPS: a medir…",
                prominent = true)
            if (current.fps > 0 && current.baseline > 0 && render != RenderMode.NATIVE && !current.fallback) {
                val delta = current.fps - current.baseline
                val sign = if (delta >= 0) "+" else ""
                Note("$sign${decimal(delta.toDouble())} FPS vs. medição recente a 100% (não é um benchmark).")
            } else if (render != RenderMode.NATIVE && !current.fallback) {
                Note("Para comparar, meça primeiro a 100% com a mesma viewport.")
            }
        }
    }
    if (weak || (current?.fps?.let { it > 0 && it < 30 } == true)) {
        Note("Dispositivo com pouca memória ou FPS baixo: experimente 50% ou 75%.", warning = true)
    } else {
        Note("Escalas acima de 100% podem baixar o FPS e aumentar o uso de memória.")
    }
}

@Composable
private fun QualitySettings(inEditor: Boolean, lighting: AuthoredLighting?) {
    Section("Qualidade")
    if (inEditor) {
        var sendFailed by remember(lighting?.enabled) { mutableStateOf(false) }
        HubPill(
            label = "Usar TICs de Luz",
            active = lighting?.enabled == true,
            enabled = lighting != null,
            role = Role.Switch,
            modifier = Modifier.fillMaxWidth(),
        ) {
            if (lighting != null) {
                sendFailed = !EditorClient.sendChecked("setAuthoredLighting", "enabled" to !lighting.enabled)
            }
        }
        when {
            sendFailed -> Note("Não foi possível enviar à engine.", warning = true)
            lighting == null -> Note("Iluminação dos TICs indisponível nesta viewport.")
            !lighting.enabled -> Note("Iluminação direta original. Os TICs de Luz não foram alterados.")
            else -> {
                val ms = lighting.cpuMs?.let { String.format(Locale.getDefault(), "%.3f", it) }
                val submitted = lighting.submitted
                Note(if (ms != null) "CPU: $ms ms · recolha e envio de luzes no último quadro"
                     else "Custo CPU indisponível.", prominent = true)
                if (submitted != null) Note("Luzes enviadas: $submitted")
                Note("Não mede GPU. O interruptor só vale para esta sessão.")
            }
        }
    }
    Note("Perfis de qualidade · em breve")
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        listOf("Baixa", "Média", "Alta").forEach { preset ->
            key(preset) {
                HubPill(preset, enabled = false, modifier = Modifier.weight(1f), onClick = {})
            }
        }
    }
    Note("Sombras · em breve")
    listOf("GI e reflexos", "AO em ecrã", "Clusters").forEach { feature ->
        key(feature) {
            HubPill("$feature · em breve", enabled = false, modifier = Modifier.fillMaxWidth(), onClick = {})
        }
    }
    Note("Anti-aliasing · em breve")
    Note("Distância de desenho · em breve")
    Note("O motor ajusta o alcance da câmara à cena; não tem um controlo de qualidade global.")
}

@Composable
private fun GeneralSettings() {
    val context = LocalContext.current
    val lifecycleOwner = LocalLifecycleOwner.current
    var allFiles by remember { mutableStateOf<Boolean?>(null) }
    if (Build.VERSION.SDK_INT >= 30) {
        DisposableEffect(lifecycleOwner) {
            fun refresh() {
                allFiles = hubAttempt("estado do armazenamento") { Environment.isExternalStorageManager() }.getOrNull()
            }
            val observer = LifecycleEventObserver { _, event -> if (event == Lifecycle.Event.ON_RESUME) refresh() }
            hubAttempt("observar armazenamento") { lifecycleOwner.lifecycle.addObserver(observer) }
            refresh()
            onDispose { hubAttempt("parar de observar armazenamento") { lifecycleOwner.lifecycle.removeObserver(observer) } }
        }
    }
    Section("Geral")
    // 1.2.10 (FASE 3.2): o interruptor «Animação reduzida» SAIU — servia
    // apenas o olho animado do hub, e o hub novo é SEM fundo animado (o
    // EyeBackground deixou de ser invocado; nenhum outro consumidor lia
    // a preferência — verificado no grep de HubMotion/MOTION_KEY).
    if (Build.VERSION.SDK_INT >= 30) {
        HubPill("Acesso a ficheiros…", modifier = Modifier.fillMaxWidth()) {
            context.startActivity(Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                Uri.parse("package:" + context.packageName)))
        }
        Note(when (allFiles) {
            true -> "Acesso a todos os ficheiros concedido."
            false -> "Acesso a todos os ficheiros desativado."
            null -> "Estado da permissão indisponível."
        })
    }
}

private fun decimal(value: Double): String = String.format(Locale.getDefault(), "%.1f", value)

@Composable
private fun Section(label: String) {
    Text(label, style = MaterialTheme.typography.titleMedium, color = Tokens.sapphireSoft)
}

@Composable
private fun Note(label: String, prominent: Boolean = false, warning: Boolean = false) {
    Text(label, style = MaterialTheme.typography.bodySmall,
        color = if (warning) Tokens.warn else if (prominent) Tokens.textPrimary else Tokens.textSecondary)
}
