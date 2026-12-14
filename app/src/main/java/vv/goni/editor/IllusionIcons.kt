package vv.goni.editor

// ILLUSION 1.0.0 (STAGE 1) — OS ÍCONES DO EDITOR COMPOSE.
//
// Desenhados À MÃO como ImageVector (zero dependências de ícones — a
// regra da casa: nada além do estritamente necessário entra no Gradle).
// Traço 2dp, cantos levemente arredondados, 24dp de caixa — o mesmo
// vocabulário visual refinado do material.

import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.path
import androidx.compose.ui.unit.dp

private var _icons: MutableMap<String, ImageVector> = mutableMapOf()

private fun icon(
    name: String,
    fill: Boolean = false,
    builder: androidx.compose.ui.graphics.vector.PathBuilder.() -> Unit,
): ImageVector {
    val existing = _icons[name]
    if (existing != null) return existing
    // o traço é o TEXTO primário dos tokens (nenhum hex fora do tema —
    // o contrato R-030 estendido à UI Compose)
    val stroke = SolidColor(IllusionTokens.textPrimary)
    val v = ImageVector.Builder(
        name = name,
        defaultWidth = 24.dp,
        defaultHeight = 24.dp,
        viewportWidth = 24f,
        viewportHeight = 24f,
    ).apply {
        path(
            fill = if (fill) stroke else null,
            stroke = if (fill) null else stroke,
            strokeLineWidth = 2f,
            strokeLineCap = StrokeCap.Round,
            strokeLineJoin = StrokeJoin.Round,
            pathBuilder = builder,
        )
    }.build()
    _icons[name] = v
    return v
}

/** círculo por 4 cúbicas (o kappa clássico — o PathBuilder não tem circle). */
private fun androidx.compose.ui.graphics.vector.PathBuilder.circ(
    cx: Float, cy: Float, r: Float,
) {
    val k = 0.5523f * r
    moveTo(cx + r, cy)
    curveTo(cx + r, cy + k, cx + k, cy + r, cx, cy + r)
    curveTo(cx - k, cy + r, cx - r, cy + k, cx - r, cy)
    curveTo(cx - r, cy - k, cx - k, cy - r, cx, cy - r)
    curveTo(cx + k, cy - r, cx + r, cy - k, cx + r, cy)
}

/** O acesso aos ícones (as chaves são o vocabulário — um por conceito). */
object IllusionIcons {
    val more: ImageVector get() = icon("more", fill = true) {
        circ(5f, 12f, 1.6f)
        circ(12f, 12f, 1.6f)
        circ(19f, 12f, 1.6f)
    }
    val play: ImageVector get() = icon("play", fill = true) {
        moveTo(8f, 5.5f); lineTo(18.5f, 12f); lineTo(8f, 18.5f); close()
    }
    val pause: ImageVector get() = icon("pause", fill = true) {
        moveTo(8f, 5.5f); lineTo(8f, 18.5f)
        moveTo(16f, 5.5f); lineTo(16f, 18.5f)
    }
    val stop: ImageVector get() = icon("stop", fill = true) {
        moveTo(6.5f, 6.5f); horizontalLineToRelative(11f)
        verticalLineToRelative(11f); horizontalLineToRelative(-11f); close()
    }
    val folder: ImageVector get() = icon("folder") {
        moveTo(3f, 7f); lineTo(3f, 18f); lineTo(21f, 18f); lineTo(21f, 9f)
        lineTo(12f, 9f); lineTo(9.5f, 6f); lineTo(3f, 6f); close()
    }
    val file: ImageVector get() = icon("file") {
        moveTo(6f, 3f); lineTo(14f, 3f); lineTo(18f, 7f)
        lineTo(18f, 21f); lineTo(6f, 21f); close()
        moveTo(14f, 3f); lineTo(14f, 7f); lineTo(18f, 7f)
    }
    val mesh: ImageVector get() = icon("mesh") {
        // o cubo isométrico (o glifo da malha 3D)
        moveTo(12f, 3f); lineTo(20f, 7.5f); lineTo(20f, 16.5f)
        lineTo(12f, 21f); lineTo(4f, 16.5f); lineTo(4f, 7.5f); close()
        moveTo(12f, 3f); lineTo(12f, 12f); lineTo(4f, 7.5f)
        moveTo(12f, 12f); lineTo(20f, 7.5f)
        moveTo(12f, 12f); lineTo(12f, 21f)
    }
    val texture: ImageVector get() = icon("texture") {
        // a imagem (montanha + sol — o glifo universal)
        moveTo(3f, 5f); lineTo(21f, 5f); lineTo(21f, 19f); lineTo(3f, 19f); close()
        moveTo(8.5f, 10f); lineTo(8.5f, 10.01f)
        moveTo(3f, 16f); lineTo(9f, 10.5f); lineTo(13.5f, 14.5f)
        lineTo(17f, 11.5f); lineTo(21f, 15f)
    }
    val sceneIcon: ImageVector get() = icon("scene") {
        // a cena (o palco em perspetiva)
        moveTo(3f, 20f); lineTo(21f, 20f)
        moveTo(5f, 20f); lineTo(7f, 8f); lineTo(17f, 8f); lineTo(19f, 20f)
        moveTo(12f, 8f); lineTo(12f, 20f)
        moveTo(9.5f, 4.5f); lineTo(14.5f, 4.5f)
    }
    val script: ImageVector get() = icon("script") {
        // o chevron de código
        moveTo(9f, 7f); lineTo(4f, 12f); lineTo(9f, 17f)
        moveTo(15f, 7f); lineTo(20f, 12f); lineTo(15f, 17f)
    }
    val audio: ImageVector get() = icon("audio") {
        moveTo(4f, 10f); lineTo(4f, 14f); lineTo(8f, 14f)
        lineTo(13f, 18.5f); lineTo(13f, 5.5f); lineTo(8f, 10f); close()
        moveTo(16.5f, 9f)
        curveTo(18f, 10.5f, 18f, 13.5f, 16.5f, 15f)
    }
    val camera: ImageVector get() = icon("camera") {
        moveTo(3f, 8f); lineTo(17f, 8f); lineTo(17f, 18f); lineTo(3f, 18f); close()
        moveTo(17f, 12f); lineTo(21f, 9.5f); lineTo(21f, 16.5f); lineTo(17f, 14f)
    }
    val light: ImageVector get() = icon("light") {
        // o ambiente (o sol do WorldEnvironment)
        circ(12f, 12f, 4.2f)
        moveTo(12f, 3.5f); lineTo(12f, 5.5f)
        moveTo(12f, 18.5f); lineTo(12f, 20.5f)
        moveTo(3.5f, 12f); lineTo(5.5f, 12f)
        moveTo(18.5f, 12f); lineTo(20.5f, 12f)
        moveTo(6f, 6f); lineTo(7.4f, 7.4f)
        moveTo(16.6f, 16.6f); lineTo(18f, 18f)
        moveTo(6f, 18f); lineTo(7.4f, 16.6f)
        moveTo(16.6f, 7.4f); lineTo(18f, 6f)
    }
    val particles: ImageVector get() = icon("particles", fill = true) {
        circ(12f, 5f, 0.9f)
        circ(7f, 9.5f, 0.9f)
        circ(17f, 9.5f, 0.9f)
        circ(5f, 14.5f, 0.9f)
        circ(12f, 13.5f, 0.9f)
        circ(19f, 14.5f, 0.9f)
        circ(8f, 19.5f, 0.9f)
        circ(16f, 19.5f, 0.9f)
    }
    val weather: ImageVector get() = icon("weather") {
        // a nuvem + gota (o clima)
        moveTo(7f, 16f)
        curveTo(4.8f, 16f, 3f, 14.2f, 3f, 12f)
        curveTo(3f, 10f, 4.5f, 8.4f, 6.4f, 8.1f)
        curveTo(7.2f, 5.7f, 9.4f, 4f, 12f, 4f)
        curveTo(15.2f, 4f, 17.9f, 6.4f, 18f, 9.5f)
        curveTo(19.7f, 9.8f, 21f, 11.3f, 21f, 13f)
        curveTo(21f, 14.7f, 19.7f, 16f, 18f, 16f); lineTo(7f, 16f); close()
    }
    val wind: ImageVector get() = icon("wind") {
        moveTo(3f, 8f); lineTo(14f, 8f)
        curveTo(16f, 8f, 16f, 5f, 14f, 5f)
        moveTo(3f, 12f); lineTo(18f, 12f)
        curveTo(20.5f, 12f, 20.5f, 16f, 18f, 16f)
        moveTo(3f, 16f); lineTo(10f, 16f)
    }
    val body: ImageVector get() = icon("body") {
        // a física (a bola quicando)
        moveTo(12f, 13f)
        curveTo(14.2f, 13f, 16f, 11.2f, 16f, 9f)
        curveTo(16f, 6.8f, 14.2f, 5f, 12f, 5f)
        curveTo(9.8f, 5f, 8f, 6.8f, 8f, 9f)
        curveTo(8f, 11.2f, 9.8f, 13f, 12f, 13f); close()
        moveTo(12f, 13f); lineTo(12f, 20f)
        moveTo(6f, 20f); lineTo(18f, 20f)
    }
    // 1.2.31 — o «Mostrar colisores»: o cubo em WIREFRAME (as 3 faces
    // visíveis de uma caixa 3D — o MESMO desenho que o gizmo faz no
    // viewport)
    val collider: ImageVector get() = icon("collider") {
        moveTo(5f, 8f); lineTo(5f, 16f); lineTo(13f, 20f)
        lineTo(13f, 12f); lineTo(5f, 8f); close()
        moveTo(5f, 8f); lineTo(11f, 4f); lineTo(19f, 8f)
        lineTo(13f, 12f)
        moveTo(19f, 8f); lineTo(19f, 16f); lineTo(13f, 20f)
    }
    val ui: ImageVector get() = icon("ui") {
        // o retângulo de UI + o cursor
        moveTo(3f, 5f); lineTo(21f, 5f); lineTo(21f, 19f); lineTo(3f, 19f); close()
        moveTo(3f, 9f); lineTo(21f, 9f)
        moveTo(6.5f, 7.2f); lineTo(6.5f, 7.21f)
    }
    val tic: ImageVector get() = icon("tic") {
        // o TIC genérico (o losango do motor)
        moveTo(12f, 4f); lineTo(19f, 12f); lineTo(12f, 20f); lineTo(5f, 12f); close()
    }
    val plus: ImageVector get() = icon("plus") {
        moveTo(12f, 5f); lineTo(12f, 19f)
        moveTo(5f, 12f); lineTo(19f, 12f)
    }
    val search: ImageVector get() = icon("search") {
        circ(10.5f, 10.5f, 6f)
        moveTo(15f, 15f); lineTo(20f, 20f)
    }
    val close: ImageVector get() = icon("close") {
        moveTo(6f, 6f); lineTo(18f, 18f)
        moveTo(18f, 6f); lineTo(6f, 18f)
    }
    val chevronRight: ImageVector get() = icon("chevron_right") {
        moveTo(9.5f, 6f); lineTo(15.5f, 12f); lineTo(9.5f, 18f)
    }
    val chevronDown: ImageVector get() = icon("chevron_down") {
        moveTo(6f, 9.5f); lineTo(12f, 15.5f); lineTo(18f, 9.5f)
    }
    val eye: ImageVector get() = icon("eye") {
        moveTo(2.5f, 12f)
        curveTo(5f, 6.5f, 9f, 4.5f, 12f, 4.5f)
        curveTo(15f, 4.5f, 19f, 6.5f, 21.5f, 12f)
        curveTo(19f, 17.5f, 15f, 19.5f, 12f, 19.5f)
        curveTo(9f, 19.5f, 5f, 17.5f, 2.5f, 12f); close()
        circ(12f, 12f, 2.6f)
    }
    val eyeOff: ImageVector get() = icon("eye_off") {
        moveTo(4f, 4f); lineTo(20f, 20f)
        moveTo(2.5f, 12f)
        curveTo(5f, 6.5f, 9f, 4.5f, 12f, 4.5f)
        curveTo(15f, 4.5f, 19f, 6.5f, 21.5f, 12f)
        curveTo(19f, 17.5f, 15f, 19.5f, 12f, 19.5f)
        curveTo(9f, 19.5f, 5f, 17.5f, 2.5f, 12f); close()
    }
    val trash: ImageVector get() = icon("trash") {
        moveTo(5f, 7f); lineTo(19f, 7f)
        moveTo(9f, 7f); lineTo(9f, 4.5f); lineTo(15f, 4.5f); lineTo(15f, 7f)
        moveTo(6.5f, 7f); lineTo(7.5f, 20f); lineTo(16.5f, 20f); lineTo(17.5f, 7f)
    }
    val rename: ImageVector get() = icon("rename") {
        moveTo(4f, 20f); lineTo(8f, 19f); lineTo(19f, 8f); lineTo(16f, 5f)
        lineTo(5f, 16f); close()
        moveTo(14f, 7f); lineTo(17f, 10f)
    }
    val copy: ImageVector get() = icon("copy") {
        moveTo(9f, 9f); lineTo(19f, 9f); lineTo(19f, 20f); lineTo(9f, 20f); close()
        moveTo(9f, 15f); lineTo(4.5f, 15f); lineTo(4.5f, 4.5f); lineTo(15f, 4.5f)
        lineTo(15f, 9f)
    }
    val move: ImageVector get() = icon("move") {
        moveTo(5f, 9f); lineTo(19f, 15f)
        moveTo(19f, 15f); lineTo(15f, 15.2f)
        moveTo(19f, 15f); lineTo(18.8f, 11f)
        moveTo(12f, 21f); lineTo(12f, 15f)
        moveTo(12f, 15f); lineTo(19f, 15f)
    }
    // 1.3.2 — a MÃOZINHA: o PAN de 1 dedo (a 6.ª ferramenta do rail do
    // C++; o toggle da toolbar Compose lê o eco «editor.panMode»)
    val hand: ImageVector get() = icon("hand") {
        moveTo(8f, 13f); lineTo(8f, 7f)
        moveTo(12f, 13f); lineTo(12f, 4.5f)
        moveTo(16f, 13f); lineTo(16f, 7f)
        moveTo(8f, 13f); curveTo(8f, 18.6f, 10f, 20.4f, 12f, 20.4f)
        curveTo(14f, 20.4f, 16f, 18.6f, 16f, 13f)
        moveTo(8f, 15.6f); curveTo(5.6f, 15.2f, 4.3f, 13f, 5.3f, 11.2f)
        lineTo(7.6f, 8.6f)
    }
    val importIcon: ImageVector get() = icon("import") {
        moveTo(12f, 3.5f); lineTo(12f, 14f)
        moveTo(8f, 10.5f); lineTo(12f, 14.5f); lineTo(16f, 10.5f)
        moveTo(4.5f, 17.5f); lineTo(4.5f, 20.5f); lineTo(19.5f, 20.5f)
        lineTo(19.5f, 17.5f)
    }
    val gridView: ImageVector get() = icon("grid_view") {
        moveTo(4f, 4f); lineTo(10f, 4f); lineTo(10f, 10f); lineTo(4f, 10f); close()
        moveTo(14f, 4f); lineTo(20f, 4f); lineTo(20f, 10f); lineTo(14f, 10f); close()
        moveTo(4f, 14f); lineTo(10f, 14f); lineTo(10f, 20f); lineTo(4f, 20f); close()
        moveTo(14f, 14f); lineTo(20f, 14f); lineTo(20f, 20f); lineTo(14f, 20f); close()
    }
    val listView: ImageVector get() = icon("list_view") {
        moveTo(4f, 6f); lineTo(20f, 6f)
        moveTo(4f, 12f); lineTo(20f, 12f)
        moveTo(4f, 18f); lineTo(20f, 18f)
    }
    val resize: ImageVector get() = icon("resize") {
        moveTo(5f, 19f); lineTo(19f, 5f)
        moveTo(11f, 19f); lineTo(19f, 11f)
        moveTo(17f, 19f); lineTo(19f, 17f)
    }

    val sort: ImageVector get() = icon("sort") {
        moveTo(7f, 4f); lineTo(7f, 15f)
        moveTo(3.5f, 11.5f); lineTo(7f, 15f); lineTo(10.5f, 11.5f)
        moveTo(14f, 8f); lineTo(20f, 8f)
        moveTo(14f, 12.5f); lineTo(18f, 12.5f)
        moveTo(14f, 17f); lineTo(16.5f, 17f)
    }
    val console: ImageVector get() = icon("console") {
        moveTo(3f, 5f); lineTo(21f, 5f); lineTo(21f, 19f); lineTo(3f, 19f); close()
        moveTo(6.5f, 9.5f); lineTo(9.5f, 12f); lineTo(6.5f, 14.5f)
        moveTo(12f, 15f); lineTo(16.5f, 15f)
    }
    val hierarchy: ImageVector get() = icon("hierarchy") {
        moveTo(5f, 5f); lineTo(10f, 5f); lineTo(10f, 9f); lineTo(5f, 9f); close()
        moveTo(5f, 15f); lineTo(10f, 15f); lineTo(10f, 19f); lineTo(5f, 19f); close()
        moveTo(14.5f, 10f); lineTo(19.5f, 10f); lineTo(19.5f, 14f); lineTo(14.5f, 14f); close()
        moveTo(10f, 7f); lineTo(12f, 7f); lineTo(12f, 12f); lineTo(14.5f, 12f)
        moveTo(10f, 17f); lineTo(12f, 17f); lineTo(12f, 12f)
    }
    val inspector: ImageVector get() = icon("inspector") {
        // o painel de propriedades (as linhas campo/valor)
        moveTo(4f, 5f); lineTo(20f, 5f); lineTo(20f, 19f); lineTo(4f, 19f); close()
        moveTo(8f, 5f); lineTo(8f, 19f)
        moveTo(10.5f, 9f); lineTo(17f, 9f)
        moveTo(10.5f, 12f); lineTo(17f, 12f)
        moveTo(10.5f, 15f); lineTo(17f, 15f)
        moveTo(5.8f, 9f); lineTo(5.81f, 9f)
    }
    val timeline: ImageVector get() = icon("timeline") {
        // os keyframes na régua
        moveTo(3f, 5f); lineTo(21f, 5f); lineTo(21f, 19f); lineTo(3f, 19f); close()
        moveTo(7f, 12f)
        lineTo(7.9f, 10.8f); lineTo(8.8f, 12f); lineTo(7.9f, 13.2f); close()
        moveTo(13f, 12f)
        lineTo(13.9f, 10.8f); lineTo(14.8f, 12f); lineTo(13.9f, 13.2f); close()
        moveTo(18f, 12f)
        lineTo(18.9f, 10.8f); lineTo(19.8f, 12f); lineTo(18.9f, 13.2f); close()
    }
    val assets: ImageVector get() = icon("assets") {
        // a pasta + o cubo (o browser de assets)
        moveTo(3f, 6.5f); lineTo(9.5f, 6.5f); lineTo(11.5f, 9f)
        lineTo(21f, 9f); lineTo(21f, 19f); lineTo(3f, 19f); close()
        moveTo(10f, 12.5f); lineTo(14f, 14.8f); lineTo(14f, 17.2f)
        lineTo(10f, 17.2f); lineTo(8f, 15f); close()
    }
    val settings: ImageVector get() = icon("settings") {
        circ(12f, 12f, 3f)
        moveTo(12f, 3.5f); lineTo(12f, 6f)
        moveTo(12f, 18f); lineTo(12f, 20.5f)
        moveTo(4.6f, 7.8f); lineTo(6.8f, 9f)
        moveTo(17.2f, 15f); lineTo(19.4f, 16.2f)
        moveTo(4.6f, 16.2f); lineTo(6.8f, 15f)
        moveTo(17.2f, 9f); lineTo(19.4f, 7.8f)
    }
    val undo: ImageVector get() = icon("undo") {
        moveTo(8f, 7f); lineTo(4f, 11f); lineTo(8f, 15f)
        moveTo(4f, 11f); lineTo(15f, 11f)
        curveTo(18.5f, 11f, 20f, 13f, 20f, 15.5f)
        curveTo(20f, 17.5f, 19f, 19f, 17.5f, 20f)
    }
    val home: ImageVector get() = icon("home") {
        moveTo(4f, 11f); lineTo(12f, 4.5f); lineTo(20f, 11f)
        moveTo(6f, 10f); lineTo(6f, 19.5f); lineTo(18f, 19.5f); lineTo(18f, 10f)
    }
    val gizmoMove: ImageVector get() = icon("gizmo_move") {
        // o gizmo de MOVER (as 3 setas)
        moveTo(12f, 12f); lineTo(12f, 3.5f)
        moveTo(12f, 3.5f); lineTo(10f, 5.8f); moveTo(12f, 3.5f); lineTo(14f, 5.8f)
        moveTo(12f, 12f); lineTo(20.5f, 12f)
        moveTo(20.5f, 12f); lineTo(18.2f, 10f); moveTo(20.5f, 12f); lineTo(18.2f, 14f)
        moveTo(12f, 12f); lineTo(12f, 20.5f)
        moveTo(12f, 20.5f); lineTo(10f, 18.2f); moveTo(12f, 20.5f); lineTo(14f, 18.2f)
    }
    val gizmoRotate: ImageVector get() = icon("gizmo_rotate") {
        // o gizmo de RODAR (o arco com seta)
        moveTo(19f, 12f)
        arcTo(18f, 18f, 0f, isMoreThanHalf = false, isPositiveArc = true,
              x1 = 5f, y1 = 12f)
        moveTo(5f, 12f); lineTo(7.5f, 9.8f)
        moveTo(5f, 12f); lineTo(7.6f, 14f)
        circ(12f, 12f, 1.4f)
    }
    val gizmoScale: ImageVector get() = icon("gizmo_scale") {
        // o gizmo de ESCALAR (o cubo + as setas de esticar)
        moveTo(9f, 9f); lineTo(15f, 9f); lineTo(15f, 15f); lineTo(9f, 15f); close()
        moveTo(12f, 9f); lineTo(12f, 4f); moveTo(10.2f, 5.8f); lineTo(12f, 4f)
        lineTo(13.8f, 5.8f)
        moveTo(15f, 12f); lineTo(20f, 12f); moveTo(18.2f, 10.2f); lineTo(20f, 12f)
        lineTo(18.2f, 13.8f)
    }
    val resetCam: ImageVector get() = icon("reset_cam") {
        // o «Repor câmara» (o alvo ⌖)
        circ(12f, 12f, 3.2f)
        moveTo(12f, 3.5f); lineTo(12f, 6.8f)
        moveTo(12f, 17.2f); lineTo(12f, 20.5f)
        moveTo(3.5f, 12f); lineTo(6.8f, 12f)
        moveTo(17.2f, 12f); lineTo(20.5f, 12f)
    }
    val redo: ImageVector get() = icon("redo") {
        // o REFazer (o espelho do undo)
        moveTo(16f, 7f); lineTo(20f, 11f); lineTo(16f, 15f)
        moveTo(20f, 11f); lineTo(9f, 11f)
        curveTo(5.5f, 11f, 4f, 13f, 4f, 15.5f)
        curveTo(4f, 17.5f, 5f, 19f, 6.5f, 20f)
    }
    val save: ImageVector get() = icon("save") {
        // o guardar (a disquete — o universal)
        moveTo(5f, 5f); lineTo(17f, 5f); lineTo(19f, 7f); lineTo(19f, 19f)
        lineTo(5f, 19f); close()
        moveTo(8.5f, 5f); lineTo(8.5f, 10f); lineTo(15.5f, 10f)
        lineTo(15.5f, 5f)
        moveTo(8f, 19f); lineTo(8f, 14.5f); lineTo(16f, 14.5f)
        lineTo(16f, 19f)
    }
    val snap: ImageVector get() = icon("snap") {
        // o ÍMAN de posição (o chip [snap: N] da barra C++)
        moveTo(6f, 4f); lineTo(6f, 9f); curveTo(6f, 11.5f, 8f, 12.5f, 9.5f, 13f)
        curveTo(8f, 13.5f, 6f, 14.5f, 6f, 17f); lineTo(6f, 20f)
        moveTo(18f, 4f); lineTo(18f, 9f); curveTo(18f, 11.5f, 16f, 12.5f, 14.5f, 13f)
        curveTo(16f, 13.5f, 18f, 14.5f, 18f, 17f); lineTo(18f, 20f)
        moveTo(9.5f, 13f); lineTo(14.5f, 13f)
    }
    val classicUi: ImageVector get() = icon("classic_ui") {
        // a UI CLÁSSICA C++ (o fallback: a janela com a moldura)
        moveTo(4f, 5f); lineTo(20f, 5f); lineTo(20f, 19f); lineTo(4f, 19f); close()
        moveTo(4f, 8.5f); lineTo(20f, 8.5f)
        moveTo(7f, 7f); lineTo(7.6f, 7f)
        moveTo(9.4f, 7f); lineTo(10f, 7f)
        moveTo(6.5f, 11f); lineTo(10.5f, 11f); lineTo(10.5f, 16f); lineTo(6.5f, 16f); close()
    }
    val collapse: ImageVector get() = icon("collapse") {
        // o colapso de secção (a seta para baixo; o expand roda 180°)
        moveTo(7f, 10f); lineTo(12f, 14.5f); lineTo(17f, 10f)
    }
    val duplicate: ImageVector get() = icon("duplicate") {
        // o duplicar (os dois retângulos)
        moveTo(8f, 8f); lineTo(8f, 4.5f); lineTo(19.5f, 4.5f)
        lineTo(19.5f, 16f); lineTo(16f, 16f)
        moveTo(4.5f, 8f); lineTo(16f, 8f); lineTo(16f, 19.5f)
        lineTo(4.5f, 19.5f); close()
    }
    val check: ImageVector get() = icon("check") {
        moveTo(5f, 12.5f); lineTo(10f, 17f); lineTo(19f, 7f)
    }
    val lock: ImageVector get() = icon("lock") {
        moveTo(7f, 11f); lineTo(7f, 8.5f)
        curveTo(7f, 5.5f, 9f, 4f, 12f, 4f)
        curveTo(15f, 4f, 17f, 5.5f, 17f, 8.5f); lineTo(17f, 11f)
        moveTo(5.5f, 11f); lineTo(18.5f, 11f); lineTo(18.5f, 20f)
        lineTo(5.5f, 20f); close()
    }
    val addTo: ImageVector get() = icon("add_to") {
        // o «adicionar componente» (o + DENTRO da caixa)
        moveTo(4.5f, 5f); lineTo(19.5f, 5f); lineTo(19.5f, 19f)
        lineTo(4.5f, 19f); close()
        moveTo(12f, 8.8f); lineTo(12f, 15.2f)
        moveTo(8.8f, 12f); lineTo(15.2f, 12f)
    }
    // 1.3.6 — os ícones dos SEPARADORES DO DOCK (a fila ganha ícone+rótulo
    // curto; o «Á…» truncado do print morre — o glifo diz o que as letras
    // não alcançam)
    val speed: ImageVector get() = icon("speed") {
        // o mostrador do DESEMPENHO (arco + ponteiro — o glifo clássico)
        moveTo(4f, 17f)
        curveTo(4f, 10.5f, 7.5f, 7f, 12f, 7f)
        curveTo(16.5f, 7f, 20f, 10.5f, 20f, 17f)
        moveTo(12f, 17f); lineTo(15.8f, 11.5f)
        circ(12f, 17f, 1.4f)
    }
    val chat: ImageVector get() = icon("chat") {
        // o balão dos DIÁLOGOS (a bolha + a cauda)
        moveTo(4f, 6f); lineTo(20f, 6f); lineTo(20f, 15.5f)
        lineTo(10f, 15.5f); lineTo(6.5f, 19f); lineTo(6.5f, 15.5f)
        lineTo(4f, 15.5f); close()
        moveTo(8.5f, 10.8f); lineTo(8.5f, 10.81f)
        moveTo(12f, 10.8f); lineTo(12f, 10.81f)
        moveTo(15.5f, 10.8f); lineTo(15.5f, 10.81f)
    }
}
