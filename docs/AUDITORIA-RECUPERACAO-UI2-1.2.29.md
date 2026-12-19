# AUDITORIA-RECUPERACAO-UI2-1.2.29.md — a recuperação da UI 2.0 e a sua integração na linha 1.2.29

Data: 2026-12-20 · Repositório: `github.com/criandojogodenovo-sketch/Illusion` (o URL
real, verificado pelo remoto local — a missão escreve `criandojodenovo-sketch`; o
repositório acessível É `criandojogodenovo-sketch`) · Missão: «RECUPERAÇÃO E
INTEGRAÇÃO UI2 — aproveitar o trabalho da linha separada da UI 2.0 e integrá-lo na
linha 1.2.29 SEM perder funcionalidades existentes».

> **Execução apenas de LEITURA.** Nenhum ficheiro de código foi alterado, nenhum
> commit foi feito, nenhum push foi enviado, nenhuma branch foi apagada, nenhum
> reset/force-push, `main` NÃO foi tocada, nenhum APK foi gerado. As únicas
> escritas desta sessão foram ESTE documento (não rastreado na árvore de
> trabalho) e a cópia de entrega. Todas as medições abaixo vêm de `git
> show/diff/grep/rev-parse/merge-base` sobre a cópia local sincronizada com
> `origin` (fetch --all --prune no arranque; nenhuma divergência local↔remota
> nas branches auditadas).

## §1 A IDENTIFICAÇÃO DAS LINHAS E DAS VERSÕES (SHAs confirmados)

### 1.1 A base comum das duas linhas

| Ref | SHA completo | O que é |
|---|---|---|
| `origin/main` | `d84a00c6cb5237e670ff869fa1c15c705d8e42da` | o `main` (2026-11-29; versionCode 142, versionName '1.2.1') — **a base comum** de TODAS as linhas de trabalho vivas |

`git merge-base` confirma: o ancestral comum da linha 1.2.29 e da linha UI2 é
`d84a00c` — ou seja, as duas linhas nasceram do `main` da era 1.2.1 e evoluíram
**em paralelo, sem qualquer cruzamento** entre si.

### 1.2 A linha da ENGINE — onde vive realmente a versão 1.2.29

| Ref | SHA completo | versionCode | versionName | Nota |
|---|---|---|---|---|
| tag `v1.2.29-C33` | `0c1f66a6e9ccaf98606757e0525e115763126778` | **192** | **'1.2.29'** (app/build.gradle linhas 39–40) | o estado EXACTO da 1.2.29 |
| `origin/wip/c33-cjx` (HEAD) | `452ed8cdb0e9f125d859a1dfce2a5ca383eabddd` | 203 | '1.3.8' (2026-12-16) | a ÚNICA branch que CONTÉM o commit 0c1f66a |

**A resposta à pergunta «qual é a branch que contém realmente a versão 1.2.29»:**
`git branch -a --contains 0c1f66a` devolve **apenas `origin/wip/c33-cjx`**. A
1.2.29 é um commit INTERMÉDIO dessa branch — o HEAD dela já está em 1.3.8. **Nenhuma
branch tem o HEAD em 1.2.29**; o estado exacto da 1.2.29 é o ponto marcado pela tag
`v1.2.29-C33` (= commit `0c1f66a`, commit-message: «1.2.29: feat(play): O PLAY EM
JANELA SOBREPOSTA + OS PAINÉIS A 1600×720 (RELATORIO-1.2.29.md · R-087)»).

**A lição dos nomes (o aviso da missão cumprido):** os NOMES das branches NÃO são as
versões da aplicação. Medição de `versionName` no `app/build.gradle` de TODAS as 39
branches: `wip/paridade-1.2.13` declara **1.2.25**; `wip/fase2-1.2.9` declara
1.2.9; `integracao-1.2.4` declara **1.2.9**; `wip/c33-cjx` declara **1.3.8**;
todas as `ui2/*` e a `redesign/ux-ui-mobile-first` declaram **1.2.1** (nunca
bumpadas). A ÚNICA âncora verdadeira da 1.2.29 é a **tag** `v1.2.29-C33`.

A linha C33 (a engine) tem 109 commits sobre a base (`d84a00c..0c1f66a`) e
continua PARA LÁ da 1.2.29: 1.2.30 (a4586dd — o fix do print da 1.2.29), 1.2.31,
1.3.0…1.3.8 (452ed8c). **A base de integração pedida pela missão é a 1.2.29
exacta = `0c1f66a`** (ver ponto de decisão D5 no §5).

### 1.3 A linha UI2 — a cadeia completa e a descoberta desta auditoria

A linha UI2 é **uma cadeia linear única** sobre a base `d84a00c` — todas as
branches seguintes são ancestrais directas da seguinte (`merge-base --is-ancestor`
verificado 8/8):

| Branch | SHA completo | Conteúdo |
|---|---|---|
| `ui2/recovery-phase-1-2` | `1126e5e2086ce20083f1fc6080cc42eedc9d4758` | UI 2.0 FASES 1+2 (o núcleo + o motor de layout) |
| `ui2/phase-3-transform` | `11535cf31c56c644e7f90669c298122cc8cc1095` | FASE 3 (transform) + o RELATORIO-FASE3 |
| `ui2/phase-4-renderer` | `d1d2d31b666634cac67d849a685caf2897186e99` | FASE 4 (renderer + assets) |
| `ui2/phase-5-components` | `5bceb450ab80e5774299539959acf720febd2f91` | FASE 5 (17 componentes) |
| `ui2/phase-6-integracao` | `2c5f7e9a9a2643dc2451e25b9ee9f75166f87e24` | FASE 6 (o hospedeiro UIApp no ciclo real) |
| `ui2/phase-7-interaction` | `e6ad97a0a95118b6e2b78b1ff1c3440a2bdacc24` | FASES 7–9 (inspector/hierarquia/biblioteca + estabilização — campanha fechada) |
| `ui2/audit-forense-1-9` | `c744252f9c8fb43789c72ea3afb9116b3d2fe5b0` | a auditoria forense das FASES 1–9 |
| `redesign/ux-ui-mobile-first` | `b1642c820c9eb4b4a72fbeaefd936e15cb4f1745` | a campanha redesign UX/UI FASES 0–15 (mobile-first) |
| **`ui2/auditoria-integracao-1`** | **`bc2ae6f564bc8bb08d71773b0842245479b147f7`** | **a ponta DEFINITIVA: a UI2-INTEGRAÇÃO (6 commits além de b1642c8)** |

**A descoberta material desta auditoria:** surgiu uma branch NOVA no `origin`
durante o fetch inicial — `ui2/auditoria-integracao-1` (`bc2ae6f`,
2026-12-19 17:46, posterior ao fecho da FASE 15 de `b1642c8`). Ela fecha a
campanha «UI2-INTEGRAÇÃO» (a atribuição de assets mesh/tex/hdri pela bridge + os
alvos de toque + os gates no CI), com a suíte **1519/0** e o CI **VERDE** (run
170/50517163658, os 4 jobs, segundo o commit-message). É ESTA a ponta da linha
UI2 que esta auditoria adopta como referência do trabalho a recuperar — contém
TUDO: FASES 1–9 + redesign 0–15 + UI2-INTEGRAÇÃO. A linha UI2 total: **44
commits** sobre a base (`d84a00c..bc2ae6f`).

### 1.4 As dimensões medidas das duas linhas (contra a base comum)

| Métrica | ENGINE até 1.2.29 | LINHA UI2 (até bc2ae6f) |
|---|---|---|
| Commits | 109 | 44 |
| Ficheiros tocados | 333 | 127 |
| Inserções/eliminações | +67.067 / −5.247 | +29.748 / −1.050 |
| `main.cpp` | 13.632 linhas (+2.860/−348 vs base) | 11.479 linhas (+395/−36 vs base) |
| Ops da bridge | **53** (base 36 + 17 novas) | **39** (base 36 + 3 novas) |
| Tests novos | 21 ficheiros | 12 ficheiros (a família ui2_*) |
| Tests/scripts exclusivos | 9 scripts | 4 scripts |
| Suíte declarada | 1528 (1.2.25; nos commits) | 1519/0 (bc2ae6f; nos commits) |
| versionCode/Name | 192 / '1.2.29' | 142 / '1.2.1' (stale) |

## §2 OS SISTEMAS EXISTENTES EM CADA LINHA

### 2.1 O que a versão 1.2.29 JÁ POSSUI (linha C33, 109 commits)

A engine evoluiu da base 1.2.1 até à 1.2.29 por versões sucessivas (todas com
RELATORIO no repositório). Os sistemas, pela leitura dos diffs e das mensagens:

**C++/engine:** FBX 7.x (binário+ASCII, DEFLATE puro — F2); GLB/glTF completo com
skinning e retargeting por nome (F1/F3/F4); física Collider multi-forma +
trigger + máscara (1.2.6); V.ONI FASE 1 + 10 ADRs (1.2.5); os widgets de jogo
em Play InputText/ScrollVert (1.2.7) + DialogRuntime/NPC (1.2.12); o vento e os
perfis (1.2.8); a água e a vegetação (1.2.9); a escultura de terreno + o
heightmap PNG (fase/terreno T2, 1.2.19); o worker SAF em thread própria
(1.2.10); o BootTrace + o hotfix do boot (1.2.27/1.2.28); os renderers no boot
+ o watchdog do «colar» (1.2.26, 1.2.4.3); a reflexão V.ONI/VoniReflect
(1.2.25); ComponentProps/ScriptBridge/AnimationBridge (a bridge da 1.2.29 tem
+4.810 linhas em `editor-bridge/` sobre a base).

**Editor Compose (a casca da 1.2.29):** o dock Consola/Assets (1.2.17); a TABELA
DE REFLEXÃO do Inspector + a whitelist `setComponentProp` (1.2.13); o seletor
de cor (1.2.18); os widgets de valor + o Canva (1.2.22); a toolbar recolhível +
o dock que cabe com `dockClamp` (1.2.21); a JANELA DE ÁUDIO flutuante (1.2.23);
os nomes EN dos TICs + aliases históricos (1.2.24); o banimento da palavra
proibida do produto (1.2.25); **a JANELA DE PLAY SOBREPOSTA com o aspecto das
definições do projeto (`setPlayAspect`/`playWindowRect`/`PlayWindowOverlay`)
(1.2.29)**; o `assetAssign` — o picker de assets do Inspector pela FONTE ÚNICA
`applyAssetPick` com slot 0–4 (1.2.19); o import do heightmap (1.2.19).

**Os ficheiros/sistemas Kotlin que SÓ a engine tem (24, inexistentes na linha
UI2):** `ScriptWorkspace`+`ScriptWorkspaceState` (o editor V.ONI ligado ao
compilador), `AnimationWire`+`AnimationWorkspace` (a timeline de animação),
`AudioTab`, `DialogsTab`, `UiWorkspace` (o editor da UI clássica), `Workspace
FloatingWindow` + `ViewportTouchTracker` (as janelas flutuantes), `EditorHeight
Budget` (o orçamento do dock), `IllusionPanels`, `EditorListIdentity`,
`ColorMath`, `PerfMonitor` (a vigia do «colar»), `EditorAlertDialog`,
`HubChrome`+`HubPortal` (o hub em layout de ferramenta com barra lateral),
`AppSettings`+`SettingsPage`, `CrashCaptureApplication`, `ProjectDocuments`,
`ProjectImport`, `ProjectStorageDiagnostics` (+ a linha `android:name` no
manifest que liga o CrashCapture).

### 2.2 O que a linha UI2 ACRESCENTOU (44 commits, a ponta bc2ae6f)

**O subsistema C++ `ui2/` (30 ficheiros, FASES 1–9 — o coração recuperável):**
`UID/UIDocument/UIHierarchy` (F1); `UIViewport+UILayoutEngine` (F2 — âncoras,
Fixed/Stretch/Hug/Fill, Column/Row, invalidação); `UITransformEngine` (F3 —
Mat2D, local/global, invalidação descendente); `UIAsset+UIRenderer` (F4 — emite
nos QuadBatch/Renderer EXISTENTES, zero shaders novos); `UIComponents` (F5 — 17
componentes); `UIApp` (F6 — o hospedeiro no ciclo real INIT/feed/draw/TERM);
`UIInspector` (F7); `UIHierarchyView+UILibrary` (F8); a estabilização (F9).
Tudo C++17 puro, isolado num directório próprio, com **zero toques da engine**
— a zona de transplante mais limpa da integração.

**Os ganchos no `main.cpp` (11.479 linhas):** o global `ui2::UIApp g_ui2` + o
include; a montagem no INIT_WINDOW (fonte/GpuAssets/textura branca + os sinks
acção/IME); o `g_ui2.term()` no TERM_WINDOW e no arranque; o `g_ui2.resize` no
`applyContentRect` (safe area); no `frame()`: `g_ui2.dock(viewRect…)` +
`g_ui2.feed(g_input)` ANTES de todos os consumidores + a máscara `ui2Claimed`
somada ao orbit/look/tap-clear (3 sítios) + **4 pontos `g_ui2.draw()`** (o UI2
por CIMA da UI antiga); o parâmetro `jaReclamado` no `feedGizmo`; **14 sítios
`set_texture_catalog`** após cada `refreshCatalog()`; a extracção VERBATIM
`importHdriToEnv` (o núcleo do `browserImportHdri`) com o wrapper a delegar.

**A bridge (3 comandos aditivos + 3 ponteiros no Host):** `assignMesh`/
`assignTex`/`importHdri` com reqId no anel fsResults, recusas honestas e o
`S.dirty`.

**O redesign UX/UI mobile-first (FASES 0–15):** o `EditorAdaptive` por ÁREA
ÚTIL (TELEMÓVEL <600dp: folha + navegação inferior de 64dp/aba; TABLET
600–840: gavetas; DESKTOP ≥840: dock profissional com pegas); a paleta sapphire
(#00A8FF/#0066FF/#1A1F2E) no `IllusionTheme`; o `TriangleBackground`
(vectorial, zero PNGs — o ANTI-olho: os 9 PNGs do olho arquivados em
`docs/arquivo/identidade-olho/` via git mv, o `EyeBackground.kt` APAGADO); o
launcher adaptativo novo; a consola com níveis pela TAG I/W/E-GONI; o
`DebuggerPanel` e o `PerformancePanel` (DrawStats por poll); o PLAY de
apresentação EXCLUSIVA (FASE 15: em play SÓ o `ViewportHole` a full-screen); os
alvos ≥40dp; 63 ficheiros da FASE 15 SEM UM ÚNICO toque em cpp/.

**A UI2-INTEGRAÇÃO (os 6 commits da ponta):** o fluxo de ATRIBUIÇÃO de
assets pelo Compose (a LINHA assignável mesh/tex/hdri no Inspector + o
`AssetAssignDialog` por fsList + o `HdriImportDialog` por fsListPublic); os
alvos P2 (TabLabel/filtro do Assets); os gates `ui2_integracao_check.py` e
`fase15_check.py` NO CI; os docs + STATE/CODEMAP.

## §3 AS DIFERENÇAS ENTRE AS IMPLEMENTAÇÕES

**A natureza das duas linhas:** partindo do MESMO `main` (1.2.1), a linha C33
evoluiu a ENGINE e o editor-ferramenta (desktop-first: dock, workspaces,
janelas flutuantes, hub com barra lateral); a linha UI2 congelou a engine na
base e evoluiu a INTERFACE (o subsistema C++ ui2/ + a casca mobile-first). São
duas evoluções do MESMO conjunto de 20 ficheiros Kotlin da base — nunca
cruzadas.

1. **A arquitectura do editor.** A 1.2.29 tem o WORKBENCH: dock inferior com
   abas + as janelas flutuantes dos workspaces + o hub de ferramentas. A UI2
   tem a CASCA ADAPTATIVA por classes de largura (folha/gaveta/dock). **A
   casca da UI2 nunca viu os 24 ficheiros da engine** (Script/Animation/Audio/
   Dialogs/Ui workspaces, settings, hub chrome/portal, janelas flutuantes) —
   o redesign foi feito sobre a estrutura da era 1.2.1.
2. **O protocolo da bridge.** Base: 36 ops. Engine: 53 (+17, incl.
   `assetAssign`, `setPlayAspect`, `playWindowRect`, `scriptCreate`,
   `sculptSet`, `terrainHeightmap`, `uiAddElement`, `animAttachGm`…). UI2: 39
   (base + `assignMesh`/`assignTex`/`importHdri`). **As duas linhas
   resolveram a MESMA lacuna de formas diferentes**: a engine tem
   `assetAssign` (kind mesh/texture + slot 0–4 + msg, FONTE ÚNICA
   applyAssetPick, desde 1.2.19); a UI2 tem `assignMesh`/`assignTex` (sem
   slot) — duplicação funcional com assinatura mais fraca.
3. **A identidade dos handles NO JSON — A QUEBRA ESCONDIDA.** A engine 1.2.29
   emite `h`/`selection` como **STRINGS decimais do u64** (`handleJson`,
   EditorBridge.cpp:203 — «os slots 3 e 4 da geração 1 viravam ambos
   4.2949673e+09»); os comandos ACEITAM string OU number legado (`readHandle`).
   A UI2 LÊ com `o.optDouble("h", 0.0).toLong()` (EditorClient.kt — decodeTic/
   decodeInspector/selection). Com a bridge da engine, `optDouble` de uma
   string devolve o fallback **0** — a selecção/hierarquia/inspector ficam
   TODOS quebrados sem adaptação.
4. **A apresentação de Play.** Engine 1.2.29: a janela sobreposta com o
   aspecto do projeto (`PlayWindowOverlay`/`PlayWindowHole`/
   `PlayWindowGeometry`→`playWindowRect`). UI2 (FASE 15): o play EXCLUSIVO
   full-screen (só o ViewportHole + o bloco de play do main.cpp a 8687 +
   drawPlayBar na safe-area). Dois desenhos intencionais para a mesma função.
5. **O hub/identidade.** Engine 1.2.10: layout de ferramenta com barra
   lateral (o EyeBackground desinvocado — o ficheiro fica, código morto).
   UI2: o hub mobile-first + o `TriangleBackground` animado + o launcher
   novo (o olho APAGADO e arquivado).
6. **O Inspector.** Engine: a TABELA DE REFLEXÃO (ComponentProps — 1.2.13+,
   props tipadas com min/max/step/hex, whitelist, clamps, o seletor de cor,
   os widgets de valor). UI2: as linhas próprias + a atribuição de assets.
   Os FORMATOS do snapshot `components` descem do mesmo tronco base (id/k/v/
   w/t…), mas a engine publica MUITO mais (o corpo inteiro da reflexão).
7. **Versão/identidade de release.** Engine: 192/'1.2.29' (gate R-015
   release-identity). UI2: 142/'1.2.1' (nunca bumpada — a versão da
   integração é um ponto de decisão D4).

## §4 OS CONFLITOS ENCONTRADOS

### 4.1 A zona de contacto: 25 ficheiros tocados pelas DUAS linhas

Medição `diff d84a00c→`cada ponta; numstat +/− por lado (E=engine 1.2.29, U=UI2):

| Ficheiro | E | U | Classificação |
|---|---|---|---|
| `cpp/platform/main.cpp` | +2860/−348 | +395/−36 | **O conflito central** — mesmas funções: `feedGizmo`, `browserImportHdri`, `applyContentRect`, `importJobFinish`, `postLoadMigrateAndFixup`, `frame()` (draw/claims), INIT/TERM |
| `cpp/editor-bridge/EditorBridge.cpp` | +2162 (restruturado) | +59 (aditivo) | inserção dos 3 ops no `execCommand` reordenado |
| `cpp/editor-bridge/EditorBridge.h` | +162 (Host crescido) | +21 (3 ponteiros) | o Host da engine + os 3 ponteiros — união possível |
| `cpp/CMakeLists.txt` | +133 (fontes novas no meio) | +50 (ui2/ no fim) | ambos acrescentam ao MESMO alvo `goni_vv` — união textual directa |
| `tests/CMakeLists.txt` | +133 | +20 | idem, união das listas |
| `tests/test_editor_bridge.cpp` | +1110/−17 | +144/−0 | o `TestHost` evoluiu nos DOIS lados — reconciliar os gravadores |
| `EditorOverlay.kt` | +715/−220 | +673/−242 | **ambos pesados** — a casca inteira |
| `EditorTopBar.kt` | +558/−185 | +310/−45 | **ambos pesados** |
| `InspectorPanel.kt` | +990/−422 | +417/−2 | **ambos pesados** — o maior ficheiro do merge |
| `ConsolePanel.kt` | +26/−102 | +106/−38 | ambos moderados |
| `EditorClient.kt` | +803/−96 | +32/−2 | a engine reescreveu o protocolo; a UI2 tocou pouco |
| `ProjectManagerActivity.kt` | +351/−705 | +12/−11 | a engine reestruturou o hub; a UI2 tocou leve |
| `IllusionTheme.kt` | +44/−8 | +72/−63 | tokens C33 vs paleta sapphire |
| `IllusionIcons.kt` | +11/−0 | +36/−0 | ambos ADITIVOS — união |
| `AssetsPanel.kt` | +120/−215 | +3/−1 | a engine reescreveu |
| `HierarchyPanel.kt` | +105/−93 | +10/−2 | idem |
| `CreateTicDialog.kt` | +178/−62 | +1/−1 | idem |
| `OverlayDiagnostics.kt` | +67/−39 | +26/−0 | moderado |
| `EyeBackground.kt` | +191/−372 | **APAGADO** | conflito EXISTÊNCIA (a engine já o não invoca) |
| `.github/workflows/release.yml` | +35/−2 | +17/−0 | ambos aditivos (gates) — união |
| `scripts/overlay_layout_check.py` | modificado | modificado | reconciliar |
| `scripts/projects_ui_check.py` | modificado | modificado | reconciliar |
| `CODEMAP.md`/`STATE.md` | mantidos (291/399) | mantidos (299/396) | reescrever no merge (regras da casa §6, tetos <300/<400) |
| `.gitignore` | idem | idem | trivial |

### 4.2 Os conflitos FUNCIONAIS (mesma função, duas soluções)

| # | Função | Solução ENGINE 1.2.29 | Solução UI2 | Resolução proposta |
|---|---|---|---|---|
| F1 | Atribuição mesh/tex pelo Compose | `assetAssign` (1.2.19; slot 0–4 + kind + msg; EditorClient.kt:700; InspectorPanel viaAssign) | `assignMesh`/`assignTex` (UI2-INTEGRAÇÃO; sem slot) | **manter a da engine** (a regra «não reimplementar»); adaptar os diálogos da UI2 ao `assetAssign` |
| F2 | Import HDRI pelo Compose | — (não existe; só o browser C++) | `importHdri` + `importHdriToEnv` + `HdriImportDialog` | **portar a da UI2** — funcionalidade genuinamente NOVA |
| F3 | Painel de desempenho | `PerfMonitor` (a vigia do «colar») | `PerformancePanel` (DrawStats por poll) | **manter OS DOIS** (funções distintas); hospedá-los na casca adaptativa |
| F4 | Apresentação de Play | janela sobreposta (1.2.29) | exclusivo full-screen (FASE 15) | **PONTO DE DECISÃO D1** (ver §5) |
| F5 | O hub | barra lateral de ferramenta (1.2.10) + crash-capture/import/settings | hub mobile-first + TriangleBackground | **PONTO DE DECISÃO D2** — a arquitectura da engine + a identidade da UI2 |
| F6 | A identidade visual | tokens C33 + olho-morto | paleta sapphire + triângulo + launcher | **PONTO DE DECISÃO D3** |
| F7 | A consola | a do dock (1.2.17) | níveis pela TAG + chips + «limpar vista» (FASE 15) | o comportamento da UI2 DENTRO da casca unificada |

### 4.3 As quebras de protocolo e de infraestrutura

1. **Handles string vs number** (§3.3) — quebra TOTAL da selecção se não
   adaptada: é o risco nº 1 da integração, silencioso (compila e corre; os
   handles é que chegam a 0).
2. **O `TestHost` do `test_editor_bridge.cpp`** evoluiu em ambos — a união
   exige reconciliar os gravadores.
3. **Os tetos da casa** (STATE <300, CODEMAP <400, pins `ctx_*`): as duas
   linhas mantêm contagens próprias — o merge tem de recompactar os índices.
4. **O manifest**: a engine regista `.CrashCaptureApplication` — levar a
   linha + o ficheiro.
5. **O `build.gradle`**: 192/'1.2.29' vs 142/'1.2.1' — versão da integração =
   decisão D4 (nota: **1.2.30 JÁ EXISTE** na linha C33 em `a4586dd`; não
   reutilizar).
6. **Os `refreshCatalog()`**: a engine tem 16 sítios, a UI2 sincroniza o
   catálogo em 14 — os sítios MOVERAM de linha para linha; cada gancho tem de
   ser reaplicado ao sítio correspondente da 1.2.29 (não por colagem cega).

### 4.4 O que integra QUASE LIMPO (a boa notícia)

- **O `cpp/ui2/` inteiro (30 ficheiros)** — a engine NUNCA tocou o directório:
  transplante direto (só as listas CMake a união).
- Os **12 testes** `test_ui2_*`/`test_fase15_console` + os **4 scripts**
  (`ui2_integracao_check.py`, `fase15_check.py`, os 2 geradores de identidade)
  — aditivos.
- Os **recursos de identidade** (launcher adaptativo, `TriangleBackground`) —
  aditivos (a engine não tem esses PNGs/XML).
- Os **gates do CI** de ambos (união das listas run:).
- Os **docs** das campanhas (RELATORIO-UI2-*, REDESIGN-*, AUDITORIA-*) —
  aditivos.

## §5 O PLANO DE INTEGRAÇÃO POR ETAPAS

**Regras-âncora (da missão, para TODAS as etapas):** base = tag `v1.2.29-C33`
(`0c1f66a`) exacta; branch nova de integração (proposta:
`ui2/integracao-1.2.29`, criada DA tag — sem tocar em `main`, `wip/c33-cjx` ou
nas branches UI2); **a engine é a dona das funções — a UI2 é a dona da
apresentação**; nada se remove, nada se reimplementa, nenhum stub, nenhum
force-push; commits pequenos e verificados por etapa (a cadência da casa);
STATE/CODEMAP viajam em cada commit de código (regra §6).

**ETAPA 0 — guarda e linha de partida.** Criar a branch de integração da tag;
congelar as duas âncoras em variáveis de trabalho (ENGINE=`0c1f66a`,
UI2=`bc2ae6f`); correr a suíte base da engine localmente (o c33_virtual) como
linha de referência; NÃO mergear nada para `main`; publicar apenas na branch
de integração.

**ETAPA 1 — o transplante do núcleo C++ `ui2/` (a zona limpa).** Copiar os 30
ficheiros `cpp/ui2/`; unir as listas do `CMakeLists.txt` da app e do
`tests/CMakeLists.txt` (as entradas da engine + as `ui2/*`); trazer os 12
testes + os scripts; UNIR o `release.yml` (os gates das duas famílias); levar
os docs das campanhas. Validação: suíte completa local verde (a união das
suítes: a família ui2 corre ao lado da da engine), `c33_virtual` verde, os
gates Python todos. **Nesta etapa o subsistema ainda NÃO está ligado ao
main.cpp — compila e testa em isolamento (o molde da FASE 1 original).**

**ETAPA 2 — a reaplicação dos ganchos no `main.cpp` da 1.2.29 (a cirurgia).**
Reaplicar, hunks a hunk, contra as versões das funções na 1.2.29: o global
`g_ui2` + include; a montagem INIT_WINDOW (fonte/GpuAssets/textura branca +
sinks); `g_ui2.term()` (TERM_WINDOW + arranque); `g_ui2.resize` no
`applyContentRect`; no `frame()`: `dock`+`feed`+`ui2Claimed` (nos 3 pontos
de máscara) + os 4 `draw()`; o parâmetro `jaReclamado` no `feedGizmo` (a
engine alterou o CORPO da mesma função — fundir, não colar); os ganchos
`set_texture_catalog` em CADA um dos sítios `refreshCatalog()` da 1.2.29
(mapear um-a-um, sítio a sítio); a extracção `importHdriToEnv` + o wrapper
`browserImportHdri` (conferir se a 1.2.29 alterou o corpo — fundir). Validação:
compilação + `wiring087`-estilo (o TU que inclui o main.cpp) + a suíte ui2.

**ETAPA 3 — a ponte: o que se porta e o que se reusa.** (a) Portar o comando
**`importHdri`** + o ponteiro do Host (funcionalidade NOVA — sem equivalente
na engine); ligar à `importHdriToEnv` da etapa 2. (b) **NÃO portar
`assignMesh`/`assignTex`** — a engine JÁ TEM o `assetAssign` (com slot, kind
e msg; a FONTE ÚNICA applyAssetPick em ambos os lados): a integração usa o
comando DA ENGINE (regra: «não reimplementar»; «não substituir a engine
avançada»). (c) reconciliar o `TestHost` do `test_editor_bridge.cpp` (os
gravadores das duas evoluções) + portar os 2 testes de atribuição adaptados
ao `assetAssign`. Validação: os testes da bridge + `check_inspector_props` +
`ui2_integracao_check.py` (adaptado aos nomes da engine).

**ETAPA 4 — a adaptação de protocolo Kotlin (anti-quebra de handles).** No
`EditorClient` trazido pela casca UI2: ler `h`/`selection`/`inspector.h` como
**string-first** (`optString`→`toLong()` com fallback ao `optDouble` legado);
os comandos continuam a aceitar number (a bridge `readHandle` aceita ambos).
Confirmação da compatibilidade do resto do snapshot (o `t` aninhado é igual
nos dois lados; os `components` da engine são um superconjunto — a casca
deve renderizar os props que conhece e degradar honestamente os tipos que não
conhecer — SEM fingir). Validação: os pinos dos testes da suíte + o
`EditorClient` compilado (o CI a compilar o Kotlin é o árbitro).

**ETAPA 5 — a casca adaptativa sobre o editor 1.2.29 (a etapa maior).**
Sub-etapas em cadência própria, UMA de cada vez, com CI verde entre cada uma:
- **5a — identidade/tema:** a paleta sapphire + o `TriangleBackground` + o
  launcher novo (D3 decidido) sobre os tokens da engine; a união dos
  `IllusionIcons` (ambos aditivos).
- **5b — a casca `EditorOverlay`:** o `EditorAdaptive` da UI2 tornando-se a
  RAIZ do overlay da 1.2.29 e HOSPEDANDO os workspaces da engine que nunca
  viu: `ScriptWorkspace`, `AnimationWorkspace`, `AudioTab`, `DialogsTab`,
  `UiWorkspace`, `SettingsPage` — no telemóvel em FOLHA, no tablet/desktop
  nas janelas (`WorkspaceFloatingWindow` da engine, que se funde com os tetos
  de altura da UI2; o `EditorHeightBudget`/`dockClamp` da engine é o
  ORÇAMENTO dentro da folha/dock da UI2).
- **5c — os painéis:** o `InspectorPanel` com o NÚCLEO FUNCIONAL da engine
  (a tabela de reflexão: props tipadas, clamps, whitelist, o seletor de cor, os
  widgets de valor) DENTRO da apresentação da UI2 (as linhas de 40dp, as
  folhas) + as LINHAS assignáveis da UI2 re-ligadas ao `assetAssign` (etapa 3)
  e ao `importHdri`; `HierarchyPanel`/`AssetsPanel`/`ConsolePanel`/
  `CreateTicDialog`: as mudanças FUNCIONAIS da engine dentro da apresentação
  da UI2; `EditorTopBar`/navegação inferior da UI2 com os comandos da engine.
- **5d — o hub (D2):** a arquitectura funcional da engine (crash-capture,
  import, documentos, diagnósticos, settings, starter) + a apresentação
  mobile-first da UI2 com o `TriangleBackground`; levar a linha do manifest +
  o `CrashCaptureApplication`.
- **D1 (o Play) decide-se ANTES da 5b:** ver abaixo.

**Os pontos de decisão do dono (não decididos por esta auditoria):**
- **D1 — a apresentação de Play:** (1) a janela sobreposta da 1.2.29 como
  padrão (a leitura conservadora das regras da missão: «não remover sistemas
  funcionais» — a janela é a manchete da 1.2.29); (2) o exclusivo full-screen
  da UI2 como padrão (a decisão de design da campanha redesign); (3) por
  classe (telemóvel exclusivo, tablet/desktop janela — um híbrido NÃO
  testado: exige validação em ecrã). Recomendação desta auditoria: **(1) na primeira
  ronda** — preservar integralmente a 1.2.29, reavaliar (2)/(3) depois.
- **D2 — o hub:** a barra lateral de ferramenta (engine) ou o hub mobile-first
  (UI2) — recomendação: a arquitectura da engine com a identidade da UI2.
- **D3 — o tema:** tokens C33 vs paleta sapphire — recomendação: sapphire (a
  campanha redesign é a mais recente decisão de identidade do dono), mantendo
  os tokens estruturais que os painéis da engine usam.
- **D4 — a versão da integração:** '1.2.30' ESTÁ OCUPADA (a4586dd na linha
  C33); propor 1.2.32+ ou 1.4.0 — com o versionCode seguinte e o gate R-015.
- **D5 — a base exacta:** 0c1f66a (1.2.29 pura, conforme a missão) ou
  a4586dd (1.2.30 — o fix do print da própria 1.2.29). A missão diz 1.2.29;
  fica registada a existência da 1.2.30 como opção do dono.

**ETAPA 6 — a identidade de release e os meta-docs.** O `build.gradle` (D4) +
o gate release-identity; o `STATE.md`/`CODEMAP.md` recompactados aos tetos
com a entrada da integração (as regras da casa); os docs vivos actualizados
(este documento + o CODEMAP com as entradas novas).

**ETAPA 7 — a validação integral (CI, nunca APK local).** A suíte UNIÃO
local (a da engine + a família ui2 — contagem nova a medir na altura, com os
saltos ambientais declarados); `c33_virtual` verde; TODOS os gates das duas famílias; o run do
CI com os 4 jobs verdes (core-tests + c33-virtual + APK arm64 assinado +
verify-entry-symbols); SEM merge para `main`; publicação só na branch de
integração.

**ETAPA 8 — o ecrã do dono.** A validação visual em dispositivo (o padrão
declarado da casa: `adb logcat -s ILLUSION/OVERLAY GONI` + o engine.log) —
os fluxos novos logam («bridge: mesh…», «environment: HDRI…»).

**A estimativa de esforço relativa** (para dimensionar, sem datas): ETAPA 1 ≈
baixa (transplante limpo); ETAPA 2 ≈ média (a cirurgia hunks-a-hunks do
main.cpp — 14 sítios de catálogo + 4 draws + os ciclos); ETAPA 3 ≈ baixa-média
(a ponte); ETAPA 4 ≈ baixa (a quebra escondida é pequena mas CRÍTICA);
ETAPA 5 ≈ ALTA (a casca inteira a hospedar 24 ficheiros que nunca viu — a
etapa dominante, de longe); ETAPAS 6–8 ≈ baixa.

## §6 O QUE NÃO FOI FEITO NESTA EXECUÇÃO (a honestidade da casa)

- **Nenhum código foi alterado.** Nenhuma branch foi criada, apagada, movida
  ou empurrada; `main` intocada; nenhum merge, reset, rebase ou force-push;
  nenhum APK; nenhum commit (o documento vive NÃO-rastreado na árvore de
  trabalho da cópia local).
- **Nenhuma build/teste correu nesta sessão** — as contagens de suíte (1528 da
  1.2.25 / 1519 da UI2) são as DECLARADAS nas mensagens de commit das linhas,
  não re-medidas aqui; as medições desta auditoria são todas de geometria git
  (SHAs, diffs, numstats, greps) e leitura de código.
- A validação VISUAL dos fluxos (etapa 8 do plano) continua por fazer em
  qualquer linha — a limitação estrutural declarada das campanhas.
- Não foi consultado o estado do CI para além do que as mensagens de commit
  declaram (runs verdes citados textualmente).

## §7 AS EVIDÊNCIAS (os comandos-chave, reproduzíveis)

`git fetch --all --prune` · `git for-each-ref` (as 39 branches por data) ·
`git show <ref>:app/build.gradle` (versionCode/versionName de TODAS as
branches) · `git tag -l 'v1.2.*'` + `git rev-parse v1.2.29-C33` · `git
branch -a --contains 0c1f66a` · `git merge-base` (as duas linhas vs base e
entre si) · `git merge-base --is-ancestor` (a cadeia UI2 8/8) · `git diff
--stat/--numstat d84a00c..<ponta>` · `git diff --name-status` + `comm` (a
interseção de 25) · `git show <ponta>:<ficheiro>` + greps dirigidos (ops da
bridge com `\bop == `, handles `optDouble("h")` vs `handleJson`, os ganchos
`g_ui2.`/`set_texture_catalog`/`refreshCatalog`, o `assetAssign` vs os
`assignMesh`).

— a auditoria fecha: as duas linhas estão identificadas com SHAs confirmados,
os sistemas inventariados, os conflitos mapeados ficheiro a ficheiro e função
a função, e o plano por etapas pronto a executar **com autorização**, sem
perder uma única funcionalidade de nenhuma das duas linhas.
