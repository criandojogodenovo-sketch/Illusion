package vv.goni.settings

import android.content.Context
import android.content.SharedPreferences
import androidx.compose.runtime.*
import androidx.compose.ui.platform.LocalContext
import vv.goni.hub.hubAttempt

internal enum class RenderMode(val wire: Int, val label: String) {
    HALF(50, "50%"), THREE_QUARTERS(75, "75%"), NATIVE(100, "100%"), PLUS(125, "125%"),
    HIGH(150, "150%"), DOUBLE(200, "200%"), HEIGHT_1K(-1080, "1K"), HEIGHT_2K(-1440, "2K");

    companion object {
        fun fromWire(value: Int): RenderMode = entries.firstOrNull { it.wire == value } ?: NATIVE
    }
}

internal data class AppSettings(val render: RenderMode, val reduced: Boolean)

internal object AppSettingsStore {
    // Preserve the original Hub preference/key and share it with the editor.
    const val MOTION_KEY = "movimento_reduzido"
    private const val RENDER_KEY = "viewport_render_mode"
    // 1.2.30 (R-088): a altura do DOCK inferior que o dono arrastou (dp;
    // -1 = nunca escolheu — o default de 38% do corpo aplica). A escolha
    // SOBREVIVE ao reinício da app (o pedido: «guarda a escolha»).
    private const val DOCK_HEIGHT_KEY = "editor_dock_height_dp"
    fun prefs(context: Context): SharedPreferences =
        context.getSharedPreferences("illusion_hub", Context.MODE_PRIVATE)

    fun renderMode(context: Context): RenderMode =
        RenderMode.fromWire(prefs(context).getInt(RENDER_KEY, RenderMode.NATIVE.wire))

    fun read(prefs: SharedPreferences) = AppSettings(
        RenderMode.fromWire(prefs.getInt(RENDER_KEY, RenderMode.NATIVE.wire)),
        prefs.getBoolean(MOTION_KEY, false),
    )

    fun setRender(context: Context, mode: RenderMode) {
        prefs(context).edit().putInt(RENDER_KEY, mode.wire).apply()
    }

    /** 1.2.30 (R-088): a altura gravada do dock (-1 = o default de 38%). */
    fun dockHeight(context: Context): Float =
        hubAttempt("ler a altura do dock") {
            prefs(context).getFloat(DOCK_HEIGHT_KEY, -1f)
        }.getOrDefault(-1f)

    fun setDockHeight(context: Context, dp: Float) {
        hubAttempt("gravar a altura do dock") {
            prefs(context).edit().putFloat(DOCK_HEIGHT_KEY, dp).apply()
        }.getOrNull()
    }
}

@Composable
internal fun rememberAppSettings(): State<AppSettings> {
    val context = LocalContext.current.applicationContext
    val prefs = remember(context) {
        hubAttempt("abrir definições") { AppSettingsStore.prefs(context) }.getOrNull()
    }
    val result = remember(prefs) { mutableStateOf(AppSettings(RenderMode.NATIVE, true)) }
    DisposableEffect(prefs) {
        fun read() {
            if (prefs != null) {
                hubAttempt("ler definições") { AppSettingsStore.read(prefs) }.onSuccess { result.value = it }
            }
        }
        val listener = SharedPreferences.OnSharedPreferenceChangeListener { _, _ -> read() }
        hubAttempt("observar definições") { prefs?.registerOnSharedPreferenceChangeListener(listener) }
        read()
        onDispose {
            hubAttempt("parar de observar definições") { prefs?.unregisterOnSharedPreferenceChangeListener(listener) }
        }
    }
    return result
}
