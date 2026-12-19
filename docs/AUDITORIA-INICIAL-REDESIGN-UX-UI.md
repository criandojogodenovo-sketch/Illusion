# AUDITORIA-INICIAL-REDESIGN-UX-UI.md — a FASE 1 do REDESIGN COMPLETO UX/UI

Data: 2026-12-19 · Branch: `redesign/ux-ui-mobile-first` (base `c744252`,
a ponta da campanha UI2 FASES 1–9 + a AUDITORIA FORENSE) · Missão:
REDESIGN COMPLETO UX/UI — MOBILE-FIRST, RESPONSIVE, ENGINE-PRESERVING.

> Regra da casa: «Este ficheiro é um ÍNDICE, não é a verdade — a verdade é
> o código». Esta auditoria foi feita LENDO O CÓDIGO (não relatórios):
> os ficheiros do editor Kotlin foram lidos integralmente; a ponte, o hub,
> o olho e os gates foram auditados por leitura completa com ficheiro:linha.
> As validações executadas estão listadas no §10 com o resultado REAL.

## §1 O ESTADO DO REPOSITÓRIO (FASE 0 — verificado ao vivo)

- Remoto real: `criandojogodenovo-sketch/Illusion` (o cabeçalho da missão
  está correto; a secção «Repository» do briefing tem um typo —
  `criandojodenovo` — e o clone existente confirma o nome com «go»).
- `main` remota: `d84a00c` — **24 commits atrás** da base da campanha
  (a campanha UI2 correu em branch própria, como manda a regra).
- Árvore de trabalho: **LIMPA** (0 alterações não commitadas).
- A campanha anterior está PUBLICADA: `origin/ui2/audit-forense-1-9` ==
  local `c744252` (0/0 divergence).
- Nenhuma operação destrutiva foi usada; a branch nova nasce da ponta
  da campanha sem reescrever histórico.

## §2 A ARQUITECTURA REAL DO EDITOR (o que existe de verdade)

Três camadas coexistem, com um contrato claro de coexistência:

1. **A engine C++** (`app/src/main/cpp/`): o núcleo intocável — Scene/TIC,
   renderer GLES, assets, voni, física. O editor C++ «clássico»
   (`cpp/ui/`) continua íntegro como FALLBACK por contrato.
2. **A UI2** (`cpp/ui2/`, 28 TUs, ~9.8k linhas): o sistema de UI 2.0 da
   casa (FASES 1–9 fechadas + auditoria forense — §5 abaixo). Vive dentro
   da própria app C++ (o main.cpp liga o UIApp ao frame). Não é a UI do
   editor Compose — é o sistema visual do runtime.
3. **O overlay Compose** (`app/src/main/java/vv/goni/editor/` + `hub/`,
   ~5.9k linhas): o editor reconstruído em Kotlin/Compose — é AQUI que o
   redesign acontece. A ligação à engine é a ponte
   `cpp/editor-bridge/` (protocolo 2):
   - **Comandos assíncronos** (fila 512, drenada no frameTick): 32 ops
     reais — select/setTransform/createTic/deleteTic/renameTic/
     setTicVisible/duplicateTic/reparentTic/undo/redo/saveScene/play/
     pause/stop/setGizmoMode/setSnap/resetCamera/attach/detach/
     setComponentProp/touchDown|Move|Up/setOverlay/viewportRect/fsList/
     fsListPublic/fsThumb/fsRename|fsMove/fsCopy/fsDelete/fsMkdir/
     fsImport/fsWriteText/ping.
   - **Snapshots ≤10 Hz** (JSON imutável): project, play, overlay,
     viewport echo, gizmoMode, editor (undo/snap/save), dirty, catálogo
     (presets+componentes publicados PELA ENGINE — a UI nunca
     hardcodifica), stats (DrawStats real), selection, hierarchy,
     inspector (transform+componentes com metadados id/tipo/limites),
     console (tail 200), fsResults (anel 8), import.
   - **O rect do viewport é AUTORITÁTIVO da UI** (`viewportRect` +
     clamp na engine + eco no snapshot): o Compose publica o buraco e a
     engine recorta o pass 3D/gizmo/orbit/pick por ele (fallback:
     panelsRect do editor C++).

O model de apresentação actual (1.2.1): `EditorMeasure` — hierarquia
~20%/piso 160dp à esquerda, inspector ~24%/teto 280dp à direita,
**viewport NUNCA <50% da largura**; se os pisos não couberem (corpo
<720dp) os painéis passam a GAVETAS flutuantes sobre a viewport (sem
scrim). Janela: Dialog translúcido em ecrã inteiro, insets UMA vez na
raiz, cutout shortEdges — a cura 1.2.1 da falha no Realme C33.

## §3 FUNCIONALIDADES EXISTENTES (verificadas por leitura de código)

| Subsistema | Estado real (ficheiro:linha verificados) |
|---|---|
| Hierarquia | Árvore por LazyColumn (virtualizada, cenas grandes OK); pesquisa com pais abertos; colapso por nó; visibilidade; acções reais (renomear/duplicar/reparent à raiz/apagar com confirmação); criação pelo CATÁLOGO da engine (`HierarchyPanel.kt`) |
| Inspector | Nome/visibilidade/Transform (9 campos, commit por campo); componentes com props editáveis + clamps da engine; só-leitura MARCADO; secções colapsáveis; adicionar/remover componente com confirmação (`InspectorPanel.kt`) |
| Assets | Navegação real por ProjectStorage (SAF); breadcrumb; grelha+lista com miniaturas da engine (blob/LRU); pesquisa; filtro por tipo; ordenação; criar pasta/renomear/mover/copiar/apagar; importação com progresso real (`AssetsPanel.kt`) |
| Consola | Tail real da engine; pesquisa; filtro por nível (ciclo); cores por nível (`ConsolePanel.kt`) |
| Animação | Estado REAL do AnimationPlayer (leitura); timeline declarada como roadmap — sem sistema fingido (`ConsolePanel.kt:188`) |
| Viewport | Buraco transparente; toques injectados no InputState da engine (slots 0..7); ViewportToolbar flutuante (play/gizmos/snap/repor câmara) |
| Barra topo | Marca+projecto+dirty; toggles de painéis CEDO; undo/redo/save; indicador da bridge; UI clássica C++ (`EditorTopBar.kt`) |
| Estado | StatusBar com DrawStats reais (fps/tics/verts/draws/instâncias) |
| Hub | Duas colunas (40/60) em vidro; olho animado full-screen atrás; criar/importar/definições; grelha de projectos com miniaturas; pesquisa/ordenação; acções reais SAF (`ProjectManagerActivity.kt`) |
| Instrumentação | OverlayDiag loga janela/insets/origem/rect enviado/eco on-change (logcat ILLUSION/OVERLAY) — a evidência da cadeia de medida |
| CI | 5 jobs: core-tests (suíte C++ + 12 gates Python) → c33-virtual (replay) → build-release (APK arm64 assinado) → verify-entry-symbols → init-keystore (só dispatch) |

## §4 OS PROBLEMAS ENCONTRADOS (contra o briefing do redesign)

Confirmados por leitura de código — cada um com a causa real:

| # | Problema | Causa real | Severidade |
|---|---|---|---|
| P1 | **O telemóvel é tratado como desktop encolhido**: no portrait do C33 (360dp úteis) os painéis são GAVETAS de 320/300dp que cobrem ~89% da viewport; a barra de topo concentra ~11 elementos numa linha scrollable; não existe navegação inferior nem modelo um-painel-de-cada-viz | A decisão de layout é BINÁRIA (dock cabe / gavetas) — `EditorMeasure.dockFits` + `wide` — sem classe de dispositivo nem modelo de painéis por folha | **Alta (o cerne da missão)** |
| P2 | **Identidade viola o briefing**: o símbolo actual é um OLHO hiper-realista animado (hub: 9 camadas PNG, 7 animações, ~7.6MB em res/drawable-nodpi) e a tagline «A New Beginning.»; a missão EXIGE o triângulo e PROÍBE o olho | Histórico: a identidade 1.0-1.2 foi «buraco negro+olho» | **Alta** |
| P3 | **Paleta diverge da referência**: acento actual `#3E7BFA` safira; briefing: azul principal `#00A8FF`, secundário `#0066FF`, fundo escuro `#1A1F2E`, branco `#FFFFFF` | `IllusionTheme.kt` herdou a escada grafite da casa 0.12-C | Média |
| P4 | **Barra superior com elementos concorrentes**: projecto + 5 toggles de painel + histórico + guardar + indicador + fallback, tudo na MESMA linha (scroll como «rede de segurança») | `EditorTopBar.kt:75-218` — a 1.2.0 empurrou os toggles para cedo, mas no telemóvel continuam a competir com o estado do projecto | Alta no mobile |
| P5 | **Debugger/Performance não existem como ferramentas acessíveis**: só existem os números da StatusBar; a missão pede-os na navegação inferior com dados REAIS | Nunca foram construídos — não são «perdidos», são ausentes | Média |
| P6 | **Consola sem limpeza de vista**: o comentário do ficheiro descreve o clear da UI mas o BOTÃO não existe | `ConsolePanel.kt` — lacuna entre doc-comment e código | Baixa |
| P7 | **Filtro de nível da consola por CICLO invisível** (tudo→I→W→E num único chip): o utilizador não vê os níveis disponíveis | `ConsolePanel.kt:113-141` | Baixa |
| P8 | **Toque prolongado não usado** na hierarquia (só o botão ⋮) — o briefing pede long-press para acções contextuais «quando apropriado» | Nunca implementado (`combinedClickable` ausente) | Baixa |
| P9 | **7.6MB de PNGs do olho no APK** que o redesign aposenta — peso morto para o perfil C33 (4GB RAM, disco limitado) | `drawable-nodpi/hub_eye_*` (iris 1.4MB, stream_c 1.7MB...) | Média (compat/perfil) |
| P10 | **Breakpoints por largura única sem área útil**: a decisão dock/gaveta mede SÓ a largura do corpo; briefing pede largura+altura+densidade+orientação+espaço após as barras | `EditorLayoutState.remember(bodyWidthDp)` — só a largura entra | Média |

**Problemas por reproduzir no device (não reproduzíveis na sandbox — sem
SDK/emulador; documentado como limitação, §10):** os sintomas visuais do
Grupo B (viewport em fatia, hierarquia comprimida, inspector cortado)
causados pela 1.2.0 já foram CURADOS pela 1.2.1 nos termos descritos —
mas a validação em ecrã real depende do dono (o relatório 1.2.1 declara
«NÃO VERIFICADO em ecrã real»; as screenshots/logcat são do dono).

## §5 A UI2 E OS 5 RISCOS HERDADOS (3.1 do briefing — verificação)

A AUDITORIA FORENSE da campanha anterior (docs/AUDITORIA-FORENSE-UI2-
FASES-1-9.md) fechou os 5 riscos com CURAS + pins colados vermelho→verde
(tests/test_ui2_auditoria.cpp, 6 casos). Verificação DE CÓDIGO desta
auditoria (não por relatório):

1. **Colisão de expansão por 256 posições** → CURADO (D1): a expansão
   passou a chave por UID INTEGRAL (`UIHierarchyView` — tabela por UID,
   sem bit-index mod 256).
2. **Remoção de subárvores com tecto de 72** → CURADO (D2): remoção
   sem órfãs nas tabelas laterais, sem tecto temporário.
3. **12/8 linhas apresentáveis** → CURADO (D3/D15/D17): a janela
   virtual é alcançável pelo arrasto (drag), realce estável, pré-ordem
   com >72 filhos; capacidades honestas (kMaxEntries 64→128, UILibrary
   48→96) com scroll real.
4. **Alegações de zero alocações** → INSTRUMENTADO (D4): mallinfo2,
   0 B/frame em repouso (medido, não alegado).
5. **Métricas de desempenho** → DOCUMENTADAS honestamente na FASE 9
   (repouso 3.38 µs/frame = 0.02% do frame; x86_64 do sandbox/CI
   NUNCA apresentado como Android ARM64).

A suíte C++ foi RELANÇADA nesta auditoria (§10) para confirmar o estado
verde ao vivo. **A UI2 permanece o sistema visual C++ integrado — o
redesign NÃO a substitui nem duplica** (a regra de bloqueio 3.2 do
briefing): o redesign é sobre o overlay Compose do EDITOR.

## §6 O QUE É REUTILIZÁVEL (decisão de arquitectura)

Preservado por inteiro (contrato da missão «engine-preserving»):
- A ponte editor-bridge + o protocolo 2 (32 comandos + snapshot) —
  **ZERO novos comandos precisam de ser inventados** para o redesign:
  os painéis actuais já operam por eles e os novos (Debugger/
  Performance) consomem dados JÁ publicados no snapshot.
- O ViewportHole + ViewportGeometry (toques + rect autoritativo) —
  a espinha dorsal do modelo de medida.
- O OverlayHost + styles.xml (a janela em ecrã inteiro da 1.2.1).
- O EditorMeasure e o INVARIANTE viewport ≥50% no dock (a lei da casa,
  alinhada com «a viewport tem prioridade espacial»).
- TODOS os painéis (HierarchyPanel/InspectorPanel/AssetsPanel/
  ConsolePanel/CreateTicDialog/AddComponentDialog) — funcionam por
  snapshot; mudam APENAS de CONTAINER e ganham refinamentos.
- EditorClient (o decode do protocolo 2 — intocado).
- OverlayDiagnostics (a instrumentação da cadeia de medida).
- O fallback «UI clássica C++» (intocável por contrato).
- A arquitectura do fundo animado do hub (FloatState+1 corotina+partículas
  pré-alocadas+paralaxe observada sem consumir) — o MOLDE é reutilizável;
  o CONTEÚDO (olho) é substituído pelo triângulo.

## §7 O QUE PRECISA DE RECONSTRUÇÃO (e o que NÃO)

| Componente | Acção | Motivo (regra do briefing) |
|---|---|---|
| `EditorOverlay.kt` (o esqueleto) | **Reconstrução do modelo de layout** — 3 classes por área útil (telemóvel/tablet/desktop) + navegação inferior | FASE 3 mobile-first; P1/P4/P10 |
| Barra superior | Reconstrução composta: compacta no telemóvel (menu/estado/guardar/undo/redo/play), toggles só no largo; secundários em menus | FASE 3.1 |
| Fundo do hub | NOVO `TriangleBackground` (Canvas, sem bitmaps) substituindo `EyeBackground`; PNGs do olho arquivados fora de res/ (git mv para docs/arquivo/) | FASE 2.1 (olho PROIBIDO); P2/P9 |
| `IllusionTokens` | Nova paleta (missão: #00A8FF/#0066FF/#1A1F2E/#FFFFFF + escada derivada para contraste) | FASE 2.2; P3 |
| Consola | Chips de nível + limpeza da vista | FASE 8; P6/P7 |
| Debugger/Performance | NOVOS painéis — dados SÓ do snapshot real (bridge/estado/import/DrawStats) | FASE 8; P5 — «não inventar métricas» |
| Hierarquia | Long-press contextual (além do ⋮) | FASE 4; P8 |
| Ícone do launcher | Monograma → marca triangular (gerador novo, o molde scripts/ils_icon_gen.py) | FASE 2.1 |
| Gates CI | Recalibração mínima e documentada (overlay D3: ficheiro do fundo; projects_ui: `TriangleBackground`) | A casa recalibra gates quando a estrutura muda legitimamente (precedentes 0.12-C C-3, 1.2.0) |

**NÃO se reconstrói**: engine C++, ui2/, editor-bridge, EditorClient,
OverlayHost, painéis (conteúdo), ViewportHole, fallback C++.
**Zero linhas C++ novas**: o redesign vive no Compose; a engine
continua intocada (a cláusula «não modificar o core sem necessidade
demonstrada» — não há necessidade).

## §8 DEPENDÊNCIAS E RISCOS TÉCNICOS

- **Acoplamento de gates**: overlay_layout_check.py / projects_ui_check.py
  aferem LITERAIS exactos (HIER_MIN=160f, weight(0.40f), eyeScale=1.8f,
  Text("Criar projeto")...). Cada mudança legítima exige a recalibração
  do gate NO MESMO commit — sem ela o CI fica vermelho (e bem ficará).
- **Kotlin não compila localmente** (sem SDK): a compilação real só
  acontece no job build-release do CI — o risco de erro de sintaxe
  descobre-se lá (mitigado por revisão cuidadosa + CI obrigatório antes
  de fechar).
- **STATE.md viaja com cada commit de código** (gate docs-lint-state).
- **Insets**: a lei «UMA vez, na raiz» (gate A5: exatamente 1
  windowInsetsPadding) — o novo layout de folhas/navegação inferior
  respeita-a (tudo dentro da caixa já com insets).
- **A paridade com o C33 virtual** (replay c33-virtual) não cobre o
  Compose (não há instrumentação Android no CI — declarado no próprio
  gate); a validação visual em ecrã real cabe ao dono (limitação
  honesta, como na 1.2.1).
- **Risco de regressão da viewport**: qualquer painel que cubra o
  buraco muda o rect publicado — o eco no snapshot + o republish
  já defendem o caminho (ViewportGeometry.republish no eco !ok).

## §9 PLANO DE IMPLEMENTAÇÃO (a ordem dos commits)

1. `redesign/2-identidade` — tokens novos + TriangleBackground + hub +
   identidade/ícone triangulares + arquivo dos PNGs do olho +
   recalibração dos 2 gates tocados + STATE.md.
2. `redesign/3-arquitectura` — EditorOverlay 3.0: classes por área útil
   (telemóvel: barra inferior + painel único em folha; tablet: gavetas;
   desktop: dock completo com pegas), barra superior compacta,
   `EditorControls.kt` partilhado + STATE.md.
3. `redesign/4-paineis` — consola (chips+limpar), Debugger, Performance
   (dados reais), long-press da hierarquia + STATE.md.
4. `redesign/5-fecho` — CODEMAP/STATE + docs/REDESIGN-UX-UI.md final +
   verificação CI de ponta a ponta + ciclo iterativo de correcção.

Cada commit: gates Python verdes localmente; CI observado até VERDE
(os 5 jobs); documentação honesta das limitações (sem ecrã real na
sandbox).

## §10 VALIDAÇÕES EXECUTADAS NESTA AUDITORIA (evidência)

| Validação | Resultado |
|---|---|
| git status/branch/remote/ls-remote | limpo; `redesign/ux-ui-mobile-first` == c744252; main d84a00c 24 atrás |
| Leitura integral do editor Kotlin (8 ficheiros) | feita (esta conversa) |
| Leitura integral EditorBridge.h/.cpp + main.cpp (integração) | feita (32 comandos confirmados) |
| Leitura do hub + EyeBackground + VvActivity | feita (contrato do fundo animado extraído) |
| Gates Python (overlay/theme/vocab/projects/hierarchy/glyph/docs-lint) | TODOS VERDES (executados nesta auditoria) |
| Suíte C++ (test_core — incl. os 6 pins da auditoria forense) | **1 511 casos / 0 falhas** (GONI_SKIP=010m,r039,streaming_paralelo — os saltos documentados da casa; a R-039 sozinha falha por ENOSPC físico da sandbox: escreve ~1.75GB e exige 7.4GB+ livres, a sandbox tem 6.9GB — limitação da sandbox, NÃO do código, o precedente F4 §«r039 PROVADO com o limite físico») |
| SDK Android local | INEXISTENTE (compilação Kotlin impossível na sandbox — só CI) |

## §11 LIMITAÇÕES DECLARADAS

- Sem SDK/emulador na sandbox: a validação VISUAL (screenshots por
  dispositivo/orientação/densidade) e a compilação Kotlin não correm
  aqui; o CI (build-release arm64) é a única compilação real disponível.
- As referências visuais do briefing (Grupo A/B) NÃO acompanham a
  sessão (nenhum ficheiro em upload/) — a referência autoritativa são
  as descrições textuais da missão (paleta, triângulo, problemas B).
- Nada nesta auditoria declara validação em ecrã real; o que não foi
  medido está marcado como não medido.

— fim da FASE 1; a FASE 2 arranca no commit seguinte.
