# RELATORIO-1.2.14.md — O DIAGNÓSTICO DO «PORQUÊ NÃO DESENHA» + A CURA DA CORDA NO EDITOR (o Bloco B da fase de paridade)

> Campanha 1.2.14 · 2026-12-06 · branch `wip/paridade-1.2.13` (a FASE DE
> PARIDADE E REPARAÇÃO do dono — Bloco B de 8)
> **Identidade da build: versionCode 177 · versionName '1.2.14'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono: «Água, Vegetação, Corda, Áudio: diagnostica por que
> não desenham (shader, glGetError, posição, contagem de draws) e mostra
> os erros na Consola. Mostra o motivo quando um TIC não desenha.»

## §0 Sumário em uma frase

O print «Água, Vegetação e Corda: aparecem na Hierarquia, NADA se vê»
deixa de ser mistério: a CORDA tinha uma causa PROVADA no código (o
nascimento vivia DENTRO do tick da física e a física só avança em Play —
o editor ficava SEM corda até ao 1.º Play; a birthPose, agora FONTE
ÚNICA partilhada, desenha-a desde o 1.º frame) e cada TIC especial
passa a DIZER O MOTIVO na Consola (render/DrawDiag NOVO — edge-triggered:
1 linha quando o motivo nasce, 1 quando muda, 1 quando recupera; zero
spam), com as CAUSAS por ordem de especificidade (o estado do TIC, a
pegada ZERO da água, o shader que não compilou — com o `initError()` dos
3 renderers —, a camada desligada), o primeiro draw de cada renderer
afere o glGetError (1× por sessão) e o áudio com autoplay sem clip
ganha a linha honesta — e, no caminho, o run 96 da CI apanhou e curou
MAIS 31 erros Kotlin latentes da 1.2.12 (o `field()` do DialogsTab
nunca tinha compilado).

## §1 O que foi feito (código de produto)

### §1.1 O DIAGNÓSTICO — render/DrawDiag.h/.cpp (NOVO)

O `drawdiag::report(key, ticName, componente, motivo)` é o contrato: o
passe de draw de cada TIC especial reporta o motivo de não desenhar (ou
nullptr quando desenhou); o report é EDGE-TRIGGERED (só loga na MUDANÇA
— nascer/mudar/recuperar; a chamada é um strcmp quando nada muda) e o
mapa é ESTÁTICO (64 entradas, zero alocação por frame — a disciplina do
DrawStats). O motivo viaja pelo engine.log — a Consola do editor lê-o
pelo tail do snapshot (o caminho que JÁ existia; zero protocolo novo).
As linhas: «draw: o TIC «X» (Água) NÃO desenha — motivo» (warn) e
«draw: o TIC «X» (Água) voltou a desenhar» (info).

### §1.2 AS CAUSAS — a aferição FORA do gate do renderer (main.cpp)

Cada água/vegetação/corda reporta O SEU motivo por ORDEM DE
ESPECIFICIDADE (o mais específico ganha): o TIC já não existe / está
desativado / está invisível (o olho da Hierarquia) · o componente está
inativo (o campo «ativa» do Inspector — com o NOME do campo) · sem
Transform3D · a PEGADA da água é ZERO (a escala XZ — «aumente a escala
no Transform») · a densidade×raio dá 0 plantas · o RENDERIZER não
inicializou (com o `initError()`) · a camada da geometria está
desligada. A AFERIÇÃO não depende do shader (o motivo existe mesmo com
o renderer morto — no c33_virtual é assim que ela se prova); o DRAW é
que depende. O glGetError: `drainGlErrors()` antes do passe da
água/corda (os pecados de trás não são delas) e `firstDrawGlCheck()`
DEPOIS (1× por sessão por renderer — um erro GL no primeiro draw é o
sinal do device sem custo por frame).

### §1.3 A CURA DA CORDA — a birthPose como FONTE ÚNICA (RopeComp.h)

A CAUSA PROVADA do print: `g_physics.enabled = g_editor.playMode`
(main.cpp) — a física SÓ avança em Play, e o (re)nascimento da corda
(`rc.init`, a pose esticada do prego) vivia DENTRO do tick → no editor
`pts.size() < 2` → o draw saltava em silêncio. A CURA: o nascimento é
AGORA uma função do COMPONENTE (`RopeComp::birthPose(anchor)`) — a
FONTE ÚNICA — chamada pelo tick da física (o código duplicado morre) E
pelo draw do editor quando `!init` (a geometria é do componente; só o
draw é do shader): a corda aparece esticada do prego desde o 1.º frame,
honesta, e o Play pende-a como sempre.

### §1.4 O ÁUDIO — a linha honesta do autoplay sem clip

O `audioPlayerStart` com `!hasClip()` retornava em SILÊNCIO (o dono
ligava autoplay e «nada se ouvia» sem porquê): agora o TIC com autoplay
sem clip reporta «autoplay ligado SEM clip (atribua um na aba Áudio ou
no Inspector)» e o clip que não abre diz O NOME («o clip «x» não existe
no projeto (importe-o na aba Áudio)» — o toast continuava, a Consola
agora explica).

### §1.5 O `initError()` dos renderers (Water/Vegetation/RopeRender)

Cada renderer captura a CAUSA da init falhada (qual shader, o link — o
DETALHE do GL continua no engine.log pelo LOGE de sempre); o
diagnóstico mostra-a na linha do TIC.

### §1.6 A REPARAÇÃO KOTLINC da CI (o run 96 — a lição continua)

O run 96 (a ponta com a cura do comentário aninhado) revelou MAIS 31
erros reais que a 1.2.12 nunca viu: o `field()` do DialogsTab tinha
`onChange` antes de `numeric` — a LAMBDA FINAL ligava ao `numeric`
(30 erros «No value passed for parameter 'onChange'» + «Argument type
mismatch: Function0 vs Boolean» + «Unresolved reference 'it'»); a CURA:
o `numeric` anda para trás (a lambda final liga ao onChange — o
contrato de TODAS as chamadas). E o MEU `when` do Bloco A usava vírgula
(InspectorPanel:508 — «Use '||' instead of commas»); curado. O kotlinc
2.0.21 local confirma: **0 erros reais** (a triagem completa: 6182
linhas de ruído do classpath android/compose ausente — o perfil da
casa).

## §2 Provas (pins e c33_virtual)

- **5 pins NOVOS** (tests/test_drawdiag1214.cpp): o EDGE-TRIGGERED (o
  motivo nasce 1×, muda 1×, recupera 1×, CALA — com o contador de
  linhas do log IMÓVEL na repetição, a prova anti-spam); o TETO de 64
  entradas (o alocador estático nunca cresce); A LINHA CHEGA À CONSOLA
  (o report escreve no engine.log e o TAIL contém a linha com o nome do
  TIC e o motivo — o caminho que a Consola lê); A birthPose É A FONTE
  ÚNICA (duas cordas gémeas — uma nascida pelo tick com dt ínfimo, outra
  pela função — são IDÊNTICAS ponto a ponto; a geometria: o prego na
  origem, esticada para baixo pelo comprimento); A GEOMETRIA EXISTE NO
  EDITOR (!init → birthPose = desenhável).
- **FASE 1.2.14 do c33_virtual** (7 checks): a CORDA TEM GEOMETRIA no
  editor (a causa provada curada no caminho REAL do device — o
  drawTics do main.cpp); o motivo viaja na Consola (o tail do snapshot);
  a ÁGUA com pegada ZERO diz PORQUÊ (a linha com o motivo exato); a
  MUDANÇA de motivo gera linha nova; a VEGETAÇÃO inativa diz o campo
  exato («o campo «ativa» do Inspector»). NOTA do harness: os
  renderers especiais estão `!ok()` no stub (o harness não cria o
  contexto GL real deles) — é exactamente o estado em que o
  diagnóstico PROVA o seu valor (cada TIC diz «o renderizador não
  inicializou»; no device a linha só aparece se o shader falhar DE
  VERDADE).
- **Mutações coladas** (§4): M-Da (o edge-trigger morto) e M-Db (a
  birthPose com o sinal trocado).

## §3 Compat

NENHUM formato mudou (.goni byte a byte — a birthPose é runtime puro
como o nascimento de sempre; o serializer não toca). O comportamento da
corda EM PLAY é o de sempre (o tick chama a MESMA fórmula pela FONTE
ÚNICA — o pin das gémeas prova a igualdade). O draw da corda no editor
é NOVO (era: nada; agora: a pose de nascimento — a cura do print).

## §4 Mutações (quebrar → vermelho → repor → verde)

```
M-Da — o report perde o edge-trigger (loga SEMPRE):
  drawdiag_edge_triggered_um_report_por_mudanca ... FALHOU
  (elog::lineCount() == linhasAteAqui — o spam por frame ressuscita)
  (reposto → verde)

M-Db — a birthPose com o sinal trocado (a fórmula que diverge):
  corda_as_restricoes_mantem_as_distancias ... FALHOU (a 1.2.8 também
  apanha: «a corda não pendeu»)
  corda_birth_pose_a_fonte_unica_do_nascimento ... FALHOU
  (nearEqF(b->pts.back().y, 5.0f - 3.5f) — as poses divergem)
  (reposto → verde)
```

## §5 Suite e gates

- Suite completa SEM GONI_SKIP: **1503 testes — 1502 OK + a ambiental
  de sempre** (R-039 ENOSPC do disco da sandbox; o CI é o árbitro).
- c33_virtual: **1204/0** (1197 + os 7 da FASE 1.2.14).
- kotlinc 2.0.21 local (sem classpath): **0 erros reais** (o perfil
  android/compose ausente é o ruído da casa).
- Gates TODOS verdes DEPOIS da última edição de docs (§7).

## §6 O que testar no C33 (a lista do dono)

1. **A CORDA NO EDITOR** — crie um TIC «Corda» no «+»: ela APARECE
   esticada do prego desde o 1.º frame (antes: nada até ao Play). Entre
   em Play e ela pende como sempre.
2. **O PORQUÊ NA CONSOLA** — abra o separador Consola: cada Água/
   Vegetação/Corda que não desenha tem UMA linha com o motivo (a pegada
   ZERO se a escala XZ for 0; o campo «ativa» se desligar o componente;
   o olho da Hierarquia se esconder o TIC). Mexer e desfazer gera a
   linha «voltou a desenhar».
3. **A ÁGUA/VEGETAÇÃO QUE AINDA NÃO DESENHAREM NO DEVICE** — se os
   prints de 1.2.9 persistirem com TUDO ativo e escala certa, a Consola
   agora diz EXACTAMENTE o que o driver fez (shader não compilou — com
   o estágio — ou glGetError no 1.º draw): MANDAR-NOS ESSAS LINHAS é a
   prova que falta.
4. **O ÁUDIO SEM CLIP** — um TIC de Áudio com autoplay sem clip diz
   porquê na Consola (antes: silêncio).
5. **O DIALOGS TAB** — a aba Diálogos abre e os campos escrevem (a
   1.2.12 nunca tinha compilado — o `field()` curado).

## §7 Gates (verdes depois da última edição de docs)

docs_lint · docs_lint_state · R-078 (148) · gmesh_docs · ui_vocab ·
theme_hex · hierarchy · D20 · jni_parity · projects_ui · overlay ×2 ·
reload · glyph · check_main · link_parity · scope · release-identity
1.2.14/177.

## §8 Dívida honesta

- A causa REAL de Água/Vegetação não desenharem no C33 REAL não é
  reproduzível no código (os shaders seguem as lições GE8320 e o
  virtual desenha-os pelo caminho do host) — o diagnóstico deste bloco
  é o INSTRUMENTO que a revela no device (§6.3). **Não verificado sem
  o device.**
- A contagem de draws por TIC (o pedido «contagem de draws») vive no
  DrawStats/statusLine de sempre; o diagnóstico reporta o MOTIVO — a
  contagem por-TIC no painel Desempenho fica para a fila se o dono
  pedir.
