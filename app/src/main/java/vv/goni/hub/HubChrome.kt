package vv.goni.hub

// ILLUSION 1.2.10 (FASE 3.2) — AS PÁGINAS NOVAS DO HUB + O BOTÃO DO CABEÇALHO.
//
// O hub do mockup do dono troca o olho animado por uma BARRA LATERAL com
// páginas; duas são NOVAS e vivem AQUI com conteúdo REAL e honesto:
//
//   · INSTALAR (o «Install» do mockup): a identidade da build
//     (BuildConfig.VERSION_NAME/VERSION_CODE), o dispositivo e o Android
//     por campos Java-seguros (Build.* dentro de hubAttempt — a lib
//     nativa NÃO é carregada aqui), e um bloco «O que testar no C33» com
//     os fluxos reais de teste. Nada de botões mortos: a página informa.
//
//   · AJUDA (o «Help» do mockup): secções recolhíveis que falam SÓ do que
//     existe — criar projeto, importar assets, o editor e a V.ONI (a
//     linguagem de scripting da casa; a unidade da engine é o TIC).
//
// O HubHeaderButton é o botão do cabeçalho da coluna direita («Add» e
// «Novo projeto» do mockup: ≥40dp, borda hairline, canto pequeno; o
// primário com fundo safira e texto branco).

import android.app.ActivityManager
import android.os.Build
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable   // 1.2.10: o saveable NÃO vive no runtime.* (o CI apanhou)
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.path
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import vv.goni.BuildConfig
import vv.goni.editor.IllusionDims
import vv.goni.editor.IllusionIcons
import vv.goni.editor.IllusionTokens as Tokens

/** Os glifos EXCLUSIVOS do hub (desenhados à mão no MESMO molde dos
 *  IllusionIcons; vivem aqui porque a tabela de ícones do editor não muda
 *  nesta fase). */
internal object HubIcons {
    val help: ImageVector by lazy {
        ImageVector.Builder(
            name = "hub_help",
            defaultWidth = 24.dp,
            defaultHeight = 24.dp,
            viewportWidth = 24f,
            viewportHeight = 24f,
        ).apply {
            path(
                stroke = SolidColor(Tokens.textPrimary),
                strokeLineWidth = 2f,
                strokeLineCap = StrokeCap.Round,
                strokeLineJoin = StrokeJoin.Round,
            ) {
                moveTo(8.4f, 8.8f)
                curveTo(8.4f, 6.4f, 10.2f, 4.8f, 12.2f, 4.8f)
                curveTo(14.5f, 4.8f, 16f, 6.3f, 16f, 8.2f)
                curveTo(16f, 11.1f, 12f, 11.4f, 12f, 14.4f)
                moveTo(12f, 17.6f)
                lineTo(12.01f, 17.6f)
            }
        }.build()
    }

    /** o menu ⋮ da linha de projeto do mockup (o `more` dos IllusionIcons
     *  é horizontal — este é o vertical, com descrição de acesso) */
    val moreVertical: ImageVector by lazy {
        ImageVector.Builder(
            name = "hub_more_vertical",
            defaultWidth = 24.dp,
            defaultHeight = 24.dp,
            viewportWidth = 24f,
            viewportHeight = 24f,
        ).apply {
            path(
                fill = SolidColor(Tokens.textPrimary),
                stroke = null,
            ) {
                moveTo(12f, 5f)
                lineTo(13.6f, 5f)
                lineTo(13.6f, 6.6f)
                lineTo(12f, 6.6f)
                close()
                moveTo(12f, 10.7f)
                lineTo(13.6f, 10.7f)
                lineTo(13.6f, 12.3f)
                lineTo(12f, 12.3f)
                close()
                moveTo(12f, 16.4f)
                lineTo(13.6f, 16.4f)
                lineTo(13.6f, 18f)
                lineTo(12f, 18f)
                close()
            }
        }.build()
    }
}

/** O botão do cabeçalho da coluna direita (o «Add»/«Novo projeto» do
 *  mockup: alvo de toque ≥40dp, borda hairline, canto cornerSm; o
 *  primário leva o fundo safira e o texto branco do esquema). */
@Composable
internal fun HubHeaderButton(
    label: String,
    icon: ImageVector? = null,
    primary: Boolean = false,
    onClick: () -> Unit,
) {
    val context = LocalContext.current
    val shape = RoundedCornerShape(IllusionDims.cornerSm)
    val fg = if (primary) MaterialTheme.colorScheme.onPrimary else Tokens.textPrimary
    Row(
        Modifier.heightIn(min = 40.dp).clip(shape)
            .then(if (primary) Modifier.background(Tokens.sapphire, shape) else Modifier)
            .border(IllusionDims.hairline, if (primary) Tokens.sapphireDeep else Tokens.hairline, shape)
            .clickable(interactionSource = null, indication = null, role = Role.Button, onClickLabel = label) {
                hubAttempt(label, onClick).onFailure { hubFailure(context) }
            }
            .padding(horizontal = 12.dp, vertical = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (icon != null) Icon(icon, null, Modifier.size(15.dp), tint = fg)
        HubLabel(label, color = fg)
    }
}

// ---- a página INSTALAR (informação, não ação — zero botões mortos) --------

@Composable
private fun InstallSection(label: String) {
    Text(
        label,
        Modifier.padding(top = 8.dp, bottom = 2.dp),
        style = MaterialTheme.typography.titleMedium,
        color = Tokens.sapphireSoft,
    )
}

@Composable
private fun InstallRow(label: String, value: String) {
    Row(Modifier.fillMaxWidth().padding(vertical = 2.dp), verticalAlignment = Alignment.Top) {
        Text(
            label,
            Modifier.width(108.dp),
            style = MaterialTheme.typography.labelMedium,
            color = Tokens.textSecondary,
        )
        Text(
            value,
            Modifier.weight(1f),
            style = MaterialTheme.typography.labelMedium,
            color = Tokens.textPrimary,
        )
    }
}

@Composable
private fun InstallBullet(text: String) {
    Row(Modifier.fillMaxWidth().padding(vertical = 2.dp), verticalAlignment = Alignment.Top) {
        Text(
            "•",
            Modifier.padding(end = 8.dp),
            style = MaterialTheme.typography.labelMedium,
            color = Tokens.electricAccent,
        )
        Text(
            text,
            Modifier.weight(1f),
            style = MaterialTheme.typography.bodySmall,
            color = Tokens.textSecondary,
        )
    }
}

/** A página Instalar: a build REAL (BuildConfig), o dispositivo e o Android
 *  (Build.* Java-safe dentro de hubAttempt — o motor nativo NÃO arranca
 *  aqui), e o checklist do C33 com os fluxos reais de teste. */
@Composable
internal fun InstallPanel(modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val appVersion = remember {
        hubAttempt("ler versão da app") {
            "v" + BuildConfig.VERSION_NAME + " (vc " + BuildConfig.VERSION_CODE + ")"
        }.getOrDefault("indisponível")
    }
    val device = remember {
        hubAttempt("ler dispositivo") {
            listOf(Build.MANUFACTURER, Build.MODEL).filter { it.isNotBlank() }.joinToString(" ")
        }.getOrDefault("indisponível")
    }
    val hardware = remember {
        hubAttempt("ler hardware") { Build.HARDWARE }.getOrDefault("")
    }
    val android = remember {
        hubAttempt("ler versão do Android") {
            "Android " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + ")"
        }.getOrDefault("indisponível")
    }
    val memory = remember {
        hubAttempt("ler memória do dispositivo") {
            val am = context.getSystemService(ActivityManager::class.java) ?: return@hubAttempt null
            val info = ActivityManager.MemoryInfo()
            am.getMemoryInfo(info)
            if (info.totalMem > 0) "${info.totalMem / (1024L * 1024L)} MB de RAM" else null
        }.getOrNull()
    }
    Column(
        modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(vertical = 4.dp),
        verticalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        InstallSection("Aplicação")
        InstallRow("Versão", appVersion)
        InstallRow("Pacote", context.packageName)
        InstallSection("Dispositivo")
        InstallRow("Nome", device)
        if (hardware.isNotBlank()) InstallRow("Hardware", hardware)
        memory?.let { InstallRow("Memória", it) }
        InstallSection("Sistema")
        InstallRow("Plataforma", android)
        InstallSection("Motor")
        InstallRow(
            "Estado",
            "Parado no hub — o motor C++ nativo arranca ao abrir um projeto (o hub não carrega a biblioteca).",
        )
        InstallSection("O que testar no C33")
        InstallBullet("Criar um projeto («Novo projeto», «Básico» ou «Plataforma») e confirmar as pastas scenes/, meshes/ e textures/ na pasta escolhida.")
        InstallBullet("Importar um ativo no editor (painel de assets → importar) e verificar a conversão para os formatos da casa (.gmesh, .gtex).")
        InstallBullet("Abrir o editor, criar um TIC e conferir que a hierarquia e o inspector respondem ao toque.")
        InstallBullet("Guardar o projeto no editor — a linha do hub mostra o tempo relativo e a miniatura atualiza sozinha.")
    }
}

// ---- a página AJUDA (o «Help» do mockup — secções recolhíveis) ------------

/** Uma secção recolhível da ajuda: o cabeçalho (≥40dp) abre/fecha o corpo.
 *  O texto fala SÓ de funcionalidades que existem (README/ADR da casa). */
@Composable
private fun HelpSection(title: String, body: String) {
    val context = LocalContext.current
    var open by rememberSaveable(title) { mutableStateOf(true) }
    val shape = RoundedCornerShape(IllusionDims.cornerSm)
    Column(Modifier.fillMaxWidth().clip(shape).border(IllusionDims.hairline, Tokens.hairline, shape)) {
        Row(
            Modifier.fillMaxWidth().heightIn(min = 40.dp)
                .clickable(interactionSource = null, indication = null, role = Role.Button, onClickLabel = title) {
                    hubAttempt("secção $title") { open = !open }.onFailure { hubFailure(context) }
                }
                .padding(horizontal = 12.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                title,
                Modifier.weight(1f),
                style = MaterialTheme.typography.labelLarge,
                color = Tokens.textPrimary,
                maxLines = 1,
                softWrap = false,
                overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis,
            )
            Icon(
                if (open) IllusionIcons.chevronDown else IllusionIcons.chevronRight,
                null,
                Modifier.size(16.dp),
                tint = Tokens.textSecondary,
            )
        }
        if (open) {
            Text(
                body,
                Modifier.fillMaxWidth()
                    .padding(start = 12.dp, end = 12.dp, top = 4.dp, bottom = 10.dp),
                style = MaterialTheme.typography.bodySmall,
                color = Tokens.textSecondary,
            )
        }
    }
}

/** A página Ajuda: quatro secções com o vocabulário da casa (TIC, V.ONI,
 *  SAF) — nada inventado, tudo verificado no fonte do projeto. */
@Composable
internal fun HelpPanel(modifier: Modifier = Modifier) {
    Column(
        modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(vertical = 4.dp),
        verticalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        HelpSection(
            "Criar um projeto",
            "Na página Projetos, toque em «Novo projeto» para começar do zero ou «A partir de modelo» " +
                "para escolher Básico ou Plataforma. Escreva o nome e escolha a pasta no seletor do " +
                "Android (SAF) — a estrutura scenes/, meshes/ e textures/ é criada na pasta e o editor " +
                "abre com o projeto. A lista do hub guarda nome, pasta e data da última edição.",
        )
        HelpSection(
            "Importar assets",
            "No editor, abra o painel de assets e toque no ícone de importar para escolher um ficheiro " +
                "(FBX, glTF, OBJ…); o importador converte-o para os formatos da casa (.gmesh, .gtex) " +
                "dentro da pasta do projeto. O ícone Elegen Script cria um script V.ONI novo, e o menu " +
                "⋮ de cada ativo tem Renomear, Mover, Copiar e Apagar.",
        )
        HelpSection(
            "O editor",
            "O editor abre em paisagem: a viewport 3D, a hierarquia e o inspector de cada TIC, os " +
                "assets e a consola. No hub, tocar numa linha abre o projeto e o menu ⋮ tem Renomear, " +
                "Duplicar e Apagar. Se a pasta de um projeto desaparecer, a linha mostra «Pasta em " +
                "falta» — reabra a pasta por «Importar» para a recuperar.",
        )
        HelpSection(
            "V.ONI",
            "V.ONI (identidade pública: Elegen Script) é a linguagem de scripting da engine: corre em " +
                "sandbox, sem ficheiros nem rede, e os erros vêm sempre com a linha. O arranque é " +
                "central main { on moment { } allmoments { } } — on moment corre uma vez e allmoments " +
                "corre a cada frame. No editor de script, a lupa abre a documentação V.ONI com pesquisa.",
        )
    }
}
