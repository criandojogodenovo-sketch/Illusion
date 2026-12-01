package vv.goni.editor

import android.util.Log
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import kotlin.math.roundToInt
import kotlinx.coroutines.launch

/** Pesquisa e regras do catálogo real. Só a engine decide se o attach foi aplicado. */
@Composable
fun AddComponentDialog(
    catalog: List<CompInfo>,
    present: Set<String>,
    handle: Long,
    onDismiss: () -> Unit,
) = key(handle) {
    var query by remember { mutableStateOf("") }
    var pending by remember { mutableStateOf<String?>(null) }
    var warning by remember { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()
    val groups = remember(catalog, query) {
        val order = listOf(
            "essencial", "render", "iluminação", "física", "gameplay", "cena",
            "animação", "áudio", "ambiente", "efeitos", "ui", "outros",
        )
        val needle = query.trim()
        catalog.distinctBy { it.name }.filter { c ->
            c.name.contains(needle, true) || c.label.contains(needle, true) ||
                c.desc.contains(needle, true)
        }.groupBy { it.cat }.toList().sortedBy { (cat, _) ->
            order.indexOf(cat).let { if (it < 0) order.size else it }
        }
    }
    val itemCount = groups.sumOf { it.second.size }
    val density = LocalDensity.current

    // o IME lido NO CONTEXTO COMPOSABLE (o getter de WindowInsets.ime é
    // @Composable — dentro do onSizeChanged não compila); a recomposição
    // ao abrir/fechar o teclado refresca o valor capturado
    val imePx = WindowInsets.ime.getBottom(density)

    // A VIGIA (1.2.4.2): as contagens e as medidas no logcat (tag GoniDialog),
    // sempre dentro de runCatching — logar nunca pode partir o diálogo. O
    // marcador ILLUSION-GATE-LISTA-0PX grita se uma lista com N itens medir 0px.
    LaunchedEffect(catalog.size, itemCount) {
        runCatching {
            Log.i(
                "GoniDialog",
                "adicionarComp contagem catalogo=${catalog.size} itens=$itemCount " +
                    "grupos=${groups.size}",
            )
        }
    }

    Dialog(
        onDismissRequest = onDismiss,
        properties = DialogProperties(usePlatformDefaultWidth = false),
    ) {
        val focus = LocalFocusManager.current
        Surface(
            modifier = Modifier.editorFloatingHeight()
                .widthIn(max = 620.dp).fillMaxWidth(.95f).fillMaxHeight()
                .onSizeChanged { px ->
                    runCatching {
                        Log.i(
                            "GoniDialog",
                            "adicionarComp dialogo ${px.width}x${px.height}px " +
                                "ime=${imePx}px",
                        )
                    }
                },
            shape = RoundedCornerShape(16.dp),
            color = IllusionTokens.glassStrong,
            border = BorderStroke(1.dp, IllusionTokens.glassBorder),
        ) {
            Column(Modifier.padding(horizontal = 12.dp, vertical = 6.dp)) {
                // Em landscape, título e pesquisa partilham uma faixa para a lista
                // receber quase toda a altura útil. Em ecrãs estreitos empilham.
                BoxWithConstraints(Modifier.fillMaxWidth()) {
                    if (maxWidth >= 480.dp) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(8.dp),
                        ) {
                            AddTitle(Modifier.weight(1f))
                            ComponentSearch(query, { query = it }, catalog.size, Modifier.weight(1f))
                            CloseComponentDialog(onDismiss)
                        }
                    } else {
                        Column {
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                AddTitle(Modifier.weight(1f))
                                CloseComponentDialog(onDismiss)
                            }
                            ComponentSearch(query, { query = it }, catalog.size, Modifier.fillMaxWidth())
                        }
                    }
                }
                val message = warning ?: pending?.let { "A aguardar confirmação: $it…" }
                if (message != null) {
                    Text(
                        message,
                        color = if (warning == null) IllusionTokens.textSecondary else IllusionTokens.warn,
                        style = MaterialTheme.typography.bodyMedium,
                        modifier = Modifier.fillMaxWidth().padding(vertical = 6.dp)
                            .semantics { liveRegion = LiveRegionMode.Polite },
                    )
                }
                LazyColumn(
                    Modifier
                        .fillMaxWidth()
                        .weight(1f)
                        .onSizeChanged { px ->
                            runCatching {
                                val listDp = (px.height / density.density).roundToInt()
                                Log.i(
                                    "GoniDialog",
                                    "adicionarComp lista ${px.height}px/${listDp}dp " +
                                        "itens=$itemCount catalogo=${catalog.size} " +
                                        "ime=${imePx}px",
                                )
                                if (px.height == 0 && itemCount > 0) {
                                    Log.e(
                                        "GoniDialog",
                                        "ILLUSION-GATE-LISTA-0PX adicionarComp altura=0 " +
                                            "itens=$itemCount catalogo=${catalog.size}",
                                    )
                                }
                            }
                        },
                ) {
                    if (groups.isEmpty()) {
                        item {
                            Text(
                                if (catalog.isEmpty()) "Catálogo indisponível."
                                else "Nenhum componente encontrado.",
                                style = MaterialTheme.typography.bodyMedium,
                                modifier = Modifier.padding(12.dp),
                            )
                        }
                    }
                    groups.forEach { (cat, components) ->
                        item(key = EditorRowType.ComponentCategory.key(cat)) {
                            Text(
                                cat.uppercase(),
                                style = MaterialTheme.typography.labelSmall,
                                color = IllusionTokens.textSecondary,
                                modifier = Modifier.padding(top = 8.dp, start = 8.dp),
                            )
                        }
                        items(components, key = { EditorRowType.Component.key(it.name) }) { c ->
                            CompRow(
                                info = c,
                                alreadyPresent = c.name in present,
                                missingDep = c.requires != null && c.requires !in present,
                                pending = pending != null,
                                onAdd = {
                                    if (pending == null) {
                                        focus.clearFocus()
                                        warning = null
                                        pending = c.label
                                        scope.launch {
                                            val error = EditorClient.attachComponent(handle, c.name)
                                            pending = null
                                            if (error == null) onDismiss()
                                            else warning = "${c.label}: $error"
                                        }
                                    }
                                },
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun AddTitle(modifier: Modifier) {
    Text("Adicionar componente", style = MaterialTheme.typography.titleMedium,
        color = IllusionTokens.sapphireSoft, modifier = modifier)
}

@Composable
private fun CloseComponentDialog(onDismiss: () -> Unit) {
    IconButton(onClick = onDismiss) {
        Icon(IllusionIcons.close, contentDescription = "Fechar adicionar componente")
    }
}

@Composable
private fun ComponentSearch(query: String, onQuery: (String) -> Unit, count: Int, modifier: Modifier) {
    OutlinedTextField(
        value = query,
        onValueChange = onQuery,
        singleLine = true,
        label = { Text("Pesquisar ($count no registo)") },
        leadingIcon = { Icon(IllusionIcons.search, contentDescription = null, Modifier.size(17.dp)) },
        textStyle = MaterialTheme.typography.bodyMedium,
        modifier = modifier,
    )
}

@Composable
private fun CompRow(
    info: CompInfo,
    alreadyPresent: Boolean,
    missingDep: Boolean,
    pending: Boolean,
    onAdd: () -> Unit,
) {
    val canAdd = info.attachable && !alreadyPresent
    Row(
        Modifier.fillMaxWidth().heightIn(min = 52.dp)
            .clip(RoundedCornerShape(8.dp))
            .clickable(enabled = canAdd && !pending, role = Role.Button, onClick = onAdd)
            .padding(horizontal = 8.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Icon(
            if (alreadyPresent) IllusionIcons.check
            else if (!info.attachable) IllusionIcons.lock else IllusionIcons.addTo,
            contentDescription = null,
            tint = if (alreadyPresent) IllusionTokens.ok
            else if (canAdd) IllusionTokens.sapphire else IllusionTokens.textSecondary,
            modifier = Modifier.size(19.dp),
        )
        Column(Modifier.weight(1f)) {
            Text(info.label, style = MaterialTheme.typography.labelLarge, color = IllusionTokens.textPrimary)
            val notes = when {
                alreadyPresent -> "Já presente neste TIC."
                !info.attachable -> info.reason ?: "Não pode ser adicionado manualmente."
                missingDep -> "Requer ${depLabel(info.requires)} neste mesmo TIC. Adicione-o primeiro."
                else -> info.desc
            }
            if (notes.isNotBlank()) {
                Text(
                    notes,
                    style = MaterialTheme.typography.bodySmall,
                    color = if (missingDep && canAdd) IllusionTokens.warn else IllusionTokens.textSecondary,
                )
            }
        }
    }
}

private fun depLabel(dep: String?): String = when (dep) {
    "InputMap" -> "Input"
    else -> dep.orEmpty()
}
