# RELATORIO-1.2.3.md — ILLUSION 1.2.3 (versionCode 160): a CI verde na ponta de script e as 10 correções acumuladas auditadas

> Pedido do dono (branch `flegen-script-game-core`, criada sobre
> `1a887b9`): pôr o CI verde (prioridade absoluta, um commit por
> causa, sem desligar nem enfraquecer testes), auditar as 10 correções
> acumuladas com ficheiro:linha, e fechar a versão 1.2.3
> (versionCode 160) com APK assinado do CI como pré-lançamento de
> teste. Fora do pedido: Fase B, água, luzes, qualquer funcionalidade
> nova, e renomear a linguagem.
>
> Linhagem desta versão: `1a887b9` (ANIM-IMPORT F1, 1.2.2 vc 159) →
> `a32ed11` (a REPARAÇÃO CI da linhagem 1.2.2, trazida por rebase da
> branch irmã) → 4 commits documentais de script (inventário dos
> nomes, exemplos C33, Fase B, auditoria de água) → este fecho.
> A CI é o árbitro (STATE.md §5).

## §0 As regras desta versão

- **Provado** = lido no código com ficheiro:linha ou corrido no CI.
  **Hipótese** = dito e marcado como tal. **Não verificado** = ninguém
  olhou — e fica dito.
- **NENHUM teste no Realme C33 físico foi feito por mim.** O device é
  do dono; a prova dele são as screenshots dele. O que o CI corre é o
  c33_virtual (o device headless do CI), não o telemóvel.
- O APK instalável continua a ser o artefacto assinado do CI
  (STATE.md §4); os 4 secrets `VV_*` e a keystore não mudam — o
  1.2.3/vc160 atualiza por cima sem perder dados.

## §1 O que chegou vermelho (a run 33, ponta `8c6a418`)

O CI completo correu pela primeira vez sobre a linhagem 1.2.2 com a
integração de script e acusou:

- **core-tests**: `glresources_ciclo` (tests/test_012z_ctx.cpp:414 —
  «o gestor tem 9 camadas (esperado 8)») e
  `regress_viewport_rect_segue` (tests/test_sentinels.cpp:4354 — «o
  glViewport do rect desapareceu do main.cpp»).
- **c33-virtual**: 119 marcas [FAIL] contra 477 [ok] e um **SIGSEGV na
  FASE 18** do replay (`c33_virtual_replay` — ctest «Exception:
  SegFault»). Os [FAIL] começavam na FASE 2.2 («picker fechou apos o
  toque») e incluíam o validador da FASE 13.2/13.7 (avisos de botões
  com toque abaixo de 40 dp e o erro «botão pisa scroll») — o sintoma
  que o dono viu primeiro.
- **build-release/apksigner**: nunca chegaram a correr (dependem dos
  dois acima).

## §2 As causas raiz (provadas, uma a uma) e as curas

A reparação da CI foi feita UMA vez como `a32ed11` na branch irmã
`fase/anim-import-1.2.2-f1` (o mesmo processo da casa: prova na base
intocada antes de curar) e validada VERDE pela run 35 completa. Nesta
ponta ela entra por REBASE (os 4 commits documentais renascem por
cima), sem re-implementação nem divergência — os diffs foram
re-verificados linha a linha nesta sessão, contra os logs da run 33
e o código da ponta. As causas, com o veredito pedido pelo dono
(teste ou código):

- **(a) `glresources_ciclo` — o defeito é NO TESTE (pin velho), o
  código está certo.** A 1.2.2 integrou a 9.ª camada de produto
  «viewport-fbo» (o alvo offscreen do meter do rect Compose —
  app/src/main/cpp/platform/main.cpp:1144; são nove chamadas
  `registerLayer` no arranque, :1121-1146). O pin contava 8, o número
  da 1.2.1. A cura (tests/test_012z_ctx.cpp:413-420) mantém o MESMO
  rigor — igualdade exacta `== 9` — e documenta porquê. Nenhum teste
  relaxado: o contrário, a contagem voltou a dizer a verdade.
- **(b) `regress_viewport_rect_segue` — o defeito é NO TESTE (literal
  velho), o comportamento está certo.** O glViewport NÃO desapareceu:
  mudou de forma (app/src/main/cpp/platform/main.cpp:8306,
  `glViewport(renderX, renderY, viewport.width, viewport.height)`) e
  o rect continua a nascer do vp3d (:8304). A sentinela antiga colava
  o cast à MESMA expressão e morreu com o caminho offscreen. A cura
  (tests/test_sentinels.cpp:4354-4369) aferra AGORA OS DOIS passos —
  a fonte única (`renderX = static_cast<i32>(vp3d.x)`) E a fronteira
  — o teste ficou MAIS forte do que era.
- **(c) c33-virtual / validador FASE 13.2/13.7 — o defeito é NO
  CÓDIGO: o CANCEL CEGO dos toques injectados** (o bloco da 1.2.2 RC
  `e9f8219` em main.cpp:7843-7866). A limpeza dos slots injectados do
  InputState corria ao início de CADA frame com a rota da bridge
  fechada. No device é um no-op em regime (com o overlay desligado
  nada injecta), mas nos harnesses os hooks de teste são a ÚNICA
  entrada: TODOS os toques morriam. A cascata toda vem daí — o menu
  ⋯ não abre → o export do PNG não sai → o probePx18 da FASE 18
  indexa um rgba vazio e a suíte morre com SIGSEGV → e o validador da
  FASE 13.7 corre sobre ecrãs no ESTADO ERRADO (painéis abertos por
  navegação morta), donde os avisos «botões < 40 dp» e «botão pisa
  scroll» sobre botões que, no ecrã pretendido, passam. A cura mantém
  a intenção (nenhum slot injectado fica DOWN para sempre) num raio
  menor: limpar SÓ na transição aberta→fechada da rota
  (main.cpp:7843-7866 no `a32ed11`). A prova do fecho: na run 35 o
  replay correu INTEIRO — `c33_virtual_replay Passed 13.50 sec`, 100%
  tests passed, 0 failed — com o validador 0/0 e zero [FAIL] no
  replay (o `--output-on-failure` só imprime fases em falha, por isso
  o log verde é curto).
- **(d) O gate R-005 (reload_concurrency_check.py:81-101)** — o gate
  só conhecia a forma QUALIFICADA `withContext(Dispatchers.IO)`; a
  1.2.2 calçou um call-site na forma curta e os loads do hub num
  helper `launchHubIo`. A cura conhece as duas formas E aferra o
  CORPO do helper (o span só conta porque o despacho é verificado) —
  zero falsos vermelhos, rigor igual ou maior.
- **(e) O guarda do probePx18 (tests/c33_virtual.cpp:7189-7197)** —
  uma sonda sem pixel REGISTA os dois [FAIL] e segue: o harness nunca
  morre por causa própria. O SIGSEGV da run 33 APAGAVA a prova em vez
  de a mostrar; com o guard, a causa real (o toque morto) fica à
  vista. Os dois [FAIL] reais continuam a contar para o veredito.

**Nada foi desligado, ignorado ou relaxado.** Os dois pins de C++ são
igual ou mais fortes; o gate R-005 ganhou uma verificação; o replay
inteiro passou 0 falhas sem nenhuma marca silenciada.

## §3 A auditoria das 10 correções acumuladas (o pedido do dono)

Verificado NA PONTA (o código desta versão), item a item, com
ficheiro:linha. Veredicto: **as dez EXISTEM** — nenhuma falta, nenhuma
inventada.

| # | Item do dono | Veredicto | Prova (ficheiro:linha) |
|---|---|---|---|
| 1 | Overlay do editor em ecrã inteiro, insets uma só vez, viewport nunca <50% da largura | existe | `app/src/main/java/vv/goni/editor/EditorOverlay.kt:14` (tema não-flutuante + `decorFitsSystemWindows=false`), :240-243 (os 4 insets lidos 1×), :257 (`windowInsetsPadding` aplicado 1×), :98 (`VIEWPORT_MIN_PCT = 0.50f`), :128/:132 (hier/insp com piso próprio) |
| 2 | Ponte viewportRect, toque em coords de ecrã, multitoque (orbit, pan, pinch, pick, gizmo) | existe | `EditorOverlay.kt:158/169` (op «viewportRect»), :485 (o contrato), :479-483 (fila nativa; slots 0..7; órbita/pinch/pick/gizmo), `app/src/main/cpp/editor-bridge/EditorBridge.cpp:1253` (recepção), `app/src/main/cpp/platform/main.cpp:8088-8089` (pan de 2 dedos), :8805 (orbit/pinch/gizmo pela bridge, o MESMO InputState) |
| 3 | %d com Float curado no OverlayDiagnostics + runCatching nos logs | existe | `OverlayDiagnostics.kt`: ZERO ocorrências de «%d» (a classe de crash saiu da formatação), :62 (`runCatching` na emissão); runCatching nos caminhos de log/attach: `EditorClient.kt:352/365/378/424`, `ScriptWorkspace.kt:104` |
| 4 | Capturador de crashes (stack gravada e mostrada no Hub) | existe | `app/src/main/java/vv/goni/CrashCaptureApplication.java:15` (o report «c33-last-java-crash.txt»), nativo `app/src/main/cpp/platform/CrashHandler.{h,cpp}`; a mostra no Hub: `ProjectManagerActivity.kt:191-214` («Crash anterior do ILLUSION» com Copiar/Apagar, :193 corre no arranque) |
| 5 | Chaves únicas nas listas (Hierarquia, Criar TIC, Adicionar componente) | existe | `HierarchyPanel.kt:145` (`ticKey(handle)` por TIC), `CreateTicDialog.kt:119` (key por preset), `AddComponentDialog.kt:133` (key por componente), `AssetsPanel.kt:641/649` (key por rel), `ConsolePanel.kt:151` (key por id) |
| 6 | «Criar TIC» e «Adicionar componente»: lista visível, altura máxima do diálogo e scroll | existe | `CreateTicDialog.kt:105` (`heightIn(max = 420.dp)`) + LazyColumn :109-119 (o scroll do Lazy), `AddComponentDialog.kt:118` (LazyColumn `weight(1f)` — a lista encaixa no diálogo e roda), `EditorHeightBudget.kt` (o orçamento de altura partilhado) |
| 7 | Assets com raiz na pasta do projeto, nunca / | existe | `AssetsPanel.kt:593` (o hint «raiz do projeto»), :437 (o pai derivado do rel), :641/649 (o registo indexa por rel) — as entradas vivem em caminhos RELATIVOS à raiz do projeto; o confinamento é a linhagem `4ba21bb`/`78db7fa` («Confinar Assets e Elegen Script à pasta do projeto») |
| 8 | Assets/Consola/Animação como janelas flutuantes, Inspector sem texto truncado | existe | `WorkspaceFloatingWindow.kt:67-68/80/108-109` (ASSETS/CONSOLA/ANIMAÇÃO no mesmo armazém de janela), `EditorOverlay.kt:435` (o uso); `InspectorPanel.kt`: nenhum `maxLines`/ellipsis — o texto quebra linha, não corta |
| 9 | Editor de script (<>), Definições e resolução de render | existe | `EditorTopBar.kt:104` (o botão «editor de script» com o ícone do código), :108 («Definições»), `app/src/main/java/vv/goni/settings/SettingsPage.kt:119` (a secção «Resolução de render») + `settings/AppSettings.kt` (a persistência — o 55301c1) |
| 10 | Hub novo (olho, 4 botões de vidro) | existe | `app/src/main/java/vv/goni/hub/HubPortal.kt:41-46` (HubPage: Criar/Importar/Projetos/Definições), :159-160 (o vidro `glass`/`glassStrong` com a borda), `hub/EyeBackground.kt` (o olho) |

A regra do dono era esperar confirmação SE houvesse faltas: não há —
a publicação do pré-lançamento segue sem parar.

## §4 «Não quebrar nada» (a auditoria do pedido)

- **runCatching na UI**: presente nos limites de execução —
  `OverlayDiagnostics.kt:62`, `EditorClient.kt:352/365/378/424`,
  `ScriptWorkspace.kt:104/383/591/618`, `EditorTopBar.kt:108`; o
  guard de entrada do Hub está documentado em `HubPortal.kt:48-50`
  (a falha de composição vai ao `CrashCaptureApplication`).
- **Capturador de crashes mantido**: `CrashCaptureApplication.java` +
  `CrashHandler.{h,cpp}` intocados por este fecho; a mostra no Hub
  opera (§3 linha 4).
- **Chaves únicas**: as cinco listas do §3 linha 5.
- **Sem %d com Float**: zero ocorrências de «%d» no
  `OverlayDiagnostics.kt` (a prova negativa é a forma curada).
- **Sem blur por frame**: a lei da casa está no código —
  `IllusionTheme.kt:71` («contraste … NUNCA de blur»),
  `ScriptWorkspace.kt:134` («sem blur nem dim nativo»),
  `app/src/main/cpp/ui/Theme.h:69` («O vidro NÃO tem backdrop
  blur»), `app/src/main/cpp/ui/UiContext.cpp:280/457` (o brilho é
  simulado com quads, sem shaders de blur). Nada deste fecho toca em
  blur.

## §5 A versão e o APK de teste

- **versionName 1.2.3 · versionCode 160** (`app/build.gradle:39-40`) —
  maior que o 159 da 1.2.2 e que o 158 do APK instalado no C33
  (`v1.2.2-script-c33`); o update por cima instala sem desinstalar.
- O STATE.md, o CHANGELOG e este relatório viajam NO MESMO commit (a
  regra §6 do STATE.md; os gates docs-lint e release-identity são o
  árbitro).
- O APK sai do job `APK release arm64 (assinado via secrets)` — a
  mesma keystore e os mesmos 4 secrets `VV_*` de sempre; os gates
  `verify-entry-symbols`, `native_apk_check` e
  `release-identity --artifact-name` conferem a identidade. O
  pré-lançamento leva o SHA256 do APK e a tabela do §3 nas notas; o
  `unzip -l` (o `lib/arm64-v8a/libgoni_vv.so` dentro) e o
  `aapt2 dump badging` (a versão e o native-code) são verificados
  antes de publicar.
- O link do run desta ponta vive nas notas do pré-lançamento.

## §6 O que NÃO está verificado

- **O Realme C33 físico**: nenhum teste meu no telemóvel. O que está
  verde é o CI (o c33_virtual é o device headless do CI, não o C33).
  A validação em ecrã real é do dono (as screenshots dele).
- **A atualização por cima no device**: o vc160 > 158 permite-a; que
  instale SEM perder projetos é o teste do dono no device.
- **A corrida latente §4.1 do corte paralelo sob TSAN**: pré-existente
  na base (declarada no `a32ed11`), a caça segue no passo TSAN do
  workflow com relatório ao dono.

## §7 O que ficou FORA deste pedido

- Fase B da linguagem (a comparação vive em
  `docs/SCRIPT-COMPARACAO-FASE-B.md` (renomeado na 1.2.25 — o nome
  antigo citava a palavra proibida), aguardando confirmação).
- Água (a auditoria vive em `docs/AGUA-AUDITORIA.md`, aguardando
  confirmação), luzes, qualquer funcionalidade nova.
- Renomear a linguagem (a proposta vive em
  `docs/SCRIPT-NOME-INVENTARIO.md`, aguardando confirmação).
- Os 18 exemplos de referência da Fase A: não existem no remoto; o
  que existe é a seleção nova em `docs/SCRIPT-EXEMPLOS-C33.md` (os
  três mínimos: E1 allmoments, E2 criar/esconder TIC, E3 input por
  toque).
