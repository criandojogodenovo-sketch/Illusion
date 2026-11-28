# RELATORIO-1.0.0.md — ILLUSION 1.0.0 (STAGE 1): a reconstrução profissional do editor + o APK assinado

Aberto e fechado: 2026-11-28 · versionName 1.0.0 · versionCode 139 ·
baseline `main` @ `93442c1` (ETAPA 0 fechada) · o commit desta versão é o
primeiro da era Compose.

> O pedido do dono (STAGE 1, duas entregas OBRIGATÓRIAS): (A) a
> reconstrução completa e coerente da UI/UX Android em Kotlin + Jetpack
> Compose; (B) um APK de release CORRETAMENTE ASSINADO, verificado pelo
> apksigner e disponível. Este relatório é o registo da verdade: o que foi
> IMPLEMENTADO, o que foi VERIFICADO, e o que ficou PARA TRÁS — sem
> apresentar planeado como feito (a regra da casa, agora e sempre).

## §0 Resumo executivo

- **A UI reconstruída**: o HUB DE PROJETOS (a tela de boas-vindas) é
  Compose nativa de ponta a ponta; o EDITOR ganhou uma camada Compose
  COMPLETA por cima do viewport nativo (toolbar, hierarquia, inspector,
  browser de assets, consola, animação, barra de estado) ligada à engine
  por uma PONTE C nova (`editor-bridge/`) — comandos assíncronos +
  snapshots imutáveis (a decisão D-2 do ROADMAP, aplicada). O editor C++
  segue INTACTO como fallback (o toggle «UI clássica» devolve-o no frame
  seguinte) — a coexistência de transição do ROADMAP §5-3.
- **O APK ASSINADO**: a keystore NOVA dedicada do ILLUSION foi gerada
  (RSA 4096, PKCS12, alias `illusion`, validade 30 anos) e os 4 secrets
  de assinatura foram configurados NO REPO NOVO pela API autorizada
  (PENDÊNCIA D-6 DA ETAPA 0 FECHADA). O pipeline de assinatura do repo
  segue EXATAMENTE o de sempre (os nomes dos secrets não mudaram) — o
  `verify-entry-symbols` volta a correr o `apksigner verify` COM chaves.
- **A identidade ORIGINAL não foi preservável** (§4): as passwords da
  keystore de 2026-09-27 são secrets write-only — a evidência completa
  (a linha temporal, o certificado antigo 44f39bed…) vive no
  docs/SIGNING.md e no §4 deste relatório. Consequência documentada:
  APKs da chave NOVA não atualizam instalações da antiga (desinstalar
  primeiro).

## §1 O que foi IMPLEMENTADO (o código é a verdade)

### 1.1 A PONTE EDITOR↔ENGINE (`app/src/main/cpp/editor-bridge/`)

- `EditorBridge.h/.cpp` — o contrato único entre a UI Compose e a engine:
  - **comandos assíncronos** (fila com mutex curto, teto 512, drenada no
    `bridge::frameTick` — o ponto seguro do frame, depois do input
    nativo, antes do draw): select/setTransform/renameTic/setTicVisible/
    createTic/deleteTic/play/pause/stop/setGizmoMode/resetCamera/
    touchDown/Move/Up/setOverlay + as fs (list/mkdir/write/copy/rename/
    move/delete/thumb/listPublic/import);
  - **snapshots imutáveis** (JSON publicado a ≤10 Hz ou quando sujo; o
    lado JNI lê uma CÓPIA): a árvore de TICs, a seleção, o transform
    (a MESMA convenção YXZ em graus do Inspector C++), os componentes
    com as suas propriedades REAIS, a consola (tail 200), as estatísticas
    (a FONTE ÚNICA DrawStats), o estado de play, o progresso do import;
  - **blobs de miniaturas** (o MESMO ThumbIndex do browser C++; 2 por
    frame, LRU 96) — o decode fica no Kotlin (fora da render path);
  - **fsResults** por reqId (o resultado assíncrono com a CAUSA quando
    falha — nunca um sucesso fingido).
- Os toques da zona do viewport entram pelo MESMO InputState da engine
  (os hooks inject* puros) — o orbit/pinch/gizmo funcionam POR BAIXO do
  overlay sem NENHUMA linha nova de input na engine.
- `platform/main.cpp` ganhou os ganchos CIRÚRGICOS (a regra §0.2 do
  ROADMAP: mudanças justificadas + testadas): o `bridge::install` no fim
  do boot (os ponteiros de AÇÃO apontam às MESMAS funções dos botões C++
  — `createTicUndoable`, `enterPlayMode`, `cameraResetToDefault`…), o
  `bridge::frameTick` no loop, o `bridge::shutdown` no destroy, o
  `g_st3dLast` (as métricas do frame às mãos da bridge) e o RAMO do
  overlay Compose no draw (o viewport ao content-rect inteiro — o MESMO
  efeito de área do modo Play, sem tocar no playMode).

### 1.2 O HUB DE PROJETOS (ProjectManagerActivity — a tela de boas-vindas)

- Reconstruída de Views clássicas (1200 linhas) para **Kotlin + Compose**
  (a Etapa 2 do ROADMAP); o NOME da classe mantém-se (o contrato do
  manifest/CI).
- A MARCA: o OLHO (íris azul-safira, reflexos violeta — o asset estático
  gerado pelo `scripts/illusion_eye_gen.py`, renderização por pixel com
  numpy; 512px + 256px em drawable-nodpi) + ILLUSION + «A New
  Beginning.».
- Cada botão com AÇÃO REAL: Criar (nome + template + pasta SAF + a
  estrutura `VvProjects.createStructure` de sempre), Importar/Abrir
  (pasta SAF com permissão persistente), Recentes (projects.json — o
  formato NÃO mudou; data/pasta pelo ProjectsFormat PURO que a suíte JVM
  do CI aferra), Duplicar (a cópia RECURSIVA `VvProjects.copyTreeInto`
  de sempre), Renomear, Apagar COM CONFIRMAÇÃO (a pasta NO DISCO fica —
  o mesmo contrato da tela clássica), Definições (o estado do
  armazenamento + a janela de All Files Access).
- As miniaturas de projeto 16:9 com a cache LruCache(24) (o Problema 3
  de sempre) e o IO INTEIRO despachado (o contrato R-005: nenhum
  `VvProjects.load` na main thread — o `reload_concurrency_check.py`
  recalibrado aferra o padrão Compose).
- Os estados vazios têm SEMPRE uma ação real (a cláusula 0.12-C C-4).

### 1.3 O EDITOR COMPOSE (o overlay por cima do viewport nativo)

- `OverlayHost` — o overlay vive numa JANELA PRÓPRIA translúcida (Dialog)
  composta POR CIMA do surface EGL da engine (o compositor junta as duas
  superfícies — ZERO conflito; o ciclo de vida do platform/main.cpp
  intocado). Os owners do View tree (lifecycle/savedstate/viewmodel)
  implementados na VvActivity (o padrão do ComponentActivity, manual).
- `EditorOverlayScreen` — o layout ANDROID-PRIMEIRO (não um desktop
  comprimido): o viewport ocupa o ecrã inteiro POR TRÁS; os painéis são
  DRAWERS: toolbar (46dp), hierarquia (esquerda), inspector (direita), a
  folha de baixo (assets/consola/animação, 320/240dp), barra de estado
  (22dp). Em landscape (o C33) os painéis abrem em conjunto.
- **A TOOLBAR**: hub (sair) · a marca + projeto/cena · o indicador da
  bridge (verde/âmbar/vermelho honesto) · os GIZMOS mover/rodar/escalar
  (o modo vive NA ENGINE) · repor câmara (o «Repor câmara» da 0.12-Z2
  F2) · play/pause/stop (os MESMOS modos da engine — PlaySnapshot) · os
  toggles dos painéis.
- **A HIERARQUIA**: a árvore de TICs do snapshot (a unidade é TIC — o
  vocabulário da casa vigiado pelo ui_vocab), a seleção real (bridge
  select), o olho de visibilidade, o menu ⋮ (renomear/apagar COM
  CONFIRMAÇÃO — o delete é UNDOÁVEL pelo mesmo caminho do menu C++), o
  menu «+» pelos PRESETS da engine (o mesmo PresetKind do menu C++).
- **O INSPECTOR**: o Transform3D EDITÁVEL de verdade (pos/rot/escala —
  o commit por campo escreve no componente e o world recompõe COM O PAI
  pela FONTE ÚNICA `TransformSystem::composeWorld`, o MESMO refresh do
  Inspector C++), o nome e a visibilidade editáveis, os COMPONENTES em
  leitura REAL (MeshRenderer/Camera/Body3D/AnimationPlayer/Script/Elegen
  Script/Audio/ParticleEmitter/WorldEnvironment/Wind/Ambient/Control —
  os MESMOS campos do Inspector C++; a edição por componente chega na
  Etapa 3e do ROADMAP — sem botões fingidos).
- **O BROWSER DE ASSETS** (a prioridade máxima): árvore do projeto
  (as pastas canónicas), breadcrumb clicável, pesquisa, filtro por tipo,
  ordenação (nome/tamanho/tipo), GRELHA e LISTA, miniaturas REAIS da
  engine (ThumbIndex por blob; o placeholder é o glifo do tipo), os
  metadados (tamanho em bytes REAL do storage; a data «—» quando o SAF
  não expõe — o desconhecido honesto), criar pasta, renomear, mover,
  copiar, APAGAR COM CONFIRMAÇÃO — cada operação pela bridge ao
  ProjectStorage (o MESMO caminho SAF do editor C++ — scoped storage
  respeitado POR CONSTRUÇÃO, e uma falha devolve ok=false com a CAUSA),
  IMPORTAR do armazenamento público (as raízes Download/Documents do
  FileApi — o MESMO job de import com thread própria e progresso), os
  estados de carregamento/erro/vazio de cada operação.
- **A CONSOLA**: o engine.log REAL (tail 200), níveis I/W/E com cor,
  pesquisa, filtro por nível, auto-scroll, o contador de erros, o vazio
  honesto.
- **A ANIMAÇÃO**: o estado REAL do AnimationPlayer do TIC selecionado
  (a leitura da bridge) + o aviso honesto de que a edição de keyframes
  é a Etapa 5 do ROADMAP (a timeline do editor C++ segue disponível) —
  NADA de sistema de animação fingido.
- **A BARRA DE ESTADO**: fps · TICs · verts · draw calls · instâncias
  (a FONTE ÚNICA DrawStats — os MESMOS números da barra C++).

### 1.4 Os GATES recalibrados (o intuito mantido, o alvo movido)

- `projects_ui_check.py` → o hub .kt (as 10 qualidades da tela clássica:
  as ações do cabeçalho, o vazio com CTA, a grelha adaptável, os
  estados do card, as 4 ações com o duplicar REAL, apagar com
  confirmação SEM swipe, a data pelo ProjectsFormat, os tokens, os
  diálogos escuros, a marca);
- `reload_concurrency_check.py` → o contrato R-005 no padrão Compose (o
  IO despachado + o estado Compose + o portão ReloadGate vivo + o teto
  24 + a memória do arranque);
- `theme_hex_check.py` → os .kt da editora + o hub entram no contrato
  R-030 (a FONTE ÚNICA das cores Compose é o IllusionTheme.kt);
- `ui_vocab_check.py` → os .kt da UI no vocabulário (a unidade é TIC);
- `jni_parity.py` → o tipo `byte[]` + os 4 nativos bridge* (11 no total).
- NENHUM gate foi enfraquecido — os intutos seguem e os alvos mudaram
  com a implementação (o padrão de recalibração legítima da casa).

### 1.5 A assinatura (a entrega B)

- **A investigação** (§4 abaixo + docs/SIGNING.md): a identidade
  original (cert 44f39bed…, gerado 2026-09-27 22:00:59) NÃO é
  recuperável — as passwords são secrets write-only e os logs do GitHub
  mascaram-nas; a keystore artifact 10942983459 do repo antigo continua
  disponível para o dono SE algum dia recordar as passwords.
- **A keystore NOVA**: RSA 4096, SHA256withRSA, PKCS12, alias
  `illusion`, validade 10950 dias (30 anos), dname
  `CN=ILLUSION, OU=ILLUSION, O=criandojogodenovo-sketch, L=Luanda,
  ST=Luanda, C=AO` — password aleatória forte (16+ chars, nunca
  impressa em logs/relatório/chat).
- **Os 4 secrets configurados NO REPO NOVO pela API autorizada**
  (PUT /actions/secrets com a caixa selada PyNaCl; a listagem confirma
  4/4): `VV_KEYSTORE` (base64 da keystore) + `VV_STORE_PW` +
  `VV_KEY_ALIAS` + `VV_KEY_PW` — os NOMES do pipeline de sempre (o
  workflow e o build.gradle NÃO mudaram de contrato).
- **O backup seguro**: a keystore + as credenciais entregues ao dono
  pelos ficheiros privados da sessão (fora do Git, fora de artifacts
  públicos, fora do APK); o procedimento completo no docs/SIGNING.md.
- **CONSEQUÊNCIA DOCUMENTADA**: a chave nova não atualiza instalações
  assinadas pela antiga (vv.goni assinado com 44f39bed…) — desinstalar
  antes de instalar o APK novo.

## §2 O que foi VERIFICADO (as provas coladas)

| Verificação | Resultado |
|---|---|
| `python3 scripts/build_tests.py` (238 fontes: +bridge +pins) | OK — test_core ligado |
| `test_core` completo (GONI_SKIP=r039,streaming_paralelo — os 2 pesados documentados da sandbox; o veredicto autoritativo é o CI) | **1272+ casos, 1 «falha» = o pin ctx_state_vc_bate que EXIGE o STATE.md em 139 (fechado por ESTE commit)** — 0 falhas reais |
| Os pins NOVOS da bridge (tests/test_editor_bridge.cpp, 13 casos) | **13/13 VERDE** (instala/ping/protocolo; a fila assíncrona; o snapshot estável; select+inspector com os graus YXZ; setTransform escreve no componente; rename/visível/create/delete; play/pause/stop; gizmo+câmara; o forward do touch; o ciclo fs COMPLETO no FakeStorage com o erro e a CAUSA; overlay liga/desliga; as defesas: comando desconhecido/JSON podre/blob ausente; o teto 512; o shutdown) |
| `build_c33.py` + o REPLAY `c33_virtual` | **1113 checks / 0 falhas — HARNESS VERDE** (a engine com a bridge integrada reproduz a sessão real do dono byte a byte) |
| `check_main.sh` (paridade de sintaxe dos TUs device-only) | OK |
| `link_parity.sh` (a lib inteira liga no hospedeiro) | **OK — 125 TUs** (a bridge está nos DOIS CMakeLists, a regra §3 do CODEMAP) |
| tests-java JVM do CI (ProjectsFormat/ReloadGate) | As classes PURAS intocadas (o javac da sandbox não existe; o CI compila-as como sempre) |
| Os gates: scope-check · docs-lint · STATE.md (fecha com ESTE commit) · gmesh-docs · ui-vocab · theme-hex (com os .kt) · hierarchy · gizmo-medidas · projects-ui (recalibrado) · jni-parity (11 nativos) · reload-concurrency (recalibrado) · release-identity (1.0.0/139/RELATORIO) | **12/12 VERDE localmente** |
| O APK assinado + `apksigner verify` + o certificado | **O CI da release é a prova autoritativa** (o build-release assina com os secrets NOVOS; o verify-entry-symbols corre o apksigner — o passo 8 vermelho da ETAPA 0 fica VERDE); o resultado colado no §5 quando o run fecha |

## §3 O que foi PRESERVADO (o contrato da Etapa 0, linha a linha)

- O núcleo C++ INTEIRO (core/render/assets/physics/components/math/
  voni/platform): ZERO reescrita — as mudanças no main.cpp são os 4
  ganchos cirúrgicos documentados no §1.1 (a regra §0.2 do ROADMAP:
  justificação escrita + testes — os pins da bridge + o replay 1113/0);
- O renderer GLES3, o TIC/Tick, a Scene, o Transform/componentes, a
  física, a animação, a serialização, o ProjectStorage (SAF/Fs), o
  compilador/AST/VM, o Elegen Script (V.ONI), os formatos .goni/.gmesh
  — INTACTOS (o replay C33 e a suíte de 1271+ casos provam);
- Os formatos e projetos existentes: o projects.json, o manifesto, as
  cenas — os MESMOS (o hub Compose lê/escreve pelo MESMO VvProjects);
- As janelas de teste e o CI: o release.yml SEM alterações de contrato
  (o pin ubuntu-24.04 segue; os 5 jobs seguem; o scope-check viu todo o
  diff DENTRO do ci/scope.txt);
- O editor C++ COMPLETO como fallback (o toggle «UI clássica» na
  toolbar Compose desliga o overlay e o editor de sempre volta INTACTO
  — nenhuma funcionalidade removida, a coexistência do ROADMAP §5-3).

## §4 A assinatura: porquê a identidade NOVA (a evidência)

1. A linha temporal do repo de ORIGEM: o dispatch 36353774507
   (2026-09-27 22:00:50) gerou a keystore às 22:00:59 (o `notBefore` do
   certificado nos APKs assinados de outubro); o artifact
   `vv-release-keystore` 10942983459 (22:01:01) é ESSA keystore; os
   secrets `VV_*` foram configurados às 22:03:01–22:07:15 — a keystore
   em uso é a do primeiro dispatch (o cert SHA-256 44f39bed… bate com o
   notBefore).
2. As PASSWORDS não existem fora dos secrets (write-only por desenho do
   GitHub) nem da memória do dono: os inputs do workflow_dispatch NÃO
   vêm pela API; os logs mascaram os valores (`PW_STORE: ***` — provado
   no log do job init-keystore de 2026-10-04); o dispatch de outubro
   re-gerou OUTRA keystore (11298725666) COM as passwords dos secrets —
   inútil sem as passwords.
3. Conclusão honesta: a identidade original NÃO é utilizável por
   nenhum mecanismo autorizado — keystore NOVA dedicada (a instrução
   §4.1 do briefing: «If it is not available, create a new dedicated
   ILLUSION release keystore»), com a consequência documentada (a
   atualização por cima de instalações da chave antiga NÃO funciona).
4. A porta que fica aberta ao dono: SE recordar as passwords antigas, o
   artifact 10942983459 continua no repo de origem (run 36353774507) —
   basta configurar os secrets com a keystore antiga e as passwords
   para RETOMAR a identidade 44f39bed… (o pipeline não muda).

## §5 O resultado do CI (o veredicto — run 46148658338, o 864cb8c)

O pipeline completo **VERDE** pela 1ª vez na era ILLUSION (o caminho
teve 3 rondas de correção Kotlin — os 39 erros do 1.º run, os 2 owners
da lifecycle 2.8 — o registo vivo nos commits):

| Job | Resultado |
|---|---|
| Testes do core (Linux) | **SUCCESS** (a suíte completa no pin ubuntu-24.04 — com os pins NOVOS da bridge e os 5 gates recalibrados) |
| C33 virtual | **SUCCESS** (o replay 1113 checks / 0 falhas com a bridge integrada) |
| APK release arm64 | **SUCCESS — ASSINADO** (o artifact `goni-vv-1.0.0-release-signed`, 8,86 MB zip / 12,15 MB APK) |
| verify-entry-symbols | **SUCCESS — O APKSIGNER VERDE** (o passo 8 vermelho desde a ETAPA 0 ficou VERDE: a assinatura verificada com os secrets NOVOS; o certificado é o 8a98047e… da keystore `illusion` — CONFIRMADO localmente contra a keystore) |
| init-keystore | skipped (push — o de sempre) |

O APK assinado: anexado à Release **v1.0.0-illusion** (permanente — os
artifacts dos runs expiram a 90 dias, o Release não) e disponível no
artifact `goni-vv-1.0.0-release-signed` do run.

## §6 Pendências e trabalho diferido (o honesto)

- A EDIÇÃO por componente no Inspector Compose (Etapa 3e do ROADMAP):
  os componentes são leitura REAL; escrever material/PBR/física/animação
  pela bridge fica para a etapa seguinte (o editor C++ cobre entretanto);
- A TIMELINE de keyframes Compose (Etapa 5): o painel de animação lê o
  estado REAL e APONTA para a timeline C++ (UI clássica) — sem sistema
  fingido;
- O menu «+» da hierarquia Compose lista os presets do PresetKind — os
  presets do menu C++ têm MAIS opções de configuração (a primitiva por
  parâmetro) que chegam com a edição por componente;
- O ASSET BROWSER lista as pastas canónicas + as subpastas de assets/;
  a navegação por PASTA ARBITRÁRIA (criadas pelo utilizador fora das
  canónicas) precisa do `listEntries` no ProjectStorage (a interface
  SAF não enumera diretórios; o desenho do additive default está
  anotado no EditorBridge.cpp) — fica para a Etapa 3c continuar;
- O ícone do LAUNCHER segue o «G em chama» da 0.11-Y (a troca pelo olho
  é decisão de ARTE do dono — a Etapa 2 do ROADMAP entrega o pipeline;
  o asset provisório do olho está no repo);
- O teclado IME do editor de script Compose (Etapa 5) — o editor C++
  segue com o teclado in-app de sempre.

versionCode 139 · versionName 1.0.0 · o artifact chama-se
`goni-vv-1.0.0-release-signed` (o contrato R-015 do nome segue).
