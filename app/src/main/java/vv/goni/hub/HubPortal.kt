package vv.goni.hub

// ILLUSION 1.2.10 (FASE 3.2) — O HUB DO MOCKUP DO DONO.
//
// O hub deixa de ser o olho full-bleed com pílulas flutuantes e passa a
// ser o LAYOUT CLÁSSICO DE FERRAMENTA pedido no mockup: BARRA LATERAL fixa
// à esquerda (Projetos/Instalar/Definições/Ajuda — o olho pequeno +
// «ILLUSION» espaçado no cabeçalho da barra; só ícones quando a largura
// disponível é < 640dp) e a COLUNA DA DIREITA com o cabeçalho fino da
// página (o título + «Add» e «Novo projeto»), a pesquisa da lista, o
// corpo da página e o rodapé com a versão da app.
//
// SEM FUNDO ANIMADO: o EyeBackground SAI do layout do hub (o ficheiro
// fica no repo — os assets/gates ainda o referenciam — mas deixa de ser
// invocado); o chão é o token bg sólido e os painéis são panel + hairline
// (o contraste vem da escada azul-escura, não do vídeo).
//
// Os limites da casa mantêm-se: cada handler corre dentro de
// hubAttempt/runCatching (o capturador da aplicação apanha o resto), as
// chaves da LazyColumn continuam a ser o URI do projeto (VvProjects) e o
// texto de UI é português (TIC, V.ONI, SAF).

import android.content.Context
import android.util.Log
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.toggleableState
import androidx.compose.ui.state.ToggleableState
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.CancellationException
import vv.goni.BuildConfig
import vv.goni.R
import vv.goni.editor.IllusionDims
import vv.goni.editor.IllusionIcons
import vv.goni.editor.IllusionTokens as Tokens

/**
 * As páginas do hub: as 4 da BARRA LATERAL (inRail — Projetos/Instalar/
 * Definições/Ajuda) + Criar/Importar (os fluxos que os botões «Add» e
 * «Novo projeto» do cabeçalho abrem; não têm casa na barra).
 */
internal enum class HubPage(val title: String, val icon: ImageVector, val inRail: Boolean) {
    CREATE("Criar", IllusionIcons.plus, false),
    IMPORT("Importar", IllusionIcons.importIcon, false),
    PROJECTS("Projetos", IllusionIcons.folder, true),
    INSTALL("Instalar", IllusionIcons.importIcon, true),
    SETTINGS("Definições", IllusionIcons.settings, true),
    HELP("Ajuda", HubIcons.help, true),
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

/**
 * O hub 1.2.10: barra lateral + coluna de conteúdo (o mockup do dono).
 * O [panel] recebe a página ativa E o texto da pesquisa — a lista de
 * projetos filtra-se por ele; [settingsPage] recebe o «voltar aos
 * projetos» do fechar.
 */
@Composable
internal fun HubPortal(
    selected: HubPage,
    onSelect: (HubPage) -> Unit,
    settingsPage: @Composable (() -> Unit) -> Unit,
    panel: @Composable ColumnScope.(HubPage, String) -> Unit,
) {
    val context = LocalContext.current
    fun choose(page: HubPage) {
        hubAttempt("painel ${page.name}") { onSelect(page) }
            .onFailure { hubFailure(context) }
    }
    BackHandler(selected != HubPage.PROJECTS) { choose(HubPage.PROJECTS) }
    var query by rememberSaveable { mutableStateOf("") }

    // SEM fundo animado (o mockup): o chão é o token bg; a barra e a
    // coluna de conteúdo são painéis panel separados por um hairline. A
    // barra lateral recolhe para só ícones quando a largura disponível
    // é pequena (a regra 640dp do contrato 1.2.10).
    BoxWithConstraints(
        Modifier.fillMaxSize().background(Tokens.bg)
            .windowInsetsPadding(WindowInsets.safeDrawing),
    ) {
        val compact = maxWidth < 640.dp
        val railW = if (compact) IllusionDims.sideRailWCompact else IllusionDims.sideRailW
        Row(Modifier.fillMaxSize()) {
            SidebarRail(selected, ::choose, compact, Modifier.width(railW))
            Box(Modifier.fillMaxHeight().width(IllusionDims.hairline).background(Tokens.hairline))
            Column(Modifier.weight(1f).fillMaxHeight().background(Tokens.panel)) {
                // (a) o CABEÇALHO fino da página: o título + as ações do mockup
                Row(
                    Modifier.fillMaxWidth().height(48.dp).padding(horizontal = 12.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    Text(
                        selected.title,
                        Modifier.weight(1f),
                        style = MaterialTheme.typography.titleMedium,
                        color = Tokens.textPrimary,
                        maxLines = 1,
                        softWrap = false,
                        overflow = TextOverflow.Ellipsis,
                    )
                    // «Add» = importar (abre o fluxo de importar existente);
                    // «Novo projeto» = criar. Cada botão esconde-se na própria
                    // página (nenhum botão morto — a regra da casa).
                    if (selected != HubPage.IMPORT) {
                        HubHeaderButton("Add", IllusionIcons.importIcon) { choose(HubPage.IMPORT) }
                    }
                    if (selected != HubPage.CREATE) {
                        HubHeaderButton("Novo projeto", IllusionIcons.plus, primary = true) { choose(HubPage.CREATE) }
                    }
                }
                Box(Modifier.fillMaxWidth().height(IllusionDims.hairline).background(Tokens.hairline))
                // (b) a PESQUISA (a página de projetos — filtra a lista pelo nome)
                if (selected == HubPage.PROJECTS) {
                    HubSearchField(
                        query,
                        { query = it },
                        Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 4.dp),
                    )
                }
                // (c) o CORPO da página
                Column(
                    Modifier.weight(1f).fillMaxWidth()
                        .padding(start = 12.dp, end = 12.dp, top = 6.dp, bottom = 8.dp),
                ) {
                    if (selected == HubPage.SETTINGS) {
                        settingsPage { choose(HubPage.PROJECTS) }
                    } else {
                        key(selected) { panel(selected, query) }
                    }
                }
                // o RODAPÉ da coluna direita (o «versão no rodapé» do mockup)
                Box(Modifier.fillMaxWidth().height(IllusionDims.hairline).background(Tokens.hairline))
                Text(
                    "ILLUSION v" + BuildConfig.VERSION_NAME + " (vc " + BuildConfig.VERSION_CODE + ")",
                    Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 6.dp),
                    style = MaterialTheme.typography.labelSmall,
                    color = Tokens.textSecondary,
                    maxLines = 1,
                    softWrap = false,
                )
            }
        }
    }
}

/**
 * A BARRA LATERAL do mockup: o cabeçalho com o OLHO pequeno (o composto
 * estático — bg+íris+pupila+correntes+reflexos — descodificado com
 * inSampleSize: 1024px para 40dp seria 4 MB de RAM no C33) e «ILLUSION»
 * em titleMedium com 6sp de espaçamento; por baixo, os 4 itens.
 */
@Composable
private fun SidebarRail(
    selected: HubPage,
    onSelect: (HubPage) -> Unit,
    compact: Boolean,
    modifier: Modifier = Modifier,
) {
    val context = LocalContext.current
    val eye = remember {
        hubAttempt("descodificar o olho do hub") {
            val bounds = android.graphics.BitmapFactory.Options().apply { inJustDecodeBounds = true }
            context.resources.openRawResource(R.drawable.hub_eye_static).use {
                android.graphics.BitmapFactory.decodeStream(it, null, bounds)
            }
            var sample = 1
            while (bounds.outWidth / (sample * 2) >= 128 && bounds.outHeight / (sample * 2) >= 128) {
                sample *= 2
            }
            val opts = android.graphics.BitmapFactory.Options().apply { inSampleSize = sample }
            context.resources.openRawResource(R.drawable.hub_eye_static).use {
                android.graphics.BitmapFactory.decodeStream(it, null, opts)
            }
        }.getOrNull()
    }
    Column(
        modifier.fillMaxHeight().background(Tokens.panel).padding(top = 10.dp, bottom = 6.dp),
        horizontalAlignment = if (compact) Alignment.CenterHorizontally else Alignment.Start,
    ) {
        eye?.let {
            Image(
                it.asImageBitmap(),
                contentDescription = null,
                modifier = Modifier
                    .padding(horizontal = if (compact) 8.dp else 14.dp)
                    .size(40.dp)
                    .clip(RoundedCornerShape(IllusionDims.cornerSm)),
            )
        }
        if (!compact) {
            Text(
                "ILLUSION",
                Modifier.padding(start = 14.dp, top = 6.dp, bottom = 10.dp),
                style = MaterialTheme.typography.titleMedium.copy(
                    letterSpacing = 6.sp, fontWeight = FontWeight.SemiBold,
                ),
                color = Tokens.textPrimary,
                maxLines = 1,
                softWrap = false,
            )
        } else {
            Spacer(Modifier.height(10.dp))
        }
        Column(Modifier.weight(1f).fillMaxWidth().verticalScroll(rememberScrollState())) {
            HubPage.entries.filter { it.inRail }.forEach { page ->
                HubNavButton(page.title, page.icon, selected == page, compact) { onSelect(page) }
            }
        }
    }
}

/** Um item da barra lateral: alvo de toque ≥40dp; o ATIVO com fundo
 *  selectedRow e o traço 2dp azul-elétrico encostado à esquerda. */
@Composable
private fun HubNavButton(
    label: String,
    icon: ImageVector,
    active: Boolean,
    compact: Boolean,
    onClick: () -> Unit,
) {
    val context = LocalContext.current
    Row(
        Modifier.fillMaxWidth().heightIn(min = 40.dp)
            .then(
                if (active) {
                    Modifier.background(Tokens.selectedRow).drawBehind {
                        drawRect(
                            color = Tokens.electricAccent,
                            topLeft = Offset.Zero,
                            size = Size(2.dp.toPx(), size.height),
                        )
                    }
                } else {
                    Modifier
                },
            )
            .semantics { if (active) selected = true }
            .clickable(interactionSource = null, indication = null, role = Role.Button, onClickLabel = label) {
                hubAttempt(label, onClick).onFailure { hubFailure(context) }
            }
            .padding(horizontal = if (compact) 8.dp else 10.dp, vertical = 10.dp),
        horizontalArrangement = if (compact) Arrangement.Center else Arrangement.spacedBy(10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            icon, label, Modifier.size(18.dp),
            tint = if (active) Tokens.electricAccent else Tokens.textSecondary,
        )
        if (!compact) HubLabel(label, color = if (active) Tokens.textPrimary else Tokens.textSecondary)
    }
}

/** A PESQUISA da lista (o campo compacto de 40dp com «Pesquisar projetos…»
 * — 1.2.21 (Bloco B · o print do C33 1.2.19: «o texto da pesquisa fica
 * cortado»): o OutlinedTextField MATERIAL em 40dp RECADAVA o texto (o
 * mínimo interno do componente é ~56dp — o placeholder saía CORTADO ao
 * meio); o campo COMPACTO da casa: o BasicTextField com a decoração
 * PRÓPRIA (a lupa + o placeholder + o vidro) — 40dp SEM corte). */
@Composable
internal fun HubSearchField(query: String, onQuery: (String) -> Unit, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val focus = LocalFocusManager.current
    Row(
        modifier
            .height(40.dp)
            .clip(RoundedCornerShape(IllusionDims.cornerSm))
            .background(Tokens.glass)
            .border(1.dp, Tokens.glassBorder, RoundedCornerShape(IllusionDims.cornerSm))
            .padding(horizontal = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        Icon(IllusionIcons.search, "pesquisar", tint = Tokens.textSecondary)
        Box(Modifier.weight(1f).fillMaxHeight(), contentAlignment = Alignment.CenterStart) {
            if (query.isEmpty()) {
                Text(
                    "Pesquisar projetos…",
                    style = MaterialTheme.typography.labelLarge,
                    color = Tokens.textSecondary,
                    maxLines = 1,
                    softWrap = false,
                )
            }
            BasicTextField(
                value = query,
                onValueChange = {
                    hubAttempt("pesquisar projetos") { onQuery(it) }.onFailure { hubFailure(context) }
                },
                textStyle = MaterialTheme.typography.labelLarge.copy(color = Tokens.textPrimary),
                singleLine = true,
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search),
                keyboardActions = KeyboardActions(onSearch = { focus.clearFocus() }),
                modifier = Modifier.fillMaxWidth(),
            )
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
