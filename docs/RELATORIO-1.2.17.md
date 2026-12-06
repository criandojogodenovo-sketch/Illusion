# RELATORIO-1.2.17.md — O DOCK CONSOLA/ASSETS (o Bloco E da fase de paridade)

> Campanha 1.2.17 · 2026-12-06 · branch `wip/paridade-1.2.13` (a FASE DE
> PARIDADE E REPARAÇÃO do dono — Bloco E de 8)
> **Identidade da build: versionCode 180 · versionName '1.2.17'**
> (app/build.gradle — o gate R-015 afere o par).
> O pedido do dono (a auditoria dos prints do C33 1.2.9): «Consola/Assets:
> painel inferior recolhível com separadores, máx ~35% da altura, nunca
> tapa a viewport.»

## §0 Sumário em uma frase

O Assets entra NO DOCK inferior como o 7.º separador (a MESMA fila
recolhível da Consola — o clamp ~35% da 1.2.16 é dele por herança) e as
janelas flutuantes de Assets/Consola MORREM: os botões da barra de topo
(abrir assets · consola · animação) passam a LIGAR/DESLIGAR separadores do
dock — nunca mais um painel modal com scrim por cima do jogo.

## §1 O que foi feito

- **O 7.º SEPARADOR (Assets)** — `EditorOverlay.kt`: a `DockTabs` ganha
  «Assets» (o índice 6 — o contrato do `bottomDockTab` dos separadores
  0..5 segue estável byte a byte); o corpo é o MESMO `AssetsPanel` da
  janela antiga (navegação/thumbs/import/operações — zero lógica nova),
  com os `.voni` a abrirem no workspace de script (o MESMO wiring da
  janela flutuante antiga, agora com `runCatching` — a regra da casa).
  A altura segue o clamp dos «outros» separadores (~35% do corpo, chão
  de 96dp, a pega da 1.2.16 no topo — o dono ajusta e a viewport nunca
  perde a metade da LARGURA, o invariante de 1.2.1 intocado).
- **A BARRA DE TOPO APONTA AO DOCK** — `EditorTopBar.kt`: «assets» →
  separador 6 · «consola» → separador 0 · «animação» → separador 3 (a
  COMPACTA — o print do dono «a Animação ocupa o ecrã todo» morre no
  clamp de 50% da 1.2.16); o realce azul do botão lê o separador ATIVO;
  tocar no ativo RECOLHE o dock (o peek de 30dp fica sempre a um toque).
- **AS JANELAS FLUTUANTES DE ASSETS/CONSOLA MORREM** —
  `WorkspaceFloatingWindow.kt` + `EditorHeightBudget.kt`: o enum
  `WorkspaceWindow` perde `ASSETS`/`CONSOLE` (fica `NONE · ANIMATION ·
  INSPECTOR`); a pega de redimensionamento do Assets flutuante
  (`AssetResizeGrip`) e o parâmetro `assetRequested` do `workspaceSize`
  saem COM ele (código morto não fica — a casa não guarda mentiras). As
  janelas que FICAM são as que precisam de altura quase inteira: o
  Inspector aberto (o «expandir» do painel dokado) e a Animação
  EXPANDIDA (o «Abrir timeline» da secção AnimationPlayer do Inspector —
  o caminho grande de sempre, agora por ESCOLHA e não por defeito).
- **O QUE JÁ VIVIA (recapitulado para a rastreabilidade)**: a fila de
  separadores recolhível (1.2.10), a pega de altura estilo Godot com o
  clamp por separador (1.2.16), a Consola dokada com o tail do engine.log
  (1.2.14) e o DrawDiag edge-triggered na mesma aba.

## §2 Provas

- **EditorHeightBudgetTest.kt (JVM · o gate test_overlay_diag.sh corre
  COM kotlinc 2.0.21)**: as janelas que ficam (Animação/Inspector)
  honram o teto de 80% e as medidas do C33 (800×360) — o enum NÃO lista
  mais o Assets/Consola e o teste AFERRA a nova realidade (a mensagem de
  fecho diz «o Assets/Consola no dock»).
- **kotlinc 2.0.21 local** (o perfil da casa — sem o classpath
  android/compose): o CONJUNTO de mensagens de erro é IDÊNTICO ao da
  árvore 1.2.16 (diff vazio em `comm -13`) — as chamadas novas
  (`AssetsPanel` no dock, `scripts.choose`/`openFile`, os toggles de
  separador) seguem os MESMOS moldes das abas Áudio/Diálogos.
- **Gates verdes DEPOIS da última edição de docs** (§4): overlay ×2 ·
  ui_vocab · theme_hex · projects_ui · reload · glyph · docs_lint 187.
- Sem pins C++ NOVOS: o bloco é 100% camada Compose (o molde da 1.2.10
  FASE 3.2 — a estrutura aferra-se pelo overlay_layout_check no CI; o
  ARRASTO físico no C33 real segue **não verificado sem o device**).

## §3 Compat

- O saveable `bottomDockTab` (−1 recolhido · 0..6) e o `dockHeightDp`
  seguem o MESMO contrato da 1.2.16 — um projeto guardado com o dock na
  Consola abre na Consola; o 6 é NOVO (nenhum valor antigo o usa).
- `WorkspaceWindow` é `internal` do pacote editor — nenhum .goni, nenhum
  protocolo da bridge, nenhum pin C++ o lê. O `bottomDockTab` nunca foi
  serializado (session-only de sempre).
- O `AssetsPanel` NÃO mudou de assinatura (os callbacks
  `onChooseScript`/`onOpenScript` são os mesmos).

## §4 Gates (verdes depois da última edição de docs)

docs_lint 187 · docs_lint_state · R-078 (148) · gmesh_docs · ui_vocab ·
theme_hex · hierarchy · D20 · jni_parity · projects_ui · overlay ×2 ·
reload · glyph · check_main · link_parity · scope · release-identity
1.2.17/180.

## §5 O que testar no C33

1. **O Assets dokado** — toque o botão «assets» da barra: o dock sobe
   COM a fila de separadores e o Assets no corpo (~35% do corpo por
   defeito); a viewport 3D continua VIVA por cima (nenhum scrim).
2. **A pega** — arraste a faixa fina no topo do dock: o Assets cresce
   até ao teto dos ~35% do corpo e a viewport NUNCA perde a metade.
3. **A Consola** — o botão «consola» liga o separador 0 (o mesmo dock);
   tocar no separador ativo RECOLHE tudo ao peek de 30dp.
4. **O script pela aba** — navegue a um .voni na aba Assets e abra-o: o
   workspace de script sobe por cima (o MESMO de sempre).
5. **A Animação compacta** — o botão «animação» abre o separador 3
   (compacto); o «Abrir timeline» do Inspector continua a dar a janela
   grande (a escolha explícita).

## §6 Dívida honesta

- O Assets dokado nos ~35% do corpo do C33 (~100dp) é COMPACTO por
  desígnio (o briefing do dono manda) — a grelha de thumbs mostra uma
  fila útil e o scroll cobre o resto; se o dono quiser mais altura, a
  pega da 1.2.16 já sobe até ao teto (o clamp ~35% é o teto dos
  «outros» — subir o Assets ao nível da Animação/50% é uma linha se o
  dono pedir).
- A rotação da aba Assets (o `dir` navegado) não sobrevive ao recreate
  (o `remember` de sempre do painel — o mesmo comportamento da janela
  flutuante antiga; a fila de separadores e a altura SOBREVIVEM).
