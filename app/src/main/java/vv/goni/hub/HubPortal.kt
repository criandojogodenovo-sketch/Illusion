package vv.goni.hub

import android.content.Context
import android.util.Log
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.runtime.snapshots.SnapshotStateMap
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.layout.boundsInRoot
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.toggleableState
import androidx.compose.ui.state.ToggleableState
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.CancellationException
import vv.goni.editor.IllusionIcons
import vv.goni.editor.IllusionTokens as Tokens

internal enum class HubPage(val title: String, val icon: ImageVector) {
    CREATE("Criar", IllusionIcons.plus),
    IMPORT("Importar", IllusionIcons.importIcon),
    PROJECTS("Projetos", IllusionIcons.folder),
    SETTINGS("Definições", IllusionIcons.settings),
}

// Compose does not support try/catch around a composable call. Guard the entry
// point, callbacks and effects at their execution boundaries. An uncaught
// framework/composition failure still goes to CrashCaptureApplication.
internal inline fun <T> hubAttempt(operation: String, block: () -> T): Result<T> =
    runCatching(block).onFailure { error ->
        if (error is CancellationException || error is Error) throw error
        runCatching { Log.e("ILLUSION-HUB", operation, error) }
    }

internal fun hubFailure(context: Context) {
    runCatching {
        android.widget.Toast.makeText(context, "Não foi possível concluir a ação.", android.widget.Toast.LENGTH_SHORT).show()
    }
}

@Composable
internal fun HubPortal(
    selected: HubPage?,
    reducedMotion: Boolean,
    onSelect: (HubPage?) -> Unit,
    settingsPage: @Composable (() -> Unit) -> Unit,
    panel: @Composable ColumnScope.(HubPage) -> Unit,
) {
    val context = LocalContext.current
    fun choose(page: HubPage?) {
        hubAttempt("painel ${page?.name ?: "fechar"}") { onSelect(page) }
            .onFailure { hubFailure(context) }
    }
    BackHandler(selected != null) { choose(null) }
    var viewport by remember { mutableStateOf(IntSize.Zero) }
    val centers: SnapshotStateMap<HubPage, Offset> = remember { mutableStateMapOf() }
    val target = selected?.let { centers[it] }?.takeIf { viewport.width > 0 && viewport.height > 0 }
        ?.let { HubEyeTarget(it.x / viewport.width, it.y / viewport.height) }

    Box(Modifier.fillMaxSize().onSizeChanged { viewport = it }) {
        EyeBackground(Modifier.fillMaxSize(), reducedMotion = reducedMotion, target = target)
        Box(Modifier.fillMaxSize().background(Brush.verticalGradient(
            0f to Tokens.hubScrimSolid,
            .22f to Tokens.hubScrimFade,
            .40f to Tokens.hubScrimClear.copy(alpha = 0f),
            .61f to Tokens.hubScrimClear.copy(alpha = 0f),
            .79f to Tokens.hubScrimFade,
            1f to Tokens.hubScrimSolid,
        )))
        val typing = selected == HubPage.CREATE && WindowInsets.ime.getBottom(LocalDensity.current) > 0
        BoxWithConstraints(
            Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.safeDrawing),
        ) {
            if (selected == HubPage.SETTINGS) {
                settingsPage { choose(null) }
                return@BoxWithConstraints
            }
            val wide = maxWidth >= 600.dp
            val horizontal = if (wide) 24.dp else 8.dp
            Column(Modifier.fillMaxSize().padding(horizontal = horizontal, vertical = if (typing) 2.dp else 8.dp)) {
                if (!typing) Box(Modifier.fillMaxWidth().height(54.dp), contentAlignment = Alignment.Center) {
                    Text(
                        "ILLUSION",
                        style = MaterialTheme.typography.titleLarge.copy(
                            fontSize = 29.sp, letterSpacing = 8.sp, fontWeight = FontWeight.SemiBold,
                        ),
                        color = Tokens.textPrimary,
                        maxLines = 1,
                        softWrap = false,
                    )
                }
                BoxWithConstraints(Modifier.weight(1f).fillMaxWidth()) {
                    if (selected != null && maxHeight > 0.dp) {
                        val side = when {
                            !wide -> Alignment.Center
                            selected == HubPage.CREATE || selected == HubPage.IMPORT -> Alignment.CenterStart
                            else -> Alignment.CenterEnd
                        }
                        val maxPanelHeight = if (selected == HubPage.PROJECTS) 236.dp else 220.dp
                        Column(
                            Modifier.align(side).widthIn(max = if (selected == HubPage.PROJECTS) 354.dp else 310.dp)
                                .fillMaxWidth().heightIn(max = minOf(maxPanelHeight, maxHeight))
                                .hubGlass(strong = true).padding(start = 12.dp, end = 8.dp, bottom = if (typing) 4.dp else 8.dp),
                        ) {
                            if (!typing) Row(Modifier.fillMaxWidth().height(48.dp), verticalAlignment = Alignment.CenterVertically) {
                                HubLabel(selected.title, Modifier.weight(1f), heading = true)
                                HubIconButton(IllusionIcons.close, "Fechar ${selected.title}", onClick = { choose(null) })
                            }
                            key(selected) { panel(selected) }
                        }
                    }
                }
                if (!typing) Row(
                    Modifier.fillMaxWidth().padding(top = 4.dp),
                    horizontalArrangement = Arrangement.spacedBy(if (wide) 14.dp else 4.dp, Alignment.CenterHorizontally),
                ) {
                    HubPage.entries.forEach { page ->
                        val slot = if (wide) Modifier.width(126.dp) else Modifier.weight(1f)
                        HubPill(page.title, if (wide) page.icon else null, selected == page,
                            slot.onGloballyPositioned { coordinates ->
                                hubAttempt("posição ${page.name}") {
                                    val center = coordinates.boundsInRoot().center
                                    if (centers[page] != center) centers[page] = center
                                }
                            }, role = Role.Button,
                            onClick = { choose(if (selected == page) null else page) },
                        )
                    }
                }
            }
        }
    }
}

internal fun Modifier.hubGlass(strong: Boolean = false, selected: Boolean = false): Modifier {
    val shape = RoundedCornerShape(if (strong) 14.dp else 24.dp)
    return clip(shape).background(if (strong) Tokens.glassStrong else Tokens.glass)
        .border(1.dp, if (selected) Tokens.sapphireSoft else Tokens.glassBorder, shape)
}

@Composable
internal fun HubPill(
    label: String, icon: ImageVector? = null, active: Boolean = false,
    modifier: Modifier = Modifier, role: Role = Role.Button,
    enabled: Boolean = true, onClick: () -> Unit,
) {
    val context = LocalContext.current
    Row(
        modifier.heightIn(min = 48.dp).hubGlass(selected = active)
            .semantics {
                if (active || role == Role.Tab) selected = active
                if (role == Role.Switch) toggleableState = ToggleableState(active)
            }
            .clickable(interactionSource = null, indication = null, role = role, enabled = enabled) {
                hubAttempt(label, onClick).onFailure { hubFailure(context) }
            }.padding(horizontal = if (icon == null) 6.dp else 8.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp, Alignment.CenterHorizontally),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (icon != null) Icon(icon, null, Modifier.size(15.dp), tint = Tokens.sapphireSoft)
        HubLabel(label, color = if (enabled) Tokens.textPrimary else Tokens.textDisabled)
    }
}

@Composable
internal fun HubIconButton(icon: ImageVector, description: String, onClick: () -> Unit) {
    val context = LocalContext.current
    Box(Modifier.size(48.dp).clip(RoundedCornerShape(24.dp)).clickable(
        interactionSource = null, indication = null, role = Role.Button, onClickLabel = description,
    ) { hubAttempt(description, onClick).onFailure { hubFailure(context) } }, contentAlignment = Alignment.Center) {
        Icon(icon, description, Modifier.size(18.dp), tint = Tokens.textPrimary)
    }
}

@Composable
internal fun HubLabel(
    label: String, modifier: Modifier = Modifier, heading: Boolean = false, color: androidx.compose.ui.graphics.Color = Tokens.textPrimary,
) {
    Text(label, modifier = modifier,
        style = if (heading) MaterialTheme.typography.titleSmall else MaterialTheme.typography.labelLarge,
        color = color, maxLines = 1, softWrap = false, overflow = TextOverflow.Ellipsis)
}
