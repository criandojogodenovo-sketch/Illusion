# AUDITORIA-REDESIGN-FASE-15.md — A SEGUNDA AUDITORIA INDEPENDENTE

Data: 2026-12-19 · Branch: `redesign/ux-ui-mobile-first` · Base da campanha:
`c744252` · Auditado: a implementação do REDESIGN UX/UI mobile-first tal
como ficou após o fecho declarado (HEAD de partida: `e8f373c`).

> A fonte de verdade é o CÓDIGO EXISTENTE, o comportamento real da
> aplicação e os testes reproduzíveis. Nada aqui assume que «compilou»
> significa «correcto». Cada problema tem ficheiro:linha, causa, e (quando
> executável na sandbox) reprodução. As curas têm testes de regressão e a
> bateria de mutações colada (vermelho→verde). O que NÃO correu está
> declarado como NÃO verificado (§10).

## §1 O ESTADO INICIAL DA AUDITORIA (FASE 0 — verificado ao vivo)

| Verificação | Resultado real |
|---|---|
| Branch / HEAD | `redesign/ux-ui-mobile-first` @ `e8f373c` |
| Árvore de trabalho | LIMPA (zero alterações não commitadas) |
| Divergência local↔origin | `0 0` (nada a sobrescrever de terceiros) |
| Commits desde a base `c744252` | 8 (auditoria inicial → identidade → arquitectura → 2 fixes Kotlin → fecho → STATE) |
| main | NÃO tocada; SEM force push; SEM reset destrutivo (regras da campanha) |
| Suíte C++ antes das curas | **VERDE 1511/0** (GONI_SKIP=010m,r039,streaming_paralelo — os saltos DOCUMENTADOS da casa) |
| Gates Python antes das curas | TODOS VERDES (overlay/theme/vocab/hierarchy/docs-lint/projects/reload/glyph) |

O estado era exactamente o que a documentação declarava — a auditoria
arrancou de uma base honesta e limpa.

## §2 OS FICHEIROS ANALISADOS

Leitura INTEIRA (não amostragem): `EditorOverlay.kt` (1023 linhas),
`EditorTopBar.kt` (692), `HierarchyPanel.kt`, `InspectorPanel.kt`,
`AssetsPanel.kt`, `ConsolePanel.kt`, `DebuggerPanel.kt`,
`PerformancePanel.kt`, `IllusionTheme.kt`, `IllusionIcons.kt`,
`OverlayDiagnostics.kt`, `OverlayHost.kt`, `TriangleBackground.kt`,
`EditorClient.kt` (502). Leitura dirigida na integração nativa:
`main.cpp` (a decisão `composeOn` §7920, o bloco de play §8699–8740, o
scissor 3D §8251–8290, `enterPlay/leavePlay` §5804–5870),
`editor-bridge/EditorBridge.cpp` (o console do snapshot §1900–1925, o
comando `viewportRect` §1116, play/stop/pause §1263–1280),
`ui/EditorUi.cpp` (`drawPlayBar` §5708 — a barra do play na safe-area),
`ui/BottomPanel.cpp` (o parser `lineColor` §41 — o contrato da consola),
`platform/EngineLog.cpp` (o prefixo do log §195–212, `lineCount` §162,
`readTail` §275).

## §3 A PRIMEIRA AUDITORIA — OS SEIS PONTOS OBRIGATÓRIOS

Cada veredicto com a causa no código ANTES das curas.

### 3.1 O estado inicial mobile — CONFIRMADO (Alta)
`EditorLayoutState.remember` (EditorOverlay.kt) inicializava
`hierarchyOpen` a `true` INCONDICIONALMENTE. Na classe PHONE o `phoneSheet`
derivava logo `NavTool.HIERARCHY` → **a folha da Hierarquia abria
sozinha no 1.º ecrã do telemóvel e escondia a viewport** — contra o
briefing («a viewport é o ecrã», a prioridade espacial) e contra o
próprio texto do documento do redesign.
**Cura:** o default passa a ser pela CLASSE (`mutableStateOf(!phone)`,
com `phone = EditorAdaptive.mode(bodyWidthDp, docked) == PHONE`).
No telemóvel a VIEWPORT é a 1.ª apresentação; no tablet/desktop mantém-se
o comportamento 1.2.1. O default só vale na 1.ª composição: a ROTAÇÃO
preserva a escolha (o `rememberSaveable` devolve o estado guardado —
verificado na leitura do mecanismo) e a troca de classe nunca destrói
nada (os MESMOS booleans).

### 3.2 A medida dos insets e a área útil — CONFIRMADO (Média-Alta)
O `BoxWithConstraints` estava NA RAIZ (antes do contentor com
`windowInsetsPadding(safeDrawing)`): `maxW/maxH` mediam a **JANELA
INTEIRA**, não o corpo após os insets. A documentação declara
breakpoints «pela ÁREA ÚTIL (largura do corpo APÓS os insets)» — a
implementação media antes: um telemóvel landscape com cutout/gestos
(corpo útil 590dp, janela 620dp) era classificado TABLET. PHONE/TABLET/
DESKTOP podiam NÃO corresponder às dimensões reais disponíveis.
**Cura:** o `BoxWithConstraints` vive DENTRO do contentor com o padding
aplicado — `maxW/maxH` são o corpo útil real; os insets continuam a ser
aplicados UMA vez (a raiz), como o gate A5 aferra. Não há dupla
aplicação: o padding fica num único sítio e a medida acontece depois dele.

### 3.3 A navegação inferior — CONFIRMADO (Média)
Os slots eram calculados a `56f` (`bodyW / 56f`) mas o `NavTabRaw` desenha
cada aba a `64.dp` fixos — **os elementos NÃO cabiam**: no corpo de 360dp
saíam 6 slots → 5 abas directas + «Mais» = 6×64 = **384dp > 360dp** —
o «Mais» ficava cortado fora do ecrã (o `horizontalScroll` escondia o
défice; o alvo de toque ficava inacessível sem arrastar).
**Cura:** a fonte única `IllusionDims.navTabW = 64.dp` — o cálculo usa
o MESMO número que o desenho (`bodyW / IllusionDims.navTabW.value`, mínimo
2 = 1 aba + «Mais»). Tabela verificada (a aritmética espelhada no gate
`fase15_check.py` §3.3b): **320dp → 4+Mais = 320dp exacto · 360dp → 4+Mais
= 320≤360 · 400dp → 5+Mais = 384≤400 · 600/840dp → as 7 directas (448dp)
— zero overflow involuntário**; o scroll fica como rede de segurança
apenas para larguras patológicas (<256dp).

### 3.4 As alocações na animação do triângulo — CONFIRMADO (Média)
`triangleVertices()` devolvia um `FloatArray` NOVO por chamada — o Canvas
animado chamava-a **4× por frame** (anel, marca, contra-giro, núcleo) —
4 alocações por frame ENQUANTO o cabeçalho do ficheiro e o REDESIGN-UX-UI.md
§2 declaravam «zero alocação por frame». As outras funções do Canvas
foram revistas: `Color.copy`/`Offset` são value classes (sem heap); as
partículas são pré-alocadas; o Path do núcleo já era reutilizado.
**Cura:** `fillTriangleVerts(out, cx, cy, r)` escreve nos buffers
pré-alocados (`vRing/vMark/vInner/vCore = remember { FloatArray(6) }`);
a geometria é a MESMA (sin60/cos60 e vértices idênticos); o modo reduzido
(estático, desenha 1×) partilha os mesmos buffers; a paralaxe, as
partículas, o cintilar e o HubMotion ficam intocados.

### 3.5 O histórico de performance — CONFIRMADO (Média)
A amostra nascia num `SideEffect { if (fps>0) history.push(fps) }` — uma
por RECOMPOSIÇÃO bem-sucedida, não por leitura da engine: qualquer
reconfiguração da UI (arrastar uma pega, abrir/fechar folha, IME)
empurrava amostras DUPLICADAS do mesmo valor; e, inversamente, com o
StateFlow conflation em estado estacionário, nada chegava. A amostra não
correspondia a uma actualização identificável.
**Cura:** o `EditorClient` ganha o **contador de polls** `pollSeq`
(sobe a cada decode bem-sucedido do snapshot — o poll de 10 Hz); o painel
observa-o (`collectAsState`) e insere a amostra num
`LaunchedEffect(pollSeq)` — **UMA amostra por POLL identificável**;
recomposições sem leitura nova ficam fora da história. A média/o mínimo
nasce das amostras reais (a aritmética do anel foi revista: correcta — a
média/min não dependem da ordem). O fecho/reabrir do painel RECOMEÇA a
história (a sessão do painel) — agora dito na nota honesta do próprio
painel. A origem/frequência das amostras está descrita no rótulo.

### 3.6 A limpeza da consola — CONFIRMADO (Média) + um segundo achado (Alta funcional)
(a) A fronteira: `consoleLines` (EditorBridge.cpp §1904→`elog::lineCount`,
contador MONÓTONO por linha escrita — EngineLog.cpp §162) alimenta o
`base = consoleLines - tail.size` (o índice global 0-based do tail —
CONTRATO verificado por teste). O «limpar vista» gravava
`clearAfter = consoleLines` e o filtro era `base + i > clearAfter` —
**a PRIMEIRA linha nova depois da limpeza tem índice global
EXACTAMENTE `clearAfter` e o `>` escondia-a** (incluindo o caso-limite
«limpar com consola vazia»: índice 0 > 0 → falso). A 2.ª linha nova já
entrava — o sintoma silencioso de «a 1.ª mensagem não aparece».
**Cura:** o filtro passa a `base + i >= clearAfter`. Prova comportamental
em `tests/test_fase15_console.cpp` (§6.3) com as DUAS variantes replicadas.
(b) **ACHADO ADICIONAL (segunda auditoria): o nível da linha NUNCA era
parseado.** `ConsoleLine.level` lia `raw[11] == '/'` / `raw[10]` — índices
FIXOS que nunca casaram o prefixo REAL do engine.log
(`"MM-DD HH:MM:SS.mmm I/GONI: "` — EngineLog.cpp §195: o nível está no
índice 19, colado à TAG; o índice 11 é ':'). O nível saía SEMPRE '?' →
os chips I/W/E do redesign filtravam NADA («sem resultados» com linhas
na consola), as cores por severidade nunca aplicavam, e as «últimas E/W»
do DebuggerPanel (§110: `filter { it.level == 'E' || 'W' }`) mostravam
«sem erros recentes» mesmo COM erros — uma funcionalidade documentada
como real que NÃO funcionava.
**Cura:** o parse pela TAG (`raw.contains(" I/GONI")` etc., com os
fallbacks ERROR/WARN do MESMO contrato do viewer C++ —
ui/BottomPanel.cpp `lineColor`), robusto ao comprimento do prefixo.

## §4 A SEGUNDA AUDITORIA — O RESTO DO CÓDIGO

Revistos item a item (a lista do §4 da missão):

| Área | Veredicto |
|---|---|
| Compose: estados duplicados | Nenhum estado duplicado encontrado (a folha usa os MESMOS booleans do dock/gaveta — por desenho) |
| Recomposições | O que havia de peso foi curado (§3.5: o painel deixa de recompor por SideEffect; o pollSeq contém-se ao painel) |
| Estado perdido / lifecycle | `rememberSaveable` na hierarquia/inspector/medições; OverlayHost tem os owners e o dismiss correcto |
| Bridge: protocolo/comandos/reconexão | O eco `viewportRect` + republish (LaunchedEffect 150ms) segue correcto; test_editor_bridge cobre o contrato; NENHUM comando novo foi preciso (a regra da campanha) |
| Hierarchy/Inspector: selecção/undo/commit | Intactos (não tocados pela FASE 15; suíte verde) |
| Assets: SAF/fsResults por reqId | Padrão LaunchedEffect+reqId correcto (revisto; sem alteração) |
| UI: scroll/texto/alvos | Painéis têm o seu LazyColumn/scroll próprio ✓; texto cortado: nenhum encontrado; **alvos: os NOVOS controlos prometiam ≥40dp na doc e 4 não cumpriam** (X da folha 36dp, fecho das ferramentas 32dp, chips ~26dp, «limpar vista» ~26dp) — curados para `IllusionDims.touchMin` (40dp). Os 32dp herdados da 1.2.0 na ViewportToolbar ficam declarados como dívida pré-existente (§11) |
| Portrait/landscape | A troca de classe preserva a escolha (por construção; agora também medida correcta §3.2) |
| Animação com movimento reduzido | O modo estático desenha 1× sem sensores/loop — preservado (buffers partilhados) |

## §5 O PLAY MODE — A INVESTIGAÇÃO OBRIGATÓRIA (§5 da missão)

**O problema histórico é real e foi localizado com precisão.**

O lado C++ (leitura, main.cpp): em PLAY o render 3D é FULL-SCREEN
(§8251: o `glScissor`/`glViewport` só existem `if (!g_editor.playMode)`
— «o jogo é dele») e o bloco de play (§8699–8740) desenha a barra de
play (`drawPlayBar` — pausar/stop/fps, DENTRO da safe-area), os
TouchControls e o canvas do jogo; `composeOn = bridge::composeOverlayActive()
&& !g_editor.playMode` (§7920) — com o overlay ligado EM PLAY, a bridge
não publica o rect e a engine renderiza o jogo no ecrã inteiro.

O lado Kotlin (leitura, OverlayHost/EditorOverlay): **a janela Compose
do overlay NUNCA se escondia em play** — a barra compacta (com fundo
`toolbarBg`), a navegação inferior (52dp), a barra de estado e QUALQUER
folha aberta continuavam POR CIMA do jogo; a barra de play da engine
(desenhada na safe-area) ficava TAPADA pela barra de topo Compose
(z-order da janela) e inacessível. O utilizador via o jogo ATRAVÉS da
interface de edição — o sintoma relatado: «a apresentação pode continuar
mostrando elementos da viewport e da interface de edição».

**A cura é 100% Kotlin (ZERO linhas C++ — o diff prova):** quando
`snap.play.mode` (o estado REAL publicado pela bridge), a raiz compõe
APENAS o buraco (`ViewportHole(fillMaxSize)` + `return@BoxWithConstraints`):
- o jogo fica EXCLUSIVO no ecrã (a engine renderiza full-screen por trás
  da janela transparente);
- os toques atravessam o buraco pelo MESMO `InputState` da bridge →
  **a barra de play da engine (pausar/stop) fica VISÍVEL E INTERACTIVA**
  (o `drawPlayBar` hit-test lê o InputState que os `touchDown/Move/Up`
  alimentam — o mesmo caminho dos gizmos em edição);
- PAUSE: o botão da barra da engine congela o mundo (estado mantido);
- STOP: `leavePlayMode` repõe a pose de edição (PlaySnapshot) e o
  snapshot publica `play.mode=false` → o overlay recompõe o editor
  EXACTO (a selecção/câmara/rect nunca foram tocados; os painéis abertos
  voltam ao sítio — o estado vive nos rememberSaveable/na engine);
- a transição fica LOGADA (`OverlayDiag.playPresentation` — o dono vê
  a evidência no logcat ILLUSION/OVERLAY).

Comportamento esperado vs entregue: EDIT = editor completo ✓ ·
PLAY = apresentação exclusiva do jogo (a barra da engine é a UI do JOGO,
não de edição) ✓ · PAUSE = suspenso com estado ✓ · STOP = regresso com
interface e estado restaurados ✓. Esconder a toolbar SOZINHO não
resolveria — era preciso: o ecrã todo transparente ao toque, o rect
correcto (a engine ignora o rect em play — verificado no C++), e os
controles de jogo/TouchControls acessíveis em toda a área.

## §6 OS TESTES (obrigatórios por §6 da missão)

### 6.1 Os comportamentais C++ (NOVO tests/test_fase15_console.cpp — 6 casos)
Correm o elog REAL (ficheiros de verdade) e a bridge REAL:
1. `fase15_elog_prefixo_nivel_na_tag` — o prefixo tem " I/GONI"/" W/GONI"/
   " E/GONI" (o contrato do parse da UI) e o índice fixo 11 NÃO casa;
2. `fase15_contador_global_monotonico` — `lineCount` sobe por linha;
3. `fase15_tail_janela_deslizante` — o tail = últimas 200 em ordem
   cronológica; o índice global de tail[i] É `lineCount - size + i`
   (a aritmética `base` da UI);
4. `fase15_fronteira_da_limpeza_da_vista` — **a fronteira**: com C
   linhas e clearAfter=C, a 1.ª linha nova nasce com índice global
   EXACTAMENTE C; o filtro `>=` mostra-A (1), o `>` esconde-A (0); a
   2.ª linha nova: 2 vs 1 — a diferença é SEMPRE a 1.ª;
5. `fase15_limpeza_consola_vazia` — o caso-limite (índice 0 == corte);
6. `fase15_bridge_console_snapshot` — o snapshot publica
   `console.lines == lineCount` e o tail == readTail (a FONTE do
   EditorClient.kt).

### 6.2 O gate estrutural (NOVO scripts/fase15_check.py — 9 blocos/16 aferimentos)
Põe a ferros AS CURAS (expressões exactas + ordem de medida + o ramo
play sem chrome): §3.1 default por classe · §3.2 insets-antes-da-medida ·
§3.3 slots 64dp + **a tabela das larguras 320/360/400/600/840** (o
espelho aritmético da fórmula) · §3.4 zero `triangleVertices(` · §3.5
pollSeq/LaunchedEffect/SEM SideEffect · §3.6 `>=` + a TAG · §5 o ramo do
play (nada de EditorTopBar/Nav/StatusBar/PanelSheet DENTRO dele) · os
alvos ≥40dp.

### 6.3 A BATERIA DE MUTAÇÕES (vermelho→verde colado — 10/10 MORDEM)
| Mutação | O gate/teste disse |
|---|---|
| M1 fronteira `>` (o bug original) | FALHOU F11: «a 1.ª linha nova nasce EXACTAMENTE no corte» |
| M2 `hierarchyOpen=true` (o bug 3.1) | FALHOU F1: «a folha abre sozinha e esconde a viewport» |
| M3 slots a 56dp (o bug 3.3) | FALHOU F5: «os slots não contam pela largura EFECTIVA» |
| M4 play sem o retorno | FALHOU F13: «falta o ramo da apresentação exclusiva» |
| M5 volta a alocar por frame | FALHOU F8: «falta o fillTriangleVerts» |
| M6 amostra por recomposição | FALHOU F10: «a amostra não nasce do LaunchedEffect(pollSeq)» |
| M7 nível por índice fixo | FALHOU F12: «o parse não usa a TAG real» |
| M8 insets fora da medida | FALHOU F3: «windowInsetsPadding 0× — insets UMA vez» |
| M9 (C++ ENGINE) a TAG do engine.log `GONI→GXXX` | **os testes comportamentais ficaram VERMELHOS** (`tail[i].find(" W/GONI") != npos`) — repostos → verdes |
| M10 o retorno Unit do fillTriangleVerts | FALHOU F8: «não devolve o buffer» — a lição da ronda 2 do CI INCORPORADA no gate |

### 6.4 A SUÍTE COMPLETA EXECUTADA
`test_core` **1517 casos OK / 0 falhas** (1511 da campanha + 6 novos),
GONI_SKIP=010m,r039,streaming_paralelo (os saltos documentados da casa:
R-039 exige 7.4GB livres em disco; a sandbox tem 6.9GB — limitação
FÍSICA, não do código). TODOS os gates Python verdes (incluindo o novo
fase15_check e os 8 de sempre). O scope-check: todo o diff dentro de
ci/scope.txt.

### 6.5 O CICLO ITERATIVO DE CI DESTA FASE (correu de verdade — 3 rondas)
- **Ronda 1** (f5bc1a3, run **166/50503242813** FALHOU): os jobs dos
  testes do core e do C33 virtual VERDES; o job do APK apanhou **4 erros
  de TIPOS Kotlin** no TriangleBackground (o `fillTriangleVerts` devolvia
  `Unit` nas 4 chamadas NESTED — «Argument type mismatch: actual type is
  kotlin.Unit») — **o CI FUNCIONOU: apanhou um defeito que o gate
  estrutural não apanha** (o gate não é compilador; a verificação de
  tipos vive no job do APK).
- **Ronda 2** (5168c30, run **167/50505058590** FALHOU): a cura do
  retorno deixou o PIN F8 do gate VERMELHO (a assinatura virou
  multi-linha e o pin era um literal de UMA linha).
- **Ronda 3** (97067d6, run **168/50505108922 SUCESSO INTEIRO**): os
  4 jobs (core+c33-virtual+APK arm64 assinado+verify-entry-symbols)
  VERDES na MESMA ronda; o pin F8 aferra agora TAMBÉM o retorno
  (`: FloatArray`) — a lição da ronda 2 incorporada no gate com a
  mutação M10 colada.

## §7 OS FICHEIROS MODIFICADOS (o diff real)

| Ficheiro | O que mudou |
|---|---|
| editor/EditorOverlay.kt | a raiz: insets ANTES da medida (BoxWithConstraints DENTRO do padding) · o default `!phone` · os slots por `IllusionDims.navTabW` · O RAMO PLAY (o jogo exclusivo) · o X/fecho a 40dp · os comentários |
| editor/IllusionTheme.kt | `IllusionDims.navTabW = 64.dp` (a fonte única do slot) |
| editor/OverlayDiagnostics.kt | `playPresentation()` (a transição play↔editor no logcat) |
| editor/EditorClient.kt | `pollSeq` (o contador de polls) · `ConsoleLine.level` pela TAG |
| editor/PerformancePanel.kt | a amostra por `LaunchedEffect(pollSeq)` · a nota honesta |
| editor/ConsolePanel.kt | a fronteira `>=` · os chips/«limpar vista» a ≥40dp |
| hub/TriangleBackground.kt | `fillTriangleVerts` + 4 buffers pré-alocados (o estático partilha) |
| tests/test_fase15_console.cpp | NOVO — os 6 comportamentais |
| tests/CMakeLists.txt | a entrada do teste novo |
| scripts/fase15_check.py | NOVO — o gate das curas |

**ZERO linhas C++ da engine foram mexidas** (o diff da FASE 15 não toca
`app/src/main/cpp/` — a regra «engine-preserving» cumprida à letra; a
múltipla M9 tocou-o só DURANTE o teste de mutação e foi REPOSTA).

## §8 A RECONCILIAÇÃO DAS EVIDÊNCIAS CI↔DOCUMENTOS (o pedido §9 da missão)

A cadeia REAL dos runs (GitHub Actions API, lida ao vivo nesta sessão):

| Commit | Run | Conclusão | O que a doc dizia |
|---|---|---|---|
| 085683e (identidade) | 160/50486140644 | failure | «vermelha com 12 falhas nos pins» ✓ certo |
| 067c7f1 (arquitectura) | 161/50488334737 | failure | «o resultado FINAL colado no §12» — o §12 só colou o run seguinte |
| 887feda (fix Kotlin) | 162/50489921643 | failure | «apanhou 2 erros de compilação» ✓ certo |
| 1407b25 (fix STATE) | 163/50491431555 | **success** | «VERDE INTEIRO» ✓ certo — MAS |
| 7b9d76c (o FECHO) | 164/50493346837 | **failure** | A doc chamava-lhe o fecho VERDE — **o run do fecho FALHOU nos Testes do core** (o STATE ficou em 302>300 — o próprio commit seguinte documenta) e os jobs do APK/símbolos foram SKIPPED |
| e8f373c (fix STATE) | 165/50493447148 | **success** | NÃO era mencionado como o run verde final da campanha |

**A contradição reconciliada:** o run verde 50491431555 pertence a
`1407b25` (correcto no REDESIGN-UX-UI.md §12) mas o STATE.md §0 dizia
«Último commit: o FECHO do REDESIGN UX/UI (o run 50491431555 VERDE
INTEIRO)» — atribuía ao FECHO um run que é do commit ANTERIOR; o fecho
propriamente dito (7b9d76c) fechou VERMELHO (STATE 302) e o VERDE final
da campanha é o run 165 (e8f373c). Ambos os ficheiros foram corrigidos
nesta FASE 15 para contar a cadeia EXACTA (6 runs, 4 vermelhos, o verde
final = e8f373c/50493447148).

## §9 AS CORRECÇÕES POR GRAVIDADE (resumo executivo)

| # | Problema | Gravidade | Estado |
|---|---|---|---|
| 1 | Play mode com a interface de edição sobre o jogo (§5) | Alta | CURADO (Kotlin-only) |
| 2 | Estado inicial: folha abre sozinha no telemóvel (3.1) | Alta | CURADO |
| 3 | Nível da consola nunca parseado — chips/cores/Debugger mortos | Alta funcional | CURADO |
| 4 | Breakpoints mediam a janela, não o corpo útil (3.2) | Média-Alta | CURADO |
| 5 | «Mais» cortado fora do ecrã a 360dp (3.3) | Média | CURADO |
| 6 | 4 alocações por frame no triângulo (3.4) | Média | CURADO |
| 7 | Amostras duplicadas/instáveis no histórico (3.5) | Média | CURADO |
| 8 | A 1.ª linha nova sumia após o «limpar vista» (3.6) | Média | CURADO |
| 9 | Alvos de toque <40dp em controlos novos | Média-baixa | CURADO (4 controlos) |

## §10 AS LIMITAÇÕES HONESTAS

1. **A validação VISUAL em ecrã real NÃO correu** (sem SDK/emulador na
   sandbox — a limitação estrutural de sempre). O que se aferiu: código
   (leitura completa), comportamento EXECUTÁVEL da engine (testes C++),
   estrutura (gates), aritmética (tabela de larguras), e a compilação
   Kotlin acontece no job build-release do CI (o run desta fase — ver o
   STATE). As capturas/logcat em ecrã são do dono (o procedimento
   reproduzível: instalar o APK assinado do CI, adb logcat -s
   ILLUSION/OVERLAY e ver `classe:`/`play: apresentação exclusiva`/
   `insets[raiz]` — o Realme C33, Android 13, 4GB é o alvo).
2. Os «testes de largura» (320–840dp) são a aritmética espelhada no
   gate + a fórmula aferida no .kt — SEM Compose runtime não há teste de
   layout renderizado; a rotação/teclado em runtime ficam para o ecrã
   real do dono (a instrumentação loga a troca de classe).
3. O fps da curva continua MEDIÇÃO DO LADO DA UI (por poll, 10 Hz) —
   não é instrumentação da engine (a nota do painel diz-no).

## §11 O QUE FICA ABERTO (declarado, não inventado)

- Os 32dp herdados da 1.2.0 na ViewportToolbar (play/gizmos da barra
  flutuante) — pré-existentes ao redesign; subir para 40dp muda a
  densidade visual de uma barra que o dono já viu a funcionar — fica
  como dívida EXPLÍCITA de tokes, decisão do dono.
- O `consoleClear` na ENGINE e o `consoleFetch` além do tail de 200 (a
  bridge de hoje é só-leitura sobre o log) — extensões aditivas futuras.
- A timeline de keyframes (Etapa 5 do ROADMAP — sem sistema fingido).
- O pin do dono no C33 real (o logcat desta fase tem as linhas novas:
  `play:` e `classe:` pós-insets).

## §12 A ENTREGA

A entrega desta FASE 15 considera-se concluída por: problemas
comprovados corrigidos com evidência (§3–§5), testes de regressão
executados e verdes (1517/0), a bateria de mutações a morder (10/10),
os gates verdes, a bridge INTACTA (nenhum comando novo — zero mudanças
C++), as funcionalidades anteriores disponíveis (a suíte inteira +
c33-virtual no CI), o Play Mode investigado e documentado (§5), e as
afirmações sem evidência RECONCILIADAS (§8). **O CI FINAL: o run
168/50505108922 do `97067d6` — os 4 jobs VERDES na mesma ronda (o
APK arm64 assinado incluído: o Kotlin das curas COMPILOU e montou;** os
símbolos ANativeActivity_onCreate/android_main/JNI verificados no .so).
Commits pequenos e descritivos na branch de trabalho
(f47d073→fc5b177→f5bc1a3→5168c30→97067d6); SEM merge para main.

— a auditoria fecha; o que ficou aferido está posto a ferros e o que
não pôde correr está dito por extenso.
