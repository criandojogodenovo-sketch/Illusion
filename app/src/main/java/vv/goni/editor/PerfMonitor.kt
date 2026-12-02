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
//   · o MOTOR PARADO: uma janela "perf" com 0 frames com a bridge viva é
//     o loop que não corre — o «colar» visto de fora.
//
// Onde ver: `adb logcat -s GoniPerf`. O ALERTA >50 ms sai no Log.w (motor
// no relatório de ~5 s; compose imediato no próprio quadro). O relatório
// sai a cada ~5 s (50 polls a 10 Hz — o ritmo do poll do EditorClient).
import android.os.Debug
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import android.view.Choreographer
import java.util.Locale
import java.util.concurrent.atomic.AtomicBoolean

internal object PerfMonitor {

    private const val TAG = "GoniPerf"
    private const val ALERT_MS = 50.0
    private const val REPORT_EVERY_POLLS = 50      // 10 Hz → ~5 s
    private const val HEARTBEAT_STALE_MS = 3_000L  // a main «bloqueada»

    private val started = AtomicBoolean(false)
    private val main = Handler(Looper.getMainLooper())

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

    fun start() {
        if (!started.compareAndSet(false, true)) return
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
            // AVANÇA = o loop da engine que não corre (Log.e por segundo)
            val now = SystemClock.uptimeMillis()
            if (perf.tick != lastTick) {
                lastTick = perf.tick
                tickFreshAt = now
            }
            val staleMs = if (tickFreshAt != 0L) now - tickFreshAt else 0L
            if (staleMs > 1_000L) {
                Log.e(TAG, String.format(Locale.ROOT,
                    "MOTOR PARADO — o tick %d não avança há %dms (o «colar» " +
                        "do dono visto de fora)", perf.tick, staleMs))
                tickFreshAt = now   // 1 grito por segundo, não por poll
            }
            if (polls % REPORT_EVERY_POLLS != 0) return

            // o batimento da main: o Choreographer não bate há 3 s?
            val stale = SystemClock.uptimeMillis() - heartbeatAt
            if (heartbeatAt != 0L && stale > HEARTBEAT_STALE_MS) {
                Log.e(TAG, String.format(Locale.ROOT,
                    "MAIN BLOQUEADA %dms (o Choreographer não bate)", stale))
            }

            val threads = Thread.getAllStackTraces()
            val blocked = threads.count { it.value.isNotEmpty() &&
                it.key.state == Thread.State.BLOCKED }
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

    private fun usedJavaMb(): Int {
        val rt = Runtime.getRuntime()
        return ((rt.totalMemory() - rt.freeMemory()) / (1024 * 1024)).toInt()
    }
}
