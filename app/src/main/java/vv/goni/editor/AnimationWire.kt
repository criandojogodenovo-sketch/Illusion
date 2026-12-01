package vv.goni.editor

import java.util.UUID
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.withTimeoutOrNull
import org.json.JSONArray
import org.json.JSONObject

enum class AnimationTarget(val wire: String, val title: String) {
    POSITION("pos", "Posição"), ROTATION("rot", "Rotação"), SCALE("escala", "Escala"),
    // F4: os TRS LOCAIS dos joints do esqueleto (por nome em `element`)
    JOINT_POS("jpos", "joint pos"), JOINT_ROT("jrot", "joint rot"), JOINT_SCALE("jescala", "joint escala"),
}

data class AnimationClip(val index: Int, val name: String, val duration: Float, val previewable: Boolean)
data class AnimationKey(val index: Int, val time: Float, val xyz: List<Float>)
data class AnimationTrack(
    val index: Int, val target: AnimationTarget, val curve: String,
    val element: String, val keyCount: Int, val keys: List<AnimationKey>,
)

/** F4: um joint do esqueleto do TIC (nome + TRS local corrente — o prefill do «+ Chave»). */
data class AnimationJoint(
    val index: Int, val name: String,
    val pos: List<Float>, val rot: List<Float>, val scale: List<Float>,
)

/** F4: o estado da mistura (runtime — o blend nunca é serializado). */
data class AnimationBlend(
    val clip: Int, val weight: Float, val duration: Float, val elapsed: Float, val active: Boolean,
)

/** F4: uma transição da máquina de estados (fim de clip once → crossfade). */
data class AnimationTransition(val from: Int, val to: Int, val dur: Float)

data class AnimationState(
    val active: Int, val playing: Boolean, val cursor: Float, val preview: Boolean,
    val clips: List<AnimationClip>, val tracks: List<AnimationTrack>, val otherTracks: Int,
    val mode: String, val speed: Float, val blend: AnimationBlend?,
    val joints: List<AnimationJoint>, val jointCount: Int,
    val transitions: List<AnimationTransition>,
)
data class AnimationResult(val ok: Boolean, val error: String?)

internal object AnimationWire {
    private fun JSONArray?.indices() = 0 until (this?.length() ?: 0)

    fun state(o: JSONObject?): AnimationState? = runCatching {
        o ?: return null
        val clips = o.optJSONArray("clips")
        val tracks = o.optJSONArray("tracks")
        val joints = o.optJSONArray("joints")
        val transitions = o.optJSONArray("transitions")
        fun num3(arr: JSONArray?): List<Float>? {
            if (arr == null || arr.length() != 3) return null
            val v = (0 until 3).map { arr.optDouble(it).toFloat() }
            return v.takeIf { it.all(Float::isFinite) }
        }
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
                AnimationTrack(index, target, track.optString("curve"), track.optString("element"),
                    track.optInt("keyCount"), points)
            }.distinctBy { it.index },
            otherTracks = o.optInt("otherTracks"),
            mode = o.optString("mode", "loop"),
            speed = o.optDouble("speed", 1.0).toFloat().takeIf { it.isFinite() && it > 0f } ?: 1f,
            blend = runCatching {
                AnimationBlend(
                    clip = o.optInt("blendClip", -1),
                    weight = o.optDouble("blendWeight", 0.0).toFloat().takeIf { it.isFinite() } ?: 0f,
                    duration = o.optDouble("blendDuration", 0.0).toFloat().takeIf { it.isFinite() } ?: 0f,
                    elapsed = o.optDouble("blendElapsed", 0.0).toFloat().takeIf { it.isFinite() } ?: 0f,
                    active = o.optBoolean("blending"),
                )
            }.getOrNull(),
            joints = joints.indices().mapNotNull { i ->
                val j = joints?.optJSONObject(i) ?: return@mapNotNull null
                val name = j.optString("name").takeIf(String::isNotBlank) ?: return@mapNotNull null
                AnimationJoint(
                    j.optInt("index", i), name,
                    num3(j.optJSONArray("pos")) ?: listOf(0f, 0f, 0f),
                    num3(j.optJSONArray("rot")) ?: listOf(0f, 0f, 0f),
                    num3(j.optJSONArray("escala")) ?: listOf(1f, 1f, 1f),
                )
            },
            jointCount = o.optInt("jointCount"),
            transitions = transitions.indices().mapNotNull { i ->
                val t = transitions?.optJSONObject(i) ?: return@mapNotNull null
                val from = t.optInt("from", -1)
                val to = t.optInt("to", -1)
                val dur = t.optDouble("dur").toFloat().takeIf { it.isFinite() && it > 0f } ?: 0.4f
                if (from < 0 || to < 0) null else AnimationTransition(from, to, dur)
            },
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
