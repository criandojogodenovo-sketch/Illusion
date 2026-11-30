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
