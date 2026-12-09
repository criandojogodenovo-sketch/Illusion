# CHANGELOG.md — o registo da era ILLUSION

> Este changelog abre com a era ILLUSION (a migração do repo e o que
> vem depois). O histórico COMPLETO por versão da era G.One VV vive
> onde sempre viveu: `docs/DIARIO.md`, `docs/RELATORIO-*.md` e
> `docs/arquivo/` — nada disso foi reescrito. As convenções de
> verdade da casa seguem: nada de apresentar planeado como feito; o
> estado por sistema vive no STATE.md e o plano no
> docs/ROADMAP-ILUSION.md.

## [ILLUSION-1.2.28] — o HOTFIX do boot: o caminho crítico volta à 1.2.25 + as camadas estacionadas

**Identidade da build: versionCode 191 · versionName '1.2.28'** (o gate
R-015 afere o par). **HOTFIX com prioridade absoluta (a parte B — o
Play em janela sobreposta + os painéis — só arranca depois desta
release testada no C33)** — o print do dono (C33 1.2.27/190): o boot
para DEPOIS do áudio (a última linha «áudio oboe ATIVO»; nunca chega ao
BOOT 6/6 nem diz FALHOU; a viewport preta; duas aberturas no MESMO
ponto; a 1.2.25 arrancava — REGRESSÃO da 1.2.26/1.2.27). A CAUSA NÃO FOI
PROVADA em leitura (a auditoria completa no RELATORIO-1.2.28.md §1: a
ÚNICA instrução nova entre o áudio e a cena era o `publishBootState` a
tomar o MUTEX DA BRIDGE na thread da engine; antes dele, o init das 3
camadas no driver GE8320). A CURA (defensiva por desenho — remove TODOS
os candidatos do caminho): **(1) O CAMINHO CRÍTICO VOLTA À 1.2.25** —
o watchdog (TERM+INIT sintético), a sonda glcaps, o anel EngineLoopDiag
(ficheiro apagado) e o publishBootState/publishBootNow SAEM; o poll
volta a `ALooper_pollAll(g_ready ? 0 : -1)`; **(2) O DIAGNÓSTICO
PASSIVO** — o platform/BootTrace.h/.cpp: os átomicos step/fail/frames
(zero lock na engine) + o **boot-trace.txt** com fwrite+fflush por
passo (um único escritor; a verdade sobrevive a um crash a meio do
passo seguinte) + os marcadores BOOT n/N de sempre; o snapshot MÍNIMO
do boot nasce na THREAD DO POLL (a UI mantém o boot visível SEM a
engine tomar um único mutex); **(3) AS CAMADAS ESTACIONADAS** — a
Água/Vegetação/Corda fora do boot, do registo GL e do menu «Criar TIC»
(o core/Parked.h é o interruptor; as tabelas V.ONI, os virtuals e os
serializers INTACTOS; as cenas antigas carregam sem crash e a Consola
avisa «componente estacionado»); **(4) A UI** — o cabeçalho quebra em 2
LINHAS com o motivo completo, a Consola ganha o chão das 6 linhas
(dockClamp console=204dp no C33) e a pega do dock fica visível (12dp).
Provas: suite 1533 OK (a ambiental R-039 do disco; o CI arbitra) ·
c33_virtual 1323/0 (a FASE 1.2.28: o boot chega a g_ready com as 3
camadas estacionadas) · mutações M-28a/b/c vermelho→verde · TODOS os
gates VERDES · o push do ramo DISPARA o CI (runs 114/115 — provado).
**NÃO VERIFICADO no C33** — a lista §6 do RELATORIO-1.2.28.md é a do
dono (o cabeçalho, a Consola filtrada por «boot» e o boot-trace.txt).

## [ILLUSION-1.2.27] — o HOTFIX do boot: a engine arranca sempre que pode e, quando não pode, diz porquê

**Identidade da build: versionCode 190 · versionName '1.2.27'** (o gate
R-015 afere o par). **HOTFIX com prioridade absoluta (os blocos 2..7
SUSPENSOS até a 1.2.26 estar resolvida no C33)** — o print do dono
(C33 1.2.26/189): «a engine nunca chega a arrancar» (o cabeçalho preso
no «a engine a arrancar…», fps «—», «Criar TIC: 0 tipos», a Hierarquia
«Cena vazia», a viewport preta; a 1.2.25 arrancava — REGRESSÃO da
1.2.26). A auditoria com ficheiro:linha (provado por leitura; o
comportamento do GE8320 fica NÃO VERIFICADO sem o aparelho):
**(1) O GATILHO DO SINTOMA** — o snapshot da bridge só é publicado no
`frameTick`, que NUNCA corre sem `g_ready` (o `continue` do loop):
boot falhado = UI cega no «a arrancar…» para sempre (o catálogo «0
tipos» e a «Cena vazia» são o snapshot VAZIO, não a engine parada a
mentir); **(2) O CICLO INFINITO** — o watchdog da 1.2.26 não tinha
TETO: um boot persistentemente falhado = TERM+INIT sintético a cada
0.5 s PARA SEMPRE com a janela viva (a thread da engine NUNCA morta —
casa com o print); **(3) as 3 camadas novas não abortavam o boot por
RETORNO (o `continue` já existia) mas são o trabalho novo no caminho
crítico do arranque** — um crash/hang do driver dentro delas casa com
o sintoma. **A CURA (R-085)**: as camadas `ropes`/`agua`/`vegetacao`
NUNCA-FATAIS (o flag `fatal` — só o renderer aborta; registadas
`optional=true` no gestor) + o TETO do watchdog (**2 retries e o erro
ESTÁVEL** — o INIT REAL do sistema recomeça o orçamento) + o BOOT
VISÍVEL (**`bridge::publishBootState`**: o snapshot MÍNIMO publicado
nas mudanças do arranque enquanto !g_ready — o passo, o MOTIVO, as
retries e o TAIL da consola; o campo `boot` no snapshot completo; o
Kotlin `BootState` + `bootStalled` (o relógio de 5 s sem tick) e a
linha do projeto que diz «engine: falhou no passo X — ver a Consola»)
+ os MARCADORES **`BOOT n/N nome OK|FALHOU(motivo)`** no engine.log
(o separador Consola lê-os: um print do dono mostra o ponto EXATO).
**PROVAS**: o injetor por NEEDLE do glstub (`failShaderSourceNeedle`
— a falha cirúrgica de UMA camada: «uHalf»/«aPlant»/«uCol»), o pin
wiring1227 (o boot com a água morta TERMINA g_ready no caminho REAL),
a FASE 1.2.27 do c33_virtual (cada camada morta sozinha + o teto com
erro estável + o snapshot mínimo com o motivo + a ressuscitação) + a
sentinela R-085 + a AUDITORIA dos testes que normalizam estados
partidos (o ramo `else` da FASE 1.2.20 que aceitava «sem renderer»
como PASS morreu — virou exigência do renderer VIVO). **NÃO
VERIFICADO no ecrã real** (a lista §7 do RELATORIO-1.2.27.md — o dono
testa: arrancar, abrir a Consola, criar um TIC, mandar o print).

## [ILLUSION-1.2.26] — a estabilidade: os renderers no boot + o watchdog do «colar» (o Bloco 1 do objetivo único)

**Identidade da build: versionCode 189 · versionName '1.2.26'** (o gate
R-015 afere o par). **O BLOCO 1 — ESTABILIDADE (prioridade absoluta): a
água, a corda e a vegetação VISÍVEIS no C33 + o fim do travamento do
motor.** (1) **A CAUSA RAIZ PROVADA (ficheiro:linha)**: as camadas
`ropes`/`agua`/`vegetacao` estavam REGISTADAS no GLResourceManager mas
FALTAVAM na `bootLayers` do INIT_WINDOW — num arranque normal o init
delas NUNCA corria (só uma perda de contexto as criaria) e o C33 via «o
renderizador não inicializou» com o TIC vivo na Hierarquia. ENTRAM no
boot (R-084). Os shaders já eram GE8320-safe (highp int/float desde a
1.2.9 — a auditoria da 1.2.26 refuta a hipótese do MEDIUMP para os
três). (2) **O FALLBACK SIMPLES GARANTIDO**: um shader da água/vegetação
que falhe NÃO é água invisível — é a versão cor+alpha (sem Fresnel, sem
vento, sem hash) + o AVISO na Consola (elog) + o draw CONTINUA (o
injetor `failShaderCompileCalls` do stub afervela o caminho SEM device).
(3) **O FIM DO «COLAR»**: um boot que falha a meio adormecia no
`ALooper_pollAll(-1)` PARA SEME (o Android não re-envia o INIT; a janela
do Dialog Compose seguia viva — «botões respondem, viewport não»; o dono
curava «saindo e voltando a entrar»). AGORA: o watchdog do boot (a
decisão PURA `bootWatchdogDue` + o ciclo TERM+INIT SINTÉTICO
`bootWatchdogRun` — o «sair e voltar a entrar» AUTOMÁTICO, 0.5 s entre
tentativas, o passo falhado no log). (4) **O DUMP ALARGADO**: o anel dos
últimos 20 EVENTOS do motor + a linha «loop:» (ready/frames/renderMode/
play/pausa/boot/retries — platform/EngineLoopDiag.h NOVO) via sonda da
bridge — o dump do detector (PerfMonitor) passa a dizer O QUE a thread
esperava e DISTINGUE o fundo do Android (ready=0 boot=ok) do bloqueio
real; o grito «MOTOR PARADO» leva a linha «loop:» consigo. (5) **A
CONSOLA diz o NASCER dos renderers** (os «pronto» no engine.log) + a
linha glcaps por INIT (renderer/GL/GLSL/precisões) + a NOTA da linha
positiva da vegetação («512 plantas» — as instâncias reais contadas).
**Provas**: a FASE 1.2.26 do c33_virtual (1326 checks VERDE: os
renderers no boot pelo ciclo REAL, os 8 modos de render — 50..200%,
-1080/-1440 — com/sem seleção em editor e Play sem parar o tick, o
«colar» REPRODUZIDO com o injetor do eglstub e CURADO pelo watchdog, a
distinção fundo≠bloqueio) + 5 pins (test_estabilidade1226.cpp) + a
sentinela R-084 + as mutações M-1/M-Ea/M-Eb COLADAS (RELATORIO-1.2.26).
**NÃO VERIFICADO no C33 real** (sem aparelho: o comportamento do DRIVER
GE8320 com o modo 200 e o visual das ondas são do dono — a lista «o que
testar» no RELATORIO §7).

## [ILLUSION-1.2.25] — o adendo V.ONI: a reflexão — a linguagem lê e escreve a TABELA do Inspector (o Bloco F dos prints 1.2.19)

**Identidade da build: versionCode 188 · versionName '1.2.25'** (o gate
R-015 afere o par). O **Bloco F da fase dos prints do C33 1.2.19 + o
adendo V.ONI**: a V.ONI é a linguagem ÚNICA — tudo o que o Inspector
edita, o script lê e escreve PELA MESMA TABELA. (1) **A REFLEXÃO
(editor-bridge/VoniReflect.h/.cpp NOVO)**: o `tic.COMPONENTE.campo` e
o `tic.COMPONENTE.campo=valor` resolvem pela tabela `ComponentProps`
(a fonte única da 1.2.13 — os nomes são os do registo: AguaComp,
AudioPlayer, Control…; os campos os MESMOS ids do setComponentProp; a
defesa é a do `pd.write` de sempre COM o `afterSet`; o
`componentByName` MUDA-SE para a tabela — a bridge e a V.ONI partilham
o MESMO caminho). Os TIPOS: Num→Num · Bool→Bool · Str/Choice/Asset→Txt
(o id canónico) · Vec3→Vec3 (o `.x/.y/.z` da cadeia segue) ·
**RGBA→Texto "r,g,b,a"** (a linguagem não tem Vec4 — um Vec3 MUDARIA o
alfa em silêncio: RECUSADO). (2) **OS HOOKS (o padrão da casa)**: o
`EngineHost` ganha `CompPropGet/SetFn` + `CompAttachFn` NO FIM do
construtor (append-only); o `VoniSystem` ganha `setCompPropFns`/
`setCompAttachFn`; o main instala os adaptadores + o `attachComponentToTic`
(o NÚCLEO do attach EXTRAÍDO do op da bridge — UMA só defesa) +
`markSnapshotDirty` (a UI vê no MESMO frame). (3) **O COMANDO
`attach("tic", "Componente")`**: monta um componente pelo registo da
engine (o attachable/requires do CompMeta; a recusa honesta ENSINA) —
o virtual NO FIM da vtable (a lição ABI). (4) **O REGISTO**: as
entradas «propriedades de componente» e «attach» NO FIM do kEntries
com Docs — e a `VONI_referencia.md` + `llms-full.txt` REGENERADAS (a
bijeção R-013 byte a byte). (5) **A AUDITORIA DO ALINHAMENTO** (o
RELATORIO-1.2.25.md §1-§2): as DOIS tabelas — o que o C++ clássico tem
que o Kotlin não tem (o achado: AS DOCS DA V.ONI com pesquisa são só
do C++ — o próximo bloco com o CONTINUAR do dono) e a cobertura V.ONI
da bridge (tudo verde menos o detach e o criar-elementos-de-UI —
dívida declarada). (6) **PROVAS**: 7 pins NOVOS
(test_voni_reflexao.cpp: a escrita/leitura Num · o Bool e a ESCOLHA ·
o `.x` do Vec3 · o RGBA como Texto nos DOIS sentidos com o Vec3
RECUSADO · os 4 erros que ensinam · o attach + o duplicado recusado ·
o MESMO caminho da bridge com o afterSet (o clamp 5→2)) + a FASE
1.2.25 do c33_virtual (3 checks pelo caminho REAL: em Play o script
ESCREVE 0.5 · o attach MONTA · o bus lê «efeitos» pelo export) ·
suite 1528 (1527 OK + a ambiental de sempre).

## [ILLUSION-1.2.24] — os nomes ingleses + os aliases históricos (o Bloco E dos prints 1.2.19)

**Identidade da build: versionCode 187 · versionName '1.2.24'** (o gate
R-015 afere o par). O **Bloco E da fase dos prints do C33 1.2.19** (o
pedido: «os TICs novos com nomes em inglês» sem partir os projectos
antigos). (1) **OS NOMES (core/Presets.cpp)**: os CINCO presets PT
nascem EN — Terrain/Rope/Water/Vegetation/Dialog (os KINDS e a ORDEM
das enums INTACTOS: a ABI de sempre; os que já eram EN seguem byte a
byte; a FONTE ÚNICA continua a ser o `presetName`). (2) **OS ALIASES
(platform/main.cpp)**: os nomes PT de 1.2.8..1.2.12 viram ALIASES de
compatibilidade no `createTic` — o comando antigo continua a CRIAR o
MESMO kind e o TIC nasce com o nome novo (com o sufixo de unicidade
«Water.001» se já existir); os projectos, scripts e tests antigos não
partem (o nome do TIC é TEXTO LIVRE no .goni — o velho «Agua» abre
«Agua»). (3) **O MENU «+» E O CATÁLOGO**: a fila publica os nomes
novos NA MESMA ORDEM (o índice é o contrato) e o catálogo da bridge
segue o `presetName` — a UI inteira fala a língua da engine; os labels
PT dos COMPONENTES no Inspector («Corda», «Terreno») SEGUEM (o pedido
era dos TICs). (4) **A HONESTIDADE**: os comentários do switch de
presets e os LOGI dizem o nome REAL que nasce («TIC Terrain criado ·
1.2.24: era «Terreno»»). (5) **PROVAS**: o pin
`preset_1224_os_cinco_nomes_ingles` (os CINCO EN · os que já eram EN ·
a ORDEM 13/17/18/19/20) + a FASE 1.2.24 do c33_virtual (5 checks pelo
caminho REAL da bridge: o nome novo cria · o alias cria «Water.001» ·
o catálogo publica os novos e o PT SAIU · a limpeza) + os tests
antigos atualizados (`terrain_preset`, `agua_veg_os_presets_do_menu`,
as FASEs 1.2.12/1.2.14/1.2.20 com os `find` pelos nomes novos).

## [ILLUSION-1.2.23] — a janela de áudio: o MESMO corpo em GRANDE (o Bloco D dos prints 1.2.19)

**Identidade da build: versionCode 186 · versionName '1.2.23'** (o gate
R-015 afere o par). O **Bloco D da fase dos prints do C33 1.2.19** (o
pedido: «o áudio sem janela própria» — a ala do dock mostrava os clipes
espremidos na altura ~35% do corpo). (1) **O COMPONENTE JÁ VIVIA NO
INSPECTOR** (a verificação honesta do print): o `AudioPlayer` está na
tabela de reflexão desde a 1.2.13 (clip · volume · pitch · loop ·
autoplay · posicional · raio interno/externo · barramento — o R-078
afere o trio publicação↔escrita↔serializer; a FASE do c33_virtual
confirma a ESCOLHA do barramento no Inspector) — o que FALTAVA era a
JANELA. (2) **A JANELA DE ÁUDIO**: o `WorkspaceWindow.AUDIO` NOVO no
enum (a MESMA medida da Animação: `min(900, 92%)` × `maxH` — o
orçamento partilhado da `workspaceSize`) + o botão de ABRIR (o ícone
resize · a dica «Abrir a janela de áudio») na cabeceira da aba Áudio do
dock + a janela flutuante com o MESMO `AudioTabBody` em GRANDE (clipes
· import · pré-escuta · misturador · 3D — zero lógica nova, o corpo
faz o scroll no espaço que o dock não dá) e a cabeça com o fecho.
(3) **PROVAS**: o `EditorHeightBudgetTest` (JVM, no CI pelo
`test_overlay_diag.sh`) — o AUDIO entra nos DOIS loops do enum (a
altura 288f no C33 · os limites em combinações arbitrárias) + o pin da
largura `500..900`; o comentário desatualizado «as duas que ficaram»
corrigido (Animação, Inspector e Áudio); a varredura de IMPORTS da
lição 1.2.22 cumpre-se (todos os símbolos do diff conferidos — o
`HubIconButton` importado · os ícones/tokens do MESMO pacote).

## [ILLUSION-1.2.22] — os widgets de valor + o canva do dono: Slider, Toggle e Barra de vida ENTRAM (o Bloco C dos prints 1.2.19)

**Identidade da build: versionCode 185 · versionName '1.2.22'** (o gate
R-015 afere o par). O **Bloco C da fase dos prints do C33 1.2.19** (o
pedido: «Slider, Toggle, Barra de vida: em breve» + «os botões
Renomear/Duplicar/Apagar dobram em 3 linhas» + «sem controlos de
escala/rotação» + «não dá para editar o texto da label, só o nome da
camada»). (1) **OS WIDGETS DE VALOR (a engine)**: os kinds
Slider/Toggle/HealthBar NO FIM das enums (UiElement 11..13 · Control
12..14 — a ABI da casa; o mapeamento EXPLÍCITO no setKind) + o payload
`vmin/vmax/value` NO FIM do struct (só serializa != default — os .goni
antigos byte a byte) + o DRAW em QUADS da casa (o trilho/a pill/a barra
com a BRASA do tema — zero shaders novos) + o PLAY: o
`feedValueWidgets` NOVO (o slider arrasta com o valor =
vmin+fração×span CLAMPada; o toggle alterna no RELEASE NO MESMO TIC — o
protocolo do botão; o z-order pelo hitTestUiTree: um toggle/botão POR
CIMA de um slider recebe o toque — o topo ganha) + os props
vmin/vmax/valor na TABELA de reflexão (28→31 · o R-078 com os três
troços ligados). (2) **O CANVA (a aba UI)**: a PALETA ganha os TRÊS (a
fila «em breve» MORRE) + a secção PROPRIEDADES do selecionado (os
numéricos x/y/w/h/rot + vmin/vmax/valor + O TEXTO editável — o print do
dono morre) + a PEGA DE ROTAÇÃO no canvas (o círculo acima do
topo-centro; o corpo GIRA desenhado com o MESMO pivô da engine) + os
botões da camada em ÍCONES (rename/copy/trash — UMA linha de 40dp, o
rótulo no contentDescription) + A CURA do bug latente do hit-test (o
ox/oy do centrado do palco era IGNORADO — os toques caíam deslocados
quando o palco não enche a largura). (3) **PROVAS**: 5 pins NOVOS
(test_widgets1222.cpp: os kinds/espelho/nomes/defaults · o serializer
com o round-trip e o byte-a-byte · o slider em Play (o drag, o clamp, o
span-zero, o fora) · o toggle (o ciclo 0↔1, o dedo-que-sai NÃO dispara)
· o draw dos três com os QUADS EXATOS da brasa) · a FASE 1.2.22 do
c33_virtual (24 checks: a criação pela bridge com os rects default · as
props pela tabela (vmax=2/valor=0.75 escrevem E lêem) · o .goni
transporta e REABRE · o drag do slider em Play escreve 1.5 · o tap do
toggle liga/desliga · a limpeza) · suite 1520 (1519 OK + a ambiental de
sempre) · c33_virtual 1286/0 · TODOS os gates VERDES (docs_lint ·
docs_lint_state · R-078 151 · gmesh · ui_vocab · theme_hex · hierarchy
· D20 · jni_parity · projects_ui · overlay ×2 · reload · glyph ·
check_main · link_parity · scope · release-identity 1.2.22/185) ·
docs/RELATORIO-1.2.22.md.

## [ILLUSION-1.2.21] — o layout do C33: a toolbar recolhível + o dock que cabe (o Bloco B dos prints 1.2.19)

**Identidade da build: versionCode 184 · versionName '1.2.21'** (o gate
R-015 afere o par). O **Bloco B da fase dos prints do C33 1.2.19** (o
pedido: «a barra de topo e a toolbar do viewport são altas; o fundo da
viewport fica cortado; Animação/Assets/Áudio mostram 1-2 linhas; o texto
da pesquisa do hub fica cortado»). (1) **A TOOLBAR DO VIEWPORT COMPACTA
E RECOLHÍVEL**: os paddings descem (50→44dp; os alvos de 40dp seguem) e
o chevron DOBRA a fila numa pílula de um botão (o estado saveable no
`EditorLayoutState.viewportToolsOpen` NOVO — o alto da viewport volta ao
dono); a barra de topo JÁ cumpre o ≤48dp (46dp, aferido). (2) **O DOCK
QUE CABE**: a `dockClamp(bodyDp, screenDp)` PURA NOVA (EditorHeightBudget)
— o TETO 50% do corpo PARA TODOS os separadores (o antigo ~35% do corpo
dava ~102dp no C33 e a fila+pega comiam 40dp → 1-2 LINHAS de conteúdo,
o print) e o CHÃO ≥35% do ECRÃ ÚTIL (no C33 126dp ≈ 4+ linhas; cede ao
invariante da viewport nos ecrãs muito baixos); pins NOVOS no
EditorHeightBudgetTest (o caso C33 exato 126..146dp · a gama real · as
defesas arbitrárias). (3) **A PESQUISA DO HUB SEM CORTE**: o
OutlinedTextField MATERIAL em 40dp recadava o texto (o mínimo interno
~56dp) — o campo COMPACTO da casa (o BasicTextField + a lupa + o
placeholder + o vidro próprios). (4) **SEM RÓTULOS DOBRADOS**: o
MiniTabRow com maxLines=1. 100% camada Compose (o molde da 1.2.17 —
zero pins C++; a suite 1.2.20 intacta) · o kotlinc local: o diff do
CONJUNTO de erros SÓ a troca dos ruídos do classpath (BasicTextField↔
OutlinedTextField) · TODOS os gates VERDES · docs/RELATORIO-1.2.21.md.

## [ILLUSION-1.2.20] — o nascimento à frente da câmara + o corpo do NPC + a linha positiva (o Bloco A dos prints 1.2.19)

**Identidade da build: versionCode 183 · versionName '1.2.20'** (o gate
R-015 afere o par). O **Bloco A da fase dos prints do C33 1.2.19** (o
pedido: «Água, Vegetação e NPC aparecem na Hierarquia, draws 0, nada se
vê»). (1) **O NASCIMENTO À FRENTE DA CÂMERA**: o `createTicFromPreset`
ganha o `birthPos` OPCIONAL — o XZ do alvo da órbita (alinhado ao snap
da barra), o Y de sempre do preset; `nullptr` = a origem byte a byte
(o populateStarter e os pins antigos intactos); os singletons
(WorldEnvironment/Wind) ficam sempre na origem. (2) **O CORPO DO NPC**:
o preset ganha o MeshRenderer do cubo (o MESMO contrato visual do
PlayerBody3D — antes era Transform+NpcComp+Collider SEM nada a desenhar:
o «draws 0» era BY DESIGN). (3) **A LINHA POSITIVA**: o `reportDrawn`
NOVO no DrawDiag loga o par honesto na Consola — o que o passe FEZ
(draws/vértices/pos/escala) ao lado da linha do motivo (edge-triggered:
1× por nascimento/recuperação; um motivo novo apaga-a e a recuperação
re-loga); os motivos da pegada ZERO e da densidade×raio ganham OS
VALORES (escala/pos/densidade/raio). (4) **A LIÇÃO R-076 COLADA**:
`precision highp int` no FS do Material PBR (usa ints:
uSplat/uAlphaMode/uTwoSided/uAuthoredLightState), das partículas e do
base+SDF do Renderer (defesa); o `firstDrawGlCheck` ganha o sinal
POSITIVO («correu limpo — glGetError OK»). 4 pins + FASE 1.2.20 do
c33_virtual (10 checks) · suite 1515 (1514 OK + a ambiental de sempre)
· c33_virtual 1262/0 · docs/RELATORIO-1.2.20.md.

## [ILLUSION-1.2.12..1.2.19] — a FASE DE PARIDADE E REPARAÇÃO (os prints do C33 1.2.9, blocos A..H)

**A fila fechada da fase de paridade** (o detalhe por versão vive nos
`docs/RELATORIO-1.2.1{2..9}.md` e no STATE.md §0 — o índice denso):
**1.2.12** (vc 175) os Diálogos e os NPCs (DialogComp + o painel em
Play + o NpcComp + a aba Diálogos + R-083) · **1.2.13** (vc 176) a
tabela de reflexão do Inspector (ComponentProps — 23 componentes · 148
campos; publicar E escrever pela MESMA tabela; R-078 contra ela) ·
**1.2.14** (vc 177) o diagnóstico do «porquê não desenha» (DrawDiag
edge-triggered na Consola + a birthPose da corda FONTE ÚNICA) ·
**1.2.15** (vc 178) o ambiente implícito VERIFICADO ponta-a-ponta (o
«Ambiente» na Hierarquia, os 15 campos, o ciclo dia/noite em Play) ·
**1.2.16** (vc 179) o import da animação + o dock redimensionável
(animAttachGm + «Importar…» + a HDragHandle) · **1.2.17** (vc 180) o
dock Consola/Assets (o 7.º separador; as janelas flutuantes morrem) ·
**1.2.18** (vc 181) o seletor de cor (ColorMath.kt PURO + os 4 sliders
+ a ponte linear) · **1.2.19** (vc 182) o picker de assets + o
heightmap do terreno (assetAssign + terrainHeightmap + o FIX CI dos 2
imports Compose — a 1.ª build de APK verde com os blocos D–H); o H é o
ADR-012 (a chuva que aterra, PROPOSTA).

## [ILLUSION-1.2.11] — o Canva e a aba Áudio: a aba UI estilo Canva e o misturador persistido

**Identidade da build: versionCode 174 · versionName '1.2.11'** (o gate
R-015 afere o par). A **FASE 4 do dono** em duas frentes. (1) **A ABA
UI ESTILO CANVA** (`UiWorkspace.kt`, janela do molde do script): a
paleta com botão/texto/imagem/joystick **ponta a ponta** + painel/painel
de vidro/coluna/linha/menu/cartão/artigo/campo de texto/scroll («em
breve» honesto em slider/toggle/barra de vida); o canvas desenha pelos
rects **RESOLVIDOS** da engine (o novo snapshot `uiTree` — âncoras +
safe-area + containers; o Kotlin NUNCA replica as fórmulas; a altura
viaja como "ht" porque o "h" é o handle); o arrasto/redimensiona pelo
`setComponentProp` com snap 8px local; o joystick/acao2 arrastam pelas
frações do TouchControls; as **CAMADAS** (z-order topo-primeiro + o olho
+ rename/duplicar/apagar) e o **PINCEL DE ESTILO** (copiar/aplicar
cor/opacidade/letra/estilo); o **Control ficou PUBLICADO EDITÁVEL pela
bridge** (o espelho do Inspector C++ com a whitelist aferrada às MESMAS
clamps — o padrão R-078; sentinela **R-082**). (2) **A ABA ÁUDIO**
(`AudioTab.kt`, o 5.º separador do dock): os clipes do catálogo com
pré-escuta (a voz única pela bridge) + o IMPORT .wav/.ogg/.mp3 (o MESMO
fsImport) + o **MISTURADOR de 3 barramentos** (Música/Efeitos/
Interface) **PERSISTIDO no project.goni `settings.audio`** (o objeto
aberto do F5-A; grava e REABRE aplicado — sentinela **R-081**) + o 3D
distância mín/máx + o barramento por TIC + atribuir o clip. A engine
ganhou os **barramentos no AudioEngine** (o ganho por voz no mix;
default 1 = byte a byte; o `AudioPlayer.bus` no .goni só != Efeitos), o
**playSound com o 4.º argumento de barramento** e o **uiPressed()**
à V.ONI (o anel dos presses no Play; a leitura CONSOME 1× — o contrato
do hit; o host velho morre com o erro claro). 7 pins
(test_canva_audio1211.cpp) + a FASE 1.2.11 do c33_virtual (21 checks: o
clique no botão ACORDA o anel; o misturador grava e reabre aplicado) +
M-Ca/M-Cb coladas no RELATORIO-1.2.11.md §4 · STATE 296/CODEMAP 397 ·
vc 174/1.2.11.

## [ILLUSION-1.2.10] — estabilidade + visual: o travamento morto, os tokens do dono, o céu implícito

**Identidade da build: versionCode 173 · versionName '1.2.10'** (o gate
R-015 afere o par). A **FASE 3 do dono** em três frentes. (1)
**ESTABILIDADE**: o I/O `content://` SAIU da thread do tick — o worker
**«goni-io»** (`platform/SafDispatch.h`) executa TODO o SafIo com
**espera limitada a 3 s** (erro claro que diz o prazo e o op),
**resultado por fila** com descarte honesto do tardio (o fd fecha),
**disjuntor** de 5 s (fail-fast no chamador — o custo total de um
provider morto é UM prazo) e **instrumentação >100 ms** + contadores no
probe do detector de travamento; o `SafStorage` ganha mutex recursivo
(a corrida tick↔workers do rangeMu documentada); sentinela **R-080**
com M-80A/B coladas. (2) **VISUAL**: a escada de tokens vira a família
**AZUL-ESCURA** dos 2 mockups (borda fina, cantos pequenos, eléctrico)
+ `IllusionPanels.kt` (PanelShell/CollapsibleSection/MiniTabRow); o
**HUB** de barra lateral (Projetos/Instalar/Definições/Ajuda; olho
pequeno estático; pesquisa; «há X horas» + caminho por linha; rodapé
com a versão; SEM fundo animado — o EyeBackground desliga-se) e o
**EDITOR** com o dock inferior de separadores (Consola/Definições do
Projeto/Desempenho/Animação, recolhível), o **Inspector em secções**
(Visibilidade/componentes/Material/Transform — os 114 campos do R-078
intactos) e a toolbar do mockup (**Seleccionar** = modo 3 com o gizmo
off; **Grelha** = `setViewportLayer` session-only; Câmara (repor);
Perspectiva desactivada «em breve» — a engine não tem câmara de editor
ortográfica). (3) **GAMEPLAY-VISUAL**: o **WorldEnvironment IMPLÍCITO
EDITÁVEL** (o starter VAZIO nasce com o TIC «Ambiente»; projectos
antigos byte a byte), o **gizmo da câmara 24/12dp com alvos de toque
≥40dp** (preview 56..144dp; dump D20 regenerado a 2,86%/3,67% — pins
≤4%/≤6% respeitados), o **pin do addKey «só no canal escolhido»** e a
**Animação compacta** no dock inferior. 8 pins + 25 checks da FASE
1.2.10 + 3 do skybox; c33_virtual **1150/0**; TODOS os gates verdes
(o projects_ui e o overlay_layout aferram o CONTRATO NOVO do hub).

## [ILLUSION-1.2.9] — a água simples e a vegetação: a onda, a flutuação e o plantio

**Identidade da build: versionCode 172 · versionName '1.2.9'** (o gate
R-015 afere o par). O **TIC Água** (ADR-006, o nível SIMPLES): o
`AguaComp` (registry id 21) com a pegada |escala| XZ do TIC — a «box
achatada» da auditoria — e as **2 ondas seno** no vertex shader no
padrão **uWind×t** (a fase VIAJA na direção do vento; as constantes
λ 3.0/1.7 u e ω 1.6/2.7 rad/s vivem UMA vez em
`components/WaterComp.h` — a FONTE ÚNICA `agua::waveHeightAt` que o VS
replica LINHA A LINHA: **física e visual NUNCA divergem**). O
**Fresnel de 2 TERMOS** (o Schlick F0=0.02; o TERMO DO CÉU lendo o
gradiente horizonte/zénite do raio refletido e o TERMO DO SOL o
especular — tudo do SkyRenderer, SEM render target extra — a decisão
do ADR) + o **alpha por distância** (a «profundidade falsa» honesta) +
a **cor/transparência/altura de onda no Inspector** (defaults
byte-compat: só não-default grava no .goni). A **FLUTUAÇÃO** do Rigid
no tick da física (o empuxo ∝ submersão + damping vertical + arrasto
horizontal — constantes ESTIMATIVAS a calibrar no C33, como manda a
auditoria) lendo a MESMA fórmula com o MESMO relógio (`windTime` — um
vento só, uma água só; fora da pegada = byte a byte). A **VEGETAÇÃO**:
o `VegetationComp` (id 22) com capim/arbusto/árvore — o **plantio
DETERMINÍSTICO por semente** (distribuição UNIFORME no disco do raio;
a altura vem do terreno ATIVO) com o **TETO de 512 plantas/TIC**, o
render **INSTANCIADO** (1 `glDrawArraysInstanced` por TIC — o molde
das partículas) de quads **billboard** com o **VENTO do CAMPO no VS
escalado pelo PERFIL** (capim/arbusto→folha; árvore→árvore — a tabela
`kWindProfiles` da 1.2.8; a raiz FICA plantada) e o desenho PROCEDURAL
por tipo no FS com discard (o MASK no passe opaco — sem asset novo).
A plantação por **Inspector** (tipo/raio/densidade/semente); o PINCEL
no terreno **ADIADO** (a máquina Sculpt é campanha própria — ADR-006).
O **aguaAltura(x?, z?)** à V.ONI (a superfície da MESMA fórmula; sem
água: 0 — o silêncio; o virtual NO FIM da interface + a referência
REGENERADA). Os presets «Água»/«Vegetação» no «+» (kinds 18/19 NO
FIM; o menu 3D passa a 18 itens). O custo MEDIDO no hospedeiro
(waveHeightAt 12.4 ns; vegPlant 3.8 µs/frame a 503; o tick +1.84 µs
com 40 a flutuar) + os DrawStats por draw (a água default 384
índices/1 draw; a vegetação 2048 vértices/1 draw) — o FPS do C33 é a
lista §7 do RELATORIO-1.2.9.md. **18 pins + M-Aa/Ab/Ac/Va/Vb** + os
recalibrados (menu 18, registry 23, camadas 12, Count 20, R-060);
suite completa sem GONI_SKIP: **1464 OK** + a ambiental de sempre
(R-039); c33_virtual 1128/0; R-078 a 114 campos.

## [ILLUSION-1.2.8] — o vento e os perfis: o campo windAt, os perfis de física e a corda

**Identidade da build: versionCode 171 · versionName '1.2.8'** (o gate
R-015 afere o par). O **WindTIC vira CAMPO** (ADR-011): os campos
`gustStrength`/`gustFreq`/`noiseScale`/`noiseSpeed` (defaults 0 = o
vento global de sempre, **byte a byte**) e a FONTE ÚNICA
**`windAt(w, pos, t)`** — a rajada com **fase por lugar** (a cena nunca
oscila em uníssono) e o value-noise 3D de 2 oitavas cujo domínio
**VIAJA com o vento** (os rajudos atravessam a cena); o módulo vive no
trilho **[0, 2·strength]** (o ruído nunca inverte). **A MESMA fórmula no
shader das partículas** (o `uWind` morre como uniform; o VS calcula o
campo do vértice pela réplica linha a linha `windFieldGL` — o MESMO hash
e a MESMA ordem das contas; sem WindTIC: a F1 intacta). Os **perfis de
física** no BodyComp (a tabela `kWindProfiles`: **folha** abana ζ=0.5,
**árvore** balança suave, **bola** deriva devagar com a área π·r² real;
**nenhum** = o de sempre, byte a byte; `windp` serializa só não-default)
com o arrasto do Rigid que converge à velocidade do vento e o balanço do
Static na mola subamortecida (o PlaySnapshot mata o estado no fim do
Play). A **CORDA verlet** (um TIC Transform+RopeComp é o PREGO; 2..24
elos; restrições ×24; **bate** nos sólidos e no terreno; render **POR
LINHA** GL_LINES com depth — o 16.º preset do «+»). O **`windForce()`**
à V.ONI (o módulo no ponto ou no TIC dono; o relógio é o da física —
**um vento só**); a referência regenerada. 21 pins + as mutações
M-Va/Vb/Vc coladas. O detalhe no `docs/RELATORIO-1.2.8.md`.

## [ILLUSION-1.2.7] — os widgets de jogo: InputText (teclado in-app, escrita ao vivo) e ScrollVert

**Identidade da build: versionCode 170 · versionName '1.2.7'** (o gate
R-015 afere o par). O **ADR-005 P1 — o `InputText`**: o kind `inputtext`
na árvore de UI (os ids 0..9 intactos; o espelho `elem.kind` mapeado
EXPLÍCITO no `setKind`); em Play o toque no campo **FOCa** e abre o
**TECLADO IN-APP de sempre** (o `drawTextInput` purpose 19 — o MESMO
`keyboardLayout` do editor, uma só fonte de geometria); a escrita é **AO
VIVO** (`ui::inputTextSync` → `Control::writeInputText` → o hook
**`onInput`** que pode FILTRAR o texto in-place ou RECUSAR a tecla — o
buffer do teclado resincroniza pelo aceite); o **pre-claim do diálogo**
NUNCA rouba o dedo do joystick (o critério do ADR-005); a V.ONI lê e
escreve pela **prop `texto`** (a escrita passa pelo MESMO hook). O
**ADR-005 P2 — o `ScrollVert`**: o kind `scrollv` (os filhos dispostos
como o VBox com offset **−scroll**; o h é o VIEWPORT fixo — o conteúdo
pode ser 3×); o drag é a **máquina ScrollMath de sempre** (clamp severo +
o TAP < 12px RE-DESPACHADO à ação do botão filho — o protocolo «drag em
qualquer sítio = scroll, tap num item = ação»; o flick rápido com
press+move+release no MESMO frame não perde o arrasto — apanhado pelo
pin); o hit-test **CLIPA os filhos ao viewport** (a paridade draw/hit);
o thumb da casa à direita; o `.goni` transporta `scroll` só quando != 0.
9 pins (`tests/test_widgets127.cpp`). O detalhe no
`docs/RELATORIO-1.2.7.md`.

## [ILLUSION-1.2.6] — a FASE A/B: colisores próprios, restituição, eventos hit()/entered()/exited(), raycast(), factores de material e o 2.º botão

**Identidade da build: versionCode 169 · versionName '1.2.6'** (o gate
R-015 afere o par). O **componente `Collider`** (novo, no fim do
registry — ids intactos): caixa/esfera/cápsula/OBB com centro/tamanho/
raio/altura, `trigger` (overlap sem resposta física) e `mask` de
camadas (u8); **vários por TIC** (a lista `shapes`); o BodyComp passa a
USAR os colisores do TIC (o 1.º sólido é a forma do corpo; os extras
são alvos estáticos); **byte-compat**: sem Collider é o caminho de
sempre (o `.goni` antigo fica byte a byte — só grava não-defaults; o
pin `dump == dump(load(dump))`). A **restituição 0..1** no BodyComp
(default 0 = o de sempre; limiar anti-jitter de 1 u/s) com a bola a
quicar+assentar aferrada por pins. Os **triggers** geram **enter/exit
por diferença de conjunto** e os eventos chegam à V.ONI como as
**funções `hit(alvo?)` / `entered(alvo?)` / `exited(alvo?)`** (leitura
que CONSOME; o filtro por nome não consome o pendente de outro) e o
**`raycast(x,y,z,dx,dy,dz,dist?,mask?)`** devolve o NOME do TIC sólido
mais próximo (as entradas NO FIM da tabela — a bijeção do R-013; a
referência pública regenerada). Os **factores de material por TIC**
(metálico/rugosidade/emissivo → `DrawProps`; o gate `matfOn` por TIC;
TICs com factores saem do batch de instancing — a fusão é por
assinatura). O **2.º botão «acao2»** no TouchControls (a mesma máquina
de slots; 3 toques simultâneos aferrados; `action("acao2")` + as props
RTTI `acao`/`acao2` para a V.ONI ler). O **ADR-011** desenha o vento
como campo (`windAt` + perfis folha/árvore/corda/bola/água — o capim
só depois). 17 pins novos + a tabela R-078 alargada. O detalhe no
`docs/RELATORIO-1.2.6.md`.

## [ILLUSION-1.2.5] — os 10 ADRs + a V.ONI FASE 1: destroy(alvo) e som por script

A auditoria técnica dos 12 blocos vira **arquitetura**: 10 ADRs em
`docs/adr/` (física/colisões, tempo/interpolação, V.ONI, input, UI/áudio,
ambiente/água/vegetação, terreno/splines/estradas, gameplay/veículos/NPCs/
diálogos, modelagem/UV/rigging/animação, exportação/distribuição) — cada
um com o estado REAL (implementado/parcial/ausente/não verificado/
proposto) e critérios de aceitação por fase. A **FASE 1** implementa os
dois buracos essenciais da linguagem: **`destroy("alvo")`** — o
SOFT-destroy (`Scene::deactivate/revive`: o TIC sai do jogo sem perder o
slot nem os componentes; o `PlaySnapshot` ganhou `actives` e repõe ao
SAIR do Play — o sandbox continua honesto) — e **`playSound("audio/x.gi",
volume?, loop?)`/`stopSound()`** (as vozes ficam AGARRADAS à run:
`killVoices` em todos os fins de run — nunca ficam órfãs a tocar). A
referência pública regenerada do registo (R-013); 15 pins novos
(linguagem+motor); a **LIÇÃO ABI**: virtuals novos do `Host` SEMPRE no
FIM da vtable (o crash do 1.º build era ABI misto de `.o` velhos — a
mesma lição tc7/tc8 do 0.12-Z2-F4, agora escrita no `Voni.h`).
`IMPLEMENTATION_STATUS.md` (raiz) com as evidências; o detalhe no
`docs/RELATORIO-1.2.5.md`.

## [ILLUSION-1.2.4.4] — o travamento do C33: o stress de 200 apanha o bug do zumbi + o detector de travamento embutido

O dono: «o editor trava até sair e voltar a entrar, intermitente, com
TIC Player incluído». O **stress de 200** novo no c33_virtual
({criar,apagar,desfazer,refazer,selecionar}×200 com Player+luz+
WorldEnvironment pela bridge REAL, métricas a cada 20 passos) ficou
**VERMELHO na 1.ª run** e apanhou um bug REAL: o **redo de um apagar
nunca re-apagava** — o restore do lado vazio caía na «re-criação» e
nascia um **TIC zumbi "" por ciclo**, a cena enchia sem o dono criar
nada (o perfil do «colar»: tudo abranda até sair e voltar, que limpa os
zumbis). Fix PROVADO ×200: `snapIsTombstone` (o lado vazio APAGA nos
dois sentidos) + o undo guarda o handle re-criado — a 2.ª run VERDE,
1128 checks, refazer=200, fila=1, memória plana (a curva:
`stress-1.2.4.4-curva.png` + o CSV como artefacto do CI). O **detector
de travamento embutido**: tick do motor parado >1 s OU main bloqueada
>3 s grava `c33-last-freeze.txt` (a sonda da bridge NÃO BLOQUEANTE —
try_lock, held=true = mutex preso; a fila + o anel dos ÚLTIMOS 8
COMANDOS; memória; as stacks de TODAS as threads Java; as nativas de
/proc/self/task) e o **Hub mostra no arranque seguinte** com Copiar —
o mesmo ritual do capturador de crashes. Auditoria de bloqueios
PROVADA: sem ciclo de locks, sem espera sem timeout (a única ordem é
bridge→elog, acíclica; jobs = worker+join do terminado no frame
seguinte; ProjectSlot espera COM timeout). Importação PROVADA: corre na
thread da ENGINE (nunca na main), para `assets/` (.gmesh) e
`textures/` (.gtext; HDRI → `textures/hdri_*.png`). Interfaces: o C++
clássico e o overlay PARTILHAM `g_editor`/`g_scene` POR DESENHO (uma
fonte, o overlay só esconde o desenho). Secção Script: o buraco PROVADO
(recusa sem o componente) ganhou a porta — «Anexar componente Script»
no Inspector do Player e do TIC vazio. **NÃO CONFIRMADO**: que o zumbi
era O motor do travamento (o detector + o `stats.tics` do GoniPerf
decidem no device), bloqueio GL/EGL do driver, a duração real de
imports no C33. Gate **R-079** + mutações M-79A/M-79B.

## [ILLUSION-1.2.4.3] — a vigia do «colar» (GoniPerf) + a auditoria do Inspector fechada (gate R-078)

O dono: «a engine fica a colar até sair e voltar a entrar» — e
«campo que não grava deve avisar, nunca falhar em silêncio». A
primeira frente NÃO se declara curada: nasce a MEDIÇÃO que a decide
(tudo em runCatching, tag `GoniPerf`): o frame do MOTOR (o dt de cada
frameTick, publicado no objeto aditivo `perf` do snapshot — o
protocolo 2 mantém-se), o frame do COMPOSE (Choreographer), os
UPLOADS de malha por janela (`drainMeshUploads` no Mesh.cpp), a FILA
da bridge (drenados+pico), a memória NATIVA e JAVA, as THREADS (+
BLOCKED) e o batimento da main, e os gritos: `ALERTA` >50 ms,
`MOTOR PARADO` (janela sem frames) e `MAIN BLOQUEADA`. A segunda
fronte fecha com PROVA: o gate **R-078**
(`scripts/check_inspector_props.py`, no CI) — a TABELA da auditoria é
o contrato (84 campos; cada um com publicação + lista branca + save +
load, com os aliases reais e o ciclo `tex%u` do Terreno) — e a
mutação M-78B prova que a 1.2.4.2 tinha **4 campos partidos**:
`WindTIC.active`, `AmbientEnvironment.active` e
`ParticleEmitter.active` editavam-se sem gravar (perdiam-se ao
recarregar sem UM aviso) e o `skyType` publicava-se TEXTO mas a
lista branca lia NÚMERO (qualquer edição gravava 0 às escondidas) —
todos corrigidos (o skyType vira ESCOLHA). NOTA HONESTA: a primeira
leitura suspeitou do instancing/streaming/frustum/autoPlay
«hardcoded false» — eram o padrão «só o false nasce» (default ON
omitido) e estavam CORRETOS. A secção **Material** nasce no
Inspector (os 5 slots de textura do C++ antigo: albedo/normal/
rugosidade-metálico/emissivo/oclusão + tint — já serializados e
usados pelo draw PBR-lite); o campo `AnimationPlayer.playing` traz o
selo honesto «runtime (não grava)». O **WorldEnvironment** ganha o
guard pedido: o catálogo desativa a linha com o motivo («já existe um
— o 1.º ativo manda») e a engine recusa o comando às escuras. O
Inspector fica mais compacto (paddings/espaçamentos). O terreno/undo
NÃO re-enviam dados por frame (provado em código: dirty-driven; o
autosave só a cada 180 s). **AGUARDA o LOG do C33 + screenshots** —
nada do «colar» se declara sem eles.

## [ILLUSION-1.2.4.2] — o «Criar TIC» muda para o host do gémeo + o gate R-077 + a vigia no logcat

O dono provou no C33: a 1.2.4.1 instalada (vc 164, construída à mão da
única fonte 1.2.4.1 do repo — `d048f5a`) AINDA não mostrava a lista
«(18 tipos)» (nem com o campo vazio, nem com «pl»), e a 1.2.3 também
não. A CONFISSÃO: o «fix» da 1.2.4.1 — `weight(1f, fill = false)` no
ÚLTIMO filho da Column — é ESTRUTURALMENTE INERTE (um último filho com
weight(fill=false) mede o mesmo que sem weight); a análise da causa era
certa, a cura não media nada — declarada sem prova em ecrã real. A
CURA REAL (a estrutura que o dono prescreveu e que o gémeo
«Adicionar componente» sempre usou): o CreateTicDialog sai do
AlertDialog do M3 (o slot `text` pesa weight(1f, fill=false) e o
wrap-content dentro media a lista a 0dp no C33 paisagem 800x360dp) e
passa a `Dialog(usePlatformDefaultWidth=false, decorFitsSystemWindows=
false)` + `Surface(editorFloatingHeight().imePadding().fillMaxHeight())`
+ Column(título, pesquisa, lista `weight(1f, fill=true)` +
`heightIn(min=140.dp)`, botões fixos). A VIGIA: os dois diálogos
logam em runCatching (tag `GoniDialog`) as contagens antes/depois do
filtro, a altura da lista e do diálogo, com e sem teclado — e o
marcador `ILLUSION-GATE-LISTA-0PX` (Log.e) grita se uma lista com N
itens medir 0px. O GATE (R-077, `scripts/check_dialog_lists.py`, no
workflow a seguir ao docs-lint): falha VERMELHO se um diálogo com
lista voltar ao host M3, se a lista perder o weight(fill=true), ou se
o CreateTicDialog perder o chão 140dp/imePadding — provado VERMELHO
na 1.2.4.1 (M-77A) e na 1.2.3 (M-77B), VERDE na árvore corrente.
**AGUARDA SCREENSHOT DO C33 — nada de «corrigido» sem ecrã real.**

## [ILLUSION-1.2.4.1] — o registo CORRIGIDO: o diagnóstico era certo, a «cura» era inerte

O bug: em paisagem 800x360dp o diálogo abria com «pesquisar (18
tipos)» e ZERO opções — o LazyColumn wrap-content
(`heightIn(max=420.dp)`) dentro do slot `text` do AlertDialog do M3
media 0dp quando a sobra depois do chrome era ≤ 0. A CAUSA estava
certa. A «cura» publicada na altura — `weight(1f, fill = false)` no
LazyColumn (último filho) — NÃO MEDIA NADA: um último filho com
weight(fill=false) recebe a mesma restrição (a sobra) que sem weight
nenhum. A 1.2.4.2 aplica a cura real e o gate R-077 proíbe voltar.

## [ILLUSION-1.2.4 INTEGRAÇÃO] — a ponta de integração abre (f4 → terreno → rendering)

O pedido do dono confirmado: `integracao-1.2.4` a partir de 4b5d19a
(1.2.3/160), um merge de cada vez com o release CI inteiro VERDE entre
eles — f4 (contém f1/f2/f3: GLB completo, FBX 7.x, animação com
mistura/máquina de estados/faixas), depois terreno (T1..T4), depois
rendering (luz direcional/pontual/spot, com a alteração da ao gatilho
do workflow c33-crash-capture.yml REVERTIDA — só o código entra). O
`wip/terreno-paralela` NÃO entra (duplicado provado do T1 — backup
intocado) e os docs F0 (`fase/anim-import`) entram no fim. A
identidade é definida UMA vez pela integração: **versionName 1.2.4,
versionCode 163** (> 162 da f4 e > 160 do instalado no C33), mesma
keystore e os mesmos 4 secrets `VV_*`. O inventário completo, a matriz
funcionalidade x branch e os conflitos provados vivem no
`docs/INTEGRACAO-INVENTARIO.md` (o commit 1e13e8c) e o fecho no
`docs/RELATORIO-1.2.4.md`.

## [ILLUSION-1.2.3 CI VERDE NA PONTA DE SCRIPT · C33 TESTE] — a herança curada entra na flegen-script-game-core e as 10 correções acumuladas ficam auditadas (vc 160)

O pedido do dono: CI verde na ponta de script (sem desligar nem
enfraquecer testes), a auditoria ficheiro:linha das 10 correções
acumuladas e o APK assinado da ponta como pré-lançamento de teste —
versão 1.2.3, versionCode 160 (> 159 da 1.2.2, > 158 do APK
instalado no C33). A reparação da CI chega pela branch irmã
`fase/anim-import-1.2.2-f1` (`a32ed11` — a run 35 VERDE nos 4 jobs,
com o replay do c33_virtual inteiro `Passed 13.50 sec`, 0 falhas) e
entra nesta ponta por REBASE, sem re-implementação: os diffs foram
re-verificados linha a linha (as causas, os veredictos
teste-vs-código e as provas em `docs/RELATORIO-1.2.3.md` §2). Fora do
pedido e fora desta versão: Fase B, água, luzes, funcionalidade nova,
renomear a linguagem.

### Feito
- A AUDITORIA DAS 10 (RELATORIO-1.2.3.md §3): as dez EXISTEM na ponta
  com ficheiro:linha — o overlay com os insets uma vez e a viewport
  nunca abaixo de 50%, a ponte viewportRect com o multitoque
  (orbit/pan/pinch/pick/gizmo), o OverlayDiagnostics sem «%d» e com
  runCatching, o capturador de crashes com a stack no Hub, as chaves
  únicas nas 5 listas, os diálogos «Criar TIC»/«Adicionar componente»
  com altura máxima e lista que roda, os Assets presos à raiz do
  projeto, as janelas flutuantes Assets/Consola/Animação com o
  Inspector sem texto truncado, o editor de script + Definições com a
  resolução de render, e o Hub (olho + 4 botões de vidro).
- A AUDITORIA «NÃO QUEBRAR» (RELATORIO-1.2.3.md §4): runCatching nos
  limites da UI, o capturador de crashes mantido, chaves únicas,
  ZERO «%d» no OverlayDiagnostics e ZERO blur por frame (a lei da
  casa citada em 4 ficheiros).
- A VERSÃO 1.2.3/vc160 (app/build.gradle:39-40) + o STATE.md + este
  changelog + o RELATORIO-1.2.3.md NO MESMO commit (a regra §6).
- O APK DE TESTE sai do job `APK release arm64 (assinado via
  secrets)` — a mesma keystore e os mesmos 4 secrets `VV_*`; o
  pré-lançamento no GitHub Releases leva o SHA256 e a tabela do §3
  nas notas; `unzip -l` (o libgoni_vv.so dentro) e
  `aapt2 dump badging` (a versão e o native-code) verificados antes
  de publicar. O link do run verde vive nas notas.

### Não verificado
- O Realme C33 físico: nenhum teste no telemóvel — o CI corre o
  c33_virtual (o device headless do CI). A validação em ecrã real é
  do dono (as screenshots dele), e com ela fecha a versão.
## [ILLUSION-1.2.2 ANIM-IMPORT F4 · REPARAÇÃO APK] — as fontes FBX da F2 faltavam ao CMake da app

O job do APK (assembleRelease) perdia o `vv::fbx::parseFbxAny` desde a
F2 — as fontes entraram no CMake dos TESTES (a suíte do host compila
verde) mas não no `app/src/main/cpp/CMakeLists.txt` (o APK liga por
ESTE). A REPARAÇÃO acrescenta `assets/FbxInflate.cpp` +
`assets/FbxImporter.cpp` à lista da app — o release assinado volta às
mãos do dono (a F1 foi a última verde; F2/F3 empurraram com o job
vermelho).

## [ILLUSION-1.2.2 ANIM-IMPORT F4] — A UI Compose de animação: mistura, máquina de estados e faixas de joint

A fase F4 (a última) da campanha ANIM-IMPORT: a janela ANIMAÇÃO deixa
de ser só o clip do Transform3D — a bridge ganha 7 ações (setMode/
setSpeed/setBlend/crossfade/stopBlend/addTransition/removeTransition),
as faixas de JOINT editam-se (jpos/jrot/jescala por NOME, o TRS local
com prefill), a MISTURA manual aparece na ANTEVISÃO da viewport e a
MÁQUINA DE ESTADOS básica entra no runtime SERIALIZADA (o fim de um
clip «once» com transição dispara o crossfade ao destino e segue a
tocar — tempo contínuo). O relatório próprio com ficheiro:linha e
pins: `docs/RELATORIO-ANIM-IMPORT-F4.md`.

### Feito
- O protocolo: playback (modo/velocidade — dados da cena, gravados) +
  mistura (runtime, nunca serializada) + transições (dados da cena,
  gravadas); todos os recusos NOMEIAM o problema.
- A UI Compose (a linguagem HUB): o menu do modo + o stepper da
  velocidade, o menu de joints (teto de 256 publicados com o aviso
  honesto) + as 3 faixas do joint escolhido, o slider do peso da
  mistura + o crossfade + o estado corrente, a lista das transições
  com adicionar/remover — os «em breve» textuais onde não existe
  (condições/parâmetros, faixas de UI).
- Pins ×4 (tests/test_animation_bridge.cpp) + o harness c33_virtual
  1113/1113 VERDE.

### Não feito / limitações declaradas
- Gatilhos por CONDIÇÃO/PARÂMETRO («em breve» na UI — o que existe é o
  fim do clip «once»); a árvore de esqueleto visual completa (o menu é
  plano por nome); a edição de curvas; o blend por track (o peso é
  global). Sem validação em ecrã real (a screenshot do C33 é do dono).

## [ILLUSION-1.2.2 ANIM-IMPORT F3] — Animação separada + retargeting por nome (o básico REAL)

A fase F3 da campanha ANIM-IMPORT (a prioridade 3 do dono): o .glb/.gltf
SEM malhas deixa de ser recusado — os clips entram sozinhos (o .gm pelo
helper gltfWriteGanim partilhado) e aplicam-se POR NOME de joint ao
esqueleto do TIC SELECIONADO (o dialogo «aplicar ao TIC?» do finalize,
kind 'g'); joints sem correspondência AVISAM com nome e contagem (o
log + o toast — nunca silêncio). O ficheiro VAZIO de vez continua
recusado (a mensagem NOMEIA o que falta). O relatório próprio com
ficheiro:linha e pins: `docs/RELATORIO-ANIM-IMPORT-F3.md`.

### Feito
- O parse deixa o documento só-animações seguir (a recusa fica para o
  vazio) e o conversor escreve o .gm sozinho (o MESMO bloco de sempre
  extraído — serve o glTF, o só-animações E o FBX).
- O attachGAnim retargeta POR NOME (a ordem do esqueleto alvo pode ser
  outra — o pin prova) e AVISA os joints sem correspondência
  (nome+contagem no log; contagem no out-param para o toast; sem
  esqueleto também avisa).
- A entrada do editor: o dialogo do import só-animações pergunta o TIC
  alvo; o «Sim» attacha com undo + toast honesto.
- Pins ×5 (tests/test_animimport.cpp).

### Não feito / limitações declaradas
- O .gm NÃO está no catálogo/seletor do Inspector (a via é o dialogo do
  import; reaplicar = reimportar — a F4 pode estender o catálogo).
- Retarget só por NOME (semântica/posição fora do básico); ficheiros de
  exporters comerciais NÃO entraram nesta fase (o dono valida no C33).

## [ILLUSION-1.2.2 ANIM-IMPORT F2 · CURA DO CACHE STALE] — a Perna 3 do 0.11-T-FIX: o madvise que mentia pelo cache morto

A caça ao crash intermitente da suíte que BARAVA o push da F2: o MESMO
perfil do §4.1 (wild-write invisível ao TSAN/ASan) — a causa PROVADA era o
cache `thread_local` do `rangeIsFileBacked` que sobrevivia ao munmap: o
malloc reciclava o buraco do ficheiro desmapeado para heap/anónimas e um
`dropRange` seguinte acertava o REGISTO MORTO → `madvise(MADV_DONTNEED)`
sobre anónimas → páginas inteiras a zero (é o KERNEL a escrever — por isso
o TSAN não via corrida e o ASan via o runtime dele zeroado). O relatório
com a prova red→green: `docs/RELATORIO-0.11-T-FIX-PERNA3-CACHE.md`.

### Feito
- A GERAÇÃO dos mapeamentos: `gMapGeneration` sobe em cada `unmapFile64` —
  o cache do `rangeIsFileBacked` carimba a geração e só responde com a
  geração IGUAL (um unmap QUALQUER, de qualquer thread, mata todos os
  caches: a reciclagem de endereços nunca volta a mentir).
- O span do madvise CONFINADO às páginas inteiras dentro de [addr, addr+len)
  (defesa em profundidade no ponto único do FileApi).
- O pin `fix_p1_cache_stale_morre_no_munmap` (a anónima NO buraco do
  ficheiro desmapeado: o cache diz FALSE e o drop é no-op; sem a cura
  dizia TRUE e ZEROAVA — red→green reproduzível).
- Os binários de `tests/build-c33` refeitos com a cura (c33_virtual
  1113/0).

### Não feito / limitações declaradas
- O residual ≥7 workers forçados do `regress_streaming_paralelo` segue
  ABERTO (pré-existente na base 8ae3ebd; a ablação TOTAL do madvise não o
  mata — é um write de dados de pesos f32 em memória reciclada, sensível
  ao layout; as manifestações ≤4-workers desta sandbox MORRERAM com a
  cura). A caça continua documentada no §3 do relatório da Perna 3.

## [ILLUSION-1.2.2 ANIM-IMPORT F2] — FBX 7.x: binário E ASCII (o subconjunto REAL documentado)

A F2 da campanha ANIM-IMPORT (a prioridade 2 do dono): o .fbx deixa de ser
«formato não suportado ainda» e IMPORTA pelo subconjunto REAL cuja fonte de
verdade é o `docs/FBX_formato.md`. O relatório próprio com ficheiro:linha e
os pins: `docs/RELATORIO-ANIM-IMPORT-F2.md`.

### Feito
- O DECODER ZLIB/DEFLATE PURO (FbxInflate): os ARRAYS do FBX binário chegam
  comprimidos (Encoding=1) — os três tipos de bloco, o adler-32 do fim
  VERIFICADO, zero dependências (o espírito do loadPng da casa). Pins contra
  streams REAIS do zlib de referência + 300 pares de fuzz no desenvolvimento.
- O PARSER BINÁRIO 7.1-7.7 (registos u32 E u64) E O ASCII 7.x: a MESMA
  árvore de registos, a MESMA caminhada; a versão 6.x recusa honesto.
- A MALHA (triangulação em leque do PolygonVertexIndex), os MATERIAIS POR
  NOME (o primeiro ligado; a DiffuseColor → baseColor; os extra e as
  texturas avisam), a PELE (LimbNode+Cluster com o inverseBind; >4
  influências descartadas com renormalização + aviso) e os CLIPS (ktime
  46186158000/s → segundos exatos; o euler GRAUS → quat).
- A SAÍDA é um GltfModel: o MESMO downstream do glTF — merge em mundo →
  .gmesh (com LOD e props GTB2) → .gm (gltfAttachSkin/gltfAttachClips).
  O import expandido pedido AVISA e entra fundido (o expand é do glTF).
- Os AVISOS honestos (nunca silêncio — o §3 da F0): câmaras/luzes/vídeos/
  blendshapes/camadas extra/materiais extra contam-se e logam; o total ao
  toast pelo stats.formatWarn.
- Pins ×9 (tests/test_fbx_import.cpp) + o contrato do wiring085
  atualizado (o .fbx lista 'm' no catálogo).

### Não feito / limitações declaradas
- Ficheiros de exporters comerciais NÃO foram importados nesta fase (os
  pins são a prova do CONTRATO documentado; o ficheiro real no C33 é a
  validação do dono — a regra da campanha).
- Texturas FBX não importam (aviso; .png à mão). 6.x recusado. Tetos: 256
  MB · 65535 verts · 128 joints · 4 influências · 1 material · 1 camada.

## [ILLUSION-1.2.2 ANIM-IMPORT F1 · REPARAÇÃO CI] — a herança vermelha do merge 1.2.2 curada (a CI volta a ser o árbitro)

O push da F1 foi a PRIMEIRA vez que a suíte completa correu sobre a
linhagem 1.2.2: a base `c33-assets-elegen-1.2.2` vive no
branches-ignore do release.yml (a CI dela era o c33-crash-capture —
só build/publish) e o lado `c33-rendering-mobile` da integração já
corria VERMELHO nos mesmos dois jobs (a run 46316934193). Nada disto
é da campanha ANIM-IMPORT — mas sem a CI verde a campanha não anda.
Tudo provado NA BASE intocada (worktree de 8ae3ebd, a mesma suíte, os
mesmos vermelhos) antes de curar. O diagnóstico com ficheiro:linha:
docs/RELATORIO-ANIM-IMPORT-F1.md §REPARAÇÃO CI.

### Feito
- O CANCEL CEGO DOS TOQUES INJECTADOS (a causa comum dos dois jobs):
  o bloco da 1.2.2 RC (e9f8219, «preservar gestos e multitouch no
  viewport Compose») limpava TODOS os slots injectados do InputState ao
  início de CADA frame com a rota da bridge fechada — no device é um
  no-op (com o overlay desligado nada injecta), mas os hooks de TESTE
  do InputState são a ÚNICA entrada do c33_virtual e do test_core: os
  toques morreram TODOS (o menu ⋯ que não abre → o export PNG sem
  ficheiro → o probePx18 a indexar o rgba vazio → o SEGFAULT da FASE
  18 do replay; o viewport_drag_sem_teleporte idem — o arrasto no
  gizmo nunca agarrava). A cura com a MESMA intenção num raio menor:
  a limpeza corre SÓ na TRANSIÇÃO aberta→fechada da rota (o overlay
  desligou ou o modo saiu de Play/UI a MEIO de um gesto do Compose —
  o slot injectado ficaria DOWN para sempre); o regime permanente
  fechado não toca em nada. O c33_virtual volta a 1113/0.
- A CONTAGEM DAS CAMADAS GL (9): a 1.2.2 integrou a camada
  «viewport-fbo» (o alvo offscreen do meter do rect Compose, com o
  DONO do invalidate registado no arranque — main.cpp:1144); o pin
  glresources_ciclo vivia preso no 8 da 1.2.1 e acusava o produto de
  ter uma camada a mais.
- A SENTINELA regress_viewport_rect_segue: o padrão antigo (o cast
  colado à expressão do glViewport) morreu com o caminho offscreen do
  viewport-fbo — a fronteira SEGUE a nascer do vp3d (renderX/renderY)
  e o glViewport CONSOME-O no passe 3D direto; a sentinela agora
  aferra os DOIS passos (a fonte ÚNICA e a fronteira).
- O GATE R-005 (reload_concurrency_check.py): a 1.2.2 calçou os loads
  do hub no helper launchHubIo (o corpo é ioScope.launch e o ioScope é
  CoroutineScope(Dispatchers.IO)) e um call-site na forma CURTA
  withContext(Dispatchers.IO) com o import; o gate só conhecia a forma
  QUALIFICADA e acusava R-005.2 em loads JÁ confinados. Agora conhece
  as DUAS formas e AFERA o corpo do helper (zero confiança: o span
  conta porque o despacho é verificado, não porque o nome promete).
- O probePx18 do c33_virtual ganhou o guarda: o check REGISTA e segue
  — uma sonda sem pixel CALA-SE (o harness nunca morre por causa
  própria; o SEGFAULT da FASE 18 escondia a causa real atrás do
  crash — o crash APAGOU a prova em vez de a mostrar).

### Não feito / limitações declaradas
- A corrida latente §4.1 (o SIGSEGV no pthread_join do
  convertGltfToV3) segue FORA desta reparação: é pré-existente da base
  (provada no worktree 8ae3ebd), dispara no sandbox de 2 núcleos em
  regime de suíte completa e NÃO disparou na CI (2 corridas com 4
  workers, as duas verdes nesse teste); a caça vive no passo TSAN do
  workflow com o continue-on-error e o relatório ao dono.
- Nada verificado em ecrã real (a regra da campanha: a screenshot do
  Realme C33 é do dono).

## [ILLUSION-1.2.2 ANIM-IMPORT F1] — GLB/glTF completo (pele em blocos + o .gm no expand + os avisos honestos)

A F1 da campanha ANIM-IMPORT (a auditoria F0 confirmada pelo dono): fecha
o BACKLOG 0.10-A. O relatório próprio com ficheiro:linha e os pins:
docs/RELATORIO-ANIM-IMPORT-F1.md.

### Feito
- O CONVERSOR STREAMING escreve ossos+pesos nos blocos (0.10-A (1)):
  JOINTS_0/WEIGHTS_0 lidos por primitiva, kAttrBones u8×4 +
  kAttrWeights f32×4 + kGmeshV3FlagSkinned (o MESMO layout do
  writeGMesh — o leitor/runtime de sempre consume); o modelo com pele
  acima de 65535 vértices ENTRA em vez de falhar; a verificação bit a
  bit compara a pele; o LOD decimado carrega os joints/weights.
- O REMAP dos JOINTS_0 (o bug latente CURADO): o glTF indexa a ordem
  ORIGINAL do array «joints»; o esqueleto vive na REORDENADA
  pais-primeiro. GltfSkin::origToJoint remapeia no merge E no
  streaming — um glTF com o filho declarado primeiro deixava de
  apontar o joint ERRADO.
- O ATTACH do .gm no import EXPANDIDO (0.10-A (2)): o finalize anexa
  esqueleto+clips ao TIC da PEÇA SKINADA (gltfExpandAttachAnim) — os
  clips deixam de ficar órfãos no ficheiro.
- O modelo MISTO (pele em parte das primitivas): entra ESTÁTICO com o
  aviso claro (log + stats.mixedSkin + toast) — a regra «skin parcial
  não vale nada» preservada (pesos a zero colapsariam no shader); o
  import expandido por nós resolve por PEÇA.
- Os AVISOS honestos: morph targets, câmaras, luzes
  KHR_lights_punctual e jpeg/mime não-PNG contam no parse, logam uma
  linha por causa e chegam ao toast (stats.formatWarn) — nunca
  silêncio.
- Pins F1 ×5 + o c33_virtual FASE 26 segue verde pelo caminho novo.

### Não feito / limitações declaradas
- Nada verificado em ecrã real (a regra da campanha: a screenshot do
  Realme C33 é do dono). O remap >128 joints segue o cap do UBO
  (skeleton recusado com log); a pele no MERGE sem fonte de bin
  (multi-buffer .gltf) mantém o teto de 65535 com a mensagem honesta.
## [fase/terreno T4] — O CHÃO DO TERRENO NA FÍSICA (o heightfield de repouso)

- `render/TerrainMesh.h`: `terrainWorldHeight` (a altura do terreno em
  COORDS DE MUNDO — mundo→local pelo conjugado da rotação + escala,
  bilinear, o Y de volta ao mundo; −1e30 = sem terreno).
- `physics/PhysicsSystem.cpp`: os TERRENOS ativos+visíveis da cena viram
  o CHÃO dos corpos — um corpo por BAIXO da superfície no (x,z) dele
  SOBE até ela e fica grounded (a resolução VERTICAL, o MESMO contrato
  do chão estático; o sweep LATERAL contra a encosta fica documentado
  como LIMITE honesto no RELATORIO-TERRENO §T4).
- Pin: `terrain_physics_ground` (a bola rígida POUSA no topo do monte
  2.0+r; o terreno DESLOCADO também apanha — o mundo→local do transform).

## [fase/terreno T3] — AS CAMADAS DE TEXTURA PINTÁVEIS (o splat)

- `TerrainComp`: 4 camadas (a BASE = o texPath de sempre + as camadas
  1..3 com PESO POR VÉRTICE em grelhas gémeas da de alturas; o resize
  preserva os pesos; Σw ≤ 1 garantido pelo pincel e pela FS).
- O pincel «pintar» (SculptTool::Paint): a camada ativa sobe ao alvo e as
  outras descem proporcionalmente (a soma NUNCA passa 1 — o clássico
  splat); a camada 0 (base) APAGA a pintura; o `paintLayer` vive nos
  params (a toolbar escolhe).
- O RENDER splat (o MESMO truque do skin): `aSplat` no location 5 (só o
  VAO do terreno liga; os meshes de sempre seguem byte a byte) + o
  FS blends a base (1−Σw) com as 3 camadas (units 3/4/5; uSplat=0 = o
  lit de sempre EXPLÍCITO a cada draw); `Mesh::createSplat/updateSplat`
  (o VBO extra — a pintura re-sobe SÓ os pesos).
- A serialização: "tex2..4" (só quando definidas) + "w1..w3" quantizados
  a 2 decimais (só quando há peso — os .goni de sempre ficam byte a
  byte); o "w" estranho é IGNORADO (a defesa do "h").
- O undo: a região da pincelada leva ALTURAS e PESOS (SculptGrid); o
  delete é undoável COM a pintura (o TicSnap leva os pesos).
- A toolbar: o chip «pintar» + os chips base/cam.1..3 (só com o pincel
  de pintar) — SÓ com um TerrenoComp selecionado.
- Pins: `sculpt_paint_layers` (a saturação, a troca proporcional, a
  base que apaga, o resize que preserva, o round-trip quantizado, a
  defesa do "w", o undo da pintura).

## [fase/terreno T2] — A ESCULTURA (os 5 pincéis + raio/intensidade/queda + toque e pinch + undo/redo por pincelada)

- `ui/TerrainSculpt.h/.cpp` NOVOS (o molde ui/CamGizmo: a matemática de
  input+desenho da ferramenta, GL-free, aferrável por 8 pins):
  - as 5 FERRAMENTAS pedidas: elevar/baixar (h ± strength·peso·kStampGain —
    uma passagem pela largura do pincel eleva ≈ strength), suavizar (média
    3×3 lida de CÓPIA — sem viés direcional), nivelar (à altura capturada
    no 1.º carimbo da pincelada) e ruído (determinístico por vértice — o
    MESMO ponto = o MESMO valor);
  - RAIO/INTENSIDADE/QUEDA com clamps de defesa (0.25..32 · 0..4 · 0..1);
    a queda é UMA lei para todas (falloff 0 = cilindro duro; 1 = cúpula
    (1−u²)^4 suave);
  - o RAYCAST ecrã→terreno que não existia: o raio do pixel pela BASE da
    câmara (o unproject da casa) + marcha com passo step()/2 e bisseção de
    8 contra o heightfield (slab do AABB primeiro; margem ±1 passo para o
    AABB degenerado do terreno flat);
  - o DRAG interpolado (carimbos a cada radius/2 — o arrasto rápido não
    deixa buracos; segmento > 4×radius = teleporte, carimba só no destino);
  - a MÁQUINA DE GESTOS: press com acerto arma e reclama o dedo; 12px (o
    MESMO kTapPx da casa) separam o tap (seleção) da pincelada; o dedo
    PARADO não acumula (só carimba ao ANDAR); 2.º dedo DURANTE a pincelada
    = PINCH DO RAIO (a pincelada pausa e o anel cresce/encolhe); 2.º dedo
    sem pincelada = a câmara é dona dos dois (desarma limpo);
  - o ANEL de retrovisor (a circunferência do raio projetada NA SUPERFÍCIE
    — segue as alturas).
- `core/UndoStack`: o RELÓGIO PARTILHADO (nextUndoSeq) — as pinceladas e
  as operações de TIC interleavam nos MESMOS botões: quem se desfaz é o
  MAIS RECENTE (o dispatcher editorUndoAny/RedoAny do main).
- O UNDO DA PINCELADA é POR RECT (só a região tocada viaja — nunca a
  grelha inteira; orçamento de 6 MB com expulsão dos mais velhos; resolve
  o TIC pelo handle VIVO ou pelo NOME — o padrão restoreTic).
- `platform/main.cpp`: o feed da escultura no MESMO sítio do gizmo (com a
  ferramenta ligada o gizmo CEDE o dedo — move-se o terreno com a
  ferramenta off); as máscaras claimed alargadas (orbit/tap respeitam o
  pincel); o anel desenhado nos DOIS ramos (overlay Compose e clássico);
  o desfacher unificado nos botões da barra C++ e nos comandos da bridge;
  o canUndo/canRedo conta os DOIS stacks.
- EditorBridge: o comando `sculptSet` (os params vivem NA ENGINE — o
  padrão gizmoMode; só o que mexeu viaja, com as clamps de defesa) + o
  objeto `sculpt` no snapshot (ADITIVO — o decode antigo ignora sem
  mentir, o padrão viewportRect).
- Compose (EditorClient/EditorTopBar): o `SculptState` decodificado com
  runCatching; os chips das 6 ferramentas + os 3 sliders (raio/força/
  queda) na toolbar do viewport — SÓ com um TerrenoComp selecionado e
  fora do Play (nada de botões mortos); Floats formatados com %.1f (NUNCA
  %d — a lição do RC1 da 1.2.2); o hint «2.º dedo = raio».
- `tests/test_terrain.cpp`: +8 pins (weight/noise/stamp_ops/drag/raycast/
  undo_rect/undo_interleave/feed — o feed injeta o gesto INTEIRO com o
  InputState da casa). BUGS CURADOS pelos pins: o conjugado do Quat estava
  com a ordem errada ({x,y,z,w} da casa — a ordem errada era uma rotação
  de 180° silenciosa); as atribuições procX/procY do "dedo parado"
  faltavam no feed; o sentinela R-060 contava 13 presets (o Terreno é o
  14.º).
- Verificação local: os 16 pins do terreno+escultura VERDES; check_main
  LIMPO; TODOS os gates VERDES (scope/docs-lint/jni-parity/theme-hex/
  ui-vocab/glyph/gmesh/hierarchy/projects-ui/overlay-layout); a suíte
  corre com as 4 falhas PRÉ-EXISTENTES da base (§3 do RELATORIO-TERRENO).

## [fase/terreno T1] — o TIC DE TERRENO (heightmap em chunks com LOD)

- `components/TerrainComp.h` NOVO: a grelha GLOBAL de alturas (f32, unidades
  de mundo) partilhada pelos chunks — o vértice da costura existe UMA vez;
  32×32 quads/chunk (33×33 vértices, cabe no índice u16), 1..8×1..8 chunks;
  dirty POR CHUNK (a escultura da T2 marca); `resize` com PRESERVAÇÃO do
  rect comum e defesa contra grelha inconsistente; `heightAtLocal` bilinear
  (a física da T4 e o pincel da T2 perguntam por aí).
- `render/TerrainMesh.h` NOVO (GL-free, o padrão Grid.h): os vértices do
  chunk com NORMAIS por diferenças centrais na grelha global (casam byte a
  byte na costura), UVs globais; os índices por nível de LOD (passo 1/2/4 —
  nível 0: 6144 índices, 1: 1536, 2: 384) + `lodLevelFor` (0 = OFF).
- `render/Mesh`: move ctor/assign (o vector do espelho GPU mexe os Mesh) +
  `updateVertices`/`updateIndices` (re-upload no MESMO VAO/VBO/EBO — a
  escultura não recria objetos GL; validação isfinite a MESMA do create).
- `platform/main.cpp`: o espelho GPU (`TerrainGpu` — um Mesh POR chunk),
  sync no draw (a PODA primeiro, os chunks sujos depois), cull por frustum
  por chunk + LOD pela distância ao AABB (SÓ os índices re-sobem quando o
  nível muda); o 15.º item do «+» cria o Terreno (Transform+TerrenoComp,
  SEM mesh, SEM física — a colisão vem na T4).
- EditorBridge: o catálogo (preset «Terreno» + componente «TerrenoComp»),
  os props do Inspector (chunksX/Z, lado, LOD 1/2, tint, textura, ativo —
  com as MESMAS clamps de defesa) e o `setComponentPropValue` com resize
  PRESERVADOR.
- SceneSerializer: o TerrenoComp viaja no .goni (FLAT não tem "h" — os
  ficheiros de sempre ficam byte a byte; esculpido faz round-trip
  quantizado a 3 decimais; "h" com comprimento errado é IGNORADO).
- UndoStack: o TicSnap leva o terreno (o delete é undoável COM as alturas).
- pickSceneTic apanha o terreno (AABB da patch projetado — o MESMO método
  do mesh).
- `tests/test_terrain.cpp` NOVO: 8 pins (grelha/height/mesh/LOD/AABB/
  preset/serialize/undo). Verificação local: os 8 VERDES; a suíte corre
  com as 5 falhas PRÉ-EXISTENTES da base 8ae3ebd (viewport_drag_sem_
  teleporte, glresources_ciclo, sentinela_r039, ctx_state_vc [CORRIGIDA
  AQUI — STATE.md dizia 157, o build.gradle é 158], regress_viewport_rect)
  — documentadas no RELATORIO-TERRENO.md §T1.

## [ILLUSION-1.2.2 RC1] — diagnóstico do primeiro layout no C33

- Remove o formatador posicional em `OverlayDiag.viewportOrigin` e protege os
  logs de diagnóstico contra exceções. Mantém o capturador Java/Kotlin no Hub.
- Adiciona teste JVM e gate contra formatadores posicionais no `OverlayDiag`.
- A validação desta build no C33 ainda não foi realizada.

## [ILLUSION-1.2.1] — 2026-11-29 — a reparação do overlay no C33 real + o hub em duas colunas

O dono testou a 1.2.0 no Realme C33 (1600×720, landscape) e ela FALHOU:
o Inspector solto no centro, a viewport em fatia de ~64px, faixas pretas
laterais e a hierarquia escura. A 1.2.1 instrumenta a cadeia de medida
INTEIRA em runtime, cura a janela do overlay (o par
usePlatformDefaultWidth/decorFitsSystemWindows que faltava), aferra o
modelo de medida do briefing num gate novo do CI e refaz o hub ao estilo
Unity Hub/Godot (o briefing completo, o audit com ficheiro:linha e o
NÃO VERIFICADO declarado: RELATORIO-1.2.1.md).

### Feito
- A INSTRUMENTAÇÃO (o passo 1 do dono): o OverlayDiagnostics.kt NOVO
  publica no logcat ILLUSION/OVERLAY — sempre NA MUDANÇA — o tamanho
  REAL da janela do Dialog (decor + origem + layoutParams), os insets
  que o decor VÊ e os que a raiz APLICA, as larguras REAIS de
  Hierarquia/Inspector/viewport com a decisão dock/gaveta, a ORIGEM que
  produz o rect, o rect ENVIADO e o ECO; o main.cpp ganhou o «viewport
  USADO» (o rect pós-clamp, on-change) — a cadeia enviada→recebida→eco→
  usada inteira num `adb logcat -s ILLUSION/OVERLAY GONI`.
- A JANELA (a causa nº1): o Dialog deixou o tema por defeito
  (FLUTUANTE — apertável + o decor a consumir os insets = o
  double-inset) e ganhou o tema NÃO-flutuante translúcido
  (res/values/styles.xml + cutout shortEdges em values-v27) +
  setDecorFitsSystemWindows(false) (flags LAYOUT_* pré-30): o
  MATCH_PARENT vale o ECRÃ INTEIRO e os insets são aplicados UMA vez,
  na raiz Compose.
- O MODELO DE MEDIDA (a causa nº2/3): o EditorMeasure NOVO — hierarquia
  ~20% do corpo com piso 160dp, inspector ~24% com teto 280dp, viewport
  NUNCA <50% da largura (os tetos dinâmicos das pegas clampeiam o
  arrasto), gavetas SEM SCRIM quando o dock não cabe (nenhum composable
  opaco sobre o buraco; o toque na zona 3D é da engine) e UMA só fonte
  de largura para defaults E decisão (a divergência cfg.screenWidthDp ×
  maxWidth do diálogo morreu).
- O HUB: duas colunas (a marca + as acções à esquerda com o Criar a
  ocupar a linha; a lista de projectos à direita com o SCROLL PRÓPRIO —
  o hack .height(((shown.size+1)/2*150).dp) que CORTAVA a lista em
  baixo foi removido), o olho REDUZIDO e CENTRADO com a ÍRIS INTEIRA
  (1,8× a dimensão menor em vez de 1,15× a maior) e o SCRIM de
  legibilidade (o gradiente horizontal com os tokens hubScrim* no
  IllusionTheme.kt).
- O GATE NOVO scripts/overlay_layout_check.py no job core-tests: a
  janela, o modelo, a cadeia de medida e o hub aferrados
  ESTRUTURALMENTE no fonte (o CI sem ecrã; a verificação VISUAL é do
  dono — o §7 do relatório com o passo-a-passo do logcat).

### Verificação
test_core 0 falhas (GONI_SKIP=os 2 pesados da sandbox) · check_main/
link_parity VERDES · os gates Python TODOS VERDES (incl. o novo
overlay_layout_check) · **NÃO VERIFICADO em ecrã real** — sem SDK/
emulador no sandbox/CI; as screenshots e os valores do logcat são do
dono (RELATORIO-1.2.1.md §1/§7).

## [ILLUSION-1.2.0] — 2026-11-29 — a STAGE 1.2: o repair do workspace landscape + o olho animado + o ícone ILS

O dono reportou a regressão de landscape da 1.1.0 (os painéis a tapar
o viewport no C33 800×360dp); esta etapa cura a causa raiz, faz do
olho a identidade VIVA do hub em ecrã inteiro e troca o ícone da app
pelo monograma ILS (o briefing completo, o audit com ficheiro:linha e
as provas: RELATORIO-1.2.0.md).

### Feito
- O REPAIR DO WORKSPACE (P1): o audit achou 4 causas raiz — a engine
  desenhava o 3D no rect LEGADO do editor C++ (a barra de 40dp + a tab
  de 32dp que já não existiam na UI Compose), as larguras FIXAS
  264/300dp que comiam 73% do ecrã, a toolbar scrollable com os
  toggles FORA do ecrã e os toques em coords da janela do diálogo. A
  cura é o MODELO DE MEDIDA AUTORITÁTIVO: o comando bridge
  `viewportRect` (protocolo 2 ADITIVO, com o eco no snapshot; pins ×3)
  e a engine recorta o pass 3D/aspect/gizmo/orbit/pick pelo rect da
  UI; os insets UMA vez na raiz; as larguras PROPORCIONAIS com tetos
  relativos; a toolbar com a SUA região + o divisor e os toggles CEDO;
  a TOOLBAR DO VIEWPORT flutuante (o play/gizmos/snap/repor — o molde
  do vpchrome C++); o cabeçalho PRÓPRIO no conjunto de baixo; os
  cabeçalhos de painel FORTES; os toques em COORDS DO ECRÃ; o estreito
  com o inspector fechado por defeito + o scrim.
- O OLHO HIPER-REALISTA ANIMADO do hub (B/C): as 9 camadas assadas
  pelo scripts/illusion_eye_hub_gen.py (a íris com os DOIS planos
  musculares cruzados + o colarete + os criptos + o limbo nítido; a
  pupila-horizonte com o anel de fótons em lâmina — perfil radial
  provado 5×; as correntes elétricas em 3 profundidades que SAEM do
  olho; os reflexos molhados de 3 atos; a pálpebra com a penumbra + a
  sombra projetada; o fundo com a órbita + o ANEL DIAGONAL QUENTE
  preservado) após 3 rondas de crítica VLM até ACCEPT, e o
  vv/goni/hub/EyeBackground.kt com as 7 animações (a rotação lenta da
  íris, as correntes em sentidos opostos, a pulsação da pupila, o
  piscar irregular com o duplo ocasional, o paralaxe dedo/giroscópio
  com 4 profundidades, as partículas pré-alocadas, o bloom cozido) — o
  loop escreve SÓ em FloatState lido na fase de desenho (zero
  bitmap/alocação por frame), PARA no ON_PAUSE e tem o MODO DE
  MOVIMENTO REDUZIDO persistido nas Definições.
- O HUB EM VIDRO (D): o olho é o fundo em ecrã inteiro (1.15× a
  dimensão maior — a íris corta nas bordas) e a UI vive por cima nos
  painéis translúcidos com a borda fina (nunca blur por frame); o
  wordmark 30p + a tagline; a hierarquia Criar > Importar/Definições;
  a entrada escalonada e o pressScale.
- O ÍCONE «ILS» (E): o monograma em peso pesado safira→elétrico com o
  bisel e a LÂMINA do horizonte azul→ciano; o adaptativo + o
  MONOCROMÁTICO (themed icons Android 13+) + o legacy 48..192 nas 5
  densidades; o fundo #05060A; 5 rondas de crítica VLM até ACCEPT com
  a prova numérica (0 px de lixo cromático — o bug do over() uint8
  curado); os pins do ícone recalibrados com nota.
- A PRESERVAÇÃO (F): o núcleo C++ intocado na estrutura (as únicas
  mudanças nativas: o comando viewportRect + o eco e as 6 linhas do
  main.cpp); a UI C++ clássica INTACTA como fallback; a assinatura e
  os 4 secrets VV_* de sempre; os formatos .goni/.gmesh intocados; os
  gates TODOS (os recalibrados documentam a MESMA INTENÇÃO).

### Limitações declaradas (o RELATORIO §7)
- O sandbox não tem Android SDK/emulador/dispositivo: o Compose NÃO
  foi executado em ecrã (a compilação é aferida pelo CI; as
  screenshots ficam ao dono).
- O fps da animação NÃO foi medido (o orçamento é cumprido por
  desenho; o número no C33 fica ao dono).
- O portrait do editor não é atingível por desenho (sensorLandscape).

## [ILLUSION-1.1.0] — 2026-11-28 — a STAGE 1.1: o redesign da UI/UX + a correção da descoberta de componentes

O dono REJEITOU a apresentação visual e o layout da 1.0.0; esta etapa
faz o editor EXISTENTE parecer uma game engine (o briefing completo, o
audit antes de mexer e as provas: RELATORIO-1.1.0.md).

### Feito
- A IDENTIDADE «BURACO NEGRO + OLHO REALISTA»: a pupila é o horizonte
  de eventos com o anel de fótons em lâmina + o fosso escuro; a íris
  safira com as fibras em espiral de acreção; o disco externo inclinado
  com o doppler EXTREMO e o arco da lente; o hub usa o asset como PEÇA
  CENTRAL (o olho isolado REMOVIDO; avaliado por crítica de direção de
  arte até ACCEPT).
- O ESPAÇO DE TRABALHO RESPONSIVO: nos ecrãs largos a hierarquia à
  esquerda + o viewport AO CENTRO + o inspector à direita DOCKADOS E
  SIMULTÂNEOS (a 1.0.0 só mostrava UM painel) + o baixo em abas; tudo
  colapsável e AJUSTÁVEL pelas pegas; nos estreitos, drawers; o estado
  sobrevive à rotação; o offset da janela nos toques do viewport.
- A TOOLBAR completa: undo/redo · guardar (com o ● DIRTY do título) ·
  play/pause/stop · os gizmos · o SNAP real · repor câmara · os toggles
  dos painéis · a UI CLÁSSICA C++ (o fallback intacto).
- A DESCOBERTA REAL (o protocolo 2 da bridge): o CATÁLOGO publicado
  PELA ENGINE (os 13 PresetKind + a Camera especial + os 17 componentes
  do registo com as regras); os diálogos de criar TIC e adicionar
  componente com pesquisa/categorias/descrições; O BUG DA CÂMARA da
  1.0.0 CURADO; a edição por componente no Inspector (os MESMOS campos
  do C++ com as MESMAS clamps; o selo «ro» no só-leitura; o − com
  confirmação).
- A HIERARQUIA com pesquisa + colapso por nó + duplicar + mover para a
  raiz; o BROWSER com a ÁRVORE de pastas lateral + a data nos
  metadados.

### Engine
- ZERO mudança de comportamento no núcleo (a cláusula «preserve the
  engine»): as únicas linhas de produto C++ são a bridge ESTENDIDA (os
  comandos apontam às MESMAS funções dos botões C++) e o Host do
  main.cpp; o c33_virtual 1113/0 prova a UI C++ byte a byte.

## [ILLUSION-1.0.0] — 2026-11-28 — a STAGE 1: a reconstrução do editor + o APK assinado

O primeiro ILLUSION de cara nova (o plano: ROADMAP-ILUSION.md; a
verdade completa, provas coladas e pendências: RELATORIO-1.0.0.md).

### Feito
- A PONTE editor↔engine (`cpp/editor-bridge/`): comandos assíncronos
  drenados no ponto seguro do frame + snapshots JSON imutáveis (≤10 Hz)
  + blobs de miniaturas — a UI Compose NUNCA toca no estado da engine.
- O HUB DE PROJETOS em Compose (a tela de boas-vindas reconstruída: a
  marca com o OLHO azul-safira + «A New Beginning.»; criar com
  templates/abrir/importar/recentes/duplicar (cópia real)/renomear/
  apagar com confirmação/definições — cada botão com ação REAL; o
  formato projects.json e o VvProjects NÃO mudaram).
- O OVERLAY do editor em Compose (toolbar com play/pause/stop + gizmos
  + repor câmara; hierarquia com seleção/visibilidade/criar/apagar com
  confirmação; inspector com o transform EDITÁVEL (a convenção YXZ do
  Inspector C++) + os componentes em leitura real; o BROWSER DE ASSETS
  com árvore/breadcrumb/pesquisa/filtro/ordenação/grelha-lista/
  miniaturas/import com progresso/renomear-mover-copiar-apagar com
  confirmação e a CAUSA em cada falha — tudo pelo ProjectStorage
  (scoped storage por construção); a consola real com níveis/pesquisa;
  o estado de animação REAL; a barra de estado pela FONTE ÚNICA
  DrawStats). O editor C++ segue INTACTO como fallback («UI clássica»).
- A ASSINATURA (a pendência D-6 da ETAPA 0 FECHADA): a keystore NOVA
  dedicada (RSA 4096, alias `illusion`, 30 anos) + os 4 secrets VV_*
  configurados no repo pela API autorizada — o APK 1.0.0 sai ASSINADO e
  o apksigner do verify-entry-symbols volta a correr com chaves
  (docs/SIGNING.md — o registo da identidade, o backup e a forense da
  identidade antiga 44f39bed… que NÃO era recuperável: as passwords são
  secrets write-only).
- Pins ×13 NOVOS da bridge (tests/test_editor_bridge.cpp) · os 12 gates
  VERDES (5 recalibrados ao alvo Compose com o intuito de casa:
  projects_ui · reload_concurrency · theme_hex (+os .kt) · ui_vocab
  (+os .kt) · jni_parity (11 nativos, +byte[])) · c33_virtual 1113/0
  com a bridge integrada · a versão sobe a 1.0.0/139 (o gate
  release-identity aferra o tripé artifact==build==RELATORIO).

### Não verificado nesta etapa
- O checklist no device real (C33) — fica para o dono com o APK
  assinado do CI (o costume da casa: o artefacto do CI é o que se
  instala).
- Os 2 testes pesados de recursos (r039/streaming paralelo) correm NO
  CI (o veredicto autoritativo — as provas da sensibilidade da sandbox
  estão na MIGRATION.md §2-b desde a ETAPA 0).

## [ILLUSION-0] — 2026-11-28 — a migração (ETAPA 0)

O repo ativo passa a ser `criandojogodenovo-sketch/Illusion` — a
evolução do G.One VV. Registo completo das provas em `MIGRATION.md`.

### Feito
- Migração íntegra por mirror git: 5 ramos, 7555 objetos, histórico
  completo preservado (402 commits no `main`), destino inspecionado
  vazio antes do push, sem force-push, repo de origem intocado
  (verificado ref-a-ref depois).
- Verificação local da build inalterada (g++ 14.2): `test_core`
  0 falhas / exit 0 (1271 casos) · `c33_virtual` 1113 checks / 0 falhas ·
  `check_main.sh` OK · os 10 gates de documentação VERDE.
- Verificação no CI do repo novo (dispatch no `main` b7ea826): o
  C33 virtual VERDE; o core-tests vermelho por desvio do runner —
  o `ubuntu-latest` saltou de GCC 13.3 (out/2026, baseline verde)
  para GCC 15.2 (nov/2026) e dois testes de exatidão FP viraram
  (provas completas: MIGRATION.md §3-a).
- Pin `ubuntu-24.04` nos jobs `core-tests` e `c33-virtual`
  (repõe o compilador GNU 13.3.0 do baseline verde; zero linhas de
  produto mudaram — reversível, decisão D-0).
- O FECHO CONFIRMADO no CI do repo novo (commit f249af1):
  `core-tests` VERDE (a suíte completa no compilador do baseline) ·
  `c33-virtual` VERDE · `APK release` VERDE (unsigned) · o
  `verify-entry-symbols` vermelho SÓ no apksigner (a pendência D-6).
  No caminho, o sentinela ctx_state_curto apanhou o §0 novo do
  STATE.md acima do teto de 300 linhas (326) — comprimido ao estilo
  denso da casa (298) no mesmo fecho: o gate a funcionar como
  desenhado.
- Abertura da documentação da era nova: `MIGRATION.md`,
  `docs/ROADMAP-ILUSION.md` (o plano da reconstrução do editor em
  Kotlin/Compose — etapas 1..8, tudo PLANEADO), `CHANGELOG.md`,
  a secção §0 do `STATE.md` e o banner do `README.md`.

### Pendente (decisão do dono)
- D-6: os 4 secrets de assinatura no repo novo (o
  `verify-entry-symbols` fica vermelho sem eles — MIGRATION.md §3-b).
- D-0: endurecer os 2 testes de exatidão FP para reabrir o
  `ubuntu-latest` (MIGRATION.md §3-a).

### Não verificado nesta etapa
- O checklist no device real (C33) — não há APK novo assinado sem os
  secrets (D-6); a validação no device fica para o fecho da D-6 e as
  etapas do ROADMAP.
- Os ramos `estudo/primeiro-passo` e `proof/mutacao-R005/R006` não
  foram corridos no CI do repo novo (o GitHub só disparou workflow
  para o `forensics-087` no push em lote — MIGRATION.md §3-c).

## [G.One VV e anteriores]

O registo das versões 0.6.7 .. 0.12-W-1 (até `b7ea826`, vc 138)
continua em `docs/DIARIO.md` e `docs/arquivo/` — intocado.
