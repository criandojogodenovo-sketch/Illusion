# RELATORIO-1.2.21.md — O LAYOUT DO C33: A TOOLBAR RECOLHÍVEL + O DOCK QUE CABE (o Bloco B da fase dos prints 1.2.19)

> Campanha 1.2.21 · 2026-12-07 · branch `wip/paridade-1.2.13` (a fase
> dos prints do C33 1.2.19 — Bloco B de 6 + o adendo V.ONI)
> **Identidade da build: versionCode 184 · versionName '1.2.21'**
> (app/build.gradle — o gate R-015 afere o par).
> O pedido do dono (os prints do C33 1.2.19): «a barra de topo e a
> toolbar do viewport são altas; o fundo da viewport fica cortado;
> Animação/Assets/Áudio mostram 1-2 linhas; o texto da pesquisa do hub
> fica cortado».

## §0 Sumário em uma frase

A toolbar do viewport fica COMPACTA (50→44dp) e RECOLHÍVEL (o chevron
dobra-a numa pílula de um botão — o alto da viewport volta ao dono); o
dock inferior ganha o CHÃO de ≥35% do ECRÃ ÚTIL e o TETO de 50% do
corpo PARA TODOS os separadores (no C33 o teto antigo ~35% do corpo dava
~102dp ≈ 1-2 linhas de conteúdo — agora 126..146dp ≈ 4+ linhas, com a
`dockClamp` PURA aferrada por pins); a pesquisa do hub deixa de cortar o
texto (o OutlinedTextField MATERIAL em 40dp recadava — o campo compacto
da casa com o BasicTextField e a decoração própria); e os rótulos dos
separadores nunca dobram (maxLines=1).

## §1 O que foi feito

- **A TOOLBAR DO VIEWPORT COMPACTA E RECOLHÍVEL (EditorTopBar.kt ·
  EditorOverlay.kt)**: os paddings descem (topo 6→2dp · vertical 2→1dp)
  sem perder os alvos de 40dp (a regra 1.2.10 segue) — a pílula passa
  de ~50dp para ~44dp; o 1.º botão da fila é o CHEVRON que a DOBRA e a
  pílula recolhida é UM botão (o chevron que ABRE) — o estado vive no
  `EditorLayoutState.viewportToolsOpen` NOVO (saveable: sobrevive à
  rotação; nasce ABERTA). O print «a toolbar do viewport é alta» morre:
  o dono dobra e o alto da viewport é dele.
- **A BARRA DE TOPO**: JÁ cumpre o ≤48dp pedido (46dp — `topBarH`, a
  linha única + o divisor de 1dp; aferido no código, sem mudança); a
  sensação de «alta» do print vinha da SOMA com a toolbar flutuante —
  que agora é compacta E dobrável.
- **O DOCK QUE CABE (EditorHeightBudget.kt · EditorOverlay.kt)**: a
  lógica do clamp NASCE PURA na `dockClamp(bodyDp, screenDp)` NOVA — o
  TETO é 50% do CORPO para TODOS os separadores (a Animação já tinha;
  Consola/Definições/Desempenho/Áudio/Diálogos/Assets ganham — o teto
  antigo ~35% do corpo dava ~102dp no C33 e a fila (30dp) + a pega
  (10dp) comiam 40dp → 1-2 LINHAS de conteúdo, o print do dono) e o
  CHÃO é ≥35% do ECRÃ ÚTIL (no C33 360dp → 126dp ≈ 4+ linhas; o piso
  de 96dp de sempre sobrevive nos ecrãs baixos) — nos ecrãs MUITO
  baixos o chão CEDE ao invariante da viewport (o espaço 3D é sagrado,
  a regra da casa: a viewport fica SEMPRE com ≥50% do corpo). O
  `EditorBottomDock` consome a MESMA função (a pega e a altura
  aplicada); o parâmetro NOVO `screenDp` é o ecrã útil que a raiz já
  mede.
- **A PESQUISA DO HUB (HubPortal.kt)**: o `OutlinedTextField` MATERIAL
  em 40dp RECADAVA o texto (o mínimo interno do componente é ~56dp — o
  placeholder «Pesquisar projetos…» saía CORTADO ao meio, o print); o
  campo COMPACTO da casa: o `BasicTextField` com a decoração PRÓPRIA (a
  lupa + o placeholder + o vidro `hubGlass`) — 40dp SEM corte, o
  keyboardOptions/Actions de sempre (o Search + o clearFocus).
- **SEM RÓTULOS DOBRADOS (IllusionPanels.kt)**: o `MiniTabRow` ganha
  `maxLines = 1` + `softWrap = false` (o separador tem 30dp e um
  rótulo que dobra saía cortado; a fila faz o scroll na largura — uma
  linha só é o contrato).

## §2 Provas

- **O EditorHeightBudgetTest.kt (o gate test_overlay_diag.sh com o
  kotlinc 2.0.21) GANHA os pins da `dockClamp`**: o caso C33 EXATO
  (corpo 292dp · ecrã útil 360dp → chão 126dp · teto 146dp — o ANTES
  dava teto ~102dp ≈ 1-2 linhas) · o chão de 96dp de sempre nos ecrãs
  baixos · o TETO honra a viewport ≥50% do corpo em TODA a gama REAL
  (o ecrã útil = corpo + 68dp — a toolbar 46 + o estado 22) e o chão
  HONRA os 35% do ecrã nos ecrãs comuns (corpo ≥280dp) · as defesas em
  combinações ARBITRÁRIAS (a faixa é válida e o teto honra a viewport
  em qualquer par de entradas).
- **O kotlinc 2.0.21 local (o método da 1.2.19 — o diff do CONJUNTO de
  erros contra a árvore 1.2.20)**: o conjunto fica com a MESMA
  contagem (177 = 177) e o diff contém SÓ a troca esperada dos ruídos
  do classpath (o `BasicTextField` NOVO entra, o `OutlinedTextField`
  sai — o import morto removido); ZERO erros reais.
- **Os gates estruturais**: projects_ui (o contrato do hub) ·
  overlay_layout ×2 (a cadeia do rect + a secção D do hub) · theme_hex
  (0 hex fora do Theme — os tokens de sempre) · ui_vocab — todos
  VERDES depois das edições.
- **SEM pins C++**: o bloco é 100% camada Compose (o molde da 1.2.17 —
  a lógica pura via pela `dockClamp` testada no gate; a estrutura
  aferra-se pelo overlay_layout_check no CI); a suite C++ corre
  INTACTA (a 1.2.20 fechou-a verde: 1515/1514 + a ambiental de sempre
  · c33_virtual 1262/0).

## §3 Compat

- O protocolo da bridge NÃO mudou um byte (o bloco é 100% UI Compose);
  o `viewportRect` publicado é o de sempre (a viewport cresce/quando o
  dono dobra a toolbar ou abre o dock — o `onGloballyPositioned`
  republica o rect, o caminho de sempre).
- O estado NOVO (`viewportToolsOpen`) é saveable com default ABERTA —
  quem não mexe vê a toolbar de sempre (compacta); a altura do dock
  guardada (a `dockHeightDp` de 1.2.16) continua válida (o clamp novo
  só ALARGA o teto dos «outros» separadores).
- O campo da pesquisa mantém o contrato (o `onQuery` com o
  `hubAttempt`/`hubFailure` de sempre; o placeholder e o teclado
  Search idênticos) — só a DECORAÇÃO muda (nada recortado).

## §4 Gates (verdes depois da última edição de docs)

docs_lint · docs_lint_state · R-078 (148 — nenhum campo novo) ·
gmesh_docs · ui_vocab · theme_hex (0 hex fora do Theme) · hierarchy ·
D20 · jni_parity · projects_ui · overlay ×2 · reload · glyph ·
check_main · link_parity · scope · release-identity 1.2.21/184.

## §5 O que testar no C33

1. **A toolbar dobra** — no editor, toque o chevron (o 1.º botão da
   fila de ferramentas da viewport): a fila DESAPARECE e fica a pílula
   de um botão; o alto da viewport fica LIVRE; toque de novo e a fila
   volta (o estado sobrevive à rotação do ecrã).
2. **A toolbar compacta** — a fila aberta está mais FINA (~44dp em vez
   de ~50dp) e os botões continuam fáceis de acertar (40dp de alvo).
3. **O dock que cabe** — abra Animação, Áudio ou Assets no dock: o
   painel abre com ALTURA ÚTIL (no C33 ~126..146dp ≈ 4+ linhas — não
   mais 1-2 linhas); a pega do topo ARRASTA entre o chão (35% do ecrã)
   e o teto (metade do corpo); a viewport NUNCA perde a metade do
   corpo.
4. **A pesquisa do hub** — na tela de projetos: o texto
   «Pesquisar projetos…» aparece INTEIRO no campo (nada cortado ao
   meio); escrever e o filtro funciona como sempre.
5. **Os rótulos** — os separadores do dock (Consola · Definições · …)
   ficam numa LINHA só (a fila faz scroll na largura, nunca dobra).

## §6 Dívida honesta

- «O fundo da viewport fica cortado» do print: a causa mais provável é
  a SOMA das faixas fixas (a toolbar flutuante + a fila do dock + o
  estado) a comer o buraco — a toolbar dobrável e o dock com clamp
  honesto devolvem o espaço; SE o corte persistir com a toolbar DOBRADA
  e o dock RECOLHIDO, a linha «viewport USADO …» da Consola (o
  `adb logcat -s ILLUSION GONI`) diz o rect que a engine usa — o par
  com o «viewport-enviado» do Compose isola a causa em um minuto.
- O CHÃO de 35% do ecrã Cede ao invariante da viewport nos ecrãs
  MUITO baixos (corpo < ~159dp — nenhum ecrã real da família C33; os
  pins documentam a decisão).
- Os itens da aba UI (os botões Renomear/Duplicar/Apagar dobrados e os
  widgets slider/toggle/barra de vida «em breve») são o Bloco C — a
  PRÓXIMA release desta fase.
