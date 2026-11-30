package vv.goni.editor

import java.util.UUID
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.withTimeoutOrNull
import org.json.JSONArray
import org.json.JSONObject

enum class AnimationTarget(val wire: String, val title: String) {
    POSITION("pos", "Posição"), ROTATION("rot", "Rotação"), SCALE("escala", "Escala"),
}

data class AnimationClip(val index: Int, val name: String, val duration: Float, val previewable: Boolean)
data class AnimationKey(val index: Int, val time: Float, val xyz: List<Float>)
data class AnimationTrack(
    val index: Int, val target: AnimationTarget, val curve: String,
    val keyCount: Int, val keys: List<AnimationKey>,
)
data class AnimationState(
    val active: Int, val playing: Boolean, val cursor: Float, val preview: Boolean,
    val clips: List<AnimationClip>, val tracks: List<AnimationTrack>, val otherTracks: Int,
)
data class AnimationResult(val ok: Boolean, val error: String?)

internal object AnimationWire {
    private fun JSONArray?.indices() = 0 until (this?.length() ?: 0)

    fun state(o: JSONObject?): AnimationState? = runCatching {
        o ?: return null
        val clips = o.optJSONArray("clips")
        val tracks = o.optJSONArray("tracks")
        AnimationState(
            active = o.optInt("active", -1), playing = o.optBoolean("playing"),
            cursor = o.optDouble("time", 0.0).toFloat().takeIf { it.isFinite() } ?: 0f,
            preview = o.optBoolean("preview"),
            clips = clips.indices().mapNotNull { i ->
                val clip = clips?.optJSONObject(i) ?: return@mapNotNull null
                val duration = clip.optDouble("duration").toFloat().takeIf { it.isFinite() && it >= 0f }
                    ?: return@mapNotNull null
                AnimationClip(i, clip.optString("name"), duration, clip.optBoolean("previewable"))
            },
            tracks = tracks.indices().mapNotNull trackLoop@{ i ->
                val track = tracks?.optJSONObject(i) ?: return@trackLoop null
                val index = track.optInt("index", -1).takeIf { it >= 0 } ?: return@trackLoop null
                val target = AnimationTarget.entries.firstOrNull { it.wire == track.optString("target") }
                    ?: return@trackLoop null
                val keys = track.optJSONArray("keys")
                val points = keys.indices().mapNotNull keyLoop@{ n ->
                    val k = keys?.optJSONArray(n) ?: return@keyLoop null
                    val keyIndex = k.optInt(0, -1).takeIf { it >= 0 } ?: return@keyLoop null
                    val t = k.optDouble(1).toFloat().takeIf { it.isFinite() && it >= 0f }
                        ?: return@keyLoop null
                    val xyz = (2..4).map { k.optDouble(it).toFloat() }
                    if (xyz.any { !it.isFinite() }) return@keyLoop null
                    AnimationKey(keyIndex, t, xyz)
                }.distinctBy { it.index }
                AnimationTrack(index, target, track.optString("curve"), track.optInt("keyCount"), points)
            }.distinctBy { it.index },
            otherTracks = o.optInt("otherTracks"),
        )
    }.getOrNull()

    fun results(arr: JSONArray?): Map<String, AnimationResult> = runCatching {
        arr.indices().mapNotNull { i ->
            val result = arr?.optJSONObject(i) ?: return@mapNotNull null
            val id = result.optString("reqId").takeIf { it.isNotBlank() } ?: return@mapNotNull null
            id to AnimationResult(result.optBoolean("ok"), result.opt("error") as? String)
        }.toMap()
    }.getOrDefault(emptyMap())

    suspend fun command(action: String, owner: Long, vararg args: Pair<String, Any?>): String? {
        val id = runCatching { UUID.randomUUID().toString() }.getOrElse { return "Pedido indisponível." }
        if (!EditorClient.sendChecked("animation", "action" to action, "handle" to owner,
                "animationReqId" to id, *args)) return "Não foi possível enviar à engine."
        val result = withTimeoutOrNull(5_000L) {
            EditorClient.snapshot.first { id in it.animationResults }.animationResults[id]
        } ?: return "A engine não confirmou o pedido."
        return if (result.ok) null else result.error ?: "A engine recusou o pedido."
    }

    fun stop(owner: Long) {
        EditorClient.sendChecked("animation", "action" to "stop", "handle" to owner)
    }
}
