package vv.goni.editor

// ILLUSION 1.1.0 (STAGE 1.1) — O CLIENTE DA PONTE EDITOR↔ENGINE (v2).
//
// O modelo de threading (o contrato do editor-bridge/EditorBridge.h):
//   · COMANDOS são assíncronos: `send` enfileira no nativo (mutex curto)
//     e a engine drena no ponto seguro do frame — nunca esperamos;
//   · O ESTADO volta por SNAPSHOTS: uma thread própria faz poll a 10 Hz
//     (o mesmo ritmo de publicação da engine), decodifica o JSON e
//     publica num StateFlow — a UI recompõe com o estado IMUTÁVEL;
//   · AS MINIATURAS vêm por blob (bytes) e vivem numa LruCache — o decode
//     acontece na thread do poll, nunca na composição.
//
// A 1.1.0 (o protocolo 2 da bridge): o CATÁLOGO (a descoberta REAL — os
// presets e componentes publicados PELA ENGINE; a UI NUNCA hardcodifica
// listas), o ESTADO DO EDITOR (canUndo/canRedo/snap/lastSaveOk), o DIRTY
// da cena e os METADADOS de edição das props (id/tipo/editável/limites —
// o Inspector distingue o editável do «só leitura» SEM adivinhar).
//
// A UI Compose NUNCA toca no JNI diretamente: tudo passa por aqui (a
// ponte é a única superfície — jni_parity afere os 4 nativos).

import android.content.Context
import android.os.SystemClock
import android.util.Log
import android.util.LruCache
import java.util.UUID
import java.util.concurrent.atomic.AtomicLong
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.mapNotNull
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull
import org.json.JSONArray
import org.json.JSONObject
import vv.goni.ProjectStorageDiagnostics
import vv.goni.settings.AppSettingsStore
import vv.goni.hub.hubAttempt

/** Um TIC da hierarquia (a unidade é TIC — o vocabulário da casa). */
data class TicNode(
    val handle: Long,
    val name: String,
    val kind: String,
    val visible: Boolean,
    val children: List<TicNode>,
)

// ---- 1.1.0: O CATÁLOGO (a descoberta real — a ENGINE é a fonte) --------

/** Um preset de criação de TIC (o «+» da hierarquia). */
data class PresetInfo(
    val name: String,       // o contrato do createTic
    val label: String,      // o rótulo da UI
    val desc: String,       // o que cria (a UI explica)
    val cat: String,        // a categoria do diálogo
    val icon: String,       // o glifo (o kind do ticIcon)
    val special: Boolean,   // o Camera (o caminho próprio do main.cpp)
    // 1.2.4.3 — o motivo de BLOQUEIO (o padrão attachable/reason do
    // «Adicionar componente»): o WorldEnvironment é um singleton lógico
    // da cena — quando já existe um, a engine marca-o AQUI e a UI
    // desativa a linha com o aviso claro (nunca silêncio).
    val reason: String? = null,
)

/** Um componente do registo da engine (o «Adicionar componente»). */
data class CompInfo(
    val name: String,        // a chave do attach/detach/setComponentProp
    val label: String,
    val desc: String,
    val cat: String,
    val attachable: Boolean, // a engine instancia com segurança?
    val requires: String?,   // a dependência real (o TouchControls→InputMap)
    val reason: String?,     // porque NÃO é attachable (a UI explica)
)

// ---- 1.1.0: os METADADOS de edição das props do Inspector -------------

data class PropChoice(val id: String, val label: String)

/** Uma propriedade de componente (leitura REAL + o contrato de escrita). */
data class PropInfo(
    val id: String,          // o contrato do setComponentProp
    val key: String,         // o rótulo PT
    val value: String,       // o valor atual (números "a,b,…" nos arrays)
    val writable: Boolean,   // w=0 é «só leitura» — a UI MARCA, não finge
    val type: String,        // n=número · b=booleano · s=texto · a=array · e=escolha · t=asset (1.2.13)
    val min: Double,
    val max: Double,
    val step: Double,
    val hex: Boolean,        // a UI desenha o chip de cor
    val linear: Boolean = false,  // 1.2.13: cor LINEAR (o seletor converte à exibição)
    val choices: List<PropChoice> = emptyList(),
) {
    /** as componentes numéricas do valor (arrays "a,b,c"). */
    fun numbers(): List<Double> = value.split(",").map {
        it.trim().toDoubleOrNull()?.takeIf(Double::isFinite) ?: return emptyList()
    }
}

/** Um componente do TIC selecionado (com o nome do registo). */
data class TicComponent(
    val name: String,        // a chave do detach/setComponentProp
    val label: String,
    val props: List<PropInfo>,
    val scriptFile: String = "",
    val scriptExports: List<ScriptExport> = emptyList(),
    val scriptHasSource: Boolean = false,
    val scriptRunning: Boolean = false,
    val scriptDiagnostic: ScriptDiagnostic? = null,
)

data class ScriptExport(val name: String, val type: String, val value: String, val writable: Boolean)
data class ScriptDiagnostic(val line: Int, val message: String)

internal fun JSONObject.scriptDiagnostic(): ScriptDiagnostic? =
    optString("message").takeIf(String::isNotBlank)?.let { ScriptDiagnostic(optInt("line"), it) }

/** O estado do Inspector do TIC selecionado. */
data class InspectorState(
    val handle: Long,
    val name: String,
    val kind: String,
    val visible: Boolean,
    val hasTransform: Boolean,
    val px: Float, val py: Float, val pz: Float,
    val rx: Float, val ry: Float, val rz: Float,
    val sx: Float, val sy: Float, val sz: Float,
    val components: List<TicComponent>,
)

/** O estado de play da engine.
 *
 * 1.2.29 — A JANELA DE PLAY SOBREPOSTA: `window` é o ECO do rect que a
 * engine ACEITOU (o par comando→eco do contrato de sempre; ok=false =
 * a engine ainda sem janela — o Play clássico de ecrã inteiro) e
 * `aspect` é a PROPORÇÃO REAL da engine (a fonte é o settings.goni do
 * projeto via bridge — a UI nunca assume o que ela própria mandou). */
data class PlayState(
    val mode: Boolean,
    val paused: Boolean,
    val windowOk: Boolean = false,
    val windowX: Float = 0f, val windowY: Float = 0f,
    val windowW: Float = 0f, val windowH: Float = 0f,
    val aspect: String = "auto",
    // 1.3.5 — a CÂMARA DE JOGO existe? (o aviso claro da janela de Play
    // quando o jogo corre na câmara do EDITOR por fallback — a engine é
    // a fonte: o campo "play.camera" do snapshot)
    val camera: Boolean = true,
)

/** 1.2.0 — o ECO do rect do viewport (a engine ACEITOU o rect publicado?). */
data class ViewportEcho(
    val ok: Boolean,
    val x: Float, val y: Float, val w: Float, val h: Float,
)

/** Actual output of the last presented scene frame, distinct from the request. */
data class ViewportRender(
    val requested: Int, val mode: Int,
    val width: Int, val height: Int, val viewportW: Int, val viewportH: Int,
    val offscreen: Boolean, val limited: Boolean, val fallback: Boolean,
    val fps: Float, val baseline: Float,
)

/**
 * 1.2.10 (FASE 3.2) — AS CAMADAS DE DESENHO da viewport (o toggle
 * «Grelha» da toolbar Compose): a bridge publica o estado REAL em
 * "viewportLayers" {"grid":bool,"gizmos":bool}. Objeto ADITIVO — a
 * bridge velha não o publica (null = o default honesto da casa: grelha
 * e gizmos LIGADOS).
 * 1.2.31 — a camada «colliders» (os colisores visíveis): default ON
 * no editor; a persistência é da UI (pref editor_show_colliders) e a
 * ENGINE é a fonte do estado de sessão (o toggle lê o snapshot).
 * 1.3.0 — a camada «icons» (o altifalante do Som + o losango dos TICs
 * de campo): o MESMO modelo do colliders (default ON, pref da UI).
 */
data class ViewportLayers(
    val grid: Boolean = true,
    val gizmos: Boolean = true,
    val colliders: Boolean = true,
    val icons: Boolean = true,
    // 1.3.5 — a GRELHA EM PLAY (o toggle explícito do chrome da janela;
    // default OFF — «esconde a grelha em Play, salvo toggle explícito»)
    val playGrid: Boolean = false,
)

/**
 * 1.3.0 (AUDITORIA-TPS §6) — A LISTA DE CENAS do manifesto (o menu
 * «Cenas» da UI Compose): "scenes" {"active":N,"list":[nomes]} — os
 * nomes são os de EXIBIÇÃO (basename sem extensão) e os ops trocam por
 * ÍNDICE. Objeto ADITIVO: a bridge velha não o publica (null = o menu
 * das cenas não aparece — o fallback honesto de sempre).
 */
data class ScenesState(
    val active: Int,
    val list: List<String>,
)

/**
 * 1.3.0 (AUDITORIA-TPS §0.3) — O PEDIDO DE RECUPERAÇÃO DO AUTO-SAVE:
 * o campo "autosave" {"ask":true} SÓ existe quando a engine tem
 * trabalho não guardado mais recente que o principal (o g_editor.autoAsk
 * armado 1× no boot). O diálogo Compose pergunta; as escolhas voltam
 * pelos ops autosaveRecover/autosaveDiscard.
 */
data class AutosaveAsk(
    val ask: Boolean,
)

/** fase/terreno T2 — o estado da ESCULTURA (os params vivem NA ENGINE;
 * decodificado com os defaults da casa quando o objeto falta — a bridge
 * velha nunca mente, só não esculpe). */
data class SculptState(
    val tool: Int,
    val radius: Float,
    val strength: Float,
    val falloff: Float,
    val layer: Int = 1,   // fase/terreno T3: a camada do pincel de pintar
) {
    companion object {
        val OFF = SculptState(0, 2f, 1f, 0.5f, 1)
    }
}

/**
 * 1.2.11 (FASE 4 · o Canva do dono) — UM ELEMENTO da árvore de UI com o
 * rect RESOLVIDO pela engine (âncoras + safe-area + containers — o Kotlin
 * desenha o canvas POR ESTES rects, NUNCA replica as fórmulas). Os kinds
 * "joystick"/"botao" são os controlos de toque do TIC dono (os rects do
 * layoutFor — aparecem no canvas E NÃO SÓ em Play).
 */
data class UiTreeItem(
    val handle: Long,
    val name: String,
    val kind: String,
    val x: Float, val y: Float, val w: Float, val h: Float,
    val rot: Float,
    val visible: Boolean,
    val opacity: Float,
    val parentIdx: Int,   // -1 = topo (o resolver dispõe os filhos)
    // 1.3.7 (AUDITORIA-UI §4-C4) — o PONTO DE ÂNCORA no palco (a engine
    // publica o sítio de cada âncora — o gizmo desenha a cruz AQUILO)
    val anchorX: Float = 0f,
    val anchorY: Float = 0f,
)

/** o PALCO da UI (a resolução do jogo + os elementos resolvidos). */
data class UiTreeState(
    val stageW: Float,
    val stageH: Float,
    val root: Long,
    val items: List<UiTreeItem>,
)

/** 1.3.7 (AUDITORIA-UI §4-C1) — o PREVIEW do Canva: o PNG base64
 * RENDERIZADO PELA ENGINE com o MESMO código do Play (drawUiTreePreview);
 * v = a versão (avança a CADA render); png viaja SÓ quando muda (null =
 * usar o cache da UI — o desenho de sempre fica para o fallback). */
data class UiPreviewState(
    val version: Int,
    val png: String?,
)

/** 1.2.11 (a aba Áudio) — um CLIP do projeto (o catálogo .gi da pasta
 * audio). NOTA 1.2.13: o texto antigo citava o glob da pasta com um
 * asterisco — a sequência barra-asterisco DENTRO do comentário abria um
 * comentário ANINHADO (Kotlin aninha comentários de bloco!) e engolia o
 * resto do ficheiro («Unclosed comment» no CI — a causa raiz das 782
 * cascata do run da 1.2.12; os .kt nunca tinham ido ao kotlinc). */
data class AudioClipInfo(
    val rel: String,
    val secs: Float,
    val codec: String,
)
/** o MISTURADOR (os 3 barramentos persistidos no manifesto do projeto). */
data class AudioMixerState(
    val efeitos: Float = 1f,
    val musica: Float = 1f,
    val interfaceGanho: Float = 1f,
)

/** o PREVIEW da aba (a voz única do editor; clip vazio = parado). */
data class AudioPreviewState(
    val clip: String,
    val pos: Float,   // 0..1 (-1 = parado)
)

/** a SECÇÃO «audio» inteira do snapshot (objeto ADITIVO — null = a bridge
 * velha; a UI mostra o vazio honesto). */
data class AudioTabState(
    val clips: List<AudioClipInfo> = emptyList(),
    val mixer: AudioMixerState = AudioMixerState(),
    val preview: AudioPreviewState = AudioPreviewState("", -1f),
)

/** 1.2.12 (FASE 5 · a aba Diálogos) — UMA FALA do diálogo selecionado
 * (o ramo: as opções A/B com rótulo, destino, condição e comandos). */
data class DialogFala(
    val quem: String,
    val texto: String,
    val optA: String = "",
    val optB: String = "",
    val pA: Int = -1,     // -1 = fechar; >= 0 = a linha do salto
    val pB: Int = -1,
    val condA: String = "",
    val condB: String = "",
    val cmdA: String = "",
    val cmdB: String = "",
)

/** o NPC selecionado (os waypoints por NOME + o link ao diálogo). */
data class DialogNpcState(
    val nome: String,
    val waypoints: List<String> = emptyList(),
    val speed: Float = 2f,
    val loop: Boolean = true,
    val dialog: String = "",
)

/** a SECÇÃO «dialogs» inteira do snapshot (o TIC de diálogo selecionado
 * + o NPC selecionado + os TICs de diálogo da cena para os pickers). */
data class DialogsTabState(
    val dialogTics: List<String> = emptyList(),
    val selecionado: DialogFalaSelecionado? = null,
    val npc: DialogNpcState? = null,
)

data class DialogFalaSelecionado(
    val nome: String,
    val falas: List<DialogFala> = emptyList(),
)

/** c33-rendering-mobile — Engine acknowledgement and CPU-only cost for the last lighting submission. */
data class AuthoredLighting(
    val enabled: Boolean,
    val cpuMs: Double?,
    val submitted: Long?,
)

/** 1.1.0 — o estado do EDITOR (undo/redo/snap/save/dirty).
 *  1.3.2 — os ecos do parity §0: panMode (a mãozinha) + clip (o Colar). */
data class EditorState(
    val canUndo: Boolean,
    val canRedo: Boolean,
    val snap: Float,
    val lastSaveOk: Boolean,
    val panMode: Boolean = false,
    val clip: Boolean = false,
)

/** As estatísticas do frame (a FONTE ÚNICA DrawStats da engine). */
data class EngineStats(
    val fps: Float, val tics: Int, val verts: Int,
    val drawCalls: Int, val instances: Int,
)

/**
 * 1.2.4.3 — a JANELA DE PERF do motor (o «colar» do dono no C33): o
 * frameMs de CADA frameTick (o último/a média/o máx), os uploads de
 * geometria drenados e a fila da bridge (drenados + o pico). Objeto
 * ADITIVO do snapshot — a bridge velha não o publica (null = sem vigia).
 */
data class EnginePerf(
    val frames: Int,
    val tick: Long,
    val frameMs: Double,
    val frameAvgMs: Double,
    val frameMaxMs: Double,
    val uploads: Int,
    val queueDrained: Int,
    val queueMax: Int,
)

/** O estado do job de import (atómicos da engine). */
data class ImportState(
    val active: Boolean,
    val bytesDone: Long,
    val bytesTotal: Long,
)

/** Uma entrada de diretório do browser de assets. */
data class FsEntry(
    val name: String,
    val rel: String,
    val isDir: Boolean,
    val kind: String,
    val bytes: Long,
    val mtime: Double,
)

/** O resultado assíncrono de uma operação de ficheiro (por reqId). */
data class FsResult(
    val reqId: Long,
    val ok: Boolean,
    val err: String?,
    val entries: List<FsEntry>,
    val data: JSONObject?,
)

/** Resposta da engine à solicitação de attach; distinta da aceitação na fila. */
data class AttachResult(
    val reqId: String,
    val handle: Long,
    val component: String,
    val ok: Boolean,
    val err: String?,
)

/** Uma linha da consola da engine. */
data class ConsoleLine(val raw: String, val id: String) {
    // 1.3.8 (F3 · ESTUDO-UI-EDITOR §1.5): o nível lido pelo parse ROBUSTO
    // (parseConsoleLevel — a «X/GONI» depois da hora; o índice fixo
    // raw[10]/raw[11] caía no «:» da hora e devia '?' nas linhas reais)
    val level: Char get() = parseConsoleLevel(raw)
    val text: String get() = raw
}

/**
 * 1.2.19 (Bloco G · a fase de paridade) — o CATÁLOGO DE ASSETS do picker do
 * Inspector: a MESMA lista do seletor C++ (publicada pela engine no objeto
 * aditivo "assets" — os .gmesh da pasta assets + meshes/ legado; a UI nunca
 * hardcodifica). NOTA (a lição da 1.2.13): NUNCA a sequência «barra-asterisco»
 * dentro de um KDoc — o Kotlin ANINHA comentários de bloco.
 */
data class AssetsCatalog(
    val meshes: List<String> = emptyList(),
    val textures: List<String> = emptyList(),
)

/**
 * 1.2.27 (HOTFIX do boot) — O ESTADO DO ARRANQUE da engine (o objeto
 * aditivo "boot" do snapshot: o mínimo publicado nas mudanças do boot + o
 * campo do snapshot completo). O print do dono 1.2.26: a UI ficava no «a
 * engine a arrancar…» PARA SEMPRE porque o snapshot completo só é publicado
 * pelo frameTick — que NUNCA corre sem g_ready. Com o boot visível a UI
 * mostra o PASSO corrente e o MOTIVO da falha (o dono vê onde parou sem
 * adb).
 */
data class BootState(
    val ready: Boolean,
    val step: String,
    val fail: String,
    val retries: Int,
    val frames: Long,
)

/**
 * O SNAPSHOT completo do editor (o JSON publicado pela engine, decodificado
 * uma vez por poll — a UI consome o objeto imutável).
 */
data class EditorSnapshot(
    val protocol: Int,
    val ok: Boolean,
    val projectName: String,
    val sceneName: String,
    val play: PlayState,
    val overlay: Boolean,
    val viewportEcho: ViewportEcho,
    val gizmoMode: Int,
    val editor: EditorState,
    val dirty: Boolean,
    val catalogPresets: List<PresetInfo>,
    val catalogComponents: List<CompInfo>,
    val stats: EngineStats,
    val selection: Long,
    val hierarchy: List<TicNode>,
    val inspector: InspectorState?,
    val consoleLines: Long,
    val consoleErrors: Long,
    val consoleTail: List<ConsoleLine>,
    val fsResults: List<FsResult>,
    val importState: ImportState,
    val attachResults: List<AttachResult> = emptyList(),
    val animation: AnimationState? = null,
    val animationResults: Map<String, AnimationResult> = emptyMap(),
    val viewportRender: ViewportRender? = null,
    val viewportLayers: ViewportLayers? = null,                         // 1.2.10 (FASE 3.2) — as camadas (grelha/gizmos)
    val sculpt: SculptState? = null,                                  // fase/terreno T2
    val authoredLighting: AuthoredLighting? = null,                   // c33-rendering-mobile
    val perf: EnginePerf? = null,                                     // 1.2.4.3 — a vigia do «colar»
    val uiTree: UiTreeState? = null,   // 1.2.11 (FASE 4) — o Canva
    val uiPreview: UiPreviewState? = null,  // 1.3.7 — o render da ENGINE
    val audio: AudioTabState? = null,  // 1.2.11 (FASE 4) — a aba Áudio
    val dialogs: DialogsTabState? = null,  // 1.2.12 (FASE 5) — a aba Diálogos
    val boot: BootState? = null,   // 1.2.27 (HOTFIX) — o arranque visível
    val assets: AssetsCatalog = AssetsCatalog(),  // 1.2.19 (Bloco G) — o picker do Inspector
    val scenes: ScenesState? = null,   // 1.3.0 — o menu «Cenas»
    val autosave: AutosaveAsk? = null,   // 1.3.0 — o diálogo de recuperação
)

private fun emptySnapshot() = EditorSnapshot(
    protocol = 0, ok = false, projectName = "", sceneName = "",
    play = PlayState(false, false), overlay = false,
    viewportEcho = ViewportEcho(false, 0f, 0f, 0f, 0f),
    gizmoMode = 0,
    editor = EditorState(false, false, 0f, false),
    dirty = false,
    catalogPresets = emptyList(), catalogComponents = emptyList(),
    stats = EngineStats(0f, 0, 0, 0, 0), selection = 0L,
    hierarchy = emptyList(), inspector = null,
    consoleLines = 0, consoleErrors = 0, consoleTail = emptyList(),
    fsResults = emptyList(), importState = ImportState(false, 0, 0),
)

// A ponte com o nativo vive na VvActivity (o loadLibrary da casa + o
// RegisterNatives da StorageBridge — o gate jni_parity afere OS 4 nativos
// declarados NA VvActivity.java; o client chama os wrappers públicos)
private fun nativeBridgePing(): String = vv.goni.VvActivity.bridgePing()
private fun nativeBridgeSnapshot(): String = vv.goni.VvActivity.bridgeSnapshot()
private fun nativeBridgeCommand(json: String) = vv.goni.VvActivity.bridgeCommand(json)
private fun nativeBridgeBlob(key: String): ByteArray? = vv.goni.VvActivity.bridgeBlob(key)

/**
 * 1.2.4.4 — A SONDA não bloqueante (o dump do detector de travamento):
 * try_lock no mutex da bridge — held=true é a PISTA (o mutex PRESO noutro
 * lado); com o lock em mão devolve a fila + o anel dos últimos comandos.
 * Nunca espera: o dump escrito por aqui não pode virar a vítima do que
 * diagnostica.
 */
fun bridgeProbe(): String =
    runCatching { vv.goni.VvActivity.bridgeProbe() }
        .getOrDefault("sonda indisponível")

/**
 * O CLIENTE da ponte — singleton (uma engine por processo).
 *
 * O ciclo: [start] lança o poll (10 Hz, Dispatchers.IO); [send] enfileira
 * comandos; [thumb] serve os bytes das miniaturas (LruCache + blob do
 * nativo); [stop] encerra o poll. O protocolo é aferido pelo ping — uma
 * bridge mais velha é RECUSADA (a UI mostra «bridge indisponível», nunca
 * dados podres fingindo-se de estado).
 */
object EditorClient {

    private const val POLL_MS = 100L      // o mesmo ritmo de publicação
    private const val PROTOCOL = 2        // o kProtocol 1.1.0 do EditorBridge.h
    private const val ATTACH_TIMEOUT_MS = 5_000L
    private const val ATTACH_TAG = "EditorAttach"

    private val _snapshot = MutableStateFlow(emptySnapshot())
    val snapshot: StateFlow<EditorSnapshot> = _snapshot

    private val _bridgeOk = MutableStateFlow(false)
    val bridgeOk: StateFlow<Boolean> = _bridgeOk

    /**
     * 1.2.27 (HOTFIX do boot) — o relógio do arranque: TRUE quando o motor
     * está PRESO no boot (sem tick por >5 s — o snapshot mínimo congelado
     * no MESMO passo/frames, ou nenhum sinal de vida desde o arranque do
     * poll). A UI troca o «a engine a arrancar…» pelo aviso honesto com o
     * passo — o print do dono 1.2.26 não volta a acontecer CEGO.
     */
    private val _bootStalled = MutableStateFlow(false)
    val bootStalled: StateFlow<Boolean> = _bootStalled
    private var bootStallFingerprint = ""
    private var bootStallSinceMs = 0L

    private var pollJob: Job? = null
    private val scope = CoroutineScope(Dispatchers.IO)

    private val thumbCache = LruCache<String, ByteArray>(48)
    private val reqCounter = AtomicLong(1L)

    /** O último ack de erro (o «vermelho honesto» da consola). */
    private val pendingThumbReq = HashSet<String>()

    // 1.3.5 — O ACK DOS ERROS (o MESMO contrato do ponto vermelho do
    // BottomPanel C++ · ui/BottomPanel.h:124-126: «o ponto acende de novo
    // SÓ com um E/»): o contador da engine é MONÓTONO (cumulativo desde o
    // arranque — os 215 do print do dono), e o ponto vermelho comparava-o
    // com ZERO (acceso PERMANENTE — a causa do ponto «sem explicação» no
    // print 1.3.4). O ack regista o que o dono JÁ VIU: a Consola VISTA
    // (composta) faz o ack; o ponto acende só com erros NOVOS a partir
    // daí. Estado de UI em StateFlow — a barra de topo lê-o sem polling.
    // 1.3.8 (F2 · ESTUDO-UI-EDITOR §1.1-6): o -1 é SÓ o «ainda sem
    // snapshot» — o PRIMEIRO snapshot da sessão fica o BASELINE (com 0
    // erros o ponto fica VERDE e o chip não nasce; os «novos» contam
    // desde esse snapshot ou desde a última Consola VISTA; o g_errCount
    // segue cumulativo — o contador nunca desce).
    private val _consoleAck = MutableStateFlow(-1L)
    val consoleAck: StateFlow<Long> = _consoleAck

    /** 1.3.5 — a Consola vista: o ack come os erros atuais (chamado pelo
    // corpo da Consola quando está NO ECRÃ — o dono VIU as linhas). */
    fun ackConsoleErrors(seen: Long) {
        if (seen > _consoleAck.value) _consoleAck.value = seen
    }

    fun start(context: Context) {
        if (pollJob?.isActive == true) return
        val appContext = context.applicationContext
        // 1.2.4.3 — a VIGIA do «colar» acompanha o poll (o Choreographer na
        // main + o relatório GoniPerf a cada ~5 s; runCatching lá dentro).
        // 1.2.4.4 — ganha o CONTEXTO: o dump do travamento grava em filesDir
        // (o AtomicFile do MESMO molde do capturador de crashes).
        PerfMonitor.start(appContext)
        pollJob = scope.launch {
            var lastRenderRequestAt = -1_000L
            var lastRenderRequest: Int? = null
            while (isActive) {
                try {
                    val ping = nativeBridgePing()
                    val ok = ping.startsWith("ok $PROTOCOL ")
                    _bridgeOk.value = ok
                    if (ok) {
                        val raw = nativeBridgeSnapshot()
                        if (raw.isNotEmpty()) {
                            val next = decode(JSONObject(raw))
                            _snapshot.value = next
                            // 1.3.8 (F2 · ESTUDO-UI-EDITOR §1.1-6): o
                            // BASELINE do ack — o -1 arrancava o «0 erro(s)
                            // novo(s)» a vermelho com 0 erros (0 > −1);
                            // o PRIMEIRO snapshot da sessão fica o piso e os
                            // «novos» contam a partir dele (a semântica
                            // cumulativa do g_errCount mantém-se — o ack só
                            // sobe, o contador nunca desce).
                            if (_consoleAck.value == -1L) {
                                _consoleAck.value = next.consoleErrors
                            }
                            // 1.2.27 (HOTFIX do boot) — o detector do arranque
                            // PRESO: o fingerprint do boot (passo+falha+
                            // retries+frames) CONGELADO por >5 s, ou nenhum
                            // sinal de vida (boot nulo + fps/tics a zero)
                            // desde o arranque do poll — a UI mostra o aviso
                            // honesto em vez do «a arrancar…» eterno
                            val b = next.boot
                            // o arranque está PENDENTE enquanto o boot não
                            // completa (b nulo = bridge velha ou o 1.º ms —
                            // o fingerprint de fps/tics cobre esse caso)
                            val arranquePendente = b == null || !b.ready
                            if (!arranquePendente) {
                                bootStallFingerprint = ""
                                bootStallSinceMs = 0L
                                _bootStalled.value = false
                            } else {
                                val nowMs = SystemClock.elapsedRealtime()
                                val fp = if (b != null) {
                                    "${b.step}|${b.fail}|${b.retries}|${b.frames}"
                                } else {
                                    "sem-boot|fps=${next.stats.fps.toInt()}|tics=${next.stats.tics}"
                                }
                                if (fp == bootStallFingerprint && bootStallSinceMs > 0L) {
                                    _bootStalled.value = nowMs - bootStallSinceMs > 5_000L
                                } else {
                                    bootStallFingerprint = fp
                                    bootStallSinceMs = nowMs
                                }
                            }
                            // 1.2.4.3 — a vigia do «colar»: o monitor lê a
                            // janela de perf do motor e decide sozinho o
                            // ritmo do relatório (runCatching lá dentro)
                            PerfMonitor.onSnapshot(next)
                            // Compare with engine acknowledgement, so activity/context
                            // recreation or a full command queue cannot lose a preference.
                            val ack = next.viewportRender
                            if (ack != null) {
                                hubAttempt("sincronizar resolução da viewport") {
                                    val mode = AppSettingsStore.renderMode(appContext).wire
                                    val now = SystemClock.elapsedRealtime()
                                    if (ack.requested != mode &&
                                        (lastRenderRequest != mode || now - lastRenderRequestAt >= 500)
                                    ) {
                                        nativeBridgeCommand(commandJson("setViewportRenderMode", "mode" to mode))
                                        lastRenderRequest = mode
                                        lastRenderRequestAt = now
                                    }
                                }
                            }
                        }
                    }
                } catch (t: Throwable) {
                    _bridgeOk.value = false
                    // a ponte ainda não acordou (boot da engine) — o poll
                    // segue; a UI mostra o carregamento honesto
                }
                delay(POLL_MS)
            }
        }
    }

    fun stop() {
        pollJob?.cancel()
        pollJob = null
        PerfMonitor.stop()   // 1.2.4.3 — a vigia desliga com o poll
        // 1.3.8 (F2): a sessão nova parte do BASELINE novo — o primeiro
        // snapshot seguinte comanda (não do ack da sessão morta: a
        // engine pode re-arrancar e zerar o g_errCount)
        _consoleAck.value = -1L
    }

    private fun commandJson(op: String, vararg args: Pair<String, Any?>): String {
        val o = JSONObject().put("op", op)
        for ((k, v) in args) {
            val value = if ((k == "handle" || k == "parent") && v is Long) {
                TicHandleWire.encode(v)
            } else v
            o.put(k, value ?: JSONObject.NULL)
        }
        return o.toString()
    }

    /** Envia um comando (assíncrono — a engine drena no frame seguinte). */
    fun send(op: String, vararg args: Pair<String, Any?>) {
        sendChecked(op, *args)
    }

    /** Aceitação da fila JNI; os comandos com resposta confirmam a mutação à parte. */
    internal fun sendChecked(op: String, vararg args: Pair<String, Any?>): Boolean =
        runCatching { nativeBridgeCommand(commandJson(op, *args)) }.getOrDefault(false)

    /** Envia um comando fs e devolve o reqId (a correlação do resultado). */
    fun sendFs(op: String, vararg args: Pair<String, Any?>): Long {
        val reqId = reqCounter.getAndIncrement()
        send(op, *args, "reqId" to reqId)
        return reqId
    }

    /** A aceitação na fila não confirma uma leitura, escrita ou compilação. */
    internal suspend fun requestFs(op: String, vararg args: Pair<String, Any?>): FsResult {
        val reqId = reqCounter.getAndIncrement()
        fun failure(message: String) = FsResult(reqId, false, message, emptyList(), null)
        val queued = runCatching {
            nativeBridgeCommand(commandJson(op, *args, "reqId" to reqId))
        }.getOrDefault(false)
        if (!queued) return failure("A ponte não aceitou o pedido.")
        return withTimeoutOrNull(8_000L) {
            snapshot.mapNotNull { snap -> snap.fsResults.lastOrNull { it.reqId == reqId } }.first()
        } ?: failure("O motor não confirmou o pedido a tempo.")
    }

    /** `dir` é relativo: "" representa a pasta do projeto, nunca "/". */
    internal suspend fun listProject(context: Context, source: String, dir: String): FsResult {
        // A sonda não alimenta a lista: a resposta do browser vem do nativo.
        scope.launch {
            runCatching { ProjectStorageDiagnostics.logBrowser(context, source, dir) }
                .onFailure { Log.w(ProjectStorageDiagnostics.TAG, "$source: diagnóstico da listagem falhou", it) }
        }
        return requestFs("fsList", "source" to source, "dir" to dir)
    }

    /**
     * Os bytes de uma miniatura (pede à engine na 1ª vez — o frameTick
     * materializa devagar; o poll seguinte apanha o blob pronto).
     */
    fun thumb(rel: String): ByteArray? {
        val key = "thumb:$rel"
        thumbCache.get(key)?.let { return it }
        if (pendingThumbReq.contains(rel)) {
            // já pedida — o blob pode já ter chegado à engine
            val bytes = nativeBridgeBlob(key)
            if (bytes != null && bytes.isNotEmpty()) {
                thumbCache.put(key, bytes)
                pendingThumbReq.remove(rel)
            }
            return bytes
        }
        sendFs("fsThumb", "rel" to rel)
        pendingThumbReq.add(rel)
        return null
    }

    // ---- 1.1.0: os helpers da edição por componente ---------------------

    /** Escreve UMA propriedade de componente (o commit por campo). */
    fun setComponentProp(handle: Long, component: String, prop: String,
                         value: Any): Boolean = runCatching {
        sendChecked(
            "setComponentProp",
            "handle" to handle,
            "component" to component,
            "prop" to prop,
            // O org.json do Android não escreve um List como array em put().
            "value" to if (value is List<*>) JSONArray(value) else value,
        )
    }.getOrDefault(false)

    // ---- 1.2.19 (Bloco G): o PICKER de assets + o heightmap do terreno ----

    /**
     * Atribui um asset do catálogo ao MeshRenderer do TIC pela FONTE ÚNICA
     * (o applyAssetPick da engine: bind real + fit + slots + undo).
     * kind "mesh" (rel "cube" = o cubo; "" = limpar) | "texture" (slot 0..4).
     * Devolve null em sucesso; senão a mensagem honesta da engine.
     */
    suspend fun assignAsset(handle: Long, kind: String, slot: Int = 0,
                            rel: String): String? {
        val r = runCatching {
            requestFs("assetAssign", "handle" to handle, "kind" to kind,
                      "slot" to slot, "rel" to rel)
        }.getOrNull() ?: return "A ponte não aceitou o pedido."
        return if (r.ok) null else (r.err ?: "A atribuição falhou.")
    }

    /**
     * Importa o heightmap PNG (o staged do picker SAF) ao TerrenoComp do
     * TIC — o resample bilinear com a amplitude em unidades de mundo.
     * Devolve null em sucesso; senão a mensagem honesta da engine.
     */
    suspend fun importTerrainHeightmap(handle: Long, src: String,
                                       amp: Float): String? {
        val r = runCatching {
            requestFs("terrainHeightmap", "handle" to handle,
                      "src" to src, "amp" to amp.toDouble())
        }.getOrNull() ?: return "A ponte não aceitou o pedido."
        return if (r.ok) null else (r.err ?: "A importação falhou.")
    }

    /**
     * 1.3.2 — Importa um HDRI (PNG equirect 2:1) ao Environment do TIC
     * (o seletor SAF do Inspector → o op «envHdri» → o NÚCLEO PARTILHADO do
     * browserImportHdri da engine: copia para textures/hdri_*.png e escreve
     * o hdriPath + o ambient da MÉDIA CPU — o gap §4 «no Compose não se
     * consegue importar um HDRI»).
     * Devolve null em sucesso; senão a mensagem honesta da engine.
     */
    suspend fun importEnvHdri(handle: Long, src: String): String? {
        val r = runCatching {
            requestFs("envHdri", "handle" to handle, "src" to src)
        }.getOrNull() ?: return "A ponte não aceitou o pedido."
        return if (r.ok) null else (r.err ?: "A importação falhou.")
    }

    /** null só após um eco de sucesso; caso contrário, a mensagem a mostrar. */
    suspend fun attachComponent(handle: Long, component: String): String? {
        val reqId = UUID.randomUUID().toString()
        val trace = "req=$reqId handle=${TicHandleWire.encode(handle)} component=$component"
        fun warn(reason: String, cause: Throwable? = null): String {
            runCatching { Log.w(ATTACH_TAG, "$trace $reason", cause) }
            return reason
        }
        val queued = runCatching {
            runCatching { Log.i(ATTACH_TAG, "clique $trace") }
            val command = commandJson(
                "attachComponent", "handle" to handle, "component" to component,
                "attachReqId" to reqId,
            )
            runCatching { Log.i(ATTACH_TAG, "comando $command") }
            nativeBridgeCommand(command)
        }.getOrElse {
            return warn("Não foi possível enviar o pedido à engine.", it)
        }
        runCatching { Log.i(ATTACH_TAG, "fila $trace aceite=$queued") }
        if (!queued) return warn("A ponte não aceitou o pedido (indisponível ou fila cheia).")

        // Não bloquear a UI nem fechar só por a fila o ter aceite. Embora o
        // poll possa saltar frames, o eco fica no anel por vários snapshots.
        val reply = withTimeoutOrNull(ATTACH_TIMEOUT_MS) {
            snapshot.mapNotNull { snap ->
                snap.attachResults.lastOrNull {
                    it.reqId == reqId && it.handle == handle && it.component == component
                }
            }.first()
        } ?: return warn("A engine não confirmou a tempo. Verifique o Inspector antes de tentar novamente.")
        runCatching { Log.i(ATTACH_TAG, "eco $trace aplicado=${reply.ok}") }
        return if (reply.ok) null else warn(reply.err ?: "A engine recusou o pedido.")
    }

    /** Remove um componente (o Transform3D é recusado pela engine). */
    fun detachComponent(handle: Long, component: String) {
        send("detachComponent", "handle" to handle, "component" to component)
    }

    // fase/terreno T2 — A ESCULTURA: manda SÓ o que mexeu (os campos a null
    // ficam como estão na engine — o MESMO contrato do sculptSet da bridge).
    // Os valores que chegam aqui são Float: NUNCA os formatar com %d (a
    // lição do RC1 da 1.2.2 — IllegalFormatConversionException no C33).
    fun setSculpt(
        tool: Int? = null,
        radius: Float? = null,
        strength: Float? = null,
        falloff: Float? = null,
        layer: Int? = null,   // fase/terreno T3: a camada do pincel de pintar
    ) {
        val args = mutableListOf<Pair<String, Any?>>()
        if (tool != null) args += "tool" to tool
        if (radius != null) args += "radius" to radius.toDouble()
        if (strength != null) args += "strength" to strength.toDouble()
        if (falloff != null) args += "falloff" to falloff.toDouble()
        if (layer != null) args += "layer" to layer
        if (args.isEmpty()) return
        runCatching { send("sculptSet", *args.toTypedArray()) }
    }

    // ---- a decodificação do snapshot (o protocolo 2) ---------------------

    private fun JSONObject.wireString(key: String): String? =
        (opt(key) as? String)?.takeIf { it.isNotBlank() }

    private fun JSONObject.wireFinite(key: String): Double? =
        (opt(key) as? Number)?.toDouble()?.takeIf(Double::isFinite)

    private fun <T> JSONArray.objects(decode: (JSONObject) -> T?): List<T> =
        (0 until length()).mapNotNull { i -> optJSONObject(i)?.let(decode) }

    private fun decodeLighting(o: JSONObject): AuthoredLighting? {
        val enabled = o.opt("enabled") as? Boolean ?: return null
        val cpuMs = o.wireFinite("cpuMs")?.takeIf { it >= 0 }
        val submitted = o.wireFinite("submitted")
            ?.takeIf { it in 0.0..4_294_967_295.0 && it == it.toLong().toDouble() }?.toLong()
        return AuthoredLighting(enabled, cpuMs, submitted)
    }

    private fun decode(o: JSONObject): EditorSnapshot {
        val play = o.optJSONObject("play")
        val stats = o.optJSONObject("stats")
        val con = o.optJSONObject("console")
        val imp = o.optJSONObject("import")
        val ed = o.optJSONObject("editor")
        val cat = o.optJSONObject("catalog")
        val hierarchy = decodeHierarchy(o.optJSONArray("hierarchy"))
        return EditorSnapshot(
            protocol = o.optInt("protocol", 0),
            ok = o.optBoolean("ok", false),
            projectName = o.optJSONObject("project")?.optString("name", "") ?: "",
            sceneName = o.optJSONObject("project")?.optString("scene", "") ?: "",
            play = PlayState(
                play?.optBoolean("mode", false) ?: false,
                play?.optBoolean("paused", false) ?: false,
                windowOk = play?.optJSONObject("window")?.optBoolean("ok", false) ?: false,
                windowX = play?.optJSONObject("window")?.optDouble("x", 0.0)?.toFloat() ?: 0f,
                windowY = play?.optJSONObject("window")?.optDouble("y", 0.0)?.toFloat() ?: 0f,
                windowW = play?.optJSONObject("window")?.optDouble("w", 0.0)?.toFloat() ?: 0f,
                windowH = play?.optJSONObject("window")?.optDouble("h", 0.0)?.toFloat() ?: 0f,
                aspect = play?.optString("aspect", "auto") ?: "auto",
                // 1.3.5 — a câmara de jogo (o default true é honesto: a
                // bridge VELHA não publica o campo e não pode mentir)
                camera = play?.optBoolean("camera", true) ?: true,
            ),
            overlay = o.optBoolean("overlay", false),
            viewportEcho = o.optJSONObject("viewport")?.let { vp ->
                ViewportEcho(
                    ok = vp.optBoolean("ok", false),
                    x = vp.optDouble("x", 0.0).toFloat(),
                    y = vp.optDouble("y", 0.0).toFloat(),
                    w = vp.optDouble("w", 0.0).toFloat(),
                    h = vp.optDouble("h", 0.0).toFloat(),
                )
            } ?: ViewportEcho(false, 0f, 0f, 0f, 0f),
            viewportRender = o.optJSONObject("viewportRender")?.let { r ->
                ViewportRender(
                    r.optInt("requested"), r.optInt("mode"),
                    r.optInt("width"), r.optInt("height"), r.optInt("viewportW"), r.optInt("viewportH"),
                    r.optBoolean("offscreen"), r.optBoolean("limited"), r.optBoolean("fallback"),
                    r.optDouble("fps", 0.0).toFloat(), r.optDouble("baseline", 0.0).toFloat(),
                )
            },
            authoredLighting = o.optJSONObject("authoredLighting")?.let(::decodeLighting),
            gizmoMode = o.optInt("gizmoMode", 0),
            // 1.2.10 (FASE 3.2) — as camadas da viewport (o MESMO molde do
            // sculpt: leitura defensiva, o default é LIGADO — a bridge
            // velha nunca mente, só não publica)
            viewportLayers = runCatching {
                o.optJSONObject("viewportLayers")?.let { layers ->
                    ViewportLayers(
                        grid = layers.optBoolean("grid", true),
                        gizmos = layers.optBoolean("gizmos", true),
                        colliders = layers.optBoolean("colliders", true),
                        icons = layers.optBoolean("icons", true),
                        playGrid = layers.optBoolean("playGrid", false),
                    )
                }
            }.getOrNull(),
            // 1.3.0 — A LISTA DE CENAS (o menu «Cenas»; o objeto é ADITIVO
            // — a bridge velha não o publica e o menu fica escondido)
            scenes = runCatching {
                o.optJSONObject("scenes")?.let { sc ->
                    val arr = sc.optJSONArray("list")
                    ScenesState(
                        active = sc.optInt("active", 0),
                        list = if (arr != null) {
                            (0 until arr.length()).mapNotNull { i ->
                                runCatching { arr.optString(i, "") }.getOrNull()
                                    ?.takeIf { it.isNotEmpty() }
                            }
                        } else {
                            emptyList()
                        },
                    )
                }
            }.getOrNull(),
            // 1.3.0 — O PEDIDO DO AUTO-SAVE (o campo só existe quando há
            // trabalho a recuperar — o diálogo Compose acorda por ele)
            autosave = runCatching {
                o.optJSONObject("autosave")?.let { au ->
                    AutosaveAsk(ask = au.optBoolean("ask", false))
                }
            }.getOrNull(),
            // fase/terreno T2 — a escultura (o objeto é ADITIVO: a bridge
            // velha não o publica e o grupo da toolbar fica escondido)
            sculpt = runCatching {
                o.optJSONObject("sculpt")?.let { s ->
                    SculptState(
                        tool = s.optInt("tool", 0),
                        radius = s.optDouble("radius", 2.0).toFloat(),
                        strength = s.optDouble("strength", 1.0).toFloat(),
                        falloff = s.optDouble("falloff", 0.5).toFloat(),
                        layer = s.optInt("layer", 1),
                    )
                }
            }.getOrNull(),
            // 1.2.27 (HOTFIX do boot) — o ARRANQUE VISÍVEL: o objeto aditivo
            // "boot" (o snapshot mínimo nas mudanças + o campo do completo);
            // a bridge velha não o publica e o default null segue (compat)
            boot = runCatching {
                o.optJSONObject("boot")?.let { b ->
                    BootState(
                        ready = b.optBoolean("ready", false),
                        step = b.optString("step", ""),
                        fail = b.optString("fail", ""),
                        retries = b.optInt("retries", 0),
                        frames = b.optLong("frames", 0L),
                    )
                }
            }.getOrNull(),
            // 1.2.11 (FASE 4 · o Canva) — a ÁRVORE DE UI com os rects
            // RESOLVIDOS pela engine (a leitura inteira defensiva: a
            // bridge velha não publica e o Canva mostra o vazio honesto)
            // 1.3.8 (F1 · ESTUDO-UI-CANVA §3.1-13): os handles do uiTree
            // chegam como STRING exacta (o MESMO fix da hierarquia/
            // inspector — o jnum %.9g da bridge colidia os slots
            // vizinhos: geração 1, slots 0..5 viravam TODOS 4294967300
            // e dois elementos acendiam acesos «em conflito»); o guard
            // rejeita o repetido como na hierarquia.
            uiTree = runCatching {
                o.optJSONObject("uiTree")?.let { t ->
                    val items = t.optJSONArray("items") ?: JSONArray()
                    val guard = HierarchyHandleGuard()
                    UiTreeState(
                        stageW = t.optDouble("w", 0.0).toFloat(),
                        stageH = t.optDouble("h", 0.0).toFloat(),
                        root = TicHandleWire.decode(t.opt("root")) ?: 0L,
                        items = (0 until items.length()).mapNotNull { i ->
                            val it = items.optJSONObject(i) ?: return@mapNotNull null
                            val handle = guard.accept(it.opt("h"))
                                ?: return@mapNotNull null
                            UiTreeItem(
                                handle = handle,
                                name = it.optString("n", "?"),
                                kind = it.optString("kind", "panel"),
                                x = it.optDouble("x", 0.0).toFloat(),
                                y = it.optDouble("y", 0.0).toFloat(),
                                w = it.optDouble("w", 0.0).toFloat(),
                                h = it.optDouble("ht", 0.0).toFloat(),   // "ht" — o "h" é o handle
                                rot = it.optDouble("rot", 0.0).toFloat(),
                                visible = it.optBoolean("vis", true),
                                opacity = it.optDouble("op", 1.0).toFloat(),
                                parentIdx = it.optInt("parent", -1),
                                anchorX = it.optDouble("ax", Double.NaN).toFloat(),
                                anchorY = it.optDouble("ay", Double.NaN).toFloat(),
                            )
                        },
                    )
                }
            }.getOrNull(),
            // 1.3.7 (AUDITORIA-UI §4-C1) — o PREVIEW do Canva: {v, png?} —
            // o render da ENGINE pelo MESMO código do Play; a leitura
            // defensiva como o uiTree (a bridge velha não publica nada)
            uiPreview = runCatching {
                o.optJSONObject("uiPreview")?.let { p ->
                    UiPreviewState(
                        version = p.optInt("v", 0),
                        png = p.optString("png", "").ifEmpty { null },
                    )
                }
            }.getOrNull(),
            // 1.2.11 (FASE 4 · a aba Áudio) — os clipes + o misturador +
            // o preview (o objeto é ADITIVO; defaults 1.0 = mixer velho)
            audio = runCatching {
                o.optJSONObject("audio")?.let { a ->
                    val clips = a.optJSONArray("clips") ?: JSONArray()
                    val mix = a.optJSONObject("mixer")
                    val pv = a.optJSONObject("preview")
                    AudioTabState(
                        clips = (0 until clips.length()).mapNotNull { i ->
                            val c = clips.optJSONObject(i) ?: return@mapNotNull null
                            AudioClipInfo(
                                rel = c.optString("n", ""),
                                secs = c.optDouble("secs", 0.0).toFloat(),
                                codec = c.optString("codec", "?"),
                            )
                        },
                        mixer = AudioMixerState(
                            efeitos = mix?.optDouble("efeitos", 1.0)?.toFloat() ?: 1f,
                            musica = mix?.optDouble("musica", 1.0)?.toFloat() ?: 1f,
                            interfaceGanho = mix?.optDouble("interface", 1.0)?.toFloat() ?: 1f,
                        ),
                        preview = AudioPreviewState(
                            clip = pv?.optString("clip", "") ?: "",
                            pos = pv?.optDouble("pos", -1.0)?.toFloat() ?: -1f,
                        ),
                    )
                }
            }.getOrNull(),
            // 1.2.19 (Bloco G · a fase de paridade) — o CATÁLOGO DE ASSETS do
            // picker do Inspector (a MESMA lista do seletor C++; objeto
            // ADITIVO — o vazio honesto quando a bridge não publica)
            assets = runCatching {
                val a = o.optJSONObject("assets") ?: return@runCatching AssetsCatalog()
                fun list(key: String): List<String> {
                    val arr = a.optJSONArray(key) ?: JSONArray()
                    return (0 until arr.length()).mapNotNull { i ->
                        arr.optString(i, "").ifEmpty { null }
                    }
                }
                AssetsCatalog(meshes = list("meshes"), textures = list("textures"))
            }.getOrDefault(AssetsCatalog()),
            // 1.2.12 (FASE 5 · a aba Diálogos) — as FALAS do diálogo
            // selecionado + o NPC (waypoints/link) + os TICs de diálogo
            // da cena (a leitura inteira defensiva — o padrão do uiTree)
            dialogs = runCatching {
                o.optJSONObject("dialogs")?.let { d ->
                    val tics = d.optJSONArray("tics") ?: JSONArray()
                    val sel = d.optJSONObject("selecionado")
                    val falasArr = sel?.optJSONArray("falas") ?: JSONArray()
                    val npcObj = d.optJSONObject("npc")
                    val wpArr = npcObj?.optJSONArray("wp") ?: JSONArray()
                    DialogsTabState(
                        dialogTics = (0 until tics.length()).mapNotNull { i ->
                            tics.optString(i, "").ifEmpty { null }
                        },
                        selecionado = sel?.let {
                            DialogFalaSelecionado(
                                nome = it.optString("nome", ""),
                                falas = (0 until falasArr.length()).mapNotNull { i ->
                                    val f = falasArr.optJSONObject(i)
                                        ?: return@mapNotNull null
                                    DialogFala(
                                        quem = f.optString("quem", ""),
                                        texto = f.optString("txt", ""),
                                        optA = f.optString("optA", ""),
                                        optB = f.optString("optB", ""),
                                        pA = f.optInt("pA", -1),
                                        pB = f.optInt("pB", -1),
                                        condA = f.optString("condA", ""),
                                        condB = f.optString("condB", ""),
                                        cmdA = f.optString("cmdA", ""),
                                        cmdB = f.optString("cmdB", ""),
                                    )
                                },
                            )
                        },
                        npc = npcObj?.let {
                            DialogNpcState(
                                nome = it.optString("nome", ""),
                                waypoints = (0 until wpArr.length()).mapNotNull { i ->
                                    wpArr.optString(i, "").ifEmpty { null }
                                },
                                speed = it.optDouble("spd", 2.0).toFloat(),
                                loop = it.optBoolean("loop", true),
                                dialog = it.optString("dlg", ""),
                            )
                        },
                    )
                }
            }.getOrNull(),
            editor = EditorState(
                canUndo = ed?.optBoolean("canUndo", false) ?: false,
                canRedo = ed?.optBoolean("canRedo", false) ?: false,
                snap = ed?.optDouble("snap", 0.0)?.toFloat() ?: 0f,
                lastSaveOk = ed?.optBoolean("lastSaveOk", false) ?: false,
                // 1.3.2 — os ecos ADITIVOS do parity §0 (a engine velha não
                // publica: o default é o estado DESLIGADO de sempre)
                panMode = ed?.optBoolean("panMode", false) ?: false,
                clip = ed?.optBoolean("clip", false) ?: false,
            ),
            dirty = o.optBoolean("dirty", false),
            catalogPresets = cat?.optJSONArray("presets")?.objects { p ->
                val name = p.wireString("name") ?: return@objects null
                PresetInfo(
                    name = name,
                    label = p.wireString("label") ?: name,
                    desc = p.wireString("desc").orEmpty(),
                    cat = p.wireString("cat") ?: "outros",
                    icon = p.wireString("icon") ?: "tic",
                    special = p.optBoolean("special", false),
                    reason = p.wireString("reason"),
                )
            }?.distinctBy { it.name }.orEmpty(),
            catalogComponents = cat?.optJSONArray("components")?.objects { c ->
                val name = c.wireString("name") ?: return@objects null
                CompInfo(
                    name = name,
                    label = c.wireString("label") ?: name,
                    desc = c.wireString("desc").orEmpty(),
                    cat = c.wireString("cat") ?: "outros",
                    attachable = c.opt("attachable") as? Boolean ?: false,
                    requires = c.wireString("requires"),
                    reason = c.wireString("reason"),
                )
            }?.distinctBy { it.name }.orEmpty(),
            stats = EngineStats(
                stats?.optDouble("fps", 0.0)?.toFloat() ?: 0f,
                stats?.optInt("tics", 0) ?: 0,
                stats?.optInt("verts", 0) ?: 0,
                stats?.optInt("drawCalls", 0) ?: 0,
                stats?.optInt("instances", 0) ?: 0,
            ),
            selection = TicHandleWire.decodeLive(o.opt("selection")) ?: 0L,
            hierarchy = hierarchy,
            inspector = o.optJSONObject("inspector")?.let(::decodeInspector),
            consoleLines = con?.optLong("lines", 0) ?: 0,
            consoleErrors = con?.optLong("errors", 0) ?: 0,
            consoleTail = con?.optJSONArray("tail")?.let { arr ->
                val ids = con?.optJSONArray("tailIds")
                (0 until arr.length()).mapNotNull { i ->
                    val id = ids?.optString(i)?.takeIf { it.isNotEmpty() }
                    val text = arr.optString(i).takeIf { it.isNotEmpty() }
                    if (id == null || text == null) null else ConsoleLine(text, id)
                }.distinctBy { it.id }
            } ?: emptyList(),
            fsResults = o.optJSONArray("fsResults")?.let(::decodeFsResults)
                ?: emptyList(),
            importState = ImportState(
                imp?.optBoolean("active", false) ?: false,
                imp?.optLong("bytesDone", 0) ?: 0,
                imp?.optLong("bytesTotal", 0) ?: 0,
            ),
            attachResults = o.optJSONArray("attachResults")?.let { arr ->
                (0 until arr.length()).mapNotNull { i ->
                    val r = arr.optJSONObject(i) ?: return@mapNotNull null
                    val reqId = (r.opt("reqId") as? String)?.takeIf { it.isNotBlank() }
                        ?: return@mapNotNull null
                    val handle = TicHandleWire.decodeLive(r.opt("handle")) ?: return@mapNotNull null
                    val component = r.opt("component") as? String ?: return@mapNotNull null
                    val success = r.opt("ok") as? Boolean ?: return@mapNotNull null
                    AttachResult(reqId, handle, component, success, r.opt("err") as? String)
                }
            } ?: emptyList(),
            animation = AnimationWire.state(o.optJSONObject("animation")),
            animationResults = AnimationWire.results(o.optJSONArray("animationResults")),
            perf = o.optJSONObject("perf")?.let { pf ->
                EnginePerf(
                    frames = pf.optInt("frames", 0),
                    tick = pf.optLong("tick", 0L),
                    frameMs = pf.optDouble("frameMs", 0.0),
                    frameAvgMs = pf.optDouble("frameAvgMs", 0.0),
                    frameMaxMs = pf.optDouble("frameMaxMs", 0.0),
                    uploads = pf.optInt("uploads", 0),
                    queueDrained = pf.optInt("queueDrained", 0),
                    queueMax = pf.optInt("queueMax", 0),
                )
            },
        )
    }

    private fun decodeHierarchy(roots: JSONArray?): List<TicNode> {
        val guard = HierarchyHandleGuard()
        fun decodeNodes(nodes: JSONArray?): List<TicNode> {
            if (nodes == null) return emptyList()
            return (0 until nodes.length()).mapNotNull { index ->
                val node = nodes.optJSONObject(index) ?: return@mapNotNull null
                val raw = node.opt("h")
                val handle = guard.accept(raw)
                if (handle == null) {
                    runCatching {
                        OverlayDiag.rejectedTicHandle(android.os.SystemClock.uptimeMillis(), raw)
                    }
                    return@mapNotNull null
                }
                TicNode(
                    handle = handle,
                    name = node.optString("n", "?"),
                    kind = node.optString("k", "tic"),
                    visible = node.optBoolean("v", true),
                    children = decodeNodes(node.optJSONArray("c")),
                )
            }
        }
        return decodeNodes(roots)
    }

    private fun decodeProperty(o: JSONObject): PropInfo? {
        val id = o.wireString("id") ?: return null
        val value = o.opt("v") as? String ?: return null
        val type = o.wireString("t") ?: "s"
        val min = o.wireFinite("min")
        val max = o.wireFinite("max")
        val choices = o.optJSONArray("choices")?.objects { choice ->
            val choiceId = choice.wireString("id") ?: return@objects null
            val label = choice.wireString("label") ?: return@objects null
            PropChoice(choiceId, label)
        }?.distinctBy { it.id }.orEmpty()
        val editable = o.opt("w") == true && when (type) {
            "n" -> min != null && max != null && min <= max &&
                value.toDoubleOrNull()?.isFinite() == true
            "a" -> min != null && max != null && min <= max &&
                value.split(",").all { it.trim().toDoubleOrNull()?.isFinite() == true }
            "b" -> value == "sim" || value == "não"
            "e" -> choices.any { it.id == value }
            // 1.2.13 (a fase de paridade): o ASSET edita-se por caminho (o
            // picker dos importados chega no bloco da malha/terreno)
            "s", "t" -> true
            else -> false
        }
        return PropInfo(
            id = id, key = o.wireString("k") ?: id, value = value, writable = editable,
            type = type, min = min ?: 0.0, max = max ?: 0.0, step = o.wireFinite("step") ?: 0.0,
            hex = o.opt("hex") == true, linear = o.opt("linear") == true, choices = choices,
        )
    }

    private fun decodeInspector(o: JSONObject): InspectorState? {
        val handle = TicHandleWire.decodeLive(o.opt("h")) ?: return null
        val t = o.optJSONObject("t")
        fun f(k: String) = t?.wireFinite(k)?.toFloat()?.takeIf(Float::isFinite) ?: 0f
        return InspectorState(
            handle = handle,
            name = o.optString("n", "?"),
            kind = o.optString("kind", "tic"),
            visible = o.optBoolean("v", true),
            hasTransform = t?.has("px") == true,
            px = f("px"), py = f("py"), pz = f("pz"),
            rx = f("rx"), ry = f("ry"), rz = f("rz"),
            sx = f("sx"), sy = f("sy"), sz = f("sz"),
            components = o.optJSONArray("components")?.objects { co ->
                val name = co.wireString("name") ?: return@objects null
                TicComponent(
                    name = name,
                    label = co.wireString("label") ?: name,
                    props = co.optJSONArray("props")?.objects(::decodeProperty)
                        ?.distinctBy { it.id }.orEmpty(),
                    scriptFile = co.optString("file"),
                    scriptHasSource = co.optBoolean("hasSource", false),
                    scriptRunning = co.optBoolean("running", false),
                    scriptDiagnostic = co.optJSONObject("diagnostic")?.scriptDiagnostic(),
                    scriptExports = co.optJSONArray("exports")?.let { exports ->
                        (0 until exports.length()).mapNotNull { i ->
                            val item = exports.optJSONObject(i) ?: return@mapNotNull null
                            val name = item.optString("name").takeIf(String::isNotBlank)
                                ?: return@mapNotNull null
                            ScriptExport(
                                name, item.optString("type", "other"),
                                if (item.isNull("value")) "" else item.optString("value"),
                                item.optBoolean("writable", false),
                            )
                        }.distinctBy { it.name }
                    }.orEmpty(),
                )
            }?.distinctBy { it.name }.orEmpty(),
        )
    }

    private fun decodeFsResults(arr: JSONArray): List<FsResult> {
        return (0 until arr.length()).map { i ->
            val o = arr.getJSONObject(i)
            val data = o.optJSONObject("data") ?: o.optJSONObject("payload")
            val entries = data?.optJSONArray("entries")?.let { ea ->
                (0 until ea.length()).map { j ->
                    val e = ea.getJSONObject(j)
                    FsEntry(
                        name = e.optString("name"),
                        rel = e.optString("rel"),
                        isDir = e.optBoolean("dir", false),
                        kind = e.optString("kind", "file"),
                        bytes = e.optDouble("bytes", -1.0).toLong(),
                        mtime = e.optDouble("mtime", -1.0),
                    )
                }
            } ?: emptyList()
            FsResult(
                reqId = o.optLong("reqId", 0L),
                ok = o.optBoolean("ok", false),
                err = (o.optString("err").ifBlank { o.optString("error") }).ifBlank { null },
                entries = entries,
                data = data,
            )
        }
    }
}
