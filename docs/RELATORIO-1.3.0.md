# RELATORIO-1.3.0.md — O FLUXO DE NÍVEIS + OS GLIFOS DE ÍCONES (a parte A da linha TPS)

**versionCode 195 · versionName '1.3.0'** (o gate R-015 afere o par
build.gradle ↔ relatório). A ordem do dono (AUDITORIA-TPS §0/§6/§15, a
base do jogo-modelo **TPS**): **(A1)** «Cenas no Compose» — o menu com
criar, renomear, duplicar, apagar (2.º toque) e trocar, reutilizando os
motores do `main.cpp:2308-2612` (a troca não perde alterações: **guarda**
antes — o contrato do `doSwitchScene`); **(A2)** o diálogo de recuperação
do auto-save no Compose com eco na bridge; **(A3)** o glifo do TIC de Som
(altifalante + esfera do raio) no ramo compose, seleccionável e movível
por gizmo, com o toggle «mostrar ícones» persistido — e o mecanismo
estendido aos TICs de campo (Vento/Diálogo/Clima e luz não seleccionada)
por um losango pequeno; **(A4)** harness do ciclo de cenas + mutação.
**NÃO toca no boot nem na janela de Play**; água/vegetação/corda
continuam estacionadas.

---

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| **Os 5 ops de cena chegam aos motores de sempre** | **PROVADO no harness** | A bridge publica `sceneCreate/sceneRename/sceneDuplicate/sceneDelete/sceneSwitch` (por **ÍNDICE** do manifesto — os nomes com ponto do duplicar nunca ambigüam) e a Host aponta às MESMAS funções dos menus C++ (`createSceneNamed`/`renameSceneInProject`/`duplicateSceneInProject`/`deleteSceneInProject`/`doSwitchScene` — `platform/main.cpp`); o pin `bridge_cenas_os_5_ops_a_lista_e_o_autosave` afere a passagem de argumentos, o eco do anel fs e as RECUSAS (índice fora, nome vazio, fracionário) |
| **O ciclo REAL ponta-a-ponta** | **PROVADO no harness** | A FASE 1.3.0 do c33_virtual (o replay que INCLUI o main.cpp real): criar `nivel2` → o `.goni` nasce no storage e fica ATIVA · duplicar → `main.001` SEM roubar o foco · renomear → copia→escreve→remove · **trocar** → a main é GRAVADA antes (o TIC Bau continua no ficheiro) e o TIC criado na main SOBREVIVE a sair e voltar (**nada se perde**) · apagar a ATIVA é recusado; a outra sai do disco e do manifesto |
| **A lista no snapshot** | **PROVADO no harness** | O campo ADITIVO `"scenes": {"active": N, "list": [nomes de exibição]}` (o basename sem extensão — o MESMO rótulo do menu C++; o rel cru nunca sai); a bridge velha não o publica e o menu Compose não abre (o fallback honesto) |
| **O diálogo do auto-save no Compose** | **PROVADO no harness** | O pedido (`g_editor.autoAsk`, armado 1× no boot pelo `decide()`) acorda o campo `"autosave": {"ask": true}` SÓ quando existe; as escolhas chamam o NÚCLEO PARTILHADO `autosavePerformRecovery`/`autosavePerformDiscard` (o MESMO código do diálogo C++ — extraído do draw, zero cópia); a FASE grava um autosave REAL com um TIC «Perdido», recupera PELA BRIDGE (o TIC volta), descarta (o ficheiro sai) e o campo some do snapshot |
| **O glifo do Som no ramo compose** | **PROVADO no harness** | O `drawAudioGlyph` (o glifo de SEMPRE — altifalante + esfera do raio posicional) passa a correr no ramo OVERLAY COMPOSE (`platform/main.cpp`, junto do collidergizmo), SEMPRE no editor 3D (nunca em Play nem no modo UI — o contrato clássico); o pin conta a geometria do batch: com a camada OFF os glifos SOMEM (`solidsForTest().vertexCount()` desce — a FASE 1.3.0 liga/desliga pela bridge REAL e lê o eco) |
| **O losango dos TICs de campo** | **PROVADO no harness** | O `drawFieldIconGlyph` NOVO (4 linhas ~7 px na posição do TIC): **Vento** azul-céu · **Diálogo** verde-água · **Clima** lilás (só SEM ParticleEmitter no mesmo TIC — os presets Rain/Snow/Storm desenham o próprio jorro) · **luz NÃO seleccionada** âmbar com o traço central (a seleccionada mantém o gizmo completo do LightGizmo); o MESMO pin do batch cobre-o (o TIC Wind entra na medição) |
| **O toggle «mostrar ícones»** | **PROVADO por construção** | A camada «icons» é uma SESSION da engine (`g_showIcons`, default ON) pela bridge (`setViewportLayer` + o eco `viewportLayers.icons` no snapshot); a pref `editor_show_icons` (AppSettings.kt) — o botão da toolbar do viewport grava e o `LaunchedEffect(bridgeOk)` empurra a escolha quando a bridge acorda (o MESMO molde do «mostrar colisores») |
| **O menu «Cenas» na UI Compose** | **PROVADO por construção + kotlinc** | O `SceneManagerDialog.kt` NOVO (o molde do CreateTicDialog: Surface de altura definida + lista `weight(1f, fill=true)` + rodapé fixo com o campo de criação): abrir/renomear INLINE/duplicar/apagar com **2.º toque** («Confirmar?» — o padrão do menu C++), a ATIVA com o motivo à vista («para apagar esta cena, abra outra primeiro»); o botão «cenas» na barra de topo (`sceneIcon`). O kotlinc da lição 1.2.19: o diff do CONJUNTO de erros contra a árvore 1.2.31 é só a cascata do classpath em falta (a sonda do `snap.scenes`/`snap.autosave` resolve — os padrões idênticos existem na árvore de sempre) |
| **A escolha obrigatória do autosave** | **PROVADO por construção** | O toque FORA do diálogo não decide (o `onDismissRequest` vazio — o MESMO contrato do `drawAutosaveDialog` C++: devolve sem destruir, o autosave fica para a próxima) |
| **O pixel no C33 (o menu no ecrã, os glifos, o diálogo)** | **NÃO VERIFICADO** | O CI não tem GPU do C33 (a regra da casa); o layout do diálogo é o MESMO molde medido do CreateTicDialog (a lição 1.2.4.2) e os glifos entram NO BATCH de solids (o custo do gizmo de sempre — zero shaders). NENHUM número de ms é afirmado — o dono lê o fps no print |

## §1 — A IMPLEMENTAÇÃO (o que mudou, ficheiro a ficheiro)

1. **`editor-bridge/EditorBridge.h`**: os hooks NOVOS da Host —
   `sceneCount/sceneAt/activeSceneIndex/sceneCreate/sceneRename/
   sceneDuplicate/sceneDelete/sceneSwitch` (os motores do main) e
   `autosaveAskActive/autosaveRecover/autosaveDiscard` (o diálogo).
   Zero semântica nova na bridge: chama, ecoa, publica.
2. **`editor-bridge/EditorBridge.cpp`**: os 5 ops (com as validações
   honestas: nome 1..48, índice inteiro 0..65535 — a recusa viaja no anel
   fs; o `S.dirty` só limpa no create/switch, que gravam a cena ATIVA) +
   os 2 ops do auto-save + o campo `scenes` do snapshot (nomes de
   exibição pelo basename) + o campo `autosave` (só quando há pedido) +
   a camada «icons» no eco `viewportLayers`.
3. **`platform/main.cpp`**: (a) o `g_showIcons` (session, default ON) +
   a camada «icons» nos hooks viewportLayer/setViewportLayer; (b) o
   `drawFieldIconGlyph` NOVO (o losango dos TICs de campo) junto do
   `drawAudioGlyph`; (c) o bloco de glifos NO ramo compose (depois do
   collidergizmo; `!modalCs && g_showIcons && !playMode && !uiMode` — o
   MESMO contrato do caminho clássico); (d) o NÚCLEO do auto-save
   extraído do draw (`autosavePerformRecovery`/`autosavePerformDiscard`
   — o diálogo C++ passa a chamar o MESMO código que a bridge); (e) os
   hooks da Host instalados (os retornos são o efeito OBSERVÁVEL: a
   lista/ativa mudaram — as funções de motor são void com toast).
4. **`app/src/main/java/vv/goni/editor/SceneManagerDialog.kt` NOVO**: o
   menu «Cenas» completo (a lista do snapshot com as ações por linha e a
   criação no rodapé).
5. **`EditorClient.kt`**: `ScenesState`/`AutosaveAsk` (aditivos,
   runCatching de sempre) + o campo `icons` do `ViewportLayers`.
6. **`EditorTopBar.kt`**: o botão «cenas» (entre guardar e script) + o
   toggle «mostrar ícones» na toolbar do viewport (o ícone de áudio; o
   MESMO modelo do «mostrar colisores» com a pref).
7. **`EditorOverlay.kt`**: o estado `scenesOpen` + o `onScenes` à barra;
   o diálogo do auto-save (Recuperar/Descartar — a escolha obrigatória);
   o push da pref `editor_show_icons` no arranque da bridge.
8. **`settings/AppSettings.kt`**: a pref `editor_show_icons`
   (`showIcons`/`setShowIcons` — default ON, hubAttempt em toda a
   escrita).

## §2 — AS PROVAS (o que correu, com os números)

- **`tests/test_editor_bridge.cpp`** — o pin NOVO
  `bridge_cenas_os_5_ops_a_lista_e_o_autosave`: os 5 ops com os
  argumentos certos + o eco ok/erro; as RECUSAS da bridge (nome vazio,
  índice −1/fracionário) NÃO acordam o Host; a lista no snapshot na
  ORDEM do manifesto com os nomes de exibição
  (`"list":["main","boss.001","fim"]`); o ask do auto-save acorda/some;
  as 2 escolhas chamam o Host; o host VAZIO não crasha. O teste das
  camadas ganha as colunas colliders/icons no eco exato.
- **`tests/c33_virtual.cpp`** — a **FASE 1.3.0** NOVA (o replay REAL):
  projeto com a cena main + o TIC Bau; o ciclo criar (ativa + `.goni` no
  storage + a main GRAVADA com o Bau) → duplicar (`main.001` sem foco) →
  renomear (o ficheiro muda) → **trocar 2× com um TIC novo no meio (nada
  se perde)** → apagar (a ATIVA recusada; a outra sai) → o eco
  `"list":["main","nivel2"]`; o auto-save (ask no snapshot → gravar um
  TIC «Perdido» → recuperar PELA BRIDGE → o campo some → descartar → o
  ficheiro sai); os glifos (overlay ON, TICs Audio+Wind pela bridge,
  `solidsForTest().vertexCount()` ON > OFF, o eco `icons` falso/verdadeiro).
  **O harness completo: 1445 checks, 0 falhas.**
- **A MUTAÇÃO R-089 (o vermelho → repor → verde)**: o
  `duplicateSceneInProject` sem o `push_back` da cópia no manifesto → a
  FASE 1.3.0 fica VERMELHA com **3 falhas** («a main duplicada em
  main.001» · «a main.001 renomeada para boss» · «apagar a cena ATIVA é
  RECUSADO» — os índices descem sem a cópia) → repor → **VERDE 1445/0**
  (a mutação colada no §4).
- **A suite do core inteira** + o gate docs-lint + o c33_virtual 1445
  checks (o CI é o árbitro de sempre). NOTA HONESTA do sandbox local: o
  pin ambiental `sentinela_r039_50m_verts_ram_pico_512mb` FALHA AQUI por
  **ENOSPC** (a fonte 1,7 GB + o `.gmesh` ~5 GB enchem os 6,9 GB livres
  deste sandbox; monitorado: 6,9 GB → 56 MB durante a corrida) — ZERO
  relação com o diff desta release (não toca na conversão/streaming); o
  **CI** (runner com disco maior) é o árbitro — a árvore base f508d20
  passava lá com o MESMO pin verde.
- **O kotlinc da lição 1.2.19**: o CONJUNTO de erros contra a árvore da
  1.2.31 — os únicos acréscimos são a cascata do classpath em falta
  (padrões idênticos existem na árvore de sempre: o smart-cast do
  delegado do CreateTicDialog, o optJSONArray do parse); a sonda do
  `snap.scenes`/`snap.autosave` compila LIMPA contra o EditorClient.

## §3 — O QUE NÃO ENTROU (honesto)

- O reparent por drag&drop na Hierarquia, o colar de TIC, a
  multi-seleção, «alinhar câmara à vista», o PAN de 1 dedo, o HDRI — são
  da PARTE C (1.3.2, a paridade do editor C++); ficam na fila com o
  inventário do AUDITORIA-TPS §0.
- O import/export de projectos, mundos/streaming, loading screens com
  progresso — fora do 1.º corte TPS (a ordem do §15).

## §4 — A MUTAÇÃO R-089 (colada)

```diff
--- a/app/src/main/cpp/platform/main.cpp   (a MUTAÇÃO: o duplicar sem registo)
 void duplicateSceneInProject(u32 idx) {
     ...
     g_project.scenes.push_back(nv);   // SEM ativar (a cópia não rouba o foco)
+    // R-089 MUTADO: a linha acima comentada — a cópia escreve no disco
+    // mas o MANIFESTO nunca a vê
     const bool ok = g_project.saveManifest(*g_storage);
```

```text
[FASE 1.3.0] passo: O CICLO criar/duplicar/renomear/trocar/apagar
[FAIL] a main duplicada em main.001 (a cópia não ativa)
[FAIL] a main.001 renomeada para boss (copia→escreve→remove)
[FAIL] apagar a cena ATIVA é RECUSADO (a regra de sempre)
== C33 VIRTUAL: 1445 check(s), 3 falha(s) ==
HARNESS VERMELHO — release BLOQUEADA
```

Reposta a linha → `== C33 VIRTUAL: 1445 check(s), 0 falha(s) == · HARNESS
VERDE`. A sentinela R-089 fica registada no REGRESSOES.md: **o duplicar
de cena tem de registar a cópia no manifesto** (o ficheiro órfão no
disco não é cena).

## §5 — A LISTA DO DONO NO C33 (um passo, um resultado esperado)

1. **Instalar por cima** do 1.2.31 (a assinatura é a mesma — não
   desinstalar).
2. **Abrir um projeto** → o TIC de **Som** (o altifalante amarelo + a
   esfera do raio, se posicional) **aparece na viewport** e já não se
   move às cegas; agarrá-lo pelo gizmo (seleccionar na Hierarquia) move
   o glifo junto.
3. **Criar um TIC de Vento/Diálogo/Clima** → um **losango pequeno**
   colorido (azul-céu/verde-água/lilás) marca a posição; uma **luz NÃO
   seleccionada** ganha o losango âmbar (a seleccionada mantém o gizmo
   completo).
4. **A toolbar do viewport → «mostrar ícones»** → desliga (todos os
   glifos somem) e religa; **a escolha sobrevive** a fechar/abrir a app.
5. **A barra de topo → «cenas»** → o diálogo com a lista do projeto; a
   cena atual marcada «· ativa».
6. **Criar «nivel2»** no campo do rodapé → a cena nova fica ATIVA e a
   Hierarquia esvazia (a cena nova é vazia); **voltar à «main» por
   «Abrir»** → os TICs todos de volta (**nada se perdeu** — a troca
   gravou).
7. **Duplicar a main** → nasce «main.001» SEM roubar o foco; **renomear**
   → o nome muda na lista; **apagar a main.001** → o 1.º toque arma
   («Confirmar?»), o 2.º apaga; **apagar a ATIVA** → desligado com o
   motivo à vista.
8. **O auto-save**: editar a cena, deixar passar 3 minutos (o ✓ pisca),
   **fegar a app à bruta** e reabrir → o diálogo «Recuperação do
   auto-save» **pergunta** (Recuperar/Descartar — o toque fora não
   decide); Recuperar traz o trabalho de volta.
9. (Se algo não aparecer) **a Consola com o filtro «bridge»** → as
   linhas «camada 'icons' = on/off» e «cena: …» dizem o que a engine
   fez — mandar o print ao agente.
