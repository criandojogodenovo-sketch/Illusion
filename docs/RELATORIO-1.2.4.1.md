# RELATORIO-1.2.4.1.md — o modal «Criar TIC» mostra os 18 tipos no C33 paisagem

**Versão: 1.2.4.1 · versionCode 164** (app/build.gradle:39-40) · base:
`integracao-1.2.4` 9ae2f26 (a 1.2.4/163 fechada, os 4 jobs verdes em
todos os merges — docs/RELATORIO-1.2.4.md §1) · mesma keystore e os
mesmos 4 secrets `VV_*`.

## §1 O bug (o relato do dono)

Em paisagem 800x360dp (o Realme C33), o diálogo «Criar TIC» abria com
a barra de pesquisa «pesquisar (18 tipos)» e **nenhuma opção abaixo** —
mesmo ao digitar (a mensagem «nenhum tipo de TIC casa…» também nunca
aparecia) — com a área da lista vazia/colapsada entre o campo e o
botão «Cancelar».

## §2 A causa (ficheiro:linha, no código)

1. `app/src/main/java/vv/goni/editor/EditorAlertDialog.kt:40` — o
   modificador `editorFloatingHeight` mede o diálogo inteiro com
   `maxHeight = bounds.sheetMax`, e `app/src/main/java/vv/goni/editor/
   EditorHeightBudget.kt:28` define
   `sheetMax = min(janela − topBar(46dp), 80% × janela)` → no C33
   paisagem (360dp) o diálogo inteiro fica ~288dp.
2. O slot `text` do `AlertDialog` do M3 (BOM 2024.10.01) distribui os
   ~288dp: paddings + título + botões ≈ 150dp, e o corpo — o `Column`
   de `CreateTicDialog.kt` — fica com ~120–150dp.
3. `app/src/main/java/vv/goni/editor/CreateTicDialog.kt:111-114` — o
   `LazyColumn` era **wrap-content** (`heightIn(max = 420.dp)` SEM
   weight): numa corrente de medição com sobra pequena, o
   `OutlinedTextField` (~64dp) é medido primeiro e o wrap-content da
   lista chega a **0dp** — a lista não media NADA (nem as linhas, nem
   as categorias; o «nenhum tipo…» só existe quando `filtered`
   esvazia, e com 18 tipos nunca esvazia — daí a ausência de TUDO
   abaixo do campo).
4. A prova interna de que é o padrão e não o ecrã: o diálogo gémeo
   «Adicionar componente» NUNCA colapsou — a sua lista usa o padrão
   oposto (`AddComponentDialog.kt:115`,
   `LazyColumn(Modifier.fillMaxWidth().weight(1f))` dentro de uma
   Surface que enche o `sheetMax`).

## §3 A cura (mínima, nenhum estilo tocado)

`CreateTicDialog.kt` — o `LazyColumn` ganha
`weight(1f, fill = false)` ANTES do `heightIn(max = 420.dp)` (o teto
 fica): a lista passa a tomar o espaço INTEIRO que sobra depois do campo —
o padrão provado do gémeo — e nunca mais depende de uma corrente de
wrap-content espremida. Em ecrãs altos o comportamento é o de sempre
(a lista para nos 420dp; o diálogo continua compacto porque
`fill = false`). Nenhuma cor, nenhum padding, nenhuma estrutura nova.

## §4 Como testar no telemóvel (paisagem 800x360dp)

1. Instalar o APK 1.2.4.1 (vc 164) POR CIMA da 1.2.4/1.2.3 (a mesma
   assinatura aceita o update sem desinstalar).
2. Rodar para PAISAGEM, abrir o editor, tocar no «+» da hierarquia →
   **esperado**: o diálogo abre com a pesquisa «(18 tipos)» e A LISTA
   VISÍVEL abaixo (categorias em maiúsculas — física/render/
   iluminação/cena/ambiente/efeitos/clima/… — com os 17 presets + a
   Câmara «· especial»), rolável dentro do teto de 420dp.
3. Digitar «luz» → **esperado**: só as 3 luzes (direcional/pontual/
   spot) ficam na lista.
4. Digitar «zzz» → **esperado**: a mensagem «nenhum tipo de TIC casa
   com «zzz»».
5. Limpar a pesquisa → a lista completa volta.
6. Tocar num tipo (por exemplo «Terreno») → **esperado**: o diálogo
   fecha e o TIC nasce na cena.
7. Rodar para RETRATO e repetir o 2 → **esperado**: a lista também
   aparece (o teto de 420dp manda em ecrãs altos).
8. Abrir também o «Adicionar componente» num TIC selecionado →
   **esperado**: comportamento inalterado (o gémeo nunca partiu).
