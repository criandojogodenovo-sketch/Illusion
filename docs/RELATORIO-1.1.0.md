# RELATORIO-1.1.0.md — a STAGE 1.1: UI/UX REDESIGN AND COMPONENT DISCOVERY CORRECTION

versionCode 140 · versionName 1.1.0 · 2026-11-28 · o baseline é a 1.0.0
(vc 139, o commit ae20a41)

> O dono REJEITOU a apresentação visual e o layout do editor da 1.0.0.
> Esta etapa NÃO adiciona sistemas de engine: faz o editor EXISTENTE
> parecer uma game engine coerente e profissional (o briefing da Stage
> 1.1). O núcleo C++ segue INTACTO (a única superfície tocada é a PONTE
> editor-bridge/ — estendida, nunca reescrita — e o Host do main.cpp).

## §0 O AUDIT antes de mexer (o §1 do briefing)

Lido: STATE.md, ARCHITECTURE.md, CODEMAP.md, ROADMAP-ILUSION.md,
CHANGELOG.md, docs/SIGNING.md, a UI Compose inteira, o editor-bridge, os
registos (PresetKind/ComponentRegistry), o ProjectStorage e o browser.

| A pergunta | A resposta medida no código |
|---|---|
| Tipos de TIC suportados | **13 PresetKind** (core/Presets.h: PlayerBody3D, CharacterBody3D, StaticBody3D, RigidBody3D, Mesh, Audio, WorldEnvironment, ParticleEmitter, Wind, Rain, Snow, Storm, WeatherController) **+ 1 especial** (a Camera do main.cpp choice==5: TIC+Transform+CameraComp+setOnlyActiveCamera) **+ 10 elementos de UI** (o uiPlusChoiceKind, exigem o uiMode/a árvore de UI) |
| Componentes registados | **17** (o ComponentRegistry do ComponentStore.cpp: Transform3D, MeshRenderer, InputMap, BodyComp, TouchControls, UiCanvas, Camera, AnimationPlayer, Skeleton, AudioPlayer, Script, Environment, Control, UIRoot, ParticleEmitter, WindTIC, AmbientEnvironment) |
| Expostos no Compose (1.0.0) | **ZERO operações de componente** (a bridge não tinha attach/detach/set-prop; o Inspector era leitura); **11 de 14 presets** (PlayerBody3D/CharacterBody3D/StaticBody3D ESCONDIDOS — uma lista hardcodada em HierarchyPanel.kt); **a «Câmara» PARTIDA** (mandava o preset «Camera» a um presetName inexistente — o comando morria em silêncio no elog) |
| Integrações de UI em falta | undo/redo, guardar, duplicar, reparent, snap, o toggle da UI clássica, a edição por componente, a descoberta por catálogo |
| Os que NÃO dão para expor (com o motivo) | `UiCanvas` (deprecado 0.12-B — migra para a árvore no load); `Control`/`UIRoot` (as invariantes da árvore de UI — o pai/filhos/payload — vivem no uiAddTreeElement; um attach nu a um TIC 3D parte a árvore); `Skeleton` (nasce do import glTF .gm — inerte sem malha skinada); os 10 elementos de UI (exigem o modo UI da árvore — a Etapa seguinte; disponíveis na UI clássica) |

O audit está abaixo de cada decisão (o §2/§3) — a fonte única de TUDO é
a engine, nunca uma tabela da UI.

## §1 A IDENTIDADE: O BURACO NEGRO COM O OLHO REALISTA (§2 do briefing)

O olho isolado da 1.0.0 MORREU. O scripts/illusion_identity_gen.py NOVO
(geração por pixel, numpy; o gerador antigo fica pela história) compõe:

- **a PUPILA é o horizonte de eventos** (preto absoluto) com o **ANEL
  DE FÓTONS em lâmina** + a corona + **O FOSSO escuro da esfera de
  fótons** — a assinatura lê-se DOS DOIS lados (o perfil radial medido:
  anel 230 → fosso 24 → pupila 0, NAS reduções 512 E 256);
- **a ÍRIS safira com as FIBRAS EM ESPIRAL de acreção** (o swirl aperta
  para dentro — as fibras correm radiais junto à pupila; a banda quente
  branco-dourada das correntes que caem, a zona criptal, o anel
  límbico, os reflexos violeta);
- **o DISCO EXTERNO inclinado −11°** com o **DOPPLER extremo** (o lado
  que se aproxima sobre-exposto branco-quente COM halação; o que se
  afasta derrete no vermelho-violeta quase apagado), a frente/trás pela
  linha de meio do PRÓPRIO disco com pluma (a oclusão REAL: passa à
  frente da pálpebra inferior e some atrás do olho), as estrias
  orbitais;
- **o ARCO DA LENTE por cima** (a luz dobrada — Gargantua) e **o
  HANDOFF safira→disco** (o bordo interior do anel derrete no safira da
  íris: as correntes que saem da íris SÃO o disco);
- **o olho VIVO**: a esclera azul-negra húmida (o especular da
  pálpebra inferior, a cúpula da córnea), o rim-light quente do lado do
  doppler, o vinco da pálpebra, o vermelhão subsuperficial nos cantos;
- **o espaço quase preto** com estrelas frias e o véu violeta contido.

**A avaliação por crítica de direção de arte (7 rondas, VLM)**: a 1.ª
ronda RECUSADA («dois elementos colados; sem doppler legível; sem anel
de fótons»), a iteração até a checklist COMPLETA ✅ e o veredicto final
**ACCEPT** — «Interstellar-grade accretion rendering, credible game
engine mark, scales down cleanly»; o composite «não parece colado — o
arco da lente cose os dois conceitos». As 2 notas não-bloqueantes da
ronda final foram aplicadas (a saturação do violeta; a margem inferior
esquerda da pálpebra).

O asset é ESTÁTICO (o contrato de performance do ROADMAP Etapa 2 §3:
zero trabalho GPU em runtime). O hub usa-o como **PEÇA CENTRAL**
(236dp centrado + o wordmark + a tagline), não mais o logotipo de
canto. Os PNGs do olho isolado foram REMOVIDOS; o gate projects_ui
recalibrado ao asset novo COM a MESMA intenção (o hub mostra O asset da
marca + a tagline).

## §2 O ESPAÇO DE TRABALHO (§3 do briefing)

- **ECRÃS LARGOS (≥700dp — o landscape)**: hierarquia À ESQUERDA +
  **viewport AO CENTRO (o espaço que sobra — o primário)** + inspector
  À DIREITA, **DOCKADOS E SIMULTÂNEOS** (a 1.0.0 eram um enum mutuamente
  exclusivo: UM painel de cada vez — era isto que «tapava o viewport»),
  + o conjunto de baixo em ABAS (Consola | Assets | Animação). Cada
  painel COLAPSA pelo toggle da toolbar; as LARGURAS/ALTURAS ajustam-se
  pelas PEGAS de arrasto (hierarquia 200-400dp, inspector 232-440dp,
  baixo 150-430dp).
- **ECRÃS ESTREITOS (o portrait)**: o viewport no corpo inteiro; os
  painéis em DRAWERS (um lado de cada vez — o espaço do viewport é
  sagrado); a folha de baixo em abas.
- O estado do layout SOBREVIVE à rotação (rememberSaveable nos 6
  campos: 2 aberturas, a aba, 3 medidas).
- **O offset da janela nos toques**: o buraco do viewport não nasce em
  0,0 no modo largo — as coordenadas que a engine espera são as da
  JANELA dela (o surface inteiro); o onGloballyPositioned soma a origem
  a CADA evento de CADA ponteiro (o orbit, o pinch e o gizmo seguem
  exatos; o MESMO InputState de sempre).
- A TOOLBAR completa: [hub] [ILLUSION · projeto/cena + **o ● DIRTY**] |
  [**undo/redo**] [**guardar**] | [play/pause/stop] | [mover/rodar/
  escalar] [**o SNAP com o valor real**] [repor câmara] | [hierarquia]
  [inspector] [consola] [assets] [animação] | [o indicador da bridge]
  [**a UI CLÁSSICA C++**].
- **O fallback clássico** (o briefing: «do not remove the classic
  editor fallback»): o botão devolve os painéis C++ (setOverlay off) e
  DESLIGA o overlay Compose (a janela morre para os toques chegarem ao
  editor C++ INTACTO). Voltar ao ILLUSION: reabrir a app (o onResume
  religa o overlay) — a limitação documentada, não escondida.

## §3 A DESCOBERTA E A EDIÇÃO (§4/§5 do briefing — o CRÍTICO)

- **O CATÁLOGO publicado PELA ENGINE** (o protocolo 2): os presets (os
  13 PresetKind + o especial Camera) e CADA ComponentRegistry (17) com
  label/descrição/categoria/regras (attachable, requires, reason). A UI
  NUNCA hardcodifica listas — uma entrada FUTURA do registo aparece
  sozinha no próximo snapshot. O pin `bridge_catalogo_descoberta_real`
  aferra Count+1 == 13+Camera e componentes == registry().count().
- **O diálogo «Criar TIC»**: pesquisa + categorias + descrições +
  ícones do catálogo. OS 14 EXPOSTOS (a 1.0.0 mostrava 11 e a Câmara
  estava partida).
- **O bug da Câmara CURADO**: o Host do main.cpp cria pelo MESMO
  caminho do choice==5 do C++ (TIC+Transform+CameraComp+
  setOnlyActiveCamera).
- **O diálogo «Adicionar componente»**: as regras DA ENGINE — o
  já-presente DESABILITADO (a unicidade é do storage), o não-attachable
  COM O MOTIVO à vista (o UiCanvas deprecado, o Skeleton do import, a
  árvore de UI), a dependência TouchControls→Input com o aviso.
- **A EDIÇÃO REAL no Inspector**: cada propriedade EDITÁVEL traz os
  limites da engine (min/max/step — as MESMAS clamps do Inspector C++;
  o âmbar avisa o fora-do-intervalo, o commit clampa, a engine
  RE-aplica clampFields — a defesa nos DOIS lados); os arrays
  vec3/vec4 por componente com o chip de cor; os booleanos em toggle; o
  selo «ro» no SÓ-LEITURA (a engine disse w=0 — a UI NÃO finge); o −
  com confirmação (o Transform3D não sai: é o corpo do TIC); as secções
  colapsáveis.
- **A hierarquia**: a pesquisa por nome (os pais do achado abertos), o
  COLAPSO por nó, o DUPLICAR (o duplicateWithChildren), o MOVER PARA A
  RAIZ (o reparent com a validação canReparentTo), o renomear e o
  apagar com confirmação.

## §4 O BROWSER DE ASSETS (§6 do briefing)

- **A ÁRVORE DE PASTAS lateral** (nos ecrãs ≥560dp): a raiz canónica +
  os filhos da pasta atual — o dado REAL do storage (o SAF não enumera
  diretórios: as pastas chegam pelo probe da bridge — o MESMO dado do
  breadcrumb, agora em árvore; as ausentes NÃO aparecem: honesto).
- A DATA nos metadados (o mtime do storage; «—» quando o SAF não
  expõe — o desconhecido honesto).
- O que JÁ vinha da 1.0.0 (mantido): o breadcrumb clicável, a pesquisa,
  o filtro por tipo, a ordenação, a grelha/lista, as thumbs da engine
  (ThumbIndex por blob), o criar pasta/renomear/mover/copiar/apagar COM
  CONFIRMAÇÃO (cada falha com a CAUSA), o import do armazenamento
  público com o progresso real.

## §5 O QUE NÃO MUDOU (a cláusula «preserve the engine»)

O núcleo C++ INTEIRO: o TIC/Tick, a Scene/ComponentStore/Registry, o
TransformSystem, a física, a animação, o SceneSerializer (.goni), o
.gmesh, o render GLES3, o EGL nativo, a V.ONI/Elegen Script, o
ProjectStorage (SAF/Fs), o autosave, a caixa negra, o editor C++
clássico (o fallback INTACTO). As ÚNICAS linhas de produto C++ tocadas:
o **editor-bridge** (estendido com o catálogo/attach/detach/set-prop/
undo/save/reparent/snap/dirty — os comandos apontam às MESMAS funções
dos botões C++, ZERO semântica nova) e o **Host do main.cpp** (os
ponteiros novos + o caso especial da Camera). O c33_virtual 1113/0
confirma: a UI C++ replay fica BYTE A BYTE.

## §6 AS RECALIBRAÇÕES (documentadas, com a intenção preservada)

| O quê | A intenção original | A mudança |
|---|---|---|
| O ping/snapshot do test_editor_bridge | «o ping anuncia o protocolo que a bridge fala» | os literais `1` passam à CONSTANTE `bridge::kProtocol` (o pin sobrevive a QUALQUER bump futuro; o protocolo subiu 1→2 — o catálogo e os ids de edição são incompatíveis com o decode 1.x) |
| O gate projects_ui (a marca) | «o hub mostra O ASSET da marca + a tagline» | o fragmento `illusion_eye_512` → `illusion_identity_512` (o asset da marca MUDOU de nome — a identidade nova) |

## §7 A VERIFICAÇÃO

- **test_core**: 0 falhas (GONI_SKIP=regress_streaming_paralelo,
  sentinela_r039 — os 2 pesados pré-existentes da sandbox, documentados
  no STATE §7; o CI é o veredicto).
- **os pins da bridge**: os 13 da 1.0.0 + os 7 novos da 1.1.0 (o
  catálogo com as contagens REAIS; o attach/detach com a unicidade e o
  Transform intocável; a dependência TouchControls; o setComponentProp
  com as clamps de fov/volume/vento e o clima ESCALADO pela intensidade
  pela FONTE ÚNICA; os metadados das props; os comandos
  undo/redo/duplicate/save/reparent/snap; o dirty que o save apaga) —
  TODOS VERDES.
- **c33_virtual**: 1113/0 (a UI C++ INTACTA).
- **:app:compileDebugKotlin**: VERDE (a UI Compose inteira compila).
- **os gates locais**: ui_vocab (com os 2 diálogos novos) · theme_hex ·
  projects_ui · docs-lint · jni_parity — VERDES.
- **O que SÓ O CI/device aferem** (o honesto): o APK assinado, o
  layout no ecrã real (o C33 do dono), o toque do viewport com o offset
  no device, o desempenho do snapshot a 10 Hz com o catálogo.

## §8 OS ARQUIVOS

- `app/src/main/cpp/editor-bridge/EditorBridge.{h,cpp}` — o protocolo 2
  (o catálogo, os metadados das props, o detachComponent, o
  setComponentPropValue com a lista branca, os comandos novos, o dirty).
- `app/src/main/cpp/platform/main.cpp` — o Host estendido + a Camera
  especial (o bug da 1.0.0).
- `scripts/illusion_identity_gen.py` — a identidade (NOVO).
- `app/src/main/res/drawable-nodpi/illusion_identity{,_512,_256}.png`
  (NOVOS; os illusion_eye_* REMOVIDOS).
- `app/src/main/java/vv/goni/ProjectManagerActivity.kt` — a peça central
  do hub.
- `app/src/main/java/vv/goni/editor/` — EditorOverlay (o layout
  responsivo), EditorTopBar (a toolbar completa), EditorClient (o
  protocolo 2), HierarchyPanel, InspectorPanel (a edição real),
  AssetsPanel (a árvore), ConsolePanel, IllusionIcons,
  **CreateTicDialog**/**AddComponentDialog** (NOVOS).
- `tests/test_editor_bridge.cpp` — os pins ×7 + os gravadores do
  TestHost.
- `scripts/projects_ui_check.py`, `scripts/ui_vocab_check.py` — as
  recalibrações/os diálogos novos.
- `CODEMAP.md`, `STATE.md`, `CHANGELOG.md`, `app/build.gradle` (vc 140).

## §9 O VEREDICTO DO CI (o run 46159653998 — VERDE inteiro)

O push b4355bb correu o `release.yml` completo (2026-11-28):

- **Testes do core (Linux)**: VERDE (a suíte completa no pin ubuntu-24.04).
- **C33 virtual**: VERDE — 1113/0 (a UI C++ INTACTA, byte a byte).
- **APK release arm64 (assinado via secrets)**: VERDE — o
  `goni-vv-1.1.0-release-signed` (a keystore `illusion`, os 4 secrets
  `VV_*` de sempre — a identidade NÃO mudou).
- **verify-entry-symbols**: VERDE — o apksigner com o certificado
  `CN=ILLUSION, OU=ILLUSION, O=criandojogodenovo-sketch, L=Luanda,
  ST=Luanda, C=AO`, SHA-256 `8a98047e…` (o MESMO da §1 do SIGNING.md) ·
  o gate release-identity: `versionName 1.1.0 · versionCode 140 ·
  artifact goni-vv-1.1.0-release-signed · RELATORIO-1.1.0.md declara o
  par e é o mais recente`.
- **A prova local do artefacto**: o APK descarregado do run verifica no
  apksigner com o MESMO certificado; o `assets/build_info.txt` embebido
  diz `version=1.1.0 · versionCode=140 · git=b4355bbaa8…`; os 3 PNGs da
  identidade estão NO APK (1024²/512²/256² — o resource shrinker
  renomeia, as dimensões confirmam).

**A Release v1.1.0-illusion** publicada com o APK assinado anexado:
`ILLUSION-1.1.0-release-signed.apk` (13.1 MB — instala por cima da
1.0.0: a MESMA chave).

## §10 O MAPA DO QUE FICA (as próximas etapas do ROADMAP)

- A edição de SCRIPTS no editor Compose (a Etapa 5 — o editor de código
  com o realce VoniHighlight; hoje o script anexa/liga o autoPlay e o
  código edita-se na UI clássica).
- A TIMELINE de keyframes em Compose (a Etapa 3 continuação; a leitura
  do player já está).
- Os 10 ELEMENTOS DE UI pela árvore (exige portar o uiAddTreeElement à
  bridge — as invariantes da árvore).
- A troca de CENAS e o menu de cenas em Compose (o manifesto já viaja
  no snapshot; as ações existem no C++).
- O seletor de MESH/TEXTURA no Inspector Compose (os caminhos dos
  assets são leitura hoje; a escolha vem do catálogo do browser).
