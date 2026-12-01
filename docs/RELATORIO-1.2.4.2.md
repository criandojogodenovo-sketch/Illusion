# RELATORIO-1.2.4.2.md — o «Criar TIC» no host do gémeo + o gate R-077 + a vigia no logcat

**Versão: 1.2.4.2 · versionCode 165** (app/build.gradle:39-40) · base:
`integracao-1.2.4` d048f5a (a 1.2.4.1/164) · mesma keystore e os mesmos
4 secrets `VV_*`.

## §1 O relato do dono e a origem da 1.2.4.1 instalada

O C33 (800x360dp, paisagem) com a 1.2.4.1 instalada ainda abria o
«Criar TIC» com «pesquisar (18 tipos)» e ZERO opções — com o campo
vazio e com «pl» — e o mesmo acontecia na 1.2.3. A 1.2.4.1 instalada
foi construída à mão pelo dono, fora do fluxo dos agentes. A origem no
repositório, verificada em TODAS as refs (fetch completo + um grep por
ramo): **a única fonte 1.2.4.1 do repo é `integracao-1.2.4` @ d048f5a
(versionCode 164)** — o commit do fix da 1.2.4.1, publicado como
pré-lançamento `v1.2.4.1-C33`. Logo: ou a build à mão partiu da fonte
de d048f5a (é o que os «18 tipos» indicam — o catálogo de 18 nasceu
com a integração da rendering), ou tem outro versionCode e NÃO vem
deste repositório. O dono confirma num ecrã: Definições da app →
versão (1.2.4.2/165 depois do update).

## §2 O que está PROVADO (em código — verificável por leitura)

1. **O fix da 1.2.4.1 era ESTRUTURALMENTE INERTE.** O
   `weight(1f, fill = false)` foi aplicado ao LazyColumn quando ele é
   o ÚLTIMO filho de uma Column: um último filho com
   weight(fill=false) é medido com a MESMA restrição (a sobra depois
   dos irmãos não pesados) que teria sem weight nenhum — mede
   exatamente o mesmo. A «correção» não media nada; foi declarada
   sem prova em ecrã real (a lição entrou no R-077 como padrão
   proibido).
2. **A cadeia que estrangula (a causa, esta sim certa).** O slot
   `text` do AlertDialog do material3 (BOM 2024.10.01) pesa
   `weight(1f, fill = false)` — o conteúdo do diálogo era wrap-content
   dentro dele e a LazyColumn media 0dp no C33 paisagem quando a sobra
   depois do chrome era ≤ 0. O `heightIn(max=420)` da 1.2.3 era
   igualmente inerte para este caso — daí o bug existir JÁ na 1.2.3,
   como o dono relatou.
3. **O gémeo nunca colapsou.** O «Adicionar componente» nunca viveu
   nesse host: `AddComponentDialog.kt` usa o `Dialog` próprio +
   `Surface(fillMaxHeight)` + `LazyColumn(weight(1f))` — altura
   DEFINIDA do Surface, fatia garantida da lista.
4. **O gate R-077 aferido.** `scripts/check_dialog_lists.py` dá
   VERMELHO na 1.2.4.1 (M-77A: host M3; sem weight(fill=true); sem o
   chão 140dp; sem imePadding), VERMELHO na 1.2.3 (M-77B: os mesmos
   quatro) e VERDE na árvore corrente; o AddComponentDialog passa em
   todas as mutações (o controlo negativo).

## §3 A cura (a estrutura que o dono prescreveu — a do gémeo)

O `CreateTicDialog` sai do AlertDialog do M3 e passa ao host do gémeo:
`Dialog(DialogProperties(usePlatformDefaultWidth = false,
decorFitsSystemWindows = false))` + `Surface(editorFloatingHeight()
.imePadding().widthIn(max = 620.dp).fillMaxWidth(.95f).fillMaxHeight())`
— altura DEFINIDA dentro do sheetMax da casa — + Column com o título,
a pesquisa, a lista `LazyColumn(weight(1f, fill = true) +
heightIn(min = 140.dp))` e os botões FIXOS no fundo. A fatia garantida
nunca mais depende de uma corrente de wrap-content; o chão de 140dp
faz a lista EXIGIR espaço com N itens; o imePadding põe o teclado no
orçamento. O estilo é o do gémeo (glassStrong + vidro 16dp) e o
conteúdo (pesquisa, categorias, linhas, Cancelar) é o de sempre.

## §4 A vigia (o logcat — o dono pediu e está lá)

Os DOIS diálogos (CreateTic + AddComponent) logam em `runCatching`
(tag `GoniDialog`) — logar nunca pode partir o diálogo:
- `criarTIC contagem presets=… filtrados=… grupos=… itens=…` (antes e
  depois do filtro, a cada tecla);
- `criarTIC lista …px/…dp itens=… filtrados=… presets=… ime=…px`
  (a altura medida da LazyColumn, com e sem teclado);
- `criarTIC dialogo …x…px ime=…px` (o tamanho do diálogo);
- o gémeo com as mesmas linhas (`adicionarComp …`) para comparação;
- se uma lista com N > 0 itens medir 0px: `Log.e` com o marcador
  `ILLUSION-GATE-LISTA-0PX`.

Para ver no C33: `adb logcat -s GoniDialog` (ou uma app terminal com
`logcat | grep GoniDialog`). Se a lista ainda não aparecer, o par de
linhas `dialogo` + `lista` + `contagem` diz ao certo onde morrem os
itens (a sobra do diálogo, a altura da lista, ou o filtro).

## §5 O gate R-077 (a falha que o dono pediu)

`scripts/check_dialog_lists.py`, corrido no workflow a seguir ao
docs-lint: (1) um `*Dialog.kt` com LazyColumn NÃO pode viver no host
M3 (material3.AlertDialog/EditorAlertDialog); (2) cada LazyColumn desses
diálogos leva `weight(1f[, fill = true])`; (3) no CreateTicDialog o
chão `heightIn(min ≥ 140.dp)` + `imePadding()`. Em runtime, o
marcador `ILLUSION-GATE-LISTA-0PX` grita no logcat se uma lista com N
itens medir 0px. Provas de mutação: M-77A (1.2.4.1) e M-77B (1.2.3)
VERMELHO; árvore corrente VERDE (colado no §2.4). Regra completa na
entrada R-077 do docs/REGRESSOES.md.

## §6 O que fica por provar (HIPÓTESE — o ecrã real decide)

A estrutura nova é a do gémeo (que nunca colapsou no C33 do dono) e o
gate garante-a por construção — mas NENHUM agente viu o «Criar TIC»
aberto num ecrã real. A cura está, por isso, marcada como **AGUARDA
SCREENSHOT DO C33**: só conta como corrigida com a fotografia do
diálogo em paisagem 800x360dp com a lista visível (e, idealmente, o
par de linhas `GoniDialog` com a altura medida). Se a lista ainda não
aparecer, o §4 diz-nos ao certo onde ela morre — e a hipótese seguinte
(a perda no filtro/estado) é a que o §4 `contagem` afasta ou confirma.

## §7 Como testar no C33 (paisagem 800x360dp)

1. Instalar o APK 1.2.4.2 (vc 165) por cima da 1.2.4.1 — a mesma
   assinatura aceita o update sem desinstalar.
2. Paisagem → editor → «+» da hierarquia → **esperado**: título, a
   pesquisa «(18 tipos)» e A LISTA em baixo (categorias + os 17
   presets + a Câmara), com o «Cancelar» fixo no fundo.
3. Digitar «pl» → os tipos com «pl» (o Player entre eles); «zzz» →
   «nenhum tipo de TIC casa com «zzz»»; limpar → a lista completa.
4. Tocar num tipo (por exemplo «Terreno») → o diálogo fecha e o TIC
   nasce na cena.
5. Com o teclado aberto (tocar na pesquisa): o diálogo sobe acima do
   teclado; título e pesquisa continuam visíveis.
6. Retrato: a lista também aparece (o chão de 140dp garante).
7. Comparar com o «Adicionar componente» (o gémeo): comportamento
   igual — e as linhas `adicionarComp` no logcat servem de referência.
8. Enviar de volta: o SCREENSHOT do passo 2 (e, se der, o do passo 5)
   + o `adb logcat -s GoniDialog` do passo 2. Sem o screenshot, o
   bug fica EM ABERTO no STATE (não declarado corrigido).
