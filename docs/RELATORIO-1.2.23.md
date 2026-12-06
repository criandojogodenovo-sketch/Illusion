# RELATORIO-1.2.23.md — A JANELA DE ÁUDIO (o Bloco D da fase dos prints 1.2.19)

> Campanha 1.2.23 · 2026-12-07 · branch `wip/paridade-1.2.13` (a fase
> dos prints do C33 1.2.19 — Bloco D de 6 + o adendo V.ONI)
> **Identidade da build: versionCode 186 · versionName '1.2.23'**
> (app/build.gradle — o gate R-015 afere o par).
> O pedido do dono (os prints do C33 1.2.19): «o áudio sem componente
> no Inspector, sem janela independente».

## §0 Sumário em uma frase

A metade que JÁ existia é dita com honestidade (o componente
`AudioPlayer` vive no Inspector pela tabela de reflexão desde a 1.2.13
— clip/volume/pitch/loop/autoplay/posicional/raios/barramento, o
R-078 a aferrar) e a metade que FALTAVA entra: a JANELA de áudio — o
`WorkspaceWindow.AUDIO` no enum do orçamento (a MESMA medida da
Animação), o botão de abrir na cabeceira da aba Áudio do dock e a
janela flutuante com o MESMO `AudioTabBody` em GRANDE (clipes ·
import · pré-escuta · misturador · 3D com o espaço que o dock não dá).

## §1 O que foi feito

- **A VERIFICAÇÃO HONESTA DO PRINT (o «sem componente no Inspector»)**:
  o `AudioPlayer` está na tabela `ComponentProps` desde a 1.2.13 (os
  campos clip · volume 0..1 · pitch 0.5..2 · loop · autoplay ·
  posicional · raioInterno/raioExterno · barramento como ESCOLHA
  efeitos/música/interface) — o Inspector Compose publica-o pela
  MESMA tabela que a engine usa (o contrato R-078: publicação ↔
  escrita ↔ serializer); a FASE do c33_virtual (1.2.11/1.2.12) já
  aferia a ESCOLHA do barramento no caminho do device. O print do dono
  era da ABA Áudio do dock (clipes/mixer) — que não mostra o Inspector
  de TIC nenhum; o TIC de Áudio (o preset «Audio» do menu «+») nasce
  com o `AudioPlayer` e o Inspector o mostra COMO SEMPRE. O que
  FALTAVA era a janela.
- **O ENUM (EditorHeightBudget.kt)**: o `WorkspaceWindow.AUDIO` NOVO
  no FIM do enum (NONE · ANIMATION · INSPECTOR · AUDIO) — a janela de
  áudio passa a ser a TERCEIRA que precisa de altura quase inteira (a
  Animação expandida · o Inspector expandido · a Áudio); a medida é a
  MESMA da Animação (`min(900, w×92%)` × `maxH` — o orçamento
  partilhado da `workspaceSize`, o C33 736dp de largura útil).
- **O BOTÃO DE ABRIR (EditorOverlay.kt)**: a aba Áudio do dock ganha
  a cabeceira fina («clipes · misturador · 3D» + o `HubIconButton`
  com o ícone resize · a dica «Abrir a janela de áudio») — o MESMO
  molde do «expandir» do Inspector (a descoberta de que o corpo já
  existia fechado em `AudioTabBody` torna a janela uma REUTILIZAÇÃO,
  não um rebuild); o `runCatching` do wiring de sempre.
- **A JANELA (WorkspaceFloatingWindow.kt)**: o corpo é o MESMO
  `AudioTabBody` da aba em GRANDE (os clipes · o import SAF · a
  pré-escuta · o misturador Música/Efeitos/Interface persistido · o 3D
  com distância mín/máx — zero lógica nova) com a cabeça de 48dp (o
  título «Áudio» + o fecho) — o `close` volta ao `NONE` e a viewport
  respira de novo.

## §2 Provas

- **O `EditorHeightBudgetTest` (JVM, no CI pelo
  `test_overlay_diag.sh`)**: o AUDIO entra nos DOIS loops do enum —
  (a) o loop das janelas não-NONE aferre a altura 288f no C33
  (WorkspaceSize 800×360); (b) o loop das combinações arbitrárias
  (1000×500 em passos) aferre os limites (a largura/altura medidas
  CABEM no ecrã medido); e o pin NOVO da largura: o AUDIO no C33 dá
  736dp — dentro de `500..900`.
- **A correção do comentário desatualizado**: «o checape do loop acima
  cobre as duas que ficaram» dizia DUAS (Animação e Inspector) — são
  TRÊS desde este bloco (o comentário agora diz a verdade).
- **A varredura de IMPORTS (a lição colada da 1.2.22)**: TODOS os
  símbolos do diff conferidos contra os ficheiros — o
  `vv.goni.hub.HubIconButton` IMPORTADO no EditorOverlay.kt (o único
  símbolo novo de outro pacote) · o `IllusionIcons`/`IllusionTokens`
  são do MESMO pacote `vv.goni.editor` (sem import) · os membros
  `resize`/`close` do `IllusionIcons` EXISTEM (linhas 257/192) · os
  símbolos Compose do diff (Column/Row/padding/verticalAlignment/
  labelSmall/titleSmall/background/height/weight) já vivem nos
  ficheiros com imports contínuos.
- **Zero C++** — o bloco é 100% Compose (o padrão da 1.2.17/1.2.21:
  sem pins c33_virtual; o gate + o EditorHeightBudgetTest são a
  prova).

## §3 Compat

- O protocolo da bridge NÃO mudou (zero ops novos — a janela consome
  o snapshot de sempre); o enum `WorkspaceWindow` é INTERNO ao editor
  (o `rememberSaveable` do estado — uma build antiga gravada sem o
  AUDIO abre no NONE de sempre).
- O `AudioTabBody` é o MESMO componente (uma só fonte da verdade — a
  aba e a janela não podem divergir).

## §4 Gates

docs_lint · docs_lint_state · ui_vocab · theme_hex (zero hex novo) ·
projects_ui · overlay ×2 · reload · release-identity 1.2.23/186.

## §5 O que testar no C33

1. **O botão** — abra a aba Áudio no dock (o separador «Áudio»): a
   cabeceira tem o ícone de REDIMENSIONAR à direita; toque-o: a JANELA
   de áudio abre por cima (a cabeça «Áudio» com o fecho).
2. **O corpo em grande** — na janela: os clipes · o «Importar…» (o
   SAF de sempre) · a pré-escuta (toque no clip) · o misturador com
   os 3 sliders · o 3D — TUDO com o espaço que o dock não dava (a
   lista de clipes respira).
3. **O fecho** — o X da cabeça fecha a janela e a viewport volta
   inteira; a aba do dock segue como estava.
4. **O componente no Inspector** (a metade que já vivia) — crie um
   TIC «Audio» pelo «+»: o Inspector mostra o componente Áudio com
   clip/volume/pitch/loop/autoplay/posicional/raios/barramento —
   escreva volume 0.5 e ouça a pré-escuta mais baixa.
5. **A rotação** — gire o ecrã com a janela aberta: ela volta com o
   tamanho do novo ecrã útil.

## §6 Dívida honesta

- A janela herda o layout do `AudioTabBody` — os WAVEFORMS desenham
  no dock e na janela com a MESMA densidade (a janela não redesenha
  em maior resolução; o ganho é o ESPAÇO, não a nitidez).
- O Inspector C++ CLÁSSICO (o fallback) mostra o AudioPlayer com as
  linhas comuns desde a 1.2.13 — sem a ESCOLHA do barramento (a
  tabela de alinhamento do Bloco F decide se entra).
