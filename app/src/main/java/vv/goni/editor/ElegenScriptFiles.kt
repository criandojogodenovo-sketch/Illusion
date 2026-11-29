package vv.goni.editor

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp

@Composable
internal fun ElegenScriptPicker(onDismiss: () -> Unit, onOpen: (String) -> Unit) {
    val context = LocalContext.current
    var dir by remember { mutableStateOf("") }
    var revision by remember { mutableStateOf(0) }
    var entries by remember { mutableStateOf<List<FsEntry>?>(null) }
    var listFailed by remember { mutableStateOf(false) }
    var creating by remember { mutableStateOf(false) }
    var name by remember { mutableStateOf("") }
    var creatingPath by remember { mutableStateOf<String?>(null) }
    var createError by remember { mutableStateOf<String?>(null) }

    LaunchedEffect(dir, revision) {
        entries = null
        listFailed = false
        val req = EditorClient.listProject(context, "Elegen Script", dir)
        val result = EditorClient.awaitFs(req)
        if (result?.ok == true) {
            entries = result.entries.filter { it.isDir || it.kind == "script" }
        } else {
            listFailed = true
        }
    }
    LaunchedEffect(creatingPath) {
        val path = creatingPath ?: return@LaunchedEffect
        val req = EditorClient.sendFs("fsCreateScript", "rel" to path, "text" to "")
        val result = EditorClient.awaitFs(req)
        creatingPath = null
        if (result?.ok == true) onOpen(path)
        else createError = "Não foi possível criar o script. Experimente outro nome."
    }

    EditorAlertDialog(
        onDismissRequest = { if (creatingPath == null) onDismiss() },
        containerColor = IllusionTokens.elevated,
        title = { Text(if (creating) "Novo script" else "Elegen Script") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                val location = if (dir.isEmpty()) "Projeto" else "Projeto › ${dir.replace("/", " › ")}"
                Text(location, style = MaterialTheme.typography.labelMedium)
                if (creating) {
                    OutlinedTextField(
                        value = name,
                        onValueChange = { name = it; createError = null },
                        label = { Text("Nome do script") },
                        singleLine = true,
                        enabled = creatingPath == null,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    createError?.let { Text(it, color = IllusionTokens.danger) }
                } else {
                    if (dir.isNotEmpty()) {
                        TextButton(onClick = { dir = dir.substringBeforeLast('/', "") }) {
                            Text("Voltar à pasta anterior")
                        }
                    }
                    val listed = entries
                    when {
                        listFailed -> {
                            Text("Não foi possível abrir esta pasta do projeto.")
                            TextButton(onClick = { revision++ }) { Text("Tentar de novo") }
                        }
                        listed == null -> Text("A carregar…")
                        listed.isEmpty() -> {
                            Text("Ainda não há scripts nesta pasta.")
                            TextButton(onClick = { revision++ }) { Text("Tentar de novo") }
                        }
                        else -> LazyColumn(Modifier.heightIn(max = 200.dp)) {
                            items(listed, key = { it.rel }) { entry ->
                                Text(
                                    if (entry.isDir) "${entry.name}  ›" else entry.name,
                                    modifier = Modifier.fillMaxWidth().clickable {
                                        if (entry.isDir) dir = entry.rel else onOpen(entry.rel)
                                    }.padding(vertical = 10.dp),
                                )
                            }
                        }
                    }
                }
            }
        },
        confirmButton = {
            if (creating) {
                TextButton(enabled = creatingPath == null, onClick = {
                    val raw = name.trim()
                    val base = if (raw.endsWith(".voni", ignoreCase = true)) raw.dropLast(5) else raw
                    if (base.isBlank() || base in listOf(".", "..") ||
                        base.any { it == '/' || it == '\\' || it.isISOControl() } ||
                        base.toByteArray().size > 128
                    ) {
                        createError = "Escolha um nome de ficheiro válido."
                    } else {
                        creatingPath = if (dir.isEmpty()) "$base.voni" else "$dir/$base.voni"
                    }
                }) { Text(if (creatingPath == null) "Criar e abrir" else "A criar…") }
            } else {
                TextButton(enabled = entries != null, onClick = { creating = true }) {
                    Text("Novo script")
                }
            }
        },
        dismissButton = {
            TextButton(enabled = creatingPath == null, onClick = {
                if (creating) { creating = false; createError = null } else onDismiss()
            }) { Text(if (creating) "Cancelar" else "Fechar") }
        },
    )
}

@Composable
internal fun ElegenScriptEditor(rel: String, onDismiss: () -> Unit) {
    var revision by remember(rel) { mutableStateOf(0) }
    var text by remember(rel) { mutableStateOf<String?>(null) }
    var original by remember(rel) { mutableStateOf<String?>(null) }
    var error by remember(rel) { mutableStateOf<String?>(null) }
    var saving by remember(rel) { mutableStateOf<String?>(null) }
    var confirmClose by remember(rel) { mutableStateOf(false) }
    val close = {
        if (saving == null) {
            if (text != original) confirmClose = true else onDismiss()
        }
    }

    LaunchedEffect(rel, revision) {
        error = null
        val req = EditorClient.sendFs("fsReadScript", "rel" to rel)
        val result = EditorClient.awaitFs(req)
        if (result?.ok == true && result.data?.has("text") == true) {
            val loaded = result.data.getString("text")
            original = loaded
            text = loaded
        } else {
            error = "Não foi possível abrir este script."
        }
    }
    LaunchedEffect(saving) {
        val content = saving ?: return@LaunchedEffect
        val req = EditorClient.sendFs("fsSaveScript", "rel" to rel, "text" to content)
        if (EditorClient.awaitFs(req)?.ok == true) original = content
        else error = "Não foi possível guardar o script."
        saving = null
    }

    EditorAlertDialog(
        onDismissRequest = close,
        containerColor = IllusionTokens.elevated,
        title = { Text(rel.substringAfterLast('/')) },
        text = {
            Column {
                val source = text
                val message = error
                if (source == null) {
                    Text(message ?: "A carregar…")
                    if (message != null) {
                        TextButton(onClick = { revision++ }) { Text("Tentar de novo") }
                    }
                } else {
                    OutlinedTextField(
                        value = source,
                        onValueChange = { text = it; error = null },
                        enabled = saving == null,
                        textStyle = MaterialTheme.typography.bodyMedium.copy(fontFamily = FontFamily.Monospace),
                        modifier = Modifier.fillMaxWidth(),
                    )
                    if (message != null) Text(message, color = IllusionTokens.danger)
                }
            }
        },
        confirmButton = {
            TextButton(enabled = text != null && text != original && saving == null, onClick = {
                val source = text ?: return@TextButton
                if (source.toByteArray().size > 256 * 1024) {
                    error = "O script é demasiado grande para guardar."
                } else {
                    error = null
                    saving = source
                }
            }) { Text(if (saving != null) "A guardar…" else "Guardar") }
        },
        dismissButton = { TextButton(enabled = saving == null, onClick = close) { Text("Fechar") } },
    )
    if (confirmClose) {
        EditorAlertDialog(
            onDismissRequest = { confirmClose = false },
            containerColor = IllusionTokens.elevated,
            title = { Text("Fechar sem guardar?") },
            text = { Text("As últimas alterações ao script serão perdidas.") },
            confirmButton = { TextButton(onClick = onDismiss) { Text("Fechar sem guardar") } },
            dismissButton = {
                TextButton(onClick = { confirmClose = false }) { Text("Continuar a editar") }
            },
        )
    }
}
