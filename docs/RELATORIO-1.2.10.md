# RELATORIO-1.2.10.md — ESTABILIDADE + VISUAL: o travamento morto, os tokens do dono, o céu implícito

> Campanha 1.2.10 · 2026-12-05 · branch `wip/fase3-1.2.10` (a FASE 3 do dono)
> **Identidade da build: versionCode 173 · versionName '1.2.10'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono, em três frentes: (1) **ESTABILIDADE** — «a thread
> `goni-engine` bloqueia em `VvActivity.bridgeOpenFd:898` →
> `ContentResolver.openFileDescriptor` (binder >1 s, `held=false)`»:
> auditar os chamadores, tirar a E/S `content://` do tick (thread de
> trabalho, timeout ~3 s, resultado por fila, erro claro), as
> importações copiam primeiro para a pasta do projecto, instrumentar a
> duração com alerta >100 ms e testar com um provider simulado de 5 s;
> (2) **HUB E EDITOR** com o estilo dos 2 mockups (fundo azul-escuro
> quase preto, destaque azul-elétrico, painéis com bordas finas,
> cantos pequenos; o hub com barra lateral, cabeçalho com o olho
> pequeno, lista com caminho/«há X horas»/⋮, pesquisa, Add/Novo
> projeto, versão no rodapé, SEM fundo animado; o editor com Inspector
> em secções, painel inferior com separadores, barra de estado fina);
> (3) o **Skybox/WorldEnvironment visível em projecto novo (implícito
> editável)**, o gizmo da câmara com tamanho razoável, os keyframes só
> no canal escolhido e o painel de Animação compacto por baixo.
> Fase fechada: aguarda CONTINUAR do dono.

## §0 Sumário em uma frase

O I/O `content://` deixou de viver no tick (um worker «goni-io» com
prazo de 3 s, disjuntor e erro claro — o sintoma do dono morre), a UI
veste os tokens azul-escuro dos mockups (hub de barra lateral sem olho
animado; editor com dock inferior e Inspector em secções) e todo o
projecto novo nasce com o céu editável.

## §1 O que foi feito (código de produto)

### §1.1 O TRAVAMENTO — a E/S `content://` FORA do tick (o item 1 do dono)

**A auditoria dos chamadores** (o pré-requisito pedido): Todo o I/O
`content://` do projecto entra pelo `SafStorage` → `SafIo` →
`JniSafIo` (StorageBridge.cpp) → `VvActivity.bridgeOpenFd`/`bridgeList`/
`bridgeRootDoc`/`bridgeCreate`/`bridgeDelete`/`bridgeFindFile`. No tick
(`goni-engine`) correm: os comandos `fs*` da bridge (drenados no
`frameTick`), as thumbs (orçamento 2/frame), o `refreshCatalog`
(`listDir` ×N ao abrir menus e após cada file-op), o streaming por
blocos (`readBytesAt` → 1 `openFd` POR bloco no degradado sem mmap), os
saves de cena/layout/autosave/settings e as leituras avulsas (áudio no
1.º play, `.gm` no attach). Em workers já corriam: o ImportJob, o
ThumbJob 3D, o BlackBoxJob e a gravação de áudio (os precedentes da
casa). O boot também espera o ProjectSlot na mesma thread (3 s, com
cv — já limitado).

**A cura — `platform/SafDispatch.h/.cpp` (NOVO)**: um worker ÚNICO de
I/O SAF + o adaptador `SafDispatchIo` (cada método do `SafIo` vira UM
op no worker):

- **THREAD DE TRABALHO**: o `jniSafIo()` do device devolve agora o
  `SafDispatchIo` — a thread do tick NUNCA mais chama o
  `ContentResolver` em própria voz; o worker anexa-se à VM como
  **«goni-io»** (`JniAttach.h` ganha o `kIoThreadName` — o nome separa
  nos tombstones QUEM bloqueia: o sintoma do dono era a «goni-engine»
  presa no `bridgeOpenFd`; agora um provider lento prende a «goni-io»
  e o tick segue).
- **TIMEOUT ~3 s** (`kSafIoTimeoutMs=3000`): a espera de quem chama é
  LIMITADA ao prazo (+ épsilon de escalonamento); esgotado: `false` +
  `timedOut` + o ERRO CLARO «provider SAF não respondeu em 3000 ms
  (openFd 'uri') — o motor segue; tenta de novo quando o provider
  acordar» (o texto chega ao `engine.log` pelo `elog::error` do
  SafStorage E ao caller pelo `err` do SafIo).
- **RESULTADO POR FILA**: cada pedido tem id (`submit`/`poll`
  não-bloqueante — o molde assíncrono); o resultado final (ok/erro/
  timeout) chega pela fila interna; o resultado TARDIO do provider é
  DESCARTADO honestamente (o fd que entretanto abriu FECHA no worker —
  sem leak; linha «saf-io: resultado TARDIO descartado» no log).
- **DISJUNTOR**: depois de UM timeout o circuito abre por
  `kSafIoCooldownMs=5000` — os ops seguintes FALHAM RÁPIDOS («provider
  degradado — circuito aberto (falha rápida; nova sonda em ~N ms)»),
  avaliados NO CHAMADOR (mesmo com o worker preso num binder de 5 s, o
  op novo recusa ao instante — o custo total de um provider morto é UM
  prazo, não N; passado o cooldown o próximo op é a sonda).
- **INSTRUMENTAÇÃO**: cada op é medido (`steady_clock`); >100 ms
  (`kSafIoSlowAlertMs`) = alerta «saf-io: LENTO op=… ms=…» no
  engine.log + contadores (`calls/slow/timeouts/failFast/tarde/pior`)
  na `safIoStatsText()` — a linha entra no `probe()` do detector de
  travamento (R-079): com a fila parada e timeouts>0, o provider é o
  suspeito com NOME.
- **O encerramento é honesto**: `safIoShutdown()` no fim do
  `android_main` (join, nunca detach); idempotente; o worker RENASCE
  no re-entry do editor («Sair para projetos» → novo `android_main`).

**A serialização do `SafStorage`** (a corrida que o `rangeMu` do
conversor documentava): os métodos públicos ganham um mutex RECURSIVO
(as caches `dirUris_`/`fileUris_` e o mapa de write-streams nunca
foram thread-safe; agora a regra vive NA FONTE). Custo declarado: um
op do tick que chega a meio de um op de um worker espera pelo mutex
deste (LIMITADO ao prazo do worker — o pin do c33_virtual afere o
total < ~3,6 s; um lock mais fino por cachê é dívida documentada).

**As importações copiam primeiro para a pasta do projecto** (o
auditado): o fluxo JÁ copiava a fonte para `source/` ANTES da
conversão (`importFile` passo 1: `copyToStorage` streaming → o BIN do
streaming lê a CÓPIA pelo fd do bridge) e o picker SAF da Java já
faz staging no cache-dir numa thread própria (`ProjectImport.stage`,
executor Java — zero binder na engine). A 1.2.10 AFERRA o contrato
(FASE 1.2.10 do c33_virtual + os pins `safstream_*` de sempre) e
documenta-o; NADA mudou no fluxo porque ele já era o pedido.

### §1.2 O HUB e o EDITOR com os tokens dos mockups (o item 2)

**Os tokens** (`IllusionTheme.kt` — a fonte única de sempre): a escada
de superfícies muda da família GRAFITE neutra para a **AZUL-ESCURA**
dos mockups (bg `#07090F` · panel `#0D1118` · panelAlt `#131826` ·
element `#151B2A` · elevated `#1B2334` · toolbarBg `#0F1420`; os NOMES
mantêm-se — toda a UI herda sem tocar em mais nada) + os tokens novos
`hairline`/`hairlineSoft` (a borda fina 1dp), `electricAccent`
(`#4D9AFF` — o destaque), `selectedRow` e em `IllusionDims`:
`cornerSm 4dp`/`cornerMd 6dp`/`hairline 1dp`/`dockPeek 30dp`/
`dockOpen 188dp`/`sideRailW 168dp`/`sideRailWCompact 56dp`.

**Os componentes reutilizáveis** (`editor/IllusionPanels.kt`, NOVO):
`PanelShell` (painel com borda fina e cantos pequenos SÓ nos lados que
encaram a viewport — `CornerSet`), `CollapsibleSection` (cabeçalho
32dp com chevron rodável, barra de acento elétrica quando expandido,
linha inteira clicável ≥40dp) e `MiniTabRow` (separadores compactos
30dp; o activo com `selectedRow` + texto eléctrico + traço 2dp).

**O HUB** (`hub/HubPortal.kt` reescrito + `hub/HubChrome.kt` NOVO +
`ProjectManagerActivity.kt`): a barra lateral do mockup
(Projetos/Instalar/Definições/Ajuda — só ícones abaixo de 640dp de
largura) com o **olho pequeno** (o composto estático
`hub_eye_static`, descodificado com `inSampleSize` 1024→128px — ~64 KB
não 4 MB) e «ILLUSION» espaçado; o cabeçalho com o título da página e
os botões **Add**/**Novo projeto**; a **pesquisa** («Pesquisar
projetos…») filtra por nome; a linha do projecto mostra thumb, nome,
**«há X horas»** (`ProjectsFormat.relativeTime` — existia ÓRFÃO,
agora ligado), o **caminho** (`folderLabel`) e o menu ⋮
(Renomear/Duplicar/Apagar intactos); a página **Instalar** (versão
real via BuildConfig, dispositivo, Android, RAM, «o que testar no
C33») e a página **Ajuda** (4 secções com texto VERDADEIRO lido do
README); o **rodapé** com «ILLUSION v1.2.10 (vc 173)»; **SEM fundo
animado** (o `EyeBackground` deixa de ser invocado; o toggle «Animação
reduzida» sai — era o único consumidor). NOTA honesta: o modelo
`VvProjects.Entry` NÃO tem campo de versão por projecto (só
name/uri/createdAt/editedAt) — a «versão» do mockup fica coberta pelo
rodapé (a versão REAL da app); um campo por projecto é mudança de
modelo, proposta para fase futura.

**O EDITOR** (`EditorOverlay.kt` + `InspectorPanel.kt` +
`EditorTopBar.kt` + `ConsolePanel.kt` + `settings/SettingsPage.kt`):
os painéis dokados vestem o `PanelShell` (borda fina + cantos);
o **PAINEL INFERIOR** do mockup nasce recolhível (`EditorBottomDock`):
recolhido = só a fila de separadores (30dp), aberto = 188dp com os
separadores **Consola / Definições do Projeto / Desempenho /
Animação** (o corpo da Consola e das Definições é O MESMO das janelas
flutuantes — extraído para `ConsoleBody`/`ProjectSettingsBody`; o
Desempenho mostra as métricas do snapshot em mono + a versão; a
Animação entra em modo `compact` — o item 3); o **INSPECTOR em
secções** (a ordem do mockup): «Visibilidade» e «Transform» viram
`CollapsibleSection` (estado persistido na tabela `collapsed`
existente) e o Material promove-se a sub-secção dentro do MeshRenderer
(os 5 slots de textura) — NENHUMA prop saiu (o gate R-078 continua
verde com os 114 campos); a **TOOLBAR do viewport** na ordem do
mockup: **Seleccionar** (o modo 3 NOVO da engine — o gizmo desliga, o
toque é só pick) · mover/rodar/escalar (de sempre) · **Grelha** (o
comando `setViewportLayer` NOVO — os masks do `gldbg`, session-only,
com o estado publicado no snapshot `viewportLayers`) · **Câmara
(repor)** (o resetCamera de sempre, agora rotulado) · **Perspectiva**
DESABILITADA com o selo «em breve» (a engine NÃO tem câmara de editor
ortográfica — o `CameraComp` de JOGO tem `ortho`, a do editor não; o
padrão da casa: desactivado honesto, nunca botão morto); todos os
botões ≥40dp de alvo (os antigos estavam a 32dp — subiram).

### §1.3 O céu implícito, o gizmo, os keyframes e o painel de Animação (o item 3)

- **O WorldEnvironment IMPLÍCITO EDITÁVEL**: `populateStarter`
    (core/Project.cpp) passa a criar o TIC «Ambiente» (Environment,
    `ambient 1.15`) TAMBÉM no starter VAZIO — todo o projecto novo nasce
    com o céu visível e editável no Inspector desde o 1.º frame (o vazio
    de antes era o céu da casa SEM dono). Os projectos ANTIGOS não mudam
    um byte (o populate corre SÓ no `createNew`).
- **O gizmo da câmara com tamanho razoável** (`ui/CamGizmo.h`): o glifo
  20→**24dp**, o handle 10→**12dp**, os RAIOS DE TOCUE 18/16→**40dp**
  (a regra permanente do dono) e o preview do frustum 48..120→**56..144dp**
  — os pins D20 de ÁREA (≤4% sem/≤6% com seleção) continuam a mandar e
  o dump `docs/hotfix19b-gizmo-medidas.json` REGENEROU: 2,86%/3,67%
  (verde com folga).
- **Keyframes só no canal escolhido**: o contrato do `addKey` da bridge
  JÁ É por-canal (a chave cai EXCLUSIVAMENTE na faixa pedida
  `pos`/`rot`/`escala`/joint — nunca nas outras); a 1.2.10 AFERRA-O
  com o pin novo `animation_bridge_addkey_so_no_canal_escolhido`
  (a faixa pedida nasce SOZINHA; as outras ficam intocadas; re-gravar
  no mesmo tempo = UPDATE, nunca duplica).
- **O painel de Animação compacto por baixo**: o separador «Animação»
  do dock inferior corre a timeline completa em modo `compact`
  (padding apertado) POR BAIXO do viewport — a janela flutuante
  continua a existir (os dois caminhos).

## §2 O que ficou ADIADO (com o motivo — nada escondido)

1. **A PERSPECTIVA ortográfica no EDITOR** — desactivada «em breve»: a
   câmara do editor (`render/Camera`) é perspectiva-only; o picking e
   o gizmo assumem o raio persp. Um modo orto do EDITOR é o ray-cast
   ortográfico + revisão das fórmulas — campanha própria (o
   `CameraComp` de JOGO já tem `proj:ortho` serializado e usado no
   Play).
2. **O lock fino do SafStorage** — o mutex recursivo serializa os
   métodos INTEIROS (incl. a espera do dispatch); um op do tick que
   colide com um op de worker espera pelo resto da janela DELE (≤1
   prazo, medido <3,6 s no c33_virtual). O lock por cachê
   (dirUris_/fileUris_ com mutex curto + serialização só das
   resoluções/creates) é a dívida — o risco de duplicar ficheiros no
   SAF (o bug histórico dos « (1)») não se paga por pressa.
3. **O browser de import síncrono no tick** (`browserImportAudio/
   Hdri/ParticleTex` no main.cpp): leem caminhos REAIS do All Files
   (rápidos), não `content://` — fora do sintoma do dono; mover para o
   ImportJob é follow-up natural.
4. **A versão por projecto na linha do hub** — o modelo não tem o
   campo (ver §1.2).
5. **O ícone «Seleccionar»** usa o glifo `move` do set existente (não
   há cursor no `IllusionIcons`) — um glifo dedicado é polimento.

## §3 Os pins novos (11 no core + 25 checks no c33_virtual)

`tests/test_saf_dispatch.cpp` (NOVO, 8 testes):
`politicas_puras` (as constantes da casa 3000/5000/100 + a tabela
`safGatePlan` + os nomes das threads) · `passa_e_mede` (os 4 kinds +
o ADAPTADOR SafDispatchIo + o err do alvo VERBATIM) ·
`timeout_erro_claro_e_disjuntor` (a espera <380 ms com provider de
400 ms; o erro nomeia o prazo e o op; o op seguinte falha <100 ms
«degradado»; o TARDIO descartado com o fd FECHADO — via
`fcntl(F_GETFD)`; o cooldown passa e a sonda volta) ·
`resultado_por_fila` (o submit/poll não-bloqueante; a fila só entrega
com o provider respondido ≥750 ms; entregue 1×) ·
`alerta_lentidao_100ms` (150 ms = lento contado; o LOG é aferido no
c33_virtual) · **`provider_de_5s`** (O PIN DO DONO: o provider de
5000 ms com os DEFAULTS da casa — desiste aos ~3 s com o erro «não
respondeu em 3000 ms»; o op seguinte <300 ms «degradado»; o tardio de
5 s descartado) · `shutdown_e_rearranque` (o «não arrancado» honesto;
drena; REARRANCA — o re-entry do editor) · `saf_engine_jni_saf_io_…`
(o jniSafIo() do MOTOR despacha e encerra limpo) ·
`saf_storage_serializado_entre_threads` (2 threads × 240 ops no mesmo
SafStorage — as caches serializadas).

`tests/test_editor_bridge.cpp` (+1): `bridge_gizmo_selecionar_e_
camadas_do_viewport` — o modo 3 aceite com eco no snapshot; o
`setViewportLayer` grid off/on refletido em `viewportLayers`; a camada
desconhecida recusada; sem host não crasha.

`tests/test_animation_bridge.cpp` (+1): o «só no canal escolhido»
(§1.3).

`tests/test_project.cpp` (recalibrado): o starter VAZIO agora tem
1 TIC «Ambiente» com Environment (era `count()==0` — CONTRATO NOVO do
dono).

`tests/test_cameratic.cpp` (recalibrado): o D20 com o glifo 24/handle
12 + os raios de hit ≥40dp.

`tests/c33_virtual.cpp` — **FASE 1.2.10** (25 checks): a montagem
espelha o device (`SafStorage(SafDispatchIo(provider lento))` no
`g_storage` do MOTOR): (a) um op preso no «import worker» NÃO pára o
tick (**≥20 frames REAIS enquanto o provider dorme 5 s**); (b) quando
É a vez do tick (o fsWriteText da bridge drenado no frameTick) o
pagamento é LIMITADO (<~3,6 s) e a UI vê a causa pela fila
`fsResults`; (c) o 2.º op do tick falha RÁPIDO (<600 ms) com o log do
disjuntor; (d) o TARDIO descartado (contador + log); (e) o provider a
150 ms completa e o alerta «saf-io: LENTO» fica no engine.log; (f) o
shutdown limpo. + 3 checks do SKYBOX IMPLÍCITO na FASE 13.9 (com o
TIC «Ambiente» o clear da viewport É o skyColor do Environment; sem
ele volta ao token de sempre).

## §4 A validação (evidências reais — sandbox g++ 14.2, 2 cores)

- **Suite completa SEM GONI_SKIP** (local): 1472 testes — verde com
  DUAS exceções documentadas de sempre: a **R-039** (50M verts —
  `errno 28` ENOSPC: a fonte de 1754 MB não cabe no disco da sandbox;
  o CI é o árbitro) e a **flake do streaming** (verde isolada ×3 —
  «o CI é o árbitro», a nota da 1.2.9 mantém-se).
- **c33_virtual**: **1150 checks, 0 falhas** (HARNESS VERDE — com os
  25 checks novos da FASE 1.2.10 e os 3 do skybox).
- **Provas de mutação (coladas)**:
  - **M-80A** (o prazo morto: `kSafIoTimeoutMs` 3000→300000):
    VERMELHO ×8 — `saf_dispatch_provider_de_5s` falha em
    `!d.run(...)`, `r.timedOut`, `r.err.find("não respondeu em 3000
    ms")`, `el < 4600.0`, `!d.run(rootDocOp(), r)`,
    `r.err.find("degradado")` … (o op esperou os 5 s do provider — o
    congelamento de sempre); REPONTO: VERDE.
  - **M-80B** (o disjuntor morto: o portão do chamador nunca abre):
    VERMELHO ×5 — `msSince(t1) < 100.0`,
    `r.err.find("degradado")`, `!r.timedOut`, `s.timeouts == 1` … (o
    2.º op voltou a pagar o prazo inteiro); REPONTO: VERDE.
- **GATES todos verdes** (depois da última edição de docs):
  scope-check (15 ficheiros no scope) · docs-lint · docs-lint-state ·
  R-077 (diálogos) · R-078 (**114 campos** — o Inspector em secções
  não perdeu NENHUMA prop) · gmesh-docs · ui-vocab · theme-hex (0 hex
  fora do Theme) · hierarchy · **D20** (o dump REGENERADO: 2,86% sem /
  3,67% com — pins ≤4%/≤6%; o contrato do preview 56..144dp no
  script) · jni-parity · projects-ui (o CONTRATO NOVO do hub:
  sidebar/pesquisa/rodapé/Instalar/Ajuda + o INVERSO do EyeBackground)
  · overlay-layout (a secção D do hub reescrita; A/B/C intactas) ·
  reload-concurrency · glyph (acentos) · check_main · link_parity
  (135 TUs) · test_overlay_diag (kotlinc) · release-identity
  1.2.10/173.
- **Kotlin**: a sandbox NÃO tem SDK Android (a lição da casa: «o CI é
  o compilador desta camada» — e FOI): a 1.ª run do CI (47498789072)
  apanhou 6 erros kotlinc, todos cascata de DUAS causas nos ficheiros
  do hub novo — o `rememberSaveable` fora do `runtime.*` (import do
  saveable) e o `contentPadding` num `OutlinedTextField` (parâmetro do
  BasicTextField) — corrigidas no 362bdf0; TODOS os ficheiros do editor
  (IllusionPanels/EditorOverlay/InspectorPanel/EditorTopBar/
  ConsolePanel/SettingsPage/AnimationWorkspace/EditorClient) passaram
  ao compilador do CI À PRIMEIRA. O gate docs-lint(state) apanhou
  também o próprio commit de fix sem STATE.md (a regra §6 — o commit
  documental seguinte fecha o ciclo).

## §5 Limitações declaradas

- NADA disto foi medido no C33 físico (§7 — a lista do dono). Os
  números do c33_virtual são do DISPOSITIVO VIRTUAL (o rasterizador
  honesto, 1150 checks).
- O custo por op do dispatch no caminho rápido é ~dezenas de µs (a
  ida ao worker + cv) — NÃO medido no device; o alerta >100 ms existe
  EXATAMENTE para o dono ver o provider real a resvalar.
- O dock aberto no C33 landscape come altura ao viewport (188dp) —
  nasce RECOLHIDO e recolhe-se com um toque; a validar no device.
- PROVADO: o tick nunca bloqueia >~1 prazo em E/S content:// (pins +
  FASE 1.2.10). HIPÓTESE: o provider real do dono (cartão SD/cloud)
  responde <100 ms na maioria dos ops (o alerta dirá). NÃO
  VERIFICADO: o comportamento no C33 físico.

## §6 Ficheiros mexidos

Código de produto: `app/src/main/cpp/platform/SafDispatch.h` (NOVO) ·
`SafDispatch.cpp` (NOVO) · `platform/StorageBridge.h/.cpp` (o
dispatch + o attach por thread + safIoShutdown/safIoStatsText) ·
`platform/JniAttach.h` (kIoThreadName) · `platform/main.cpp` (o
shutdown; o modo SELECIONAR nos 3 sítios; os hooks viewportLayer) ·
`core/SafStorage.h/.cpp` (o mutex recursivo) ·
`editor-bridge/EditorBridge.h/.cpp` (setViewportLayer +
viewportLayers no snapshot; o fsErr honesto nos fs* mutantes) ·
`editor-bridge/…` (nada mais) · `ui/Toolbar.h` (kGizmoModeSelect) ·
`ui/CamGizmo.h` (as medidas) · `core/Project.cpp` (o Ambiente
implícito) · `app/src/main/cpp/CMakeLists.txt` (SafDispatch nos DOIS
CMakeLists — a regra crítica).
Kotlin: `editor/IllusionTheme.kt` (a escada azul + tokens) ·
`editor/IllusionPanels.kt` (NOVO) · `editor/EditorOverlay.kt` (o dock
+ PanelShell) · `editor/InspectorPanel.kt` (secções) ·
`editor/EditorTopBar.kt` (a toolbar do mockup) ·
`editor/ConsolePanel.kt` (ConsoleBody) ·
`settings/SettingsPage.kt` (ProjectSettingsBody; o toggle do olho
saiu) · `editor/AnimationWorkspace.kt` (compact) ·
`editor/EditorClient.kt` (viewportLayers, aditivo) ·
`hub/HubPortal.kt` (o hub do mockup) · `hub/HubChrome.kt` (NOVO) ·
`ProjectManagerActivity.kt` (a lista/pesquisa/páginas).
Tests: `test_saf_dispatch.cpp` (NOVO) · `FakeSafIo.h` (o knob
slowOpenFdMs/releaseEarly) · `test_main.cpp` (o shutdown no fim) ·
`test_editor_bridge.cpp` · `test_animation_bridge.cpp` ·
`test_project.cpp` · `test_cameratic.cpp` · `c33_virtual.cpp` ·
`tests/CMakeLists.txt`.
Docs/meta: `STATE.md` · `CODEMAP.md` · `CHANGELOG.md` ·
`docs/REGRESSOES.md` (R-080) · `docs/hotfix19b-gizmo-medidas.json`
(regenerado) · `scripts/gizmo_camera_medidas.py` (o contrato 56..144)
· `scripts/projects_ui_check.py` + `scripts/overlay_layout_check.py`
(o contrato do hub) · `docs/adr/ADR-005` (estado) · este relatório.

## §7 O que testar no C33 (a lista do dono — um passo, um resultado esperado)

1. **O TRAVAMENTO**: abrir um projecto cujo provider costuma demorar
   (cartão SD/cloud) → o editor ARRANCA e o LOG diz quem esperou:
   `adb logcat -s GONI | grep saf-io` — RESULTADO ESPERADO: zero
   «TIMEOUT» com o provider rápido; se o provider dormir, UMA linha
   «saf-io: TIMEOUT … circuito aberto» e o editor CONTINUA a
   responder (antes: ecrã morto sem erro).
2. **O sintoma do dono**: com o jogo a correr, abrir
   Assets/Definições (ops fs da bridge) → NENHUM congelamento do
   frame; um «saf-io: LENTO op=… ms=…» esporádico é o provider a
   resvalar (o alerta de 100 ms).
3. **O tomizador**: criar projecto → tocar ADD/criar cena/importar →
   os toques respondem AO INSTANTE (os saves de cena/layout/autosave
   seguem pelo worker).
4. **O HUB**: o ecrã de projectos com a BARRA LATERAL
   (Projetos/Instalar/Definições/Ajuda — só ícones se estreito), o
   olho pequeno no topo da barra, a PESQUISA a filtrar, cada linha
   com o «há X horas» e o caminho, o ⋮ com Renomear/Duplicar/Apagar,
   o rodapé «ILLUSION v1.2.10 (vc 173)» — RESULTADO ESPERADO: fundo
   azul-escuro SEM animação, tudo legível no 800×360dp.
5. **O EDITOR**: os painéis com BORDA FINA e cantos pequenos; o
   Inspector com as secções VISIBILIDADE/por componente/TRANSFORM
   (todas recolhíveis — tocar no título dobra); a BARRA DE FERRAMENTAS
   com SELECIONAR (o gizmo SOME e o toque só selecciona) · mover/
   rodar/escalar · GRELHA (liga/desliga a grelha AO VIVO) · CÂMARA
   (repor) · PERSPECTIVA desabilitada «em breve».
6. **O PAINEL INFERIOR**: a fila de separadores (Consola/Definições/
   Desempenho/Animação) por baixo do viewport → tocar abre (188dp),
   tocar no ACTIVO fecha; a Animação compacta com as faixas e o
   «+ Chave» POR FAIXA (a chave só cai na faixa escolhida).
7. **O CÉU IMPLÍCITO**: criar um projecto VAZIO → a hierarquia tem o
   TIC «Ambiente» e o viewport mostra o céu; seleccionar o Ambiente →
   o Inspector edita o céu (skyColor/skyType) AO VIVO.
8. **O GIZMO DA CÂMARA**: o frustum/corpo da câmara MAIS VISÍVEL que
   na 1.2.9 (24dp) e o DEDO apanha o glifo/handles a 40dp (antes 18).
