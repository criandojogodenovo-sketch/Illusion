# INTEGRACAO-INVENTARIO.md — o inventário da integração 1.2.4 (Fase 1, SÓ LEITURA)

> Pedido do dono: inventário de TODAS as branches para a integração
> (base `flegen-script-game-core` 4b5d19a, 1.2.3/vc 160, [run
> 46417659397](https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46417659397)
> verde). Este documento NÃO está commitado nem pushed — a Fase 2 só
> começa com a confirmação do dono.
>
> Regras: **provado** = lido no código/logs com ficheiro:linha ou corrido
> na API do GitHub; **hipótese** = marcado como tal; **não verificado** =
> ninguém olhou. **NENHUM teste no Realme C33 físico foi feito por mim.**
> O token de acesso foi usado apenas em variável de ambiente transitória;
> nunca foi escrito em ficheiro, commit, log ou documento (provado:
> pickaxe `git log --all -S` vazio no 1.2.3; repetir ao fechar).

## §0 O veredicto em resumo

- **26 branches remotas** (mais a HEAD). **Com trabalho novo**: anim-f4,
  terreno, wip-terreno, rendering, anim-import-F0 (docs), forensics-087,
  hotfix-1.2.1-overlay. **Contidas na base** (nada a integrar): main,
  c33-assets-elegen, c33-assets-elegen-1.2.2 (8ae3ebd), as 8
  `diagnostics/*`, `fase/anim-import-1.2.2-f1` (a32ed11),
  `estudo/primeiro-passo`. **FORA por lei própria**: `proof/mutacao-R005`
  e `proof/mutacao-R006` («NAO FAZAR MERGE» nos próprios commits).
- **Só a base e a anim-f4 têm o release CI verde.** terreno, wip e
  rendering estão vermelhos por causas PROVADAS (§2 e §6): o terreno
  falha os 3 testes herdados que o a32ed11 curou e que ele não contém; o
  wip e o rendering morrem no **gate de scope P-01** (tocaram no
  `.github/workflows/c33-crash-capture.yml`, fora do `ci/scope.txt`) e
  herdam a mesma queda do c33-virtual. NENHUM deles falha pelo próprio
  trabalho (os testes novos do terreno passam).
- **A integrar de verdade: 3** — anim-f4 (contém f2/f3/f1), terreno
  (T1..T4) e rendering (luz) — mais a decisão do dono sobre os docs F0.
- **wip/terreno-paralela é DUPLICADO provado** do T1 do terreno (§4.3):
  não se integra.

## §1 O mapa das branches (com trabalho novo)

| Branch | Tip (link) | Data | Base | À frente/trás | versão | Último run `release` | Ficheiros |
|---|---|---|---|---|---|---|---|
| `fase/anim-import-1.2.2-f4` | [d301c80](https://github.com/criandojogodenovo-sketch/Illusion/commit/d301c80) | 30-11 | a32ed11 | 5/6 | 1.2.2 · **vc 162** | [46510526036](https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46510526036) **VERDE** (os 4 jobs) | 56 |
| `fase/terreno` | [b96595e](https://github.com/criandojogodenovo-sketch/Illusion/commit/b96595e) | 30-11 | 8ae3ebd | 4/8 | 1.2.2 · **vc 158 (sem bump)** | [46422761198](https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46422761198) **VERMELHO** | 34 |
| `wip/terreno-paralela` | [041918a](https://github.com/criandojogodenovo-sketch/Illusion/commit/041918a) | 30-11 | 8ae3ebd | 1/8 | 1.2.2 · vc 158 | [46422761657](https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46422761657) **VERMELHO** | 824 (16 reais, §4.3) |
| `c33-rendering-mobile` | [23f3785](https://github.com/criandojogodenovo-sketch/Illusion/commit/23f3785) | 29-11 | 8ae3ebd | 2/8 | 1.2.2 · **vc 159** | [46316934193](https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46316934193) **VERMELHO** | 37 |
| `fase/anim-import` (F0, docs) | [17a9d98](https://github.com/criandojogodenovo-sketch/Illusion/commit/17a9d98) | 29-11 | main (d84a00c) | 1/28 | 1.2.1 · vc 142 | [46317854158](https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46317854158) VERDE | 1 (só docs) |
| `forensics-087` | [fa63074](https://github.com/criandojogodenovo-sketch/Illusion/commit/fa63074) | 02-10 | 3f0e838 | 2/306 | 0.8.7 · vc 38 | [46122037819](https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46122037819) VERDE | 1 (workflow resolve-crash.yml) |
| `hotfix/1.2.1-overlay` | [47933c6](https://github.com/criandojogodenovo-sketch/Illusion/commit/47933c6) | 28-11 | 92e3c6e | 1/32 | 1.2.0 · vc 141 | [46201309928](https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46201309928) VERMELHO (só APK) | 9 |

O que cada uma traz (lido dos commits):

- **anim-f4** = F2 ([d6b3650](https://github.com/criandojogodenovo-sketch/Illusion/commit/d6b3650)
  FBX 7.x binário+ASCII, FbxInflate/zlib, `docs/FBX_formato.md`) → F2.3
  ([d2d87dd](https://github.com/criandojogodenovo-sketch/Illusion/commit/d2d87dd)
  cura do cache stale/madvise) → F3
  ([f542ca4](https://github.com/criandojogodenovo-sketch/Illusion/commit/f542ca4)
  animação separada + retargeting POR NOME, clips sem malhas deixam de
  ser recusados) → F4
  ([88400f0](https://github.com/criandojogodenovo-sketch/Illusion/commit/88400f0)
  UI Compose de animação: mistura, máquina de estados, faixas de joint) →
  F4-reparação
  ([d301c80](https://github.com/criandojogodenovo-sketch/Illusion/commit/d301c80)
  `FbxInflate.cpp`+`FbxImporter.cpp` entram no CMake da APP — o
  `vv::fbx::parseFbxAny` faltava à APP desde a F2: era o vermelho do
  build do APK nas f2/f3; gate R-015 com o par do build config, vc 162).
- **terreno** = T1
  ([163448e](https://github.com/criandojogodenovo-sketch/Illusion/commit/163448e)
  TIC de terreno, heightmap em chunks 33×33 com LOD) → T2
  ([7b0e114](https://github.com/criandojogodenovo-sketch/Illusion/commit/7b0e114)
  escultura: 5 pincéis, toque+pinch, undo/redo por pincelada) → T3
  ([6779b04](https://github.com/criandojogodenovo-sketch/Illusion/commit/6779b04)
  camadas de textura pintáveis: splat de 4 camadas com peso por vértice) →
  T4 ([b96595e](https://github.com/criandojogodenovo-sketch/Illusion/commit/b96595e)
  o chão do terreno na física: heightfield de repouso dos corpos).
- **rendering** = auditoria
  ([b03e6d8](https://github.com/criandojogodenovo-sketch/Illusion/commit/b03e6d8)
  `docs/C33-RENDER-AUDITORIA.md`: luz e geometria móvel) + implementação
  ([23f3785](https://github.com/criandojogodenovo-sketch/Illusion/commit/23f3785)
  TICs de luz direcional/pontual/spot + `ui/LightGizmo.h` +
  `test_light_gizmo.cpp`/`test_light_render.cpp` + `docs/C33-RENDER-FASE-1.md`
  + a mudança ao workflow, §4.6).

## §2 O CI por branch (o que correu e o que não correu)

- O workflow **`release`** é o árbitro (core-tests, c33-virtual,
  build-release, apksigner). O workflow **`C33 — pré-lançamento 1.2.2`**
  (`.github/workflows/c33-crash-capture.yml`) faz builds de teste
  assinados — os seus «verdes» **NÃO contam** como release CI
  (provado: 8ae3ebd, rendering e wip têm runs verdes aí, mas o
  `release` deles está vermelho ou nunca correu).
- **Verdes no release**: base 4b5d19a (run 46417659397) e anim-f4
  d301c80 (run 46510526036: core-tests ✓, c33-virtual ✓, APK ✓,
  apksigner ✓; init-keystore *skipped* de propósito).
- **Vermelhos, com a causa provada nos logs**:
  - `terreno` (46422761198): **core-tests** falha 3 testes — todos
    HERDADOS (§6); **c33-virtual** morre SegFault com a mesma cascata
    herdada. Os testes NOVOS do terreno (o pin R-060 de 14 presets que
    ele próprio atualizou, `test_terrain.cpp`) passam — o log lista
    exactamente 3 falhas, nenhuma do T1..T4.
  - `wip` (46422761657) e `rendering` (46316934193): **core-tests** nem
    chega aos testes — **GATE VERMELHO (scope-check), CLÁUSULA P-01**:
    `ficheiro(s) FORA do scope da campanha (ci/scope.txt):
    .github/workflows/c33-crash-capture.yml`. **c33-virtual**: SegFault
    herdado (a mesma cascata do cancel cego).
  - `f2`/`f3` (f542ca4, runs 46468359132/46468403228): core-tests ✓,
    c33-virtual ✓, **APK release ✗** — o `parseFbxAny` fora do CMake da
    APP (curado no d301c80; confere com a mensagem do próprio d301c80).
- f1 (a32ed11) verde (run 46410871377) — já contido na base.

## §3 A matriz funcionalidade × branch

Veredictos por sondas no código de cada tip (falsos positivos
verificados à mão: «GI» era o contentor de áudio `.gi` e a variável
`gi`; «água» era «marca de água»; «joystick» é o Kind do Control).

| Funcionalidade | base | anim-f4 | terreno | wip | rendering |
|---|---|---|---|---|---|
| Overlay do editor + toque (insets 1×, viewport ≥50%, ponte, multitoque) | existe | existe | existe | existe | existe |
| Criar TIC + Adicionar componente | existe | existe | existe | existe | existe |
| Assets (raiz do projeto) + janelas flutuantes | existe | existe | existe | existe | existe |
| Editor de script (<>), Definições, resolução de render | existe | existe | existe | existe | existe |
| Hub novo (olho + 4 botões de vidro) | existe | existe | existe | existe | existe |
| Capturador de crashes (stack no Hub) | existe | existe | existe | existe | existe |
| Terreno T1 (TIC heightmap em chunks/LOD) | — | — | **existe** | **existe** (T1, §4.3) | — |
| Terreno T2 (escultura, pincéis, undo/redo) | — | — | **existe** | — | — |
| Terreno T3 (splat de 4 camadas pintáveis) | — | — | **existe** | — | — |
| Terreno T4 (heightfield de repouso na física) | — | — | **existe** | — | — |
| Linguagem V.ONI: engine (voni) | existe | existe | existe | existe | existe |
| Linguagem V.ONI: docs (inventário + exemplos) | **existe** | — | — | — | — |
| Linguagem V.ONI: exemplos `.voni` | **não enviado** (6 só na pasta de entrega; os 18 da Fase A não existem no remoto) | idem | idem | idem | idem |
| Importação GLB (F1: pele nos blocos, `.gm` no import, remap JOINTS_0) | **existe** (via 1a887b9) | **existe** | — (só glTF pré-F1) | — | — |
| FBX 7.x (binário+ASCII, FbxInflate) | — | **existe** | — | — | — |
| Animação: timeline C++ | existe | existe | existe | existe | existe |
| Animação: mistura + máquina de estados + faixas (UI Compose) | — | **existe** (AnimationWorkspace.kt + AnimationBridge.cpp) | — | — | — |
| Animação: transições + retargeting por nome (F3) | — | **existe** (`retarget` = 0 nas outras) | — | — | — |
| Luz (TICs direcional/pontual/spot + gizmo + render) | — | — | — | — | **existe** |
| GI (iluminação global) | parcial (base de ambiente HDRI, sem sondas/bounces — veredicto da auditoria da rendering) | parcial | parcial | parcial | parcial |
| Geometria em blocos/streaming (gmesh v3) | existe | existe | existe | existe | existe |
| Geometria virtualizada (clusters/oclusão) | — | — | — | — | — (a auditoria diz: culling por oclusão «Não existe») |
| Água: implementação | — | — | — | — | — (a auditoria da flegen: «NADA de água existe») |
| Água: auditoria | **existe** (docs/AGUA-AUDITORIA.md) | — | — | — | — |
| Colisões editáveis | — | — | — | — | — (a física existe; o terreno T4 dá o chão heightfield; colisor editável não há) |
| UI do jogo / joystick | parcial (Kind::Joystick do Control, engine 0.7.3; sem editor dedicado) | parcial | parcial | parcial | parcial |
| Aba Áudio (UI) | — | — | — | — | — |
| Céu (sky render) e nuvens (cloudCoverage do Environment) | existe | existe | existe | existe | existe (nada novo em nenhuma) |

## §4 As inconsistências

1. **versionName/versionCode em conflito**: base 1.2.3/160 · f4
   1.2.2/**162** · f2/f3 1.2.2/161 · terreno 1.2.2/**158 (sem bump!)** ·
   wip 1.2.2/158 · rendering 1.2.2/159. Só a base diz «1.2.3». A Fase 2
   define o par UMA vez (> 162 e > 160 do instalado).
2. **Ficheiros tocados por mais de uma branch** (interseções provadas
   dos diffs): `main.cpp` (base+3+2), `EditorBridge.cpp/.h` (terreno,
   rendering, wip), `SceneSerializer.cpp` (f4, terreno, rendering, wip),
   `ComponentStore`/`Presets`/`UndoStack` (terreno, rendering, wip),
   `Material.cpp/.h` (terreno, rendering), `tests/CMakeLists.txt`
   (todas), `tests/test_sentinels.cpp` (terreno, rendering), e os três
   docs de casa (`STATE.md`, `CHANGELOG.md`, `CODEMAP.md`) em todas.
3. **Duplicados provados**: (a) `f2` e `f3` apontam para o MESMO commit
   f542ca4 — a f3 não tem commits próprios; tudo vem dentro da f4.
   (b) `wip/terreno-paralela` = o snapshot do working tree de OUTRA
   sessão: 824 ficheiros tocados mas só **16 com conteúdo real**
   (`git diff -w`: 1569+/7−; o resto é MODO 100644→100755); o conteúdo é
   o **T1 do terreno** sem T2/T3/T4 e sem os docs do T1 (T1→wip: só
   21+/184−; merges dão add/add em `TerrainComp.h`, `TerrainMesh.h`,
   `test_terrain.cpp`). (c) `f1` (a32ed11) já está contida na base.
4. **Trabalho local/sem push: NENHUM** — as branches locais do clone são
   iguais às remotas (flegen 4b5d19a, main d84a00c), stash vazio. Os
   exemplos `.voni` (6 novos) e os 18 da Fase A **não estão no
   remoto** (vivem só na pasta de entrega local).
5. **Artefactos de build cometidos**: `tests/build-c33/` tem **131
   ficheiros `.o`/binário commitados NA BASE** (herdados do 1a887b9; a f4
   acrescenta mais `.o`). Decisão do dono para a Fase 2: limpar +
   `.gitignore`, ou deixar.
6. **O gate de scope P-01 contra a rendering**: a mudança ao
   `.github/workflows/c33-crash-capture.yml` (2+/1−: acrescenta
   `c33-rendering-mobile` ao gatilho + `version_code=159`) está FORA do
   `ci/scope.txt` da base (que só permite `.github/workflows/release.yml`).
   No branch de integração isto exige: alargar o `ci/scope.txt` (o
   próprio gate diz que editá-lo É o pedido) ou reverter a mudança no
   merge — decisão do dono.
7. **Tetos dos docs**: STATE.md 298 (base) / 298 (f4) / 299 (terreno) /
   299 (rendering) com teto <300; CODEMAP.md 399/399/396/396 com teto
   400 — o merge das 3 entradas VAI estourar os tetos: a Fase 2 condensa
   como fez o 4b5d19a (a dívida de detalhe vive nos RELATORIOS).

## §5 Os conflitos provados (git merge-tree, sem tocar no working tree)

Contagem limpa (as linhas `Auto-merging`/`CONFLICT` do merge-tree são
o mesmo ficheiro contado 1×; aqui vêm só os NOMES em conflito):

| Par | Ficheiros em conflito |
|---|---|
| base × anim-f4 | `CHANGELOG.md`, `STATE.md`, `app/build.gradle` (3) |
| base × terreno | `CHANGELOG.md`, `STATE.md` (2) — `main.cpp` e `test_sentinels.cpp` AUTO-mergem |
| base × rendering | `app/build.gradle` (1) |
| base × wip | **SEM conflitos** (o modo e os adds entram limpos — não traz nada que a fase/terreno não traga melhor) |
| anim-f4 × terreno | `CHANGELOG.md`, `STATE.md` (2) |
| anim-f4 × rendering | `app/build.gradle` (1) |
| terreno × rendering | **12**: `ComponentStore.cpp/.h`, `Presets.cpp/.h`, `SceneSerializer.cpp`, `UndoStack.h`, `EditorBridge.cpp`, `Material.cpp`, `EditorClient.kt`, `test_components.cpp`, `test_sentinels.cpp`, `test_wiring011.cpp` |
| terreno × wip | **10**: add/add em `TerrainComp.h`, `TerrainMesh.h`, `test_terrain.cpp` + `SceneSerializer.cpp`, `UndoStack.cpp/.h`, `EditorBridge.cpp`, `main.cpp`, `Mesh.cpp/.h` (a sobreposição do duplicado) |

**Reconciliações semânticas** que o merge-tree NÃO vê e a Fase 2 TEM de
fechar (ambas as intenções preservadas, nunca à custa de testes):

1. `app/build.gradle`: versionName/versionCode únicos da integração.
2. `PresetKind::Count`: o terreno passou o pin R-060 de 13→14 (preset
   «Terreno», `tests/test_sentinels.cpp`) e a rendering também mexeu em
   `Presets.cpp/.h` (luz) — o enum final e o pin têm de casar com a
   contagem real.
3. `ci/scope.txt`: o gate corre em CADA push do branch de integração —
   o scope da integração (com o workflow da rendering, se mantido) tem
   de ser o pedido explícito.
4. Os tetos de STATE.md/CODEMAP.md (§4.7) e o `docs/RELATORIO-1.2.4.md`
   novo com o versionCode declarado (gate release-identity).
5. `tests/build-c33/*.o`: a f4 acrescenta binários — decidir §4.5.
6. As 3 falhas herdadas (§6) desaparecem ao trazer o lado da base
   (a32ed11) — o merge base×terreno AUTO-mergeia `main.cpp` e
   `test_sentinels.cpp`, e os lados da base são os CURADOS; CONFIRMAR no
   CI do merge, nunca relaxar os pins.

## §6 As falhas herdadas — onde aparecem e onde foram curadas

| Falha | Onde aparece (provado) | Curada em | Falta em |
|---|---|---|---|
| `glresources_ciclo` (tests/test_012z_ctx.cpp:414 «tem 9 camadas, esperado 8») | **terreno** (log 46422761198); wip/rendering: **não verificado** (o job morreu no gate P-01 antes dos testes) — hipótese: também falhariam, a herança é a mesma. NB: o terreno NÃO acrescentou camada nenhuma (9 `registerLayer` iguais, main.cpp:1377-1400 vs 1121-1146). | `a32ed11` (pin == 9, test_012z_ctx.cpp:413-420) — contido na base e na f4 | terreno, wip, rendering |
| `regress_viewport_rect_segue` (test_sentinels.cpp:4354) | **terreno** (log idem); wip/rendering: não verificado (gate). A causa: a sentinela VELHA exige `src.find("glViewport(static_cast<i32>(vp3d.x)")` (colada) e o main.cpp da 1.2.2 tem o padrão SEPARADO (renderX/renderY, main.cpp:8543 no terreno). | `a32ed11` (aferra os DOIS passos: a fonte ÚNICA + a fronteira, test_sentinels.cpp:4354-4369) — na base e na f4 | terreno, wip, rendering |
| `viewport_drag_sem_teleporte` (test_012v_viewport.cpp:442 «o arrasto no eixo Y não moveu o MUNDO») | **terreno** (log idem); wip/rendering: não verificado (gate). Causa: o cancel cego dos toques injectados (e9f8219, RC 1.2.2). | `a32ed11` (a limpeza SÓ na transição aberta→fechada da rota, main.cpp:7843-7866) | terreno, wip, rendering |
| Validador FASE 13.2/13.7 + `c33_virtual_replay` SegFault | **terreno, wip E rendering** (os 3 logs: SegFault 7-8 s + a mesma cascata `[FAIL] picker fechou apos o toque`…) — a mesma causa do cancel cego | `a32ed11` + o guarda do probePx18 (tests/c33_virtual.cpp:7189-7197: a sonda sem pixel REGISTA os [FAIL] e segue) | terreno, wip, rendering |
| Gate `reload_concurrency` (R-005, release.yml:227) | **não verificado nas 3** (0 menções nos logs: os jobs morreram antes do gate) — hipótese: falharia na forma velha (o helper `launchHubIo` existe no 8ae3ebd, herdado pelas 3) | `a32ed11` (o gate conhece as 2 formas + o corpo do helper, scripts/reload_concurrency_check.py:81-101) | terreno, wip, rendering (a confirmar no CI do merge) |
| `r039` «por disco» | A sentinela `sentinela_r039_50m_verts_ram_pico_512mb` (tests/test_010m_medicoes.cpp:152, nasceu no 9e4c491/0.10.2): a 1.ª R-039 morreu **errno 28 DISCO CHEIO** (o rmrf não-recursivo do wiring010 vazava raízes de 500 MB em /tmp). Curada no 9e4c491 (rmrf recursivo + `cleanStaleHeavyTmp`, tests/Medicoes010m.h:470-476). **Estado atual: contida em TODAS as branches (9e4c491 é antigo) e VERDE na CI** (a f4 verde o prova); o que resta é a LIMITAÇÃO LOCAL (o sandbox local não tem RAM para a sentinela — declarado no d6b3650 «RAM do sandbox; VERDE na CI» e no 163448e). A Fase 2 confia no CI, não na corrida local. | 9e4c491 (disco) — contido em tudo | ninguém |

## §7 A proposta para a Fase 2 (à espera da confirmação do dono)

1. **Ordem** (a sugerida pelo dono, confirmada pela superfície de
   conflitos — os merges contra a base são pequenos e o par pesado
   terreno×rendering fica para o fim, quando todo o contexto já lá está):
   `integracao-1.2.4` a partir de 4b5d19a → **merge f4** (traz f1/f2/f3
   dentro; conflitos: CHANGELOG/STATE/build.gradle) → **merge terreno**
   (conflitos: CHANGELOG/STATE + a reconciliação PresetKind) → **merge
   rendering** (conflitos: build.gradle + os 12 do par com o terreno) →
   CI completo verde DEPOIS DE CADA merge (não avançar com vermelho).
2. **wip/terreno-paralela**: NÃO integrar (duplicado provado §4.3 —
   sem T2/T3/T4 e sem docs). Arquivar/eliminar é decisão do dono.
3. **fase/anim-import (F0)**: só docs (`RELATORIO-ANIM-IMPORT-F0.md`) —
   integrar o doc na 1.2.4? Decisão do dono.
4. **hotfix/1.2.1-overlay**: superseded — o overlay de ecrã inteiro +
   insets vivem na base via a linha RC (EditorOverlay.kt:14/240-243/257,
   o hotfix partiu do 1.2.0 antes); **não verificado byte a byte que
   NADA do hotfix é único** — não o integro sem pedido.
5. **forensics-087**: o `resolve-crash.yml` não existe na base (era da
   era 0.8.7) — histórico, nada essencial; não integrar sem pedido.
6. **proof/mutacao-R005/R006**: FORA (os próprios commits mandam).
7. **A mudança da rendering ao workflow `c33-crash-capture.yml`**:
   manter (alargando o `ci/scope.txt`) ou reverter no merge? §4.6.
8. **Limpar `tests/build-c33/*.o`** (131+ binários cometidos)? §4.5.
9. Versão: **só eu defino** — 1.2.4 com versionCode **163** (>
   162 da f4 e > 160 instalado no C33), no mesmo commit que STATE.md,
   CHANGELOG.md, CODEMAP.md e o RELATORIO-1.2.4.md (gate de identidade);
   mesma keystore e os 4 segredos `VV_*`.
10. No fim: CI inteiro verde, pré-lançamento assinado com SHA256,
    `unzip -l` do `lib/arm64-v8a/libgoni_vv.so` e `aapt2 dump badging`.

## §8 O que NÃO está verificado

- **NENHUM teste no Realme C33 físico.** O que corre é o c33_virtual
  (device headless do CI).
- Os gates R-005/release-identity/docs-lint fino **não correram até ao
  fim** nas 3 branches vermelhas (os jobs morreram antes) — o veredicto
  vem no CI do merge; nenhuma afirmação aqui depende deles.
- O merge-tree prova os conflitos TEXTUAIS; as resoluções da Fase 2
  (ambas as intenções preservadas) são trabalho da Fase 2, não deste
  inventário.
- O conteúdo dos binários `.o` commitados não foi auditado (só contados).
- O estado «nada único no hotfix/forensics» é prova indirecta (as peças
  existem na base; não foi feito diff byte a byte).
