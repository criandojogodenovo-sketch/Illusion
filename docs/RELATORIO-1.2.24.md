# RELATORIO-1.2.24.md — OS NOMES INGLESES + OS ALIASES HISTÓRICOS (o Bloco E da fase dos prints 1.2.19)

> Campanha 1.2.24 · 2026-12-07 · branch `wip/paridade-1.2.13` (a fase
> dos prints do C33 1.2.19 — Bloco E de 6 + o adendo V.ONI)
> **Identidade da build: versionCode 187 · versionName '1.2.24'**
> (app/build.gradle — o gate R-015 afere o par).
> O pedido do dono: «os TICs novos com nomes em inglês» (sem partir os
> projectos antigos).

## §0 Sumário em uma frase

Os CINCO presets PT passam a nascer com o nome INGLÊS —
Terrain/Rope/Water/Vegetation/Dialog (os KINDS e a ORDEM das enums
INTACTOS: a ABI de sempre; a FONTE ÚNICA continua a ser o `presetName`)
— e os nomes PT de 1.2.8..1.2.12 viram ALIASES de compatibilidade no
`createTic` (o comando antigo continua a CRIAR o MESMO kind; o TIC
nasce com o nome novo) — os projectos, scripts e tests antigos não
partem.

## §1 O que foi feito

- **OS NOMES (core/Presets.cpp)**: o `presetName` devolve
  Terrain/Rope/Water/Vegetation/Dialog para os kinds Terreno/Rope/
  Agua/Vegetacao/Dialogo — os que JÁ eram ingleses seguem byte a byte
  (Npc, PlayerBody3D, WorldEnvironment, …); os KINDS e a ORDEM não
  mexem (Terreno=13 · Rope=17 · Agua=18 · Vegetacao=19 · Dialogo=20 —
  o menu e o índice são o contrato; o pin aferre).
- **OS ALIASES (platform/main.cpp — o host da bridge)**: o
  `createTicFromPresetByName` ganha a tabela dos CINCO alias PT → o
  MESMO kind (o nome nasce o NOVO inglês; se já existir, o sufixo de
  unicidade de sempre — «Water.001»); os comandos, scripts e tests
  antigos que dizem «Agua» continuam a CRIAR (a recusa honesta de
  antes segue para nomes que NÃO são preset nem alias).
- **O MENU «+» (ui/EditorUi.cpp — o editor C++ clássico)**: a fila
  publica os nomes novos NA MESMA ORDEM (o índice é o contrato do
  plusMenu); o catálogo da bridge (o que o Kotlin Consome) segue o
  `presetName` — a UI inteira fala a mesma língua que a engine.
- **A HONESTIDADE DOS COMENTÁRIOS**: os comentários do switch de
  presets (main.cpp + Presets.cpp) e os LOGI dizem agora o nome REAL
  que nasce («TIC Terrain criado») com a nota da mudança («1.2.24: era
  «Terreno»») — os toasts ao dono seguem em PT (o vocabulário da casa:
  «Terreno criado…» descreve, não nomeia).

## §2 Provas

- **test_presets.cpp — o pin `preset_1224_os_cinco_nomes_ingles`
  NOVO**: os CINCO nomes canónicos EN · os que já eram EN byte a byte
  · a ORDEM dos kinds (13/17/18/19/20 — a ABI).
- **A FASE 1.2.24 do c33_virtual (5 checks, pelo caminho REAL da
  bridge)**: o `createTic «Water»` cria o TIC «Water» · o ALIAS
  «Agua» cria «Water.001» (o MESMO kind, o sufixo de unicidade) · o
  CATÁLOGO publica «Water» e o «Terreno» SAIU da lista de presets (a
  UI segue a engine) · a limpeza deixa a cena como era.
- **Os tests antigos atualizados ao nome novo**: o `terrain_preset`
  (o nome do TIC «Terrain»), o `agua_veg_os_presets_do_menu` (os
  nomes canónicos), as FASEs 1.2.12/1.2.14/1.2.20 do c33_virtual (os
  `find("Water")`/`find("Rope")` — os TICs nascem com os nomes novos
  nos cenários que os CRIAM; os cenários que abrem .goni VELHOS
  seguem com os nomes PT gravados — o nome é texto livre no formato).
- **Suite completa local**: 1521 testes — 1520 OK + a ambiental de
  sempre (o R-039 ENOSPC da sandbox; o CI é o árbitro) ·
  c33_virtual 1291/0 (1286 + os 5).

## §3 Compat

- **Os projectos antigos NÃO partem**: o nome do TIC é TEXTO LIVRE no
  .goni (o serializer grava o que está; o velho «Agua» abre
  «Agua»); o que muda é o nome com que os TICs NOVOS nascem.
- **Os scripts V.ONI antigos NÃO partem**: o `dialog("Dialogo")` de
  um projecto velho acha o TIC «Dialogo» GRAVADO (o nome mudou só no
  NASCIMENTO); os projectos novos ligam por «Dialog».
- **A ABI segue intocada**: os kinds e a ordem das enums são o
  contrato de sempre (a forward-compat da casa — uma build ANTIGA
  abre os mesmos .goni; o alias é LÓGICA DO HOST, não do formato).
- **O catálogo**: a lista de presets publica os nomes NOVOS (a UI
  segue); os labels PT de COMPONENTES no Inspector («Corda»,
  «Terreno» — o vocabulário do dono) SEGUEM como estão (o pedido era
  dos TICs).

## §4 Gates

docs_lint · docs_lint_state · ui_vocab · theme_hex · hierarchy ·
release-identity 1.2.24/187 · scope (tudo em ci/scope.txt).

## §5 O que testar no C33

1. **O nome novo** — no editor, «+» → Water (ou Terrain/Rope/
   Vegetation/Dialog): o TIC nasce com o NOME INGLÊS na Hierarquia.
2. **O menu inteiro inglês** — abra o «+»: a fila mostra
   PlayerBody3D…WeatherController, Terrain, Rope, Water, Vegetation,
   Dialog, Npc (a ORDEM de sempre).
3. **Um projecto ANTIGO** — abra um .goni da 1.2.19 ou anterior com
   Água/Vegetação: os TICs abrem com os nomes PT gravados e a cena
   desenha como sempre (o nome é texto livre).
4. **A Consola** — crie uma Água: a linha positiva diz o TIC «Water»
   com os números (draws/vértices/pos/escala).

## §6 Dívida honesta

- O `docs/HUB-STARTER-MODELS.md` e os ADRs históricos referem os
  nomes PT da ERA deles (documentos de história — não mentem sobre o
  que ERAM; o STATE e o CODEMAP apontam a verdade corrente).
- A UI do hub (starter) não CRIA TICs por preset PT (verificado por
  varredura — nada no produto depende dos nomes PT).
