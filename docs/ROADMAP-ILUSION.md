# ROADMAP-ILUSION.md — o plano de reconstrução do editor em Kotlin/Compose

Aberto: 2026-11-28 · Baseline: `main` @ `b7ea826` (vc 138, campanha 0.12-W-1
FECHADA) · Atualizado: 2026-11-28 (1.0.0, vc 139 — a STAGE 1 do dono
antecipou o ESSENCIAL das Etapas 2/3/4 num único marco: o hub Compose
(=Etapa 2), os painéis do editor em overlay coexistente (=Etapa 3, sem
apagar os pares C++ — o fallback vive) e a bridge (=Etapa 4, versão
inicial: os comandos/select/transform/fs/console/thumbs + os toques do
viewport; a graduação completa e as pendências no RELATORIO-1.0.0.md).
O documento segue sendo o contrato do RESTANTE do percurso.)

> O ILLUSION é a EVOLUÇÃO do G.One VV: o núcleo C++ (core/render/assets/
> physics/components/platform), a V.ONI (a linguagem — a identidade pública
> — o nome público FICA V.ONI, a ordem do dono), os formatos (.goni/.gmesh/.gtex) e a suíte de
> testes SEGUEM. O que muda é o EDITOR: a UI immediate-mode própria em C++
> (ui/) é substituída, painel a painel, por uma UI Kotlin + Compose
> genuinamente nativa. Este ficheiro define as etapas, a ordem, os gates de
> verificação de cada uma e os pontos de decisão do dono.

## §0 As regras do chão (valem para TODAS as etapas)

1. **O CI continua a ser o único compilador.** Cada push corre o
   `release.yml`; etapa só fecha com o CI VERDE em todos os jobs. Nada de
   «funciona na minha máquina».
2. **O núcleo não se reescreve.** `app/src/main/cpp/core/`, `render/`,
   `assets/`, `physics/`, `components/`, `math/`, `voni/` e `platform/`
   mudam só com justificação escrita + testes. A lista de sistemas
   intocáveis de forma estrutural: TIC/Tick, Scene, ComponentStore/
   Registry, TransformSystem, PhysicsSystem, AnimationSystem, Scene-
   Serializer, ProjectStorage (Fs/Saf), ResourceManager, Renderer GLES3,
   a V.ONI inteira (léxico→VM→EngineHost) e o ciclo de vida do
   `platform/main.cpp`.
3. **O scope é pedido.** O gate scope-check (ci/scope.txt) continua: cada
   etapa que abre ficheiros novos ALARGA o scope no MESMO commit, com o
   comentário de justificação (editar o ci/scope.txt É o pedido — a regra
   da CLÁUSULA P-01 segue válida).
4. **A unidade continua a ser o TIC.** A documentação e a UI nova não
   adotam vocabulário de «cena com objetos soltos»: TIC, Componente,
   Transform, e o VONI_referencia.md continua a fonte da linguagem.
5. **Nada de funcionalidade decorativa.** Botão sem ação, painel sem dado
   real, atalho sem comando — cada elemento da UI nova liga a um comando
   que EXISTE no núcleo ou é declarado como pendente com a secção de NÃO
   VERIFICADO.
6. **Baseline de performance ANTES de mexer na UI.** A meta 60 fps
   (orçamento de ~16,67 ms/frame) afere-se com os instrumentos que JÁ
   existem: o `Bench` (core/Bench.cpp), o `c33_virtual` (o replay do
   device com os contadores 25.x do C33) e o `raster_z2` (píxeis lidos
   contra o driver GLES real). A Etapa 1 marca os números de referência;
   cada etapa seguinte não pode piorá-los sem decisão escrita do dono.

## §1 As divergências do briefing (reportadas, como manda a regra da casa)

O pedido do dono chega com três afirmações que NÃO batem com o código
atual — ficam corrigidas aqui para que o plano descreva a realidade:

- **«Dear ImGui»** — a UI atual NÃO é Dear ImGui. É um sistema
  immediate-mode PRÓPRIO em C++: `ui/UiContext.{h,cpp}`, `ui/EditorUi.cpp`,
  `ui/FontAtlas.{h,cpp}` (stb_truetype), `ui/Sdf*`/`ui/TextFit.h`,
  `ui/Gizmo.cpp`, `ui/Timeline.cpp`, etc. (~40 ficheiros). A reconstrução
  em Compose substitui ESTE sistema — o plano é o mesmo, o nome do
  substituído é este.
- **«Kotlin» no Android** — hoje o lado Java é só a exceção SAF
  (VvActivity, docs/SAF_EXCEPTION.md) e a tela de projetos
  (ProjectManagerActivity, 1200 linhas de Views clássicas). Não há Kotlin
  nem Compose no repo. A Etapa 2 introduz ambos — é fundação nova, não
  conversão de código existente.
- **«Compose Multiplatform» no desktop** — Windows/Linux são portas NOVAS
  (a engine é Android-only: NativeActivity, EGL, Oboe, SAF). O plano
  verifica a viabilidade do Compose Desktop ANTES de comprometer a
  arquitetura (Etapa 1, decisão D-3).

## §2 O ponto de partida (o inventário do baseline, medido)

- **Repositório**: 750 ficheiros em `main`; 241 `.cpp` + 186 `.h` +
  135 `.md`; 5 ramos (main, estudo/primeiro-passo, forensics-087,
  proof/mutacao-R005/R006); migração íntegra verificada em 2026-11-28
  (MIGRATION.md).
- **Núcleo**: `cpp/core/` (Tic/Tick, Scene, ComponentStore/Registry,
  TransformSystem, AnimationSystem, SceneSerializer, Project/FsStorage/
  SafStorage, UndoStack, PlaySnapshot, Bench, Time), `cpp/render/`
  (Renderer GLES3, Sky, Grid, Particles, Impostor, PBR, GpuAssets),
  `cpp/assets/` (GLTF/OBJ import, GMESH/GTEX/GI próprios, ETC2/ASTC,
  thumbs), `cpp/physics/`, `cpp/components/`, `cpp/voni/` (13 ficheiros:
  Grammar→Compile→Vm→EngineHost→Registry→Highlight→Docs→Tykers).
- **Plataforma**: `cpp/platform/` (main.cpp android_main, EglContext,
  StorageBridge/SAF, FileApi, JniAttach, InputState, ImeQueue, Oboe
  audio, CrashHandler, BlackBox).
- **Java**: 6 ficheiros, 3225 linhas (VvActivity 877, ProjectManager-
  Activity 1200, VvProjects 556, UiIcons 298, ReloadGate 130,
  ProjectsFormat 164).
- **Testes**: ~100 ficheiros em `tests/` (a suíte `test_core` — 1271
  casos, 0 falhas / exit 0 no baseline local de 2026-11-28), o
  `c33_virtual` (1113 checks / 0 falhas), o `raster_z2` (goldens de
  píxel), `tests-java/` (2 testes JVM), e os gates Python
  (docs-lint, scope, jni_parity, ui_vocab, theme_hex, hierarchy,
  gizmo_medidas, projects_ui, reload_concurrency, glyph_source).
- **Build**: Gradle + CMake (NDK 26.3, arm64-v8a, minSdk 24, targetSdk
  34, versionCode 138); CI `release.yml` com 5 jobs (core-tests,
  c33-virtual, build-release APK assinado, verify-entry-symbols,
  init-keystore).

## §3 ETAPA 1 — Preparação arquitetural (fundação, ZERO mudança de comportamento)

**Objetivo**: separar as responsabilidades UI↔núcleo no PAPEL primeiro,
para que cada etapa seguinte tenha o mapa do corte.

1. **Inventário de dependências** (documento novo,
   `docs/ILLUSION-ETAPA1-DEPENDENCIAS.md`): para cada ficheiro de `ui/`,
   a lista do que ele lê do núcleo (Scene, ComponentStore, Renderer,
   Assets) e o que ele ESCREVE (comandos, seleção, undo). Este mapa é a
   matéria-prima do contrato de comandos da Etapa 4.
2. **A fronteira C**: proposta de um `editor-bridge` — um conjunto
   pequeno e estável de funções C (cena/objeto/componente/undo/console/
   assets) exposto pelo núcleo C++ para: (a) JNI no Android, (b) FFI do
   Compose Desktop no Windows/Linux. O núcleo NÃO conhece a UI; a UI fala
   só com a bridge. A bridge é a única superfície que a Etapa 4 testa
   (jni_parity ganha um modo bridge).
3. **O mapa Android↔desktop**: o que em `platform/` é Android de verdade
   (SAF, Oboe, ImeQueue, NativeActivity) e o que é portátil (EglContext
   → EGL desktop existe; FileApi → std::filesystem; InputState →
   reúso). Saída: `ARCHITECTURE.md` ganha a secção «ILLUSION: a mesma
   core, três plataformas».
4. **Baseline de performance marcada**: corrida anotada de `Bench` +
   `c33_virtual` (contadores 25.x) + `raster_z2` numa cena
   representativa; números colados no
   `docs/ILLUSION-ETAPA1-BASELINE.md` (é o gabarito das etapas 3+).
5. **Decisões do dono (D-1..D-4)**, cada uma com recomendacao escrita e
   alternativa: D-1 formato da bridge (C ABI + structs estáveis vs.
   JSON-RPC sobre buffer); D-2 threading (a UI Compose fala com o frame
   loop do engine por comandos assíncronos + estado snapshot — nunca
   lock no render thread); D-3 Compose Desktop vs. alternativa no
   Windows/Linux (a verificação de compatibilidade é daqui); D-4 o
   destino do Java atual (VvActivity migra por último; a exceção SAF
   continua até a bridge cobrir storage).

**Verificação da etapa**: CI verde SEM mudança de código de produto (só
docs + scripts); test_core/c33_virtual/raster_z2 com os MESMOS números do
baseline.

## §4 ETAPA 2 — Identidade ILLUSION (marca, tema, Welcome Screen, Project Hub)

**Objetivo**: a cara nova — o hub de projetos Compose que substitui a
ProjectManagerActivity — sem tocar no editor em C++.

1. **Gradle ganha vida nova**: módulo `:editor` (Kotlin + Compose,
   minSdk 24 mantido), dependências travadas em versão; o `:app` mantém
   o NativeActivity e passa a HOSTAR o Compose (ComponentActivity +
   ComposeView sobre o surface nativo — a coexistição é o requisito, o
  WebView é PROIBIDO como substituto).
2. **Design system ILLUSION** (`:editor/designsystem`): tokens
   (grafite profundo/preto, azul-safira, azul-elétrico sutil, reflexos
   violeta), tipografia profissional, transições contidas e elegantes.
   O gate theme_hex ganha os tokens novos como fonte única.
3. **O OLHO** — a identidade visual central do Welcome Screen:
   - Estratégia: ASSET de alta qualidade pré-renderizado (imagem/ vídeo
     curto/APNG otimizado), carregado ASSÍNCRONO fora da render path;
     animação discreta (piscar ocasional, brilho lento) por cross-fade
     de frames ou shader 2D leve — NUNCA uma simulação 3D do olho em
     tempo real.
   - Regras de performance (contrato da Etapa 2): zero trabalho GPU
     quando o ecrã está inativo; fallback imediato (o glifo vetorial do
     olho) se o asset falhar ao carregar; medição do custo no
     baseline da etapa (frame time do hub < 8 ms no C33 virtual).
   - O asset final é produção do dono (a casa não inventa arte); a
     etapa entrega o pipeline (formatos aceites, lod/fallback, testes
     de carga) + um asset provisório licenciado marcado como tal.
4. **Project Hub funcional** (não decorativo — cada botão com ação
   real): Criar Projeto (nome, local, template, gráficos, cena inicial,
   validação — reúso do ProjectsFormat/VvProjects via port), Abrir,
   Recentes (persistido), Templates, Importar, Definições,
   Documentação, versão. A lógica de projetos JÁ existe em Java — a
   etapa PORTA para Kotlin mantendo o formato (tests-java continua
   verde; o gate projects_ui_check ganha o par Compose).
5. **A marca fica V.ONI** (1.2.25: a palavra proibida saiu do produto): a UI nova e a
   documentação (VONI_referencia.md ganha o título novo; os binários/
   classes Voni* mantêm o nome interno — é identidade pública, não
   reescrita; compatibilidade total com scripts existentes, afiada
   pelo test_voni).

**Verificação da etapa**: tests-java + test_core + c33_virtual verdes;
NOVOS testes de UI (Compose) para o hub (criar/abrir/validar, com o
formato .goni real); baseline de performance do hub medido e colado; o
APK assinado instala no device real e o dono preenche o checklist
(C33 real, como sempre).

## §5 ETAPA 3 — O editor Compose (a casca e os painéis, um a um)

**Objetivo**: a casca do editor (toolbar, hierarquia, inspector,
browser, consola, status bar, timeline) em Compose, COEXISTINDO com a UI
C++ durante a migração — o editor nunca fica inutilizável num commit
intermediário.

1. **A casca**: ComponentActivity + a janela Compose com os painéis
   dockables; o viewport 3D continua o surface NATIVO do engine (a
   renderização GLES3 do núcleo NÃO é reescrita — a Etapa 6 cuida do
   backend, esta etapa só a EMBALa).
2. **Ordem de migração dos painéis** (do mais isolado ao mais acoplado,
   cada um um sub-fecho com CI verde): (a) Consola — já tem o EngineLog
   e o BlackBox do lado C++; (b) Status bar; (c) Browser de assets
   (grid/lista, breadcrumbs, busca, filtros, ordenação, thumbs via
   ThumbIndex, import/rename/move/copy/delete com confirmação, context
   menus, drag&drop, metadados, erros de import — o pipeline JÁ existe
   em assets/); (d) Hierarquia (a árvore de TICs: criar/apagar/
   renomear/visibilidade/seleção/reparent por drag&drop — via bridge da
   Etapa 4, antecipada ao mínimo necessário); (e) Inspector (transform,
   componentes, material/PBR, física, animação, script attach — os
   editores por componente); (f) Toolbar + viewport chrome (play/pause/
   stop, gizmos T/R/S, grid, câmara — os controles que falam com o
   InputState e o Gizmo atuais).
3. **O contrato da coexistência**: cada painel migrado APAGA o par C++
   correspondente NO MESMO sub-fecho (sem duplicação de verdade), e o
   `docs/LAYOUT_HIERARCHY.md` (o contrato vigiado pelo hierarchy_check)
   é atualizado no mesmo commit — o gate segue apontando para símbolos
   reais.
4. **O replay**: o c33_virtual cobre a UI C++; a UI Compose ganha os
   SEUS testes de interface (Compose UI tests no CI, job novo
   `editor-tests`) — o replay do device passa a cobrir o caminho misto
   (o painel Compose + o viewport nativo).

**Verificação da etapa**: por sub-fecho — test_core/c33 verdes, o job
editor-tests verde, o layout-hierarchy gate verde, e a medição de frame
time do editor no C33 virtual DENTRO do orçamento (UI a 60 fps onde o
device permite; recomposições evitadas com state hoisting + derive).
A recomposição descontrolada é bug de etapa, não otimização posterior.

## §6 ETAPA 4 — Integração engine↔editor (a bridge a sério)

**Objetivo**: os comandos do editor Compose chegarem ao núcleo C++ e o
estado voltar — com a thread de render NUNCA bloqueada.

1. **A bridge da Etapa 1 vira código**: `cpp/editor-bridge/` com os
   comandos (seleção, criar/apagar/renomear TIC, reparent, set
   transform, attach/detach componente, material, undo/redo, play/
   pause/stop, save/load, console log, thumbnails) — funções C puras,
   structs estáveis, ownership documentada (quem aloca/liberta cada
   buffer).
2. **O caminho Android**: JNI fino sobre a bridge (o padrão JniAttach/
   FileApi atual é o molde); o gate jni_parity estende-se à bridge.
3. **O caminho desktop**: avaliação D-3 fechada — a porta que vencer
   (JNI da JVM desktop ou FFI) com protótipo medido nos TRÊS alvos
   (Android device, Windows, Linux) antes do compromisso.
4. **Snapshot de estado**: o editor Compose lê o estado da cena por
   snapshots imutáveis publicados pelo frame loop (o padrão PlaySnapshot
   é o molde) — sem locks na render thread, sem polls do lado C++.
5. **Integração testada**: testes de round-trip por comando (comando →
   núcleo → snapshot → UI) no job editor-tests; os sentinelas das
   operações críticas (undo, play/pause, serialize) ganham pares na
   bridge.

**Verificação**: todos os gates anteriores + os novos; a suíte de
integração bridge verdes nos três alvos; performance aferida (o custo da
bridge por frame medido e publicado — alvo < 0,5 ms/frame no C33).

## §7 ETAPA 5 — o editor de scripts V.ONI

**Objetivo**: o editor Compose assume o editor de scripts com
realce/diagnósticos, SEM tocar no compilador/VM.

1. O realce: o VoniHighlight atual é portado para a UI Compose via
   bridge (os tokens/estilos são dados, não código de UI); o
   VONI_referencia.md (64 entradas) alimenta a documentação integrada.
2. O editor de código: Componente Compose de texto (monospace, números
   de linha, realce, autocomplete de registos/funções da V.ONI via
   VoniRegistry), diagnósticos do VoniCompile apresentados no editor e
   na consola.
3. Compatibilidade como contrato: a suíte test_voni e o PLATFORMER (o
   juiz da 0.12-U) correm INALTERADOS; scripts existentes abrem e
   executam sem migração.
4. O attach de scripts no Inspector (Etapa 3e) completa-se aqui com o
   fluxo completo criar-editar-executar-parar.

**Verificação**: test_voni verde + os testes novos do editor de script;
o PLATFORMER verde no CI; o C33 real com o checklist do dono.

## §8 ETAPA 6 — Expansão gráfica (a abstração de backend + Vulkan)

**Objetivo**: uma camada de abstração que permita backends adicionais
SEM destruir o GLES3 — o Vulkan entra como backend SEPARADO,
experimental até validado.

1. **A abstração primeiro** (refactor interno SEM mudança de
   comportamento): a interface de recursos/dispositivo/comandos/
   sincronização/swapchain/shaders extraída do Renderer atual — o GLES3
   passa a SER o primeiro backend da interface (a regressão é vigiada
   pelos goldens do raster_z2 e pelos contadores 25.x do c33_virtual,
   que TÊM de sair idênticos).
2. **Vulkan como backend novo**: device/queue/swapchain/sync/
   pipelines/geração de recursos com lifetime explícito; a validação é
   por plataforma (Android/Windows/Linux investigados separadamente,
   com os relatórios de suporte por alvo).
3. **Contrato de honestidade**: o Vulkan é EXPERIMENTAL até o conjunto
   de goldens do raster_z2 ter par Vulkan EM TODAS as cenas de referên-
   cia e a performance estar medida nos três alvos. Até lá, a
   documentação e a UI dizem «experimental» — o GLES3 continua o
   backend padrão de produção.
4. O pipeline de shaders ganha a validação glslang já existente esten-
   dida ao SPIR-V.

**Verificação**: goldens GLES3 IDÊNTICOS aos do baseline (prova de que
a abstração não mudou a renderização); job novo `vulkan-tests` (só
onde o runner tem Vulkan — a investigação da Etapa 6 define onde);
relatório de performance comparado por alvo.

## §9 ETAPA 7 — Rust seletivo (só onde mede melhor)

**Objetivo**: componentes escolhidos a dedo, cada um com o dossiê
completo antes do primeiro commit.

1. **Candidatos avaliados** (a lista inicial, sujeita à avaliação):
   validação/parsing de assets importados (ZipExtract/AssetConverter
   como parsing de confiança-zero de ficheiros não confiáveis),
   verificação de recursos, processamento de ficheiros.
2. **O dossiê obrigatório por componente** (o template da casa):
   justificação técnica (porquê Rust e não C++), impacto de performance
   medido (benchmark antes/depois no mesmo CI), estratégia de ownership
   na fronteira (quem cria/liberta, os tipos da FFI), desenho da
   interoperabilidade, testes (incluindo fuzzing do parsing), custo de
   manutenção.
3. **As proibições**: nada de migração em massa de C++; nada de FFI
   desnecessária; renderização e os sistemas nativos do engine
   FICAM em C++.
4. Cada componente migrado entra com o par de testes (o mesmo contrato
   em C++ e em Rust, resultados idênticos) e um relatório fechado.

**Verificação**: o dossiê completo publicado + benchmarks colados +
testes de paridade verdes antes do merge; o dono assina cada migração.

## §10 ETAPA 8 — Validação final (Windows, Linux, Android, performance, empacotamento)

**Objetivo**: os três alvos de produção, medidos e empacotados.

1. **Android**: o APK assinado do CI (a keystore do repo novo — ver
   MIGRATION.md §3-b), o checklist completo no C33 real (a vara de
   medir de sempre), 60 fps confirmados nas cenas de referência.
2. **Windows/Linux**: o editor Compose Desktop empacotado (msi/installer
   e AppImage/deb conforme a avaliação D-3), os testes de bridge
   verdes nativamente, performance medida (UI 60 fps, viewport dentro
   do orçamento por alvo).
3. **Compatibilidade de projetos**: a suíte de round-trip dos formatos
   (.goni/.gmesh/.gtex — test_serializer, test_gmeshv3, test_f51_
   roundtrip) verde em todos os alvos; projetos antigos abrem sem
   migração destrutiva (qualquer evolução de formato vem com
   versionamento + ferramenta de migração, como manda a regra).
4. **O fecho**: CHANGELOG.md e STATE.md atualizados com o mapa final
   do que está: implementado, parcial, experimental, planeado, adiado.

## §11 O que NÃO está neste plano (as proibições de sempre)

- Reescrever o núcleo para «ficar mais moderno» — não.
- Sacrificar funcionalidade existente para simplificar a UI nova — não.
- WebView como editor — não.
- Embutir a UI C++ velha numa janela Compose e chamar de reconstrução —
  não (a coexistência da Etapa 3 é de TRANSIÇÃO, painel a painel, com
  apagamento do par velho no mesmo sub-fecho).
- Declarar Vulkan suportado antes de validado — não (Etapa 6 §3).
- Apresentar planeado como feito — não (a regra da documentação da
  casa, agora e sempre).

## §12 Os pontos de decisão do dono (resumo)

| ID | Decisão | Etapa |
|----|---------|-------|
| D-1 | Formato da bridge (C ABI vs JSON-RPC) | 1 |
| D-2 | Threading UI↔engine (comandos + snapshots) | 1 |
| D-3 | Compose Desktop vs alternativa Windows/Linux | 1 |
| D-4 | Destino do Java atual (ordem de extinção) | 1/3 |
| D-5 | O asset definitivo do olho (produção do dono) | 2 |
| D-6 | Assinatura: secrets no repo novo (MIGRATION.md §3-b) | 0/8 |
| D-7 | Cada componente Rust (dossiê + assinatura) | 7 |

— o ROADMAP fecha aqui; a execução é uma etapa de cada vez, com o CI
VERDE entre elas e o dono a assinar os desvios.
