# RELATORIO-1.3.2.md — A PARIDADE DO EDITOR C++ + O CÉU COM DONO (a parte C da linha TPS)

**versionCode 197 · versionName '1.3.2'** (o gate R-015 afere o par
build.gradle ↔ relatório). A ordem do dono (AUDITORIA-TPS §0/§4/§15):
**(C1)** as linhas «FALTA» da matriz de paridade — o **PAN de 1 dedo**
(a mãozinha `ui/ViewportChrome.cpp:355`), o **«Alinhar câmara à vista»**
(`main.cpp` ch==5 do ⋮ — `camgizmo::alignToView`), o **Colar TIC** do
clipboard (`main.cpp` choice 11 do ≡ — `pasteAsNew` + undo) e o **HDRI**
(o import que vivia só no navegador do editor C++) — todas pela MESMA
engine dos menus C++, com bridge op + botão no Compose; **(C2)** o
**WorldEnvironment/céu** com as hipóteses do dono lidas NO CÓDIGO:
(a) os projetos pré-1.2.10 sem o TIC «Ambiente» ganham-no ao abrir
(**sem perder nada** — a migração é adição pura), (b) a causa REAL do
«não vejo as nuvens procedurais» CONFIRMADA: o starter da 1.2.10 criava
o TIC mas deixava o `skyType` no DEFAULT DO CAMPO (**SÓLIDO**) — o gate
do main (`env!=nullptr && skyType==PROCEDURAL`) nunca disparava e **o
quad do céu NEM EXISTIA** (a tela era o clear navy); a cobertura nunca
foi 0 (0,4 campo / 0,3 casa) e o ramo compose SEMPRE desenhou o céu —
ambas as sub-hipóteses (b) do dono REFUTADAS na forma literal, a (a)
CONFIRMADA, a (c) refutada como bug (o ícone sol já existia na
Hierarquia — `HierarchyPanel.kt:416`; «não via o TIC» porque ele não
existia); **(C3)** o catálogo `kCompMeta` completo (as entradas
**Collider/RopeComp**) e a Hierarquia ao nível do C++: o
**drag-reparent com alvo LEGAL** (o drop no vazio = a raiz; o
descendente recusa), a **multi-seleção** (o toque no ícone de tipo, o
chip «N ×» ≤16) e o **Colar** no menu de ações. **Não entrou** (a lista
§3): exportar OBJ/Downloads, o campo de comando da consola, as Docs
V.ONI na UI, a gravação por microfone e o diagnóstico completo — a
ordem do dono para a 1.3.3+.

---

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| **A hipótese (a) — os projetos pré-1.2.10 sem o TIC** | **PROVADO no código + harness** | A leitura do caminho (`core/Project.cpp:114-130` 1.2.10 + o `populate` SÓ no createNew): as cenas gravadas sem Environment carregam `env==nullptr` — o céu corre no default da casa mas SEM DONO (nada na Hierarquia, nada no Inspector). A FASE 1.3.2: a main gravada SEM WorldEnvironment carregou e o TIC «Ambiente» NASCEU no load com o céu da casa |
| **A hipótese (b) — a cobertura 0 / o compose não desenha** | **REFUTADA na forma literal; a causa REAL confirmada** | A cobertura default nunca foi 0 (0,4 campo / 0,3 casa — `Environment.h`) e o ramo compose DESENHA o céu (o quad é do passe 3D — as golden provam-no no raster). A causa REAL (lida no gate do `main.cpp:7950`): o starter da 1.2.10 deixava o `skyType` NO DEFAULT DO CAMPO (SÓLIDO) → `skyDraw=false` → o quad NEM EXISTIA — a tela era o `glClear(skyColor)` navy. Era o sintoma do dono «não vejo as nuvens procedurais» |
| **A hipótese (c) — ícone/posição** | **REFUTADA como bug** | O ícone sol do «Ambiente» JÁ vivia na Hierarquia (`HierarchyPanel.kt:416-429`); o TIC não aparecia porque NÃO EXISTIA (a (a)) — não por ícone/posição |
| **A migração é adição pura e idempotente** | **PROVADO no harness** | A FASE 1.3.2: o `.goni` persistiu com o TIC (o Bau CONTINUA lá — nada se perde); o 2.º load NÃO duplica (o guard `environments().size()>0` é a 1.ª linha do `ensureSceneAmbienteTic`); a cena «velha» COM o seu próprio Environment (SÓLIDO 0,9) NÃO é tocada — o dono dela fica |
| **O céu do TIC migrado = o céu da casa, píxel a píxel** | **PROVADO no harness** | A FASE 1.3.2: `SkyRenderer::Params::fromEnvironment(migrado, grade12)` vs `fromEnvironment(nullptr, grade12)` — TODOS os campos (coverage/speed/height/stars/starThresh/starBright/sunDir/moonDir/moonPhase/moonBright/hor/zen) com diferença SOMA ZERO; o quad pinta o MESMO (o ambient fica no 1.0 do `env==nullptr` — o byte do lit) |
| **O starter nasce PROCEDURAL com a cobertura sem dono** | **PROVADO no harness** | A FASE 1.3.2: o `createNew` → o TIC «Ambiente» com `skyType==PROCEDURAL` e `cloudCoverage==kNoEnvCoverage` (0,3); o pin do 13.9 (o campo) idem |
| **A serialização da migração** | **PROVADO por construção** | O `cloudCov` grava SÓ quando != 0,4 (o default do campo) — o TIC migrado (0,3) grava-o EXPLÍCITO; o loader tem as defesas de sempre (clampFields sane) |
| **O PAN de 1 dedo pela bridge** | **PROVADO no harness** | O pin `bridge_132…` (o envelope + o eco «editor.panMode») + a FASE 1.3.2 no device virtual: SEM a mãozinha 1 dedo é ORBIT (o yaw anda, o alvo fica); COM ela o ALVO anda no plano da câmara e o yaw FICA — o consumo é o `updateCameraOrbit` DE SEMPRE (o toque do buraco JÁ chegava lá; faltava o interruptor) |
| **O alinhar-câmara à vista** | **PROVADO no harness** | A FASE 1.3.2: o TIC câmara a 99,99 → o op → o `Transform3D` ficou com o OLHO da orbit de edição (x/y/z exatos); o dirty acorda (o save vê) |
| **O Colar do clipboard** | **PROVADO no harness** | O pin (o eco «editor.clip»; o duplicateTic ARMA — o contrato do menu C++) + a FASE: o paste colou o sub-clone COM filhos e o UNDO desfez O COLAR (o push vive DENTRO da Host) |
| **O HDRI pela bridge** | **PROVADO no harness** | O pin (o envelope: src ABSOLUTO, as recusas SEM acordar o host) + a FASE: o fixture PNG → `hdriPath == "textures/hdri_red16.png"` + o `ambient == ambientFromAvg(averageColor(png))` EXATO + o `.gmesh` RECUSADO (o PNG é o decoder da casa) |
| **O kCompMeta completo** | **PROVADO no harness** | A FASE 1.3.2: a DESC única do kCompMeta no catálogo do snapshot (o «Collider» cru também vive na reflexão — a DESC é a prova da ENTRA) |
| **As 7 mutações M-1..M-7** | **PROVADO vermelho→verde** | Cada mutação ficou VERMELHA no harness e REPÔS ao verde (§4) |
| **As golden / o C33** | **INTOCADO / NÃO VERIFICADO** | Zero mudanças em render/raster — as golden passam (o r039 do sandbox à parte); o CI não tem GPU do C33 — a lista §5 é o roteiro do print |

## §1 — A IMPLEMENTAÇÃO (o que mudou, ficheiro a ficheiro)

1. **`components/Environment.h`**: `kNoEnvCoverage = 0,3` NOVO — a FONTE
   ÚNICA da cobertura sem dono (o valor da casa W-1 quando `env==nullptr`;
   o `kCoverageDefault` 0,4 é o DEFAULT DO CAMPO para .gonis — não são
   o mesmo número e nunca foram).
2. **`render/SkyRenderer.h`**: `kNoEnvCoverage` referencia o
   `Environment::kNoEnvCoverage` (a migração da fonte única).
3. **`core/Project.cpp`** — o starter: os DOIS ramos do
   `populateStarter` (o `empty` e o `environment`) nascem
   `skyType=PROCEDURAL` + `cloudCoverage=kNoEnvCoverage` (o ambient
   1,15 da 1.2.10 fica); as cenas ANTIGAS gravadas não mudam (o skyType
   delas vem do .goni).
4. **`platform/main.cpp`**: (a) `ensureSceneAmbienteTic` NOVO (o guard
   por existência; cria o TIC «Ambiente» procedural com a cobertura sem
   dono — o ambient no 1,0 do `env==nullptr`); (b) o passo 2.5 do
   `postLoadMigrateAndFixup` — a migração pós-load com a persistência
   silenciosa (o MESMO «em silêncio» das refs; o baseline do auto-save
   corre DEPOIS no boot); (c) o `createSceneNamed` semeia a cena nova;
   (d) `hdriImportApply` NOVO — o NÚCLEO COMUM do import do HDRI (o
   `browserImportHdri` do C++ e o op da bridge chamam o MESMO código);
   (e) os hooks `bh.alignCamToView`/`bh.setPanMode`(+`panMode`)/
   `bh.pasteTic`(+`clipArmed`)/`bh.envHdri` — os MESMOS caminhos dos
   menus C++ com o toast DENTRO.
5. **`editor-bridge/EditorBridge.h/.cpp`**: os ops `setPanMode` /
   `alignCamToView` / `pasteTic` (comandos) + `envHdri` (fs op com o
   envelope do terrainHeightmap); o eco «editor» ganha `panMode` e
   `clip` (aditivos); as entradas **Collider** («Colisores») e
   **RopeComp** («Corda») no `kCompMeta`.
6. **Kotlin**: `EditorClient.kt` (`EditorState.panMode/clip` +
   `importEnvHdri`); `IllusionIcons.kt` (a MÃOZINHA `hand`); a
   `EditorTopBar.kt` (o toggle Pan + o «Câmara (alinhar à vista)»);
   a `HierarchyPanel.kt` (a multi-seleção com o chip «N ×» e o toque no
   ícone de tipo ≤16; o drag-reparent na longa-prensa com o alvo LEGAL,
   o drop-no-vazio = raiz e o fora-da-lista = cancela; o «Colar TIC»
   honesto no menu de ações); a `InspectorPanel.kt` (`EnvHdriActions` —
   o «Importar HDRI (PNG equirect)…» pelo picker SAF).
7. **Testes**: o pin `bridge_132_a_paridade_pan_align_paste_e_hdri`
   (tests/test_editor_bridge.cpp) + a FASE 1.3.2 (tests/c33_virtual.cpp)
   + o pin do 13.9 atualizado ao contrato do TIPO (o pixel do stub segue
   o clear — o quad é do RASTER/FASE).

## §2 — AS PROVAS (os números)

- **A FASE 1.3.2** do c33_virtual (o harness inteiro): **1496 checks,
  0 falhas** — a fase nova com 40+ checks próprios.
- **O pin `bridge_132…`**: VERDE (o eco panMode/clip + o envelope do
  HDRI com as recusas SEM acordar o host).
- **A suite do core**: verde excepto o pin AMBIENTAL r039 (ENOSPC do
  sandbox — o CI com disco maior é o árbitro; o MESMO estado da 1.3.0 e
  da 1.3.1, provado verde no CI no run 48987397812).
- **As 7 mutações**: todas VERMELHAS → reposto → verde (§4).

## §3 — O QUE NÃO ENTROU (honesto — a fila da 1.3.3+)

- **Exportar para Downloads / Exportar OBJ** (`main.cpp:11912/11871`) —
  fora do escopo pedido desta release.
- **O campo de comando da consola** (`main.cpp:12268-12295`).
- **As Docs V.ONI na UI** (`ui/DocsScreen.cpp:64`) e a lupa do editor
  de script.
- **A gravação por microfone** (`ui/AudioWorkspace.cpp:88`) — o
  misturador de 3 buses segue.
- **O diagnóstico completo** (bench/caixa negra/passes/reiniciar
  renderer — `ui/SettingsPage.cpp:334-491`) e o log viewer com dumps.
- **A gravação por canais da multi-seleção** (bulk ops sobre o
  conjunto): o conjunto da 1.3.2 é o estado de SELEÇÃO do C++ (o ink +
  o «conta como seleção»); as operações em bloco são trabalho de frente
  de UI.
- O HDRI `.hdr` (RGBE) segue FORA (o decoder da casa é PNG — o aviso
  honesto do C++ mantém-se); o prop `hdri` da reflexão SEGUE só de
  leitura (a amostra mostra o ref; o IMPORT é o caminho).

## §4 — AS MUTAÇÕES M-1..M-7 (vermelho→repor→verde)

```text
M-1 (kNoEnvCoverage 0,3→0,4)  : VERMELHO — «32.1 o .goni PERSISTIU»
                                 (o serializer omite o cloudCov == default
                                 do campo; a paridade 32.2 também cai)
M-2 (o starter sem PROCEDURAL): VERMELHO — «1.3.2 o TIC 'Ambiente' do
                                 starter nasce PROCEDURAL» (o 13.9)
M-3 (a migração duplica)       : VERMELHO ×18 — a duplicação em cascata
                                 (o 32.1 IDEMPOTENTE entre eles)
M-4 (o pasteTic sem undo)      : VERMELHO — o undo desfeito
M-5 (o HDRI sem a média)       : VERMELHO — «32.5 o ambient sai da MÉDIA»
M-6 (o align não copia a pose) : VERMELHO — «32.4 o align copiou a POSE»
M-7 (o kCompMeta sem Collider) : VERMELHO — «32.6 o «Colisores» no
                                 CATÁLOGO» (pela DESC única)
```

A sentinela R-091 fica no REGRESSOES.md: **a migração consulta ANTES
de criar** — uma cena com dono NUNCA ganha segundo, e a migração é
idempotente em TODOS os loads.

## §5 — A LISTA DO DONO NO C33 (um passo, um resultado esperado)

1. **Instalar por cima** do 1.3.1 (a assinatura é a mesma).
2. **Abrir um projeto ANTIGO** (gravado antes da 1.2.10, sem o TIC
   «Ambiente») → o «Ambiente» APARECE na Hierarquia (o ícone sol, no
   topo) → o céu CONTINUA o da casa (o gradiente + sol + nuvens
   procedurais da era C++) → **seleccioná-lo → Inspector**: o céu
   edita-se (a hora do dia, a cobertura, as cores, as estrelas).
   NADA se perdeu: os TICs todos continuam (gravar → reabrir → igual).
3. **Criar um projeto NOVO** → o céu nasce PROCEDURAL com nuvens
   (a 1.2.10-1.3.1 nascia navy SÓLIDO — o sintoma morre); o «Ambiente»
   na Hierarquia desde o 1.º frame.
4. **A mãozinha** (a toolbar, junto dos gizmos) → ligar → arrastar 1
   dedo no viewport: a CÂMARA DESLIZA (o alvo anda); desligar → o mesmo
   arrasto ORBITA (o de sempre).
5. **Criar um TIC câmara → seleccioná-lo → «Câmara (alinhar à vista)»**
   (a toolbar, junto do «Repor») → o frustum/corpo da câmara fica na
   POSE da vista de edição.
6. **A Hierarquia**: tocar no ÍCONE de tipo de vários TICs → as linhas
   acendem + o chip «N ×» no topo (limpa); arrastar um TIC COM
   longa-prensa PARA CIMA de outro → o alvo acende → largar → o
   reparent (o drop no vazio da lista = «Mover para a raiz»); largar
   sobre um FILHO dele próprio → NÃO aplica (o ciclo nunca se monta).
7. **Duplicar um TIC** (o menu ⋮) → o «Colar TIC» ACENDE no menu (o
   clipboard armado) → criar um TIC alvo qualquer → Colar → o clone
   nasce; desfazer → o colado sai.
8. **Seleccionar o «Ambiente» → Inspector → «Importar HDRI (PNG
   equirect)…»** → escolher um PNG 360 → o `hdri` mostra o ref e o
   **ambiente** sai da média do mapa (uma cena escura ilumina menos);
   um `.hdr` → o aviso honesto (usa PNG equirect 2:1).
9. **O diálogo «Adicionar componente»** → «Colisores» e «Corda» estão
   na lista COM descrição (antes só chegavam a quem já os tinha do .goni).
