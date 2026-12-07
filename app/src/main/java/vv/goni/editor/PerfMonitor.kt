package vv.goni.editor

// ILLUSION 1.2.4.3 — A VIGIA DO «COLAR» (o pedido do dono: «a engine fica
// a colar até sair e voltar a entrar» — e NADA se declara sem prova).
//
// O QUE MEDe (tudo em runCatching — vigiar nunca pode partir o editor):
//   · o frame do MOTOR (ms): a janela "perf" que a bridge publica no
//     snapshot (o dt de CADA frameTick — último/média/máx da janela de
//     ~100 ms; a thread do render acumula, o publish zera);
//   · o frame do COMPOSE (ms): o Choreographer da main (o intervalo real
//     entre quadros da UI — o número que sobe quando a UI engasga);
//   · os UPLOADS DE MALHA por janela (drainMeshUploads da engine — se o
//     terreno/escultura re-sobem geometria todos os frames, vê-se AQUI);
//   · a FILA da bridge (comandos drenados + o pico de backlog);
//   · a memória NATIVA e a JAVA (o nativa a crescer sem travão é a
//     assinatura da fuga de texturas/VBOs);
//   · as THREADS (o total + as BLOCKED) e o BATIMENTO da main (o
//     heartbeat do Choreographer: se passar de 3 s, a main está
//     BLOQUEADA e o Log.e grita);
//   · o MOTOR PARADO: o tick TOTAL que não avança com a bridge viva é o
//     loop que não corre — o «colar» visto de fora.
//
// ILLUSION 1.2.4.4 — O DETECTOR DE TRAVAMENTO EMBUTIDO (o pedido do
// dono): quando o tick do motor não avança >1 s OU a main não bate >3 s,
// o detector GRAVA UM DUMP num ficheiro (c33-last-freeze.txt no filesDir,
// o MESMO AtomicFile do capturador de crashes): a sonda da bridge NÃO
// BLOQUEANTE (try_lock — held=true é a pista do mutex preso; a fila + o
// ANEL dos últimos comandos), a memória, a janela de perf, as stacks de
// TODAS as threads Java e o estado/tarefa das nativas (/proc/self/task).
// O Hub mostra o ficheiro no arranque seguinte (ProjectManagerActivity —
// o molde do crash anterior) com o botão de COPIAR. O «toque não aceite
// >2 s» da especificação vive na MESMA família: se o motor parou, o toque
// deixa de ser aceite — o dump do MOTOR PARADO traz o anel dos comandos
// que ficaram por drenar, que É a prova do toque perdido. O dump é ÚNICO
// (o ficheiro sobrescreve por episódio, com 10 s de cortesia entre eles —
// o último travamento é o que fica, como o crash de sempre).
//
// Onde ver: `adb logcat -s GoniPerf` (o relatório a cada ~5 s + os
// alertas) e o cartão no arranque seguinte do Hub.
import android.content.Context
import android.os.Debug
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.AtomicFile
import android.util.Log
import android.view.Choreographer
import java.io.File
import java.io.FileOutputStream
import java.io.OutputStreamWriter
import java.nio.charset.StandardCharsets
import java.util.Locale
import java.util.concurrent.atomic.AtomicBoolean
import vv.goni.BuildConfig

internal object PerfMonitor {

    private const val TAG = "GoniPerf"
    private const val ALERT_MS = 50.0
    private const val REPORT_EVERY_POLLS = 50      // 10 Hz → ~5 s
    private const val HEARTBEAT_STALE_MS = 3_000L  // a main «bloqueada»
    private const val TICK_STALE_MS = 1_000L       // o motor parado
    private const val DUMP_COOLDOWN_MS = 10_000L   // 1 dump por episódio

    private val started = AtomicBoolean(false)
    private val main = Handler(Looper.getMainLooper())
    @Volatile private var app: Context? = null

    // o frame do Compose (a main escreve; o poll lê — volatile)
    @Volatile private var lastFrameNs = 0L
    @Volatile private var composeMs = 0.0
    @Volatile private var composeMaxMs = 0.0
    @Volatile private var heartbeatAt = 0L

    // o relatório (só o poll toca)
    private var polls = 0
    // o MOTOR PARADO: o tick TOTAL nunca zera; um tick que não avança com a
    // bridge viva é o loop morto (o frames da janela congelava com os
    // últimos valores e nunca dizia nada)
    private var lastTick = -1L
    private var tickFreshAt = 0L
    @Volatile private var lastDumpAt = 0L

    private val frameCb = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            runCatching {
                heartbeatAt = SystemClock.uptimeMillis()
                if (lastFrameNs != 0L) {
                    val ms = (frameTimeNanos - lastFrameNs) / 1e6
                    composeMs = ms
                    if (ms > composeMaxMs) composeMaxMs = ms
                    if (ms > ALERT_MS) {
                        Log.w(TAG, String.format(Locale.ROOT,
                            "ALERTA compose %.1fms > %.0fms — o quadro da UI " +
                                "engasgou (mem nat %dMB · java %dMB)",
                            ms, ALERT_MS,
                            Debug.getNativeHeapAllocatedSize() / (1024 * 1024),
                            usedJavaMb()))
                    }
                }
                lastFrameNs = frameTimeNanos
            }
            if (started.get()) {
                runCatching {
                    Choreographer.getInstance().postFrameCallback(this)
                }
            }
        }
    }

    fun start(context: Context) {
        if (!started.compareAndSet(false, true)) return
        app = context.applicationContext
        runCatching {
            main.post {
                runCatching {
                    heartbeatAt = SystemClock.uptimeMillis()
                    Choreographer.getInstance().postFrameCallback(frameCb)
                }
            }
        }
    }

    fun stop() {
        if (!started.compareAndSet(true, false)) return
        runCatching {
            main.post {
                runCatching {
                    Choreographer.getInstance().removeFrameCallback(frameCb)
                }
            }
        }
    }

    /**
     * O relatório (o poll do EditorClient chama a 10 Hz, na thread IO —
     * o motor vem do snapshot; o resto lê-se AQUI a cada ~5 s).
     */
    fun onSnapshot(snap: EditorSnapshot) {
        if (!started.get()) return
        runCatching {
            polls++
            val perf = snap.perf
            if (perf == null) return
            // o «colar» visto de fora: a bridge viva + o tick QUE NÃO
            // AVANÇA = o loop da engine que não corre (Log.e por segundo
            // + O DUMP em ficheiro — 1 por episódio, com cortesia de 10 s)
            val now = SystemClock.uptimeMillis()
            if (perf.tick != lastTick) {
                lastTick = perf.tick
                tickFreshAt = now
            }
            val tickStale = if (tickFreshAt != 0L) now - tickFreshAt else 0L
            if (tickStale > TICK_STALE_MS) {
                // 1.2.26: o estado do LOOP na hora (a linha «loop:» da
                // sonda — ready/boot/retries/play/pausa). DISTINGUE: o
                // FUNDO do Android (ready=0 SEM falha — o sistema é dono
                // da janela) do BLOQUEADO de verdade (boot=FALHOU com a
                // janela viva, ou ready=1 com o tick parado — o swap).
                val loop = runCatching {
                    bridgeProbe().lineSequence()
                        .firstOrNull { it.startsWith("loop:") } ?: ""
                }.getOrDefault("")
                Log.e(TAG, String.format(Locale.ROOT,
                    "MOTOR PARADO — o tick %d não avança há %dms (o «colar» " +
                        "do dono visto de fora) · %s",
                    perf.tick, tickStale, loop.ifEmpty { "loop: ?" }))
                writeFreezeDump(String.format(Locale.ROOT,
                    "MOTOR PARADO — o tick do motor não avança há %dms " +
                        "(os toques deixam de ser aceites; a UI pode ainda " +
                        "responder até o enfileirar)", tickStale), now)
                tickFreshAt = now   // 1 grito/dump por segundo, não por poll
            }
            if (polls % REPORT_EVERY_POLLS != 0) return

            // o batimento da main: o Choreographer não bate há 3 s?
            val stale = SystemClock.uptimeMillis() - heartbeatAt
            if (heartbeatAt != 0L && stale > HEARTBEAT_STALE_MS) {
                Log.e(TAG, String.format(Locale.ROOT,
                    "MAIN BLOQUEADA %dms (o Choreographer não bate)", stale))
                writeFreezeDump(String.format(Locale.ROOT,
                    "MAIN BLOQUEADA — o Choreographer não bate há %dms " +
                        "(a UI inteira está presa; ver a stack da main no " +
                        "dump)", stale), now)
            }

            val threads = Thread.getAllStackTraces()
            val blocked = threads.count { it.key.state == Thread.State.BLOCKED }
            Log.i(TAG, String.format(Locale.ROOT,
                "motor %.1fms (méd %.1f · máx %.1f · %d frames) · compose " +
                    "%.1fms (máx %.1f) · uploads %d · fila %d (pico %d) · " +
                    "nat %dMB · java %dMB · threads %d (bloq %d)",
                perf.frameMs, perf.frameAvgMs, perf.frameMaxMs, perf.frames,
                composeMs, composeMaxMs,
                perf.uploads, perf.queueDrained, perf.queueMax,
                Debug.getNativeHeapAllocatedSize() / (1024 * 1024),
                usedJavaMb(), threads.size, blocked))

            // o ALERTA do motor (a janela fecha AQUI — o máx do relatório)
            if (perf.frameMaxMs > ALERT_MS) {
                Log.w(TAG, String.format(Locale.ROOT,
                    "ALERTA motor %.1fms > %.0fms (máx da janela; uploads " +
                        "%d · fila %d)", perf.frameMaxMs, ALERT_MS,
                    perf.uploads, perf.queueMax))
            }
            composeMaxMs = 0.0   // o máximo é POR JANELA de relatório
        }
    }

    /**
     * 1.2.4.4 — O DUMP do travamento (o pedido do dono, «como o capturador
     * de crashes»): AtomicFile no filesDir; a sonda da bridge NUNCA espera
     * (try_lock); as stacks Java + as nativas de /proc/self/task; tudo em
     * runCatching — o detector não pode ser a vítima do que diagnostica.
     */
    private fun writeFreezeDump(reason: String, now: Long) {
        if (now - lastDumpAt < DUMP_COOLDOWN_MS) return
        lastDumpAt = now
        val ctx = app ?: return
        runCatching {
            val sb = StringBuilder()
            sb.append("ILLUSION ").append(BuildConfig.VERSION_NAME)
                .append(" / ").append(BuildConfig.VERSION_CODE).append('\n')
            sb.append("UTC epoch ms: ").append(System.currentTimeMillis())
                .append('\n')
            sb.append("Motivo: ").append(reason).append('\n')
            // a sonda (held=true = o mutex da bridge PRESO — a pista;
            // bridgeProbe é o top-level do pacote, o MESMO ficheiro-fonte)
            sb.append("\n=== a sonda da bridge (não bloqueante) ===\n")
                .append(bridgeProbe()).append('\n')
            sb.append("\n=== a memória ===\n")
                .append(String.format(Locale.ROOT,
                    "nativa alocada %dMB · java usada %dMB\n",
                    Debug.getNativeHeapAllocatedSize() / (1024 * 1024),
                    usedJavaMb()))
            sb.append("\n=== as stacks de TODAS as threads Java ===\n")
            for ((thread, frames) in Thread.getAllStackTraces()) {
                sb.append('[').append(thread.name).append("] ")
                    .append(thread.state).append('\n')
                frames.take(24).forEach { f ->
                    sb.append("    em ").append(f.className).append('.')
                        .append(f.methodName)
                    if (f.lineNumber > 0) sb.append(':').append(f.lineNumber)
                    sb.append('\n')
                }
            }
            sb.append("\n=== as threads nativas (/proc/self/task) ===\n")
            nativeThreads(sb)
            val atomic = AtomicFile(File(ctx.filesDir, "c33-last-freeze.txt"))
            val stream = atomic.startWrite()
            var saved = false
            try {
                OutputStreamWriter(stream, StandardCharsets.UTF_8).use { w ->
                    w.write(sb.toString())
                }
                atomic.finishWrite(stream)
                saved = true
            } finally {
                if (!saved) atomic.failWrite(stream)
            }
            Log.w(TAG, "dump do travamento gravado (c33-last-freeze.txt) — " +
                "o Hub mostra-o no arranque seguinte")
        }
    }

    /** O estado + o wchan + o nome de cada thread nativa (o que se lê SEM
     *  parar o processo — backtraces nativas completas precisariam de
     *  parar/detach, que é exatamente o que o detector NÃO pode fazer). */
    private fun nativeThreads(sb: StringBuilder) {
        runCatching {
            val tasks = File("/proc/self/task")
            val ids = tasks.listFiles() ?: return
            for (t in ids) {
                val tid = t.name
                val comm = runCatching { File(t, "comm").readText().trim() }
                    .getOrDefault("?")
                val stat = runCatching { File(t, "stat").readText() }
                    .getOrDefault("")
                // o estado é o campo 3 DEPOIS do «(comm)» (o comm pode ter
                // espaços/parênteses — corta no último ')')
                val state = stat.substringAfterLast(')')
                    .trim().split(" ").getOrNull(0) ?: "?"
                val wchan = runCatching { File(t, "wchan").readText().trim() }
                    .getOrDefault("?")
                sb.append(tid).append(' ').append(state).append(' ')
                    .append(wchan).append(' ').append(comm).append('\n')
            }
        }
    }

    private fun usedJavaMb(): Int {
        val rt = Runtime.getRuntime()
        return ((rt.totalMemory() - rt.freeMemory()) / (1024 * 1024)).toInt()
    }
}
