# AUDITORIA-CORRECCAO-UI2-INTEGRACAO.md — a campanha UI2-INTEGRAÇÃO

Data: 2026-12-20 · Branch: `ui2/auditoria-integracao-1` · Base da campanha:
`b1642c8` (a FASE 15 FECHADA — o último commit validado da campanha
anterior; a suíte 1517/0 e o CI verde do run 168 a confirmá-lo). Relatório
anterior: docs/AUDITORIA-REDESIGN-FASE-15.md · Documento de redesign:
docs/REDESIGN-UX-UI.md.

> A fonte de verdade é o CÓDIGO EXISTENTE, o comportamento real da
> aplicação e os testes reproduzíveis. A missão combinava duas campanhas:
> (A) a revalidação da FASE 15 e (B) a auditoria profunda da integração da
> UI 2.0 com a engine — «não basta verificar se um botão existe: é
> necessário descobrir o que acontece quando o utilizador toca nele».
> Cada veredicto abaixo tem ficheiro:linha. O que NÃO correu está
> declarado como NÃO verificado (§11).

## §1 O ESTADO INICIAL (FASE 0 — verificado ao vivo)

| Verificação | Resultado real |
|---|---|
| Branch / HEAD | `ui2/auditoria-integracao-1` criada de `b1642c8` (o commit da FASE 15 presente e idêntico local↔origin — `git rev-parse` 0 divergência) |
| Árvore de trabalho | LIMPA no arranque; `main` NÃO tocada; sem force push; sem reset |
| O commit `b1642c8` | CONFIRMADO presente (o fecho documental da FASE 15 + STATE no mesmo commit) |
| Documentos lidos INTEGRAIS | STATE.md, CODEMAP.md, REDESIGN-UX-UI.md, AUDITORIA-REDESIGN-FASE-15.md, AUDITORIA-INICIAL-REDESIGN-UX-UI.md |
| Ficheiros da FASE 15 | 63 ficheiros no diff c744252..b1642c8 — ZERO toques em app/src/main/cpp/ (a regra «engine-preserving» cumprida) |
| Suíte antes das curas | **VERDE 1517/0** (GONI_SKIP=010m,r039,streaming_paralelo — os saltos documentados; R-039 é ENOSPC físico da sandbox) |
| Gates Python antes das curas | TODOS VERDES (glslang/native_apk não executáveis na sandbox — sem validador/APK local) |
| SDK Android local | INEXISTENTE (a compilação Kotlin real vive no job build-release do CI — a limitação declarada de sempre) |

## §2 A FASE 1 — A REVALIDAÇÃO DAS 8 CURAS DA FASE 15

Cada uma revalidada LENDO O CÓDIGO ACTUAL (não o relatório). As 8
CONFIRMADAS — sem regressões:

| # | Cura da FASE 15 | Evidência no código actual |
|---|---|---|
| 2.1 | Estado inicial por classe | `EditorOverlay.kt:296` — `mutableStateOf(!phone)`; PHONE nasce com a VIEWPORT (a folha NÃO abre sozinha); `rememberSaveable` preserva a escolha; os MESMOS booleans sobrevivem à rotação/troca de classe |
| 2.2 | Insets antes da medida | `EditorOverlay.kt:343-349` — o `windowInsetsPadding(safeDrawing)` UMA vez na raiz e o `BoxWithConstraints` DENTRO do contentor: `maxW/maxH` são o CORPO ÚTIL real (gate A5 + o pin F3/F4 do fase15_check verdes) |
| 2.3 | Slots 64dp | `EditorOverlay.kt:741` — `bodyW / IllusionDims.navTabW.value` com `navTabW = 64.dp` (`IllusionTheme.kt:177`); aritmética re-verificada: 320→4+Mais (320 exacto) · 360→4+Mais (320≤360) · 400→5+Mais (384≤400) · 600/840→as 7 (448) — zero overflow |
| 2.4 | Zero-alocação do triângulo | `TriangleBackground.kt:122-132` — `fillTriangleVerts(out: FloatArray, …): FloatArray` escreve nos 4 buffers `remember { FloatArray(6) }` (vRing/vMark/vInner/vCore); o Path do núcleo reutilizado; partículas pré-alocadas; NENHUMA `triangleVertices(` no ficheiro (pin F8) |
| 2.5 | Amostra por poll | `PerformancePanel.kt:79` — `LaunchedEffect(pollSeq)` com o contador `EditorClient.pollSeq` (sobe a cada decode; `EditorClient.kt:280`); NENHUM SideEffect empurra (pin F10) |
| 2.6 | Consola `>=` + nível pela TAG | `ConsolePanel.kt:76` — `base + i >= clearAfter`; `EditorClient.kt:166-173` — o nível por `" I/GONI"`/`" W/GONI"`/`" E/GONI"` + fallbacks ERROR/WARN (o MESMO contrato do viewer C++) |
| 2.7 | Play exclusivo | `EditorOverlay.kt:378,417-422` — `playing` → SÓ o `ViewportHole` + `return@BoxWithConstraints`; o lado C++ confirmado: `main.cpp:7921` (`composeOn = … && !playMode`), o bloco de play (8687) renderiza full-screen com `drawPlayBar` na safe-area (EditorUi.cpp:5708 — os primeiros 40dp do buraco; INTERACTIVA pelo MESMO InputState) |
| 2.8 | Alvos ≥40dp | Os 4 controlos da FASE 15 a `touchMin` (X da folha `EditorOverlay.kt:706`, fecho das ferramentas `:913`, chips `ConsolePanel.kt:239`, «limpar vista» `:167`); o Pin F16 verde — e o catálogo COMPLETO dos sub-40dp pré-existentes agora vive no §6 (a novidade desta auditoria) |

**Veredicto: a FASE 15 está CORRECTA, COMPLETA e SEM regressões** — a
suíte 1517/0 no arranque confirma-o independentemente.

## §3 AS FASES 2–8 — A AUDITORIA FUNCIONAL COMPLETA

Todos os ficheiros Kotlin do editor lidos INTEGRAIS (16 ficheiros) + a
leitura dirigida na integração C++ (bridge completa, applyAssetPick,
browserImportHdri, o bloco de play, drawPlayBar, o setComponentPropValue
com a lista branca). A MATRIZ FUNCIONAL completa vive no §8. Os achados
estruturais:

### 3.1 A geometria (FASE 3) — CORRECTA
- PHONE: topBar 46dp + folha/buraco (weight) + navegação 52dp + status
  22dp — a viewport = corpo−120dp de chrome; nenhum painel fixo prejudica
  o estreito; a barra larga usa o horizontalScroll como rede de segurança
  declarada;
- TABLET: gavetas `drawerHier/Insp` (300/320dp em corpos ≥600dp — nunca
  o piso 160dp: o piso só existe no modelo, a CLASSE tableta paga 600dp);
- DESKTOP: dock com os pisos/tetos dinâmicos (`hierCeil/inspCeil`) — o
  INVARIANTE viewport ≥50% preservado pelas pegas;
- nenhum diálogo parcialmente escondido (todos por `AlertDialog` material
  — centrados); o conteúdo atrás da barra inferior não existe (a folha
  é o corpo que sobra); a rotação preserva os MESMOS booleans.

### 3.2 A Hierarchy (FASE 4) — FUNCIONAL
O «+» abre o `CreateTicDialog` pelo CATÁLOGO DA ENGINE (13 PresetKind +
o especial Camera — a descoberta real da 1.1.0; o bug histórico «cria
sempre um Label» foi da 1.0.0 e está CURADO); criar→seleccionar→editar
funciona (o createTic devolve o handle; a engine selecciona); UID/handles
preservados pela engine (o `deleteTic` é undoável pelo TicSnap).

### 3.3 O Inspector (FASE 5) — REAL nos campos publicados; UMA LACUNA CURADA
- Nome/visível/Transform (9 campos com commit por campo)/componentes com
  clamps: TODOS escrevem pela bridge (`setTransform`/`setComponentProp`
  com a lista branca do `EditorBridge.cpp:848` — verificada campo a campo
  contra o componentsJson: cada prop writable TEM o par na whitelist);
- **A LACUNA (confirmada):** `mesh`/`tex` do MeshRenderer e `hdri` do
  Environment eram publicados `w=0` — SÓ LEITURA — porque NÃO existia
  fluxo de escrita em lado nenhum do overlay (o `applyAssetPick` vivo só no
  editor C++). O dono importava um modelo e NÃO conseguia associá-lo a um
  TIC pelo Compose. → CURADA nesta campanha (§4).

### 3.4 A física (FASE 6) — HONESTA E CORRECTA
O BodyComp real: 3 tipos (static/character/rigid) × 4 formas (sphere/
aabb/obb/capsule com defaults da casa). Os presets criam as configurações
documentadas (PlayerBody3D=Character+capsule · StaticBody3D=Static+OBB ·
RigidBody3D=Rigid+sphere — Presets.h verbatim). O Inspector publica
type/shape EDITÁVEIS (escrevem de verdade — whitelist confirmada) e
vel/grounded SÓ-LEITURA (estado de runtime — não persiste no .goni);
mass/friction/restitution NÃO existem no motor e NÃO são publicados
(«não apresentar propriedades que o motor não suporta» — cumprido).

### 3.5 Os Assets (FASE 7) — O FLUXO DOS 3 ESTADOS DISTINGUÍVEL
Ficheiro importado (fsImport→importJob com progresso) · registado
(refreshCatalog → g_catalog.meshes/textures) · USADO na cena (só quando o
MeshRenderer aponta) — os 3 estados agora COMPLETOS do lado Compose pela
cura da atribuição (§4). As miniaturas pela bridge (blob LRU); as
referências persistem no .goni (meshPath/texPath no serializer).

### 3.6 O HDRI (FASE 5.2) — a segunda LACUNA curada; a distinção honesta
- IMPORTAÇÃO (PNG equirect do público → textures/hdri_*.png): só pelo
  editor C++ (browserImportHdri) — INALCANÇÁVEL do Compose → CURADA (§4);
- A DISTINÇÃO exigida pela missão, confirmada no código:
  `Environment` usa o HDRI para **a MÉDIA de iluminação ambiente
  (ambientFromAvg — Environment.cpp) e o céu por cor** — NÃO existe IBL,
  environment mapping nem reflexões do HDRI; a casa NUNCA o afirmou (os
  relatórios dizem «o HDRI pela MÉDIA CPU» — verificado);
- `.hdr`/RGBE: fora do escopo HOJE (o aviso do C++ diz-o).

### 3.7 A bridge (FASE 8) — 32→35 comandos, ADITIVOS, sem duplicação
O protocolo SEGUE em 2 (o precedente documentado no EditorBridge.h —
«extensões aditivas futuras»); os 3 comandos novos chamam funções QUE
JÁ EXISTIAM (applyAssetPick/importHdriToEnv) — ZERO semântica nova na
engine, o contrário de «comando duplicado». O estado Kotlin = estado real
da engine: o snapshot confirma cada escrita (o inspector idem).

## §4 AS CURAS IMPLEMENTADAS (FASE 9 — cada uma com causa e evidência)

### 4.1 P1 — A ATRIBUIÇÃO DE ASSETS (a lacuna central)
- **Problema:** mesh/tex/hdri SÓ-LEITURA no Inspector Compose; sem o fluxo
  «importar → aparece em Assets → seleccionar TIC → Inspector → atribuir →
  ver na viewport».
- **Causa técnica:** a bridge não transportava a atribuição; o fluxo real
  (applyAssetPick com resolvers GL) só era alcançável pelos seletores C++.
- **Solução (3 camadas, a engine sempre a dona):**
  - `EditorBridge.h` — os ponteiros `assignMesh/assignTex/importHdri` no
    Host (nullptr = host velho → recusa honesta);
  - `EditorBridge.cpp` — o despacho `assignMesh|assignTex|importHdri`
    com resultado por reqId no anel fsResults; as recusas honestas
    («tic invalido» · «caminho invalido» · «indisponivel» · falhanço com
    causa na consola); o `S.dirty` marca na atribuição (a cena mudou);
  - `main.cpp` — as lambdas bh.* ao `applyAssetPick` (o MESMO caminho do
    seletor C++: guard do picker + snapTic ANTES + pushUndo + toast+log +
    o índice do catálogo por CAMINHO com refresh na falha) e ao
    `importHdriToEnv` — o núcleo do browserImportHdri EXTRAÍDO VERBATIM
    (o wrapper delega — zero duplicação do fluxo PNG);
  - `InspectorPanel.kt` — a LINHA assignável (mesh/tex/hdri): a linha
    inteira é o alvo (40dp — rowH) e abre o `AssetAssignDialog` (fsList
    real de assets/+meshes//textures/ + o NONE «pick 1 do seletor C++»)
    ou o `HdriImportDialog` (fsListPublic — só .png, o browser do
    público); a escolha viaja pela bridge; o snapshot seguinte CONFIRMA.
- **Testes:** `bridge_atribuicao_de_assets` + `bridge_atribuicao_host_
  velho_recusa` (test_editor_bridge.cpp) — o transporte REAL com reqId,
  o NONE, o HDRI (handle+src+name), as recusas (caminho/tic/host-velho/
  falhanço). O applyAssetPick real segue aferido pelos SEUS pins
  (test_assetpick + c33_virtual — 5 chamadas de sempre).
- **Resultado:** o fluxo da missão EXISTS ponta a ponta pelo Compose.

### 4.2 P2 — os alvos de toque sub-40dp (2 curas + o catálogo honesto)
- `TabLabel` (cabeçalho das abas das ferramentas, ~30dp de alvo) →
  `heightIn(min = IllusionDims.touchMin)` (EditorOverlay.kt — o MESMO
  remédio da FASE 15 nos chips);
- o filtro de tipo do AssetsPanel (36dp) → `size(IllusionDims.touchMin)`;
- o RESTO do catálogo sub-40dp (§6) fica DOCUMENTADO como dívida com
  ficheiro:linha — a mesma classe da dívida declarada da FASE 15 (Viewport
  Toolbar 32dp): subir os controlos internos das linhas de 30/40dp
  partiria a densidade dos painéis que o dono já viu; o padrão da casa
  («o alvo é a LINHA» — EditorLayout.h:105) cobre as linhas inteiras.

### 4.3 P2 — a FASE 15 no CI (a lacuna de infra)
O gate `fase15_check.py` corria SÓ localmente (a auditoria achou ZERO
referências no release.yml) — as 8 curas NÃO eram aferidas por RUN. Ambos
os gates (`fase15_check` + o novo `ui2_integracao_check`) agora correm no
job core-tests — as curas ficam postas a ferros POR RUN.

## §5 OS TESTES (FASE 10 — tudo executado nesta sessão)

| Validação | Resultado real |
|---|---|
| A suíte C++ COMPLETA local | **VERDE 1519/0** (1517 + os 2 novos da atribuição; GONI_SKIP=010m,r039,streaming_paralelo — R-039 é ENOSPC físico: 7.4GB vs 6.9GB livres) |
| A bateria de mutações do gate novo | 5/5 MORDEM (M1 a lambda importHdri morta · M2 o dirty apagado · M3 a chamada AssignPropRow renomeada · M4 o wrapper HDRI sem delegação · M5 o NONE tirado — vermelho→verde colado abaixo) |
| O gate novo `scripts/ui2_integracao_check.py` | **VERDE** — 15 aferimentos (I1-I15) sobre as 3 camadas + os testes |
| Todos os gates Python | VERDES (incl. fase15_check revalidado; docs-lint/theme-hex/ui-vocab/hierarchy/glyph/overlay/projects/reload/gmesh-docs) |
| O pino ctx_codemap | exige os ficheiros novos NO GIT — passa com o commit (verificado o mecanismo: `git ls-files`) |
| Build C++ da integração | VERDE (o wiring087 #inclui platform/main.cpp — a compilação do main.cpp aferida no build) |
| A compilação Kotlin | NÃO corre na sandbox (sem SDK — a limitação de sempre); corre no job build-release do CI |
| Build Android/assembleRelease | pelo job APK do CI (o precedente da FASE 15: a verificação de TIPOS vive lá) |

## §6 OS ALVOS DE TOQUE — O CATÁLOGO HONESTO (a missão §2.8)
Auditados VISUAL vs ÁREA REAL separadamente (IconButton material3 tem 48dp
de alvo POR DEFEITO — enforcement automático — os de 32/34dp VISUAIS já
são ≥48dp de toque):
- **A 40dp (curados nesta campanha):** TabLabel · filtro de tipo do Assets;
- **A ≥48dp de toque (enforcement material3):** IconButtons do Assets
  (import/mkdir/vista/ordenar 34dp visuais) · o «+» da Hierarchy (32dp
  visual);
- **SUB-40dp REAIS (dívida documentada, ficheiro:linha):** ViewportToolbar
  + PlayControls 32dp (EditorTopBar.kt:508-559/604-628 — a dívida
  DECLARADA da FASE 15) · TicRow chevron 26/eye 30/⋮ 30 (HierarchyPanel.
  kt:353-406) · InspectorPanel: eye 34 / name-apply 32 / chevron 26 / «−»
  28 / apply-trailing 22-26 (InspectorPanel.kt:106-149/248-273/369-382/
  627-643) · TreeRow 30 (AssetsPanel.kt:663-698) · breadcrumb ~20
  (AssetsPanel.kt:700-731). A LINHA inteira (≥40dp) é o alvo do select em
  todas estas listas — o padrão da casa («o alvo é a LINHA»).

## §7 O QUE FICA ABERTO (declarado, não inventado)

- **A validação VISUAL em ecrã real NÃO correu** (sem SDK/emulador na
  sandbox — a limitação estrutural de sempre; o pin do dono no C33 com o
  logcat ILLUSION/OVERLAY é o caminho de sempre; os novos fluxos logam:
  «bridge: mesh … aplicado» / «environment: HDRI … → …» no engine.log);
- os 32dp herdados da 1.2.0 na ViewportToolbar — decisão do dono (§11 da
  FASE 15); o catálogo do §6 estende-a com ficheiro:linha;
- o `consoleClear`/`consoleFetch` na ENGINE e o fsReadText — extensões
  aditivas futuras (o mesmo §11 da FASE 15);
- a timeline de keyframes (Etapa 5 do ROADMAP — sem sistema fingido);
- o streaming paralelo sob TSAN (a corrida latente documentada §7 do
  STATE — o passo do CI segue continue-on-error);
- o .hdr/RGBE do HDRI (fora do escopo do decoder da casa — o aviso do C++
  diz-o ao dono).

## §8 A MATRIZ FUNCIONAL DA UI 2.0 (a missão §3/§12)

Classificação: [IF]=IMPLEMENTADO E FUNCIONAL · [IP]=IMPLEMENTADO
PARCIALMENTE · [D]=DECLARADO AUSENTE (roadmap) · [R]=ROTEADO à engine REAL.

| Elemento | Acção | Implementação | Resultado real | Estado |
|---|---|---|---|---|
| EditorOverlay raiz | layout por classe | EditorAdaptive pós-insets | corpo real decide; insets 1× | [IF] |
| CompactTopBar ☰ | menu secundário | DropdownMenu | Animação/Debugger/Performance/UI clássica/sair | [IF] |
| undo/redo/guardar | comandos | EditorClient.send | g_undo/saveActiveScene na engine (canUndo/canRedo guardam) | [IF] |
| PlayControls ▶/⏸/■ | play/pause/stop | bridge → bh.enterPlay/leavePlay | o jogo EXCLUSIVO (a cura FASE 15) | [IF] |
| ViewportToolbar gizmos/snap/repor | setGizmoMode/setSnap/resetCamera | bridge | g_gizmo.mode/g_snapValue/cameraReset | [IF] |
| Navegação inferior | openPhoneTool | folha exclusiva + slots 64dp | sem overflow 320-840dp | [IF] |
| Hierarchy pesquisa/colapso/olho | select/setTicVisible | bridge | engine | [IF] |
| Hierarchy ⋮/long-press | rename/dup/reparent-raiz/apagar | bridge undoável | engine | [IF] |
| Hierarchy «+» | createTic | CATÁLOGO da engine | 13 PresetKind + Camera especial | [IF] |
| Inspector nome/visível/transform | renameTic/setTicVisible/setTransform | bridge | 9 campos, commit por campo | [IF] |
| Inspector componentes | setComponentProp | lista branca+clamps | idêntico ao C++ | [IF] |
| Inspector «+ componente» | attachComponent | regras da engine (attachable/requires/presente) | recusas explicadas | [IF] |
| Inspector «− componente» | detachComponent | bridge | Transform recusado pela engine | [IF] |
| **Inspector mesh/tex** | **assignMesh/assignTex** | **bridge→applyAssetPick** | **auto-bind+undo+normalização (ESTA campanha)** | **[IF — CURADO]** |
| **Inspector hdri** | **importHdri** | **bridge→importHdriToEnv** | **PNG equirect→textures/hdri_*.png+ambient médio (ESTA campanha)** | **[IF — CURADO]** |
| Assets navegação/ops | fsList/fsRename/fsMove/fsCopy/fsDelete/fsMkdir | ProjectStorage real | com causa nas falhas | [IF] |
| Assets miniaturas | fsThumb→blob LRU | ThumbIndex da engine | materializa devagar | [IF] |
| Assets import | fsImport→importJob | com progresso real | OBJ/glTF/GLB/PNG/zip/áudio | [IF] |
| Consola chips/filtros/pesquisa | nível pela TAG | ConsoleLine.level | cores/filtros REAIS (cura FASE 15) | [IF] |
| Consola «limpar vista» | corte no índice global | fronteira `>=` | a 1.ª nova ENTRA | [IF] |
| Debugger | leitura do snapshot | nada fabricado | últimas E/W + fsErr + estado | [IF] (leitura) |
| Performance | DrawStats + curva pollSeq | FONTE ÚNICA + medição UI | rotulada honesta | [IF] |
| Animação | leitura do AnimationPlayer | snapshot | timeline = [D] roadmap |
| UI clássica C++ | fallback | setOverlay false | coexistência por contrato | [IF] |
| Hub | criar/importar/projetos/definições | SAF real + TriangleBackground | animação reduzida persiste | [IF] |
| Play em rotação | o buraco recompõe | rememberSaveable | estado intacto | [IF] (código; ecrã §7) |

**Placeholders identificados:** NENHUM — os declarados ausentes (timeline
de keyframes, IBL do HDRI, física de massas) estão DOCUMENTADOS como
ausentes/roadmap em vez de fingidos; o Rigid sem solver de stacking é
PLACEHOLDER DOCUMENTADO da física C++ (BodyComp.h — a casa diz-o).
**Código morto encontrado:** nenhum novo (o EyeBackground foi REMOVIDO na
campanha anterior; os PNGs do olho arquivados por git mv).

## §9 OS FICHEIROS MODIFICADOS (o diff real desta campanha)

| Ficheiro | O que mudou |
|---|---|
| editor-bridge/EditorBridge.h | os 3 ponteiros do Host (assignMesh/assignTex/importHdri) |
| editor-bridge/EditorBridge.cpp | o despacho dos 3 comandos (reqId, recusas honestas, dirty) |
| platform/main.cpp | as lambdas bh.* ao applyAssetPick com undo/guard/catálogo · o núcleo importHdriToEnv EXTRAÍDO (o wrapper delega) |
| editor/InspectorPanel.kt | a LINHA assignável + AssetAssignDialog + HdriImportDialog (+os imports) |
| editor/EditorOverlay.kt | o TabLabel a touchMin (+imports) |
| editor/AssetsPanel.kt | o filtro de tipo a touchMin |
| tests/test_editor_bridge.cpp | os 2 comportamentais + os gravadores do TestHost |
| scripts/ui2_integracao_check.py | NOVO — o gate (15 aferimentos) |
| .github/workflows/release.yml | os 2 gates no CI (o novo + o fase15_check de vez) |
| STATE.md / CODEMAP.md | actualizados no MESMO commit (regra §6; STATE 298<300 · CODEMAP 396<400) |

## §10 A RECONCILIAÇÃO COM AS AFIRMAÇÕES ANTERIORES

- O REDESIGN-UX-UI.md §4 dizia do Inspector «INTACTO (só muda de
  CONTÊINER)» — verdade para a 1.1.0, mas a frase escondia que mesh/tex/
  hdri ERAM só-leitura SEM fluxo de atribuição; agora o §4 da doc ganha a
  correção (o MESH/TEX/HDRI com o fluxo REAL) — corrigida no MESMO commit;
- o AUDITORIA-REDESIGN-FASE-15.md §11 dizia «os 32dp herdados … decisão do
  dono» — CONFIRMADA correcta (não alterada); o catálogo do §6 estende-a
  com o inventário completo;
- o CODEMAP dizia «32 comandos» (herdado da 1.1.0) — agora «os ADITIVOS
  assignMesh/assignTex/importHdri» na linha da ponte.

## §11 AS LIMITAÇÕES HONESTAS

1. **Sem SDK/emulador na sandbox/CI para o Compose**: a validação VISUAL
   (incl. os novos diálogos de atribuição) NÃO correu; a compilação Kotlin
   real acontece no job build-release do CI; a prova em ecrã fica com o
   dono (adb logcat -s ILLUSION/OVERLAY GONI — os fluxos novos logam
   «bridge: mesh»/«environment: HDRI» no engine.log).
2. Os testes da atribuição afiram o CONTRATO DE TRANSPORTE da bridge com
   hosts FAKE (o padrão da casa para a bridge desde a 1.0.0); o caminho
   REAL do applyAssetPick segue aferido pelos pins DELE (test_assetpick,
   c33_virtual) e o wiring087 compila o main.cpp real.
3. O pin do dono no C33 real continua por fazer (o mesmo §11 da FASE 15).

## §12 A ENTREGA

- A FASE 15 revalidada (8/8 confirmadas; sem regressões) ✓
- A auditoria completa (geometria/painéis/hierarchy/inspector/física/
  assets/modelos/HDRI/bridge) com matriz funcional ✓
- A LACUNA principal CURADA (atribuição de assets mesh/tex/hdri — 3
  comandos aditivos + o fluxo no Inspector) ✓
- As 2 curas P2 de alvos + o catálogo honesto dos sub-40dp ✓
- A FASE 15 aferida POR RUN no CI (a lacuna de infra) ✓
- Testes: suíte 1519/0 + 5/5 mutações a morder + todos os gates verdes ✓
- Commits pequenos na branch de trabalho; SEM merge para main; SEM force
  push; **o CI FINAL: o run 170/50517163658 do `ef11d1e` — os 4 jobs
  VERDES na mesma ronda (Testes do core com a suíte 1519 + OS DOIS GATES
  NOVOS NO CI · c33-virtual · APK arm64 assinado — o Kotlin das curas
  COMPILOU e montou · verify-entry-symbols);** cadeia de commits:
  `976fcbd` (a bridge) → `ec1b5c3` (o Inspector) → `b336d55` (os
  testes+gate) → `955f141` (os alvos+CI) → `ef11d1e` (os docs+STATE)

— a campanha fecha; a UI 2.0 ganhou o derradeiro fluxo de EDIÇÃO REAL:
importar → atribuir → ver na viewport, tudo pela bridge, com a engine
sempre a dona.
