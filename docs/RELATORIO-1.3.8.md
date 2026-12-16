# RELATORIO-1.3.8.md — OS AJUSTES F1-F5 DO C33 (a lista cirúrgica)

**versionCode 203 · versionName '1.3.8'** (o gate R-015 afere o par
build.gradle ↔ relatório). Os QUATRO ESTUDOS da 1.3.7
(`docs/ESTUDO-UI-{EDITOR,CANVA,ELEMENTOS,DESIGN}.md` — a auditoria
só-de-leitura dos DOIS sistemas de UI) viraram a LISTA CIRÚRGICA desta
release: **SÓ os cinco ajustes abaixo, ZERO redesenho** — o dock, as
gavetas, o design system, o joystick, os gizmos, a nitidez do PNG, o
pivô/opacidade/esticar e o 9-slice esperam a especificação do dono (a
escolha A/B/C do §1.7 do ESTUDO-UI-EDITOR e a D1/D2/D3 do ESTUDO-UI-DESIGN
são dele).

- **(F1) os handles do uiTree como STRING exacta** — a causa provada do
  print «2.º elemento em conflito»: a bridge publicava os handles do
  Canva como NUMBER (`jnum` com `%.9g` — a geração 1, slots 0..5,
  arredondavam TODOS a 4294967300) e dois elementos vizinhos acendiam
  acesos com o MESMO handle (dois quadros, dois conjuntos de pegas, o
  «nome» a apontar ao primeiro). O fix é o MESMO da hierarquia/inspector
  (`handleJson` — EditorBridge.cpp:212-215) nos TRÊS sítios do uiTree;
- **(F2) o ack do contador de erros com BASELINE** — o −1 arranque
  fazia o «0 erro(s) novo(s)» vermelho com ZERO erros reais (0 > −1);
  o primeiro snapshot da sessão fica o piso (o ponto verde nasce) e os
  «novos» contam desde ele ou desde a última Consola VISTA — a
  semântica cumulativa do `g_errCount` mantém-se;
- **(F3) o nível do log DEPOIS da hora** — o leitor antigo usava o
  índice fixo `raw[10]/raw[11]` (caía no «:» do HH:MM e devia '?' em
  TODAS as linhas reais); o parse ROBUSTO (o «L/GONI» procurado depois
  da data, sem índice fixo) devolve I/W/E exatos — o filtro «erros» e a
  cor por nível da Consola funcionam calados de novo;
- **(F4) a lista de projectos refresca ao VOLTAR** — o `editedAt` era
  gravado ANTES de arrancar o editor (VvProjects.java:217-223) mas a
  lista composta nunca recompunha (sem `onResume`) — o cartão ficava no
  «há 1 d» do print;
- **(F5) os «diag» no painel Desempenho (A REMOVER)** — o orçamento em
  números («útil WxH dp · corpo · dock · viewport WxH dp») e, durante o
  Play, o `play.mode` recebido + a montagem da janela + os rects do
  buraco/moldura/scrim em px — a evidência das hipóteses §1.4 do
  ESTUDO-UI-EDITOR (eco atrasado · snapshot sem play.mode), SÓ LEITURA.

## §1 As causas (o resumo — a régua completa nos ESTUDOS)

O C33 útil é **720×312 dp** (o print: estado 48dp · navegação 48dp ·
recorte 32dp · densidade 2.0) — a régua de auditoria 800×360 afere um
ecrã que o aparelho NÃO dá (ESTUDO-UI-EDITOR §1.2). Os 15 defeitos do
print ficaram catalogados com causa ficheiro:linha; os CINCO desta
release são os que o dono classificou primeiro na fila: a colisão de
handles do Canva (§3.1-13 do ESTUDO-UI-CANVA — a MAIS grave: os comandos
select/rename/delete resolviam noutro TIC na engine), o alarme falso do
contador (§1.1-6 do ESTUDO-UI-EDITOR), o nível ilegível do log (§1.5 — o
filtro «erros» não separava as E/ das restas), o «há 1 d» da lista
(§1.6 — bug de actualização, NÃO de gravação) e a falta dos números que
explicam cada print (§1.2/§1.4 — o `viewportEcho` e o `heightBudget`
só viviam no logcat).

## §2 O que foi implementado

### F1 — a STRING exacta nos handles do uiTree

- **A bridge** (`EditorBridge.cpp`): o `handleJson` (a string exacta
  decimal — o MESMO fix de 1.2.x da hierarquia/inspector, comentado no
  próprio código como «os slots 3 e 4 da geração 1 viravam ambos
  4.2949673e+09») nos TRÊS sítios: o `root` do uiTree, os items da
  árvore e os TouchControls do dono. O empacotamento numérico antigo
  (`(gen << 32) | index` em `jnum`) MORRE no uiTree.
- **O Kotlin** (`EditorClient.kt`): o decode lê `t.opt("root")` pelo
  `TicHandleWire.decode` (dígitos exactos, o Double arredondado é
  REJEITADO) e cada item passa pelo `HierarchyHandleGuard` (o duplicado
  colidido é rejeitado como na hierarquia — um handle repetido nunca
  acende DOIS elementos). O `commandJson` já codificava o caminho de
  volta como string exacta (`TicHandleWire.encode`) — o fio fica
  EXACTO nos dois sentidos.
- **O efeito no Canva**: os 6 slots da geração 1 voltam a ser SEIS
  handles distintos — UM quadro de selecção, o `nome` do seleccionado
  certo, e os comandos (select/rename/delete/duplicate) resolvem no TIC
  CERTO.

### F2 — o BASELINE do ack (o «0 erro(s) novo(s)» vermelho morre)

O `consoleAck` arranca a −1 («ainda sem snapshot»); com 0 erros reais o
`0 > −1` acendia o ponto vermelho e o chip até a Consola ser composta
uma vez. O fix: no PRIMEIRO snapshot da sessão o ack salta para o
`consoleErrors` desse snapshot (o BASELINE) — com 0 erros o ponto fica
VERDE e o chip não nasce; os «novos» contam desde o baseline ou desde a
última visita à Consola (a Consola VISTA faz o ack de sempre); o `stop()`
repõe o −1 (a sessão nova tem o baseline NOVO — a engine pode re-arrancar
e zerar o `g_errCount`). O contador segue CUMULATIVO como sempre (o
`g_errCount` nunca desce; o que desce é o ALARME falso).

### F3 — o nível do log DEPOIS da hora (o parse robusto)

O `EngineLog` escreve «MM-DD HH:MM:SS.mmm L/GONI: msg» — o nível vive
DEPOIS da hora (índice ~19, nunca fixo). O `parseConsoleLevel` (função
PURA no ficheiro NOVO `ConsoleWire.kt`, sem dependência de Android — o
harness afere-a) procura o primeiro «X/GONI» com X em {I,W,E} depois da
data; a MENSAGEM pode ter «/» e «GONI» (o prefixo acha-se primeiro);
letra desconhecida ou sem prefixo devolve '?' (o nível honesto de sempre,
nunca um palpite). O `ConsoleLine.level` lê-o — o filtro «erros» e a cor
por nível (`ConsolePanel.kt`) voltam a separar E/ de I/W.

### F4 — a lista refresca ao VOLTAR do editor

O `onResume` (NOVO no `ProjectManagerActivity.kt`) relê o `projects.json`
no IO e publica pelo MESMO sinal do criar/importar (`entriesSignal`) — o
«agora» aparece sem tocar em nada. O PRIMEIRO onResume do arranque salta
(o onCreate já carregou a lista — reler seria o load duplo de nada).

### F5 — os «diag» no painel Desempenho (A REMOVER)

- **(a) o orçamento**: o `EditorDiag` (a raiz escreve o útil/corpo/
  largura da viewport; o dock escreve a altura aplicada e a viewport que
  sobra) alimenta as linhas «diag útil/corpo/dock/viewport» — o dono VÊ
  «720×312 dp · 244 · 84 · 360×160» que explica cada print do C33.
- **(b) durante o Play**: o `PlayWindowDiag` regista o `play.mode`
  RECEBIDO com hora, a montagem da janela (o `if (snap.play.mode)` da
  raiz) e os rects do BURACO, da MOLDURA e as 4 FAIXAS do scrim em px
  (o MESMO espaço do drawBehind). O scrim cobre o dock durante o Play —
  os valores congelam no Stop e o dono abre o Desempenho e fotografa o
  que a janela ERA (a evidência das hipóteses §1.4: eco atrasado ·
  snapshot sem play.mode · montagem).
- **SÓ LEITURA**: nenhum pointerInput novo, nenhum comportamento do Play
  mexido; as linhas vivem marcadas «diag» para saírem juntas quando o
  dono decidir o §1.4.

## §3 Provas (o que o harness AFERE)

- **HARNESS KOTLIN** (`scripts/test_overlay_diag.sh` — verde): o
  `UiTreeHandleTest` NOVO (a COLISÃO do %.9g reproduzida — os 6 handles
  distintos da geração 1 arredondam TODOS a 4294967300 no formato
  antigo; a STRING exacta faz a ida-e-volta SEM colisão; o guard rejeita
  o duplicado) e o `ConsoleWireTest` NOVO (I/W/E exatos nas linhas
  reais, os dígitos curtos, a mensagem com «/» e «GONI», o '?'
  honesto).
- **GATE ESTRUTURAL NOVO no CI** (`scripts/check_138_fixes_c33.py` — 25
  asserções, registado no `release.yml`): a string exacta nos 3 sítios da
  bridge + o decode/guard no Kotlin, o baseline do ack (e o −1 SÓ na
  declaração e no stop), o parse sem índice fixo, o onResume da lista e
  as 8 linhas «diag» do Desempenho.
- **MUTAÇÕES M-1..M-8 vermelho→repôr→verde** (8/8 —
  `scripts/mutations_138.py`, o veredicto em
  /tmp/mut/mutations_138-veredicto.txt): o jnum volta ao root do uiTree
  (M-1), o optLong volta aos items (M-2), o guard larga o duplicado
  (M-3), o baseline do ack morre (M-4), o índice fixo do nível volta
  (M-5), o parse volta ao índice fixo (M-6), o onResume morre (M-7) e
  as linhas «diag» saem (M-8) — CADA UM parte o pin esperado (gate ou
  harness).
- **Suite core**: o CI (o árbitro — docs-lint/STATE/CODEMAP/scope
  verdes; a suite C++ sem GONI_SKIP; a R-039 por ENOSPC é a falha
  ambiental CONHECIDA, não uma regressão).

## §4 O que o harness NÃO prova (a declaração honesta)

1. **O ecrã do C33** — o harness afere o CONTRATO do fio (a string
   exacta, o baseline, o parse, as escritas do diag); o print do dono é
   a prova final (a lista §5).
2. **O conteúdo dos erros E/** — quais linhas E/ dispararam 0→46→123
   no print 1.3.7 continua NÃO VERIFICADO (o logcat do aparelho; agora o
   nível certo no Kotlin aponta-as no filtro «erros»).
3. **A causa §1.4 do Play** (o print com o cromo visível durante o
   Play): as três hipóteses seguem EM ABERTO — os «diag» são a
   INSTRUMENTAÇÃO para o dono decidir (eco atrasado · snapshot sem
   play.mode · montagem), não o veredicto.
4. **Os dez defeitos RESTANTES do print** (dock 42dp, separadores
   cortados, campo M3 56dp, «0.» da pílula, subtítulo truncado, Cenas
   esmagadas…) — ficam nos ESTUDOS à espera da especificação do dono;
   esta release NÃO os toca.

## §5 A lista de verificação no C33 (um passo, um resultado esperado)

1. **Instalar por cima** do 1.3.7 (a assinatura é a mesma — vc 203).
2. **Abrir o editor** → o ponto do contador fica **VERDE** (ou nada de
   chip vermelho «0 erro(s) novo(s)» com 0 erros) — F2 morto.
3. **Abrir a Consola e voltar** → o ponto verde segue (o ack apanhado;
   erros NOVOS depois disto acendem o vermelho de novo — a semântica
   cumulativa intacta).
4. **A Consola com o filtro «erros»** → SÓ as linhas E/ (o nível lido
   certo; antes o filtro não separava nada — F3 morto).
5. **Abrir o Canva e criar um 2.º elemento** → **UM quadro** de
   selecção (não dois acesos «em conflito») e o campo «nome» mostra o
   nome do 2.º — F1 morto.
6. **Criar elementos até ao 6.º** → cada um seleccionável com o seu
   nome próprio (a geração 1, slots 0..5, SEM colisão — o caso exacto
   do %.9g).
7. **Apagar/renomear/duplicar pelo Canva** → a acção responde no
   elemento CERTO (o handle exacto chega à engine).
8. **Abrir um projecto e VOLTAR à lista** → o cartão diz **«agora»**
   (não «há 1 d») sem tocar em nada — F4 morto.
9. **O painel Desempenho** → as linhas **«diag útil 720×312 dp · corpo
   244 · dock 84 · viewport 360×160 dp»** (os números do aparelho
   real) — F5(a) visível.
10. **O Play** → depois do Stop, o Desempenho fotografa o «diag play»
    («mode recebido SIM às HH:MM:SS · janela MONTADA») e os rects do
    buraco/moldura/scrim — a evidência para o §1.4 (mandar o print).
11. (Se algo falhar) a Consola com o filtro «bridge» → mandar o print.

## §6 Ficheiros tocados

```
app/src/main/cpp/editor-bridge/EditorBridge.cpp    (F1 — o handleJson nos 3 sítios do uiTree)
app/src/main/java/vv/goni/editor/EditorClient.kt   (F1 o decode pelo TicHandleWire/guard · F2 o baseline · F3 o parseConsoleLevel)
app/src/main/java/vv/goni/editor/ConsoleWire.kt     (F3 — o parseConsoleLevel PURO — NOVO)
app/src/main/java/vv/goni/editor/EditorOverlay.kt  (F5 — o EditorDiag/o PlayWindowDiag + as linhas «diag» no Desempenho)
app/src/main/java/vv/goni/ProjectManagerActivity.kt (F4 — o onResume que refresca a lista)
tests-java/overlay-diag/ConsoleWireTest.kt         (F3 — o contrato do nível — NOVO)
tests-java/overlay-diag/UiTreeHandleTest.kt        (F1 — a ida-e-volta sem colisão — NOVO)
tests-java/overlay-diag/OverlayDiagTest.kt         (os dois exercícios no main)
scripts/test_overlay_diag.sh                       (o ConsoleWire.kt na compilação do harness)
scripts/check_138_fixes_c33.py                     (o gate ESTRUTURAL NOVO no CI)
scripts/mutations_138.py                           (as provas de mutação M-1..M-8)
.github/workflows/release.yml                      (o passo do gate 1.3.8)
app/build.gradle                                   (vc 203 · 1.3.8)
STATE.md · CODEMAP.md                              (os índices, no MESMO commit)
docs/RELATORIO-1.3.8.md                            (ESTE relatório)
```
