package vv.goni.editor

// 1.2.12 (FASE 5 · ADR-008) — A ABA DIÁLOGOS do dock (o 6.º separador):
// o editor das FALAS do diálogo selecionado (quem fala + o texto + até 2
// OPÇÕES com rótulo/destino/CONDIÇÃO V.ONI/comandos — os RAMOS do dono) e
// dos WAYPOINTS do NPC selecionado (a lista de TICs-alvo + o LOOP + a
// velocidade + o DIÁLOGO LIGADO que abre quando o jogador entra na área
// de deteção). A pré-visualização é o PLAY (o painel desenha a engine —
// o mesmo espaço do jogo; nada de prévia desenhada a meio).
//
// A LEI DA CASA: tudo pela bridge (dlgSetFalas/npcSetWaypoints/
// setComponentProp — a engine é a fonte única e o snapshot publica o
// conteúdo de volta; o Kotlin nunca replica as fórmulas), alvos ≥40dp,
// runCatching em toda a ação, chaves únicas por linha (o handle + índice).

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp

// ---------------------------------------------------------------------------
// O CORPO da aba (o 6.º separador do dock, índice 5 — o conteúdo faz o
// SEU scroll)
// ---------------------------------------------------------------------------
@Composable
internal fun DialogsTabBody(snap: EditorSnapshot, modifier: Modifier = Modifier) {
    val dlg = snap.dialogs
    val sel = dlg?.selecionado
    val npc = dlg?.npc

    Column(
        modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 12.dp, vertical = 6.dp),
        verticalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        if (sel == null && npc == null) {
            // o vazio honesto (o padrão da aba Áudio): o que selecionar e
            // onde criar — a aba ENSINA em vez de fingir
            Text(
                "Diálogos e NPCs",
                style = MaterialTheme.typography.titleSmall,
                color = IllusionTokens.textPrimary,
            )
            Text(
                "Seleciona um TIC de diálogo ou um NPC (o menu «+» cria " +
                    "os dois — Diálogo e NPC).",
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textSecondary,
            )
            Text(
                "O diálogo abre em Play com dialog(\"nome\") num script — " +
                    "ou sozinho quando o NPC ligado DETETA o jogador (a " +
                    "esfera da área de deteção).",
                style = MaterialTheme.typography.labelSmall,
                color = IllusionTokens.textSecondary.copy(alpha = .7f),
            )
            return@Column
        }

        // ---- as FALAS do diálogo selecionado ------------------------------
        if (sel != null) {
            Text(
                "DIÁLOGO · ${sel.nome}",
                style = MaterialTheme.typography.titleSmall,
                color = IllusionTokens.textPrimary,
            )
            FalasEditor(handle = snap.selection, nome = sel.nome, falas = sel.falas)
        }

        // ---- o NPC selecionado (waypoints + loop + o link) ----------------
        if (npc != null) {
            Text(
                "NPC · ${npc.nome}",
                style = MaterialTheme.typography.titleSmall,
                color = IllusionTokens.textPrimary,
            )
            NpcEditor(
                handle = snap.selection,
                ticNames = dialogCandidateNames(snap),
                dialogTics = dlg?.dialogTics ?: emptyList(),
                npc = npc,
            )
        }
    }
}

/** os NOMES de TIC da hierarquia (os candidatos a waypoint — a lista que
 * a engine publica; o picker nunca inventa nomes). */
private fun dialogCandidateNames(snap: EditorSnapshot): List<String> =
    runCatching {
        fun walk(nodes: List<TicNode>, out: MutableList<String>) {
            for (n in nodes) {
                if (n.name.isNotEmpty()) out.add(n.name)
                walk(n.children, out)
            }
        }
        val out = mutableListOf<String>()
        walk(snap.hierarchy, out)
        out
    }.getOrDefault(emptyList())

// ---------------------------------------------------------------------------
// O EDITOR DE FALAS (o buffer local ± as falas publicadas; o COMMIT manda
// a lista COMPLETA pela bridge — o eco do snapshot é a fonte de verdade)
// ---------------------------------------------------------------------------
@Composable
private fun FalasEditor(handle: Long, nome: String, falas: List<DialogFala>) {
    // o buffer local: nasce das falas publicadas e re-nasce quando a
    // SELEÇÃO muda (o identificador da linha = handle+nome — chaves únicas)
    val buf = remember(handle, nome) {
        mutableStateListOf<DialogFala>().apply {
            addAll(falas.take(64))   // o teto da casa (a engine corta igual)
        }
    }
    var expanded by remember(handle, nome) { mutableIntStateOf(-1) }

    fun commit() {
        runCatching {
            val arr = org.json.JSONArray()
            buf.forEach { f ->
                val o = org.json.JSONObject()
                o.put("quem", f.quem)
                o.put("txt", f.texto)
                o.put("optA", f.optA)
                o.put("optB", f.optB)
                o.put("pA", f.pA)
                o.put("pB", f.pB)
                o.put("condA", f.condA)
                o.put("condB", f.condB)
                o.put("cmdA", f.cmdA)
                o.put("cmdB", f.cmdB)
                arr.put(o)
            }
            EditorClient.send("dlgSetFalas", "handle" to handle, "falas" to arr)
        }
    }

    buf.forEachIndexed { i, f ->
        val isOpen = expanded == i
        Column(
            Modifier
                .fillMaxWidth()
                .background(IllusionTokens.element,
                            RoundedCornerShape(IllusionDims.cornerSm))
                .padding(horizontal = 8.dp, vertical = 4.dp),
        ) {
            // a LINHA da fala (o alvo ≥40dp; tocar abre/fecha a edição)
            Row(
                Modifier
                    .fillMaxWidth()
                    .defaultMinSize(minHeight = 40.dp)
                    .clickable(role = Role.Button) {
                        expanded = if (isOpen) -1 else i
                    },
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    "${i + 1}.",
                    style = MaterialTheme.typography.labelMedium,
                    color = IllusionTokens.electricAccent,
                )
                Text(
                    if (f.quem.isNotEmpty()) "${f.quem}: ${f.texto}"
                    else f.texto.ifEmpty { "(fala vazia)" },
                    style = MaterialTheme.typography.bodySmall,
                    color = IllusionTokens.textPrimary,
                    modifier = Modifier
                        .weight(1f)
                        .padding(start = 8.dp),
                )
                if (f.optA.isNotEmpty() || f.optB.isNotEmpty()) {
                    Icon(
                        IllusionIcons.listView,
                        contentDescription = "fala com opções",
                        tint = IllusionTokens.textSecondary,
                        modifier = Modifier.size(16.dp),
                    )
                }
            }
            if (isOpen) {
                FalaFields(f) { novo ->
                    buf[i] = novo
                    commit()
                }
                Row(
                    Modifier.fillMaxWidth().padding(top = 2.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    // MOVER para cima/baixo + apagar — os MESMOS comandos de
                    // TIC da hierarquia, aqui na lista (tudo ≥40dp)
                    SmallAction("▲") {
                        if (i > 0) {
                            val tmp = buf[i - 1]
                            buf[i - 1] = buf[i]
                            buf[i] = tmp
                            expanded = i - 1
                            commit()
                        }
                    }
                    SmallAction("▼") {
                        if (i < buf.size - 1) {
                            val tmp = buf[i + 1]
                            buf[i + 1] = buf[i]
                            buf[i] = tmp
                            expanded = i + 1
                            commit()
                        }
                    }
                    SmallAction("apagar", danger = true) {
                        buf.removeAt(i)
                        expanded = -1
                        commit()
                    }
                }
            }
        }
    }
    SmallAction("+ acrescentar fala") {
        if (buf.size < 64) {
            buf.add(DialogFala(quem = "", texto = ""))
            expanded = buf.size - 1
            commit()
        }
    }
    Text(
        "condição: uma expressão V.ONI (p.ex. \"moedas > 5\") — a opção " +
            "esconde quando é falsa; comandos: playSound(\"audio/x.gi\")…",
        style = MaterialTheme.typography.labelSmall,
        color = IllusionTokens.textSecondary.copy(alpha = .7f),
    )
}

/** os CAMPOS de UMA fala (quem/texto + as 2 opções com destino/condição/
 * comandos — os ramos do dono). */
@Composable
private fun FalaFields(f: DialogFala, onDone: (DialogFala) -> Unit) {
    var quem by remember(f) { mutableStateOf(f.quem) }
    var texto by remember(f) { mutableStateOf(f.texto) }
    var optA by remember(f) { mutableStateOf(f.optA) }
    var pA by remember(f) { mutableStateOf(if (f.pA < 0) "" else f.pA.toString()) }
    var condA by remember(f) { mutableStateOf(f.condA) }
    var cmdA by remember(f) { mutableStateOf(f.cmdA) }
    var optB by remember(f) { mutableStateOf(f.optB) }
    var pB by remember(f) { mutableStateOf(if (f.pB < 0) "" else f.pB.toString()) }
    var condB by remember(f) { mutableStateOf(f.condB) }
    var cmdB by remember(f) { mutableStateOf(f.cmdB) }

    @Composable
    fun field(
        label: String,
        value: String,
        numeric: Boolean = false,
        onChange: (String) -> Unit,
    ) {
        // 1.2.14: o `numeric` ANTES do `onChange` — a LAMBDA FINAL liga ao
        // onChange (o kotlinc da CI apanhou: a 1.2.12 nunca compilou os
        // .kt — 30 erros «No value passed for parameter 'onChange'»)
        OutlinedTextField(
            value = value,
            onValueChange = onChange,
            label = { Text(label) },
            singleLine = true,
            textStyle = MaterialTheme.typography.bodySmall,
            modifier = Modifier
                .fillMaxWidth()
                .defaultMinSize(minHeight = 40.dp),
            keyboardOptions = if (numeric) {
                androidx.compose.foundation.text.KeyboardOptions(
                    keyboardType = KeyboardType.Number)
            } else {
                androidx.compose.foundation.text.KeyboardOptions.Default
            },
        )
    }

    fun done() {
        val pa = pA.trim().toIntOrNull() ?: -1
        val pb = pB.trim().toIntOrNull() ?: -1
        onDone(f.copy(
            quem = quem, texto = texto,
            optA = optA, pA = pa, condA = condA, cmdA = cmdA,
            optB = optB, pB = pb, condB = condB, cmdB = cmdB,
        ))
    }

    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        field("quem fala (o nome no painel)", quem) { quem = it; }
        field("a fala (o texto do painel)", texto) { texto = it; }
        Text(
            "opção A (o ramo de cima; vazio = a fala avança por toque)",
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
        )
        field("rótulo A (p.ex. [Aceitar])", optA) { optA = it }
        field("destino A (linha a partir de 0; vazio = fechar)", pA,
              numeric = true) { pA = it }
        field("condição A (V.ONI; vazio = sempre)", condA) { condA = it }
        field("comandos A (V.ONI; vazio = nada)", cmdA) { cmdA = it }
        Text(
            "opção B (o ramo de baixo)",
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary,
        )
        field("rótulo B", optB) { optB = it }
        field("destino B (linha a partir de 0; vazio = fechar)", pB,
              numeric = true) { pB = it }
        field("condição B (V.ONI; vazio = sempre)", condB) { condB = it }
        field("comandos B (V.ONI; vazio = nada)", cmdB) { cmdB = it }
        SmallAction("guardar fala") { done() }
    }
}

// ---------------------------------------------------------------------------
// O EDITOR DO NPC (waypoints + loop + o diálogo ligado)
// ---------------------------------------------------------------------------
@Composable
private fun NpcEditor(
    handle: Long,
    ticNames: List<String>,
    dialogTics: List<String>,
    npc: DialogNpcState,
) {
    val wps = remember(handle, npc.nome) {
        mutableStateListOf<String>().apply { addAll(npc.waypoints) }
    }
    var link by remember(handle, npc.nome) { mutableStateOf(npc.dialog) }
    var addIdx by remember(handle, npc.nome) { mutableIntStateOf(0) }

    fun commit() {
        runCatching {
            val arr = org.json.JSONArray()
            wps.forEach { arr.put(it) }
            EditorClient.send(
                "npcSetWaypoints",
                "handle" to handle,
                "wp" to arr,
                "dlg" to link,
            )
        }
    }

    Text(
        "WAYPOINTS (a ordem do percurso; o NPC para ao detetar o jogador)",
        style = MaterialTheme.typography.labelMedium,
        color = IllusionTokens.textSecondary,
    )
    if (wps.isEmpty()) {
        Text(
            "(sem percurso — o NPC fica à espera; acrescenta abaixo)",
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary.copy(alpha = .7f),
        )
    }
    wps.forEachIndexed { i, w ->
        Row(
            Modifier
                .fillMaxWidth()
                .defaultMinSize(minHeight = 40.dp)
                .background(IllusionTokens.element,
                            RoundedCornerShape(IllusionDims.cornerSm))
                .padding(horizontal = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                "${i + 1}. $w",
                style = MaterialTheme.typography.bodySmall,
                color = IllusionTokens.textPrimary,
                modifier = Modifier.weight(1f),
            )
            SmallAction("▲") {
                if (i > 0) {
                    val t = wps[i - 1]
                    wps[i - 1] = wps[i]
                    wps[i] = t
                    commit()
                }
            }
            SmallAction("✕") {
                wps.removeAt(i)
                commit()
            }
        }
    }
    // o picker de waypoint: a LISTA dos TICs da cena (a hierarquia — a
    // engine é a fonte; nunca escrever um nome à mão que não existe)
    if (ticNames.isNotEmpty()) {
        val cand = ticNames.filter { it !in wps }
        if (cand.isNotEmpty()) {
            val name = cand[addIdx % cand.size]
            Row(
                Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    name,
                    style = MaterialTheme.typography.bodySmall,
                    color = IllusionTokens.textPrimary,
                    modifier = Modifier
                        .weight(1f)
                        .clickable(role = Role.Button) {
                            addIdx = (addIdx + 1) % cand.size
                        },
                )
                SmallAction("+ waypoint") {
                    if (wps.size < 16) {   // o teto da casa
                        wps.add(name)
                        addIdx = (addIdx + 1) % cand.size
                        commit()
                    }
                }
            }
        }
    }

    // o LOOP (o percurso fechado) — o caminho do Inspector (R-078: grava)
    Row(
        Modifier.fillMaxWidth().defaultMinSize(minHeight = 40.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            "percurso fechado (dá a volta)",
            style = MaterialTheme.typography.bodySmall,
            color = IllusionTokens.textPrimary,
            modifier = Modifier.weight(1f),
        )
        Switch(
            checked = npc.loop,
            onCheckedChange = { on ->
                runCatching {
                    EditorClient.setComponentProp(
                        handle, "NpcComp", "loop", if (on) "true" else "false")
                }
            },
        )
    }

    // o DIÁLOGO LIGADO (o picker dos TICs de diálogo da cena)
    Text(
        "DIÁLOGO LIGADO (abre quando o jogador entra na área de deteção)",
        style = MaterialTheme.typography.labelMedium,
        color = IllusionTokens.textSecondary,
    )
    if (dialogTics.isEmpty()) {
        Text(
            "(a cena não tem TICs de diálogo — cria um pelo «+»)",
            style = MaterialTheme.typography.labelSmall,
            color = IllusionTokens.textSecondary.copy(alpha = .7f),
        )
    } else {
        Row(
            Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            dialogTics.forEach { d ->
                val active = d == link
                Box(
                    Modifier
                        .background(
                            if (active) IllusionTokens.selectedRow
                            else IllusionTokens.element,
                            RoundedCornerShape(IllusionDims.cornerSm))
                        .clickable(role = Role.Button) {
                            link = if (active) "" else d
                            commit()
                        }
                        .padding(horizontal = 10.dp, vertical = 8.dp),
                ) {
                    Text(
                        d,
                        style = MaterialTheme.typography.labelMedium,
                        color = if (active) IllusionTokens.electricAccent
                        else IllusionTokens.textPrimary,
                    )
                }
            }
        }
    }
    Text(
        "a área de deteção é o Collider TRIGGER do TIC do NPC (a esfera " +
            "r=3 do preset — edita-a no Inspector)",
        style = MaterialTheme.typography.labelSmall,
        color = IllusionTokens.textSecondary.copy(alpha = .7f),
    )
}

// ---------------------------------------------------------------------------
// UMA AÇÃO pequena (≥40dp de alvo; o texto decide a cor)
// ---------------------------------------------------------------------------
@Composable
private fun SmallAction(
    label: String,
    danger: Boolean = false,
    onClick: () -> Unit,
) {
    Box(
        Modifier
            .defaultMinSize(minHeight = 40.dp, minWidth = 40.dp)
            .background(IllusionTokens.element,
                        RoundedCornerShape(IllusionDims.cornerSm))
            .clickable(role = Role.Button) { runCatching { onClick() } }
            .padding(horizontal = 10.dp, vertical = 8.dp),
    ) {
        Text(
            label,
            style = MaterialTheme.typography.labelMedium,
            color = if (danger) IllusionTokens.textSecondary
            else IllusionTokens.electricAccent,
        )
    }
}
