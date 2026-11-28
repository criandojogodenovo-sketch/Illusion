# CHANGELOG.md — o registo da era ILLUSION

> Este changelog abre com a era ILLUSION (a migração do repo e o que
> vem depois). O histórico COMPLETO por versão da era G.One VV vive
> onde sempre viveu: `docs/DIARIO.md`, `docs/RELATORIO-*.md` e
> `docs/arquivo/` — nada disso foi reescrito. As convenções de
> verdade da casa seguem: nada de apresentar planeado como feito; o
> estado por sistema vive no STATE.md e o plano no
> docs/ROADMAP-ILUSION.md.

## [ILLUSION-1.0.0] — 2026-11-28 — a STAGE 1: a reconstrução do editor + o APK assinado

O primeiro ILLUSION de cara nova (o plano: ROADMAP-ILUSION.md; a
verdade completa, provas coladas e pendências: RELATORIO-1.0.0.md).

### Feito
- A PONTE editor↔engine (`cpp/editor-bridge/`): comandos assíncronos
  drenados no ponto seguro do frame + snapshots JSON imutáveis (≤10 Hz)
  + blobs de miniaturas — a UI Compose NUNCA toca no estado da engine.
- O HUB DE PROJETOS em Compose (a tela de boas-vindas reconstruída: a
  marca com o OLHO azul-safira + «A New Beginning.»; criar com
  templates/abrir/importar/recentes/duplicar (cópia real)/renomear/
  apagar com confirmação/definições — cada botão com ação REAL; o
  formato projects.json e o VvProjects NÃO mudaram).
- O OVERLAY do editor em Compose (toolbar com play/pause/stop + gizmos
  + repor câmara; hierarquia com seleção/visibilidade/criar/apagar com
  confirmação; inspector com o transform EDITÁVEL (a convenção YXZ do
  Inspector C++) + os componentes em leitura real; o BROWSER DE ASSETS
  com árvore/breadcrumb/pesquisa/filtro/ordenação/grelha-lista/
  miniaturas/import com progresso/renomear-mover-copiar-apagar com
  confirmação e a CAUSA em cada falha — tudo pelo ProjectStorage
  (scoped storage por construção); a consola real com níveis/pesquisa;
  o estado de animação REAL; a barra de estado pela FONTE ÚNICA
  DrawStats). O editor C++ segue INTACTO como fallback («UI clássica»).
- A ASSINATURA (a pendência D-6 da ETAPA 0 FECHADA): a keystore NOVA
  dedicada (RSA 4096, alias `illusion`, 30 anos) + os 4 secrets VV_*
  configurados no repo pela API autorizada — o APK 1.0.0 sai ASSINADO e
  o apksigner do verify-entry-symbols volta a correr com chaves
  (docs/SIGNING.md — o registo da identidade, o backup e a forense da
  identidade antiga 44f39bed… que NÃO era recuperável: as passwords são
  secrets write-only).
- Pins ×13 NOVOS da bridge (tests/test_editor_bridge.cpp) · os 12 gates
  VERDES (5 recalibrados ao alvo Compose com o intuito de casa:
  projects_ui · reload_concurrency · theme_hex (+os .kt) · ui_vocab
  (+os .kt) · jni_parity (11 nativos, +byte[])) · c33_virtual 1113/0
  com a bridge integrada · a versão sobe a 1.0.0/139 (o gate
  release-identity aferra o tripé artifact==build==RELATORIO).

### Não verificado nesta etapa
- O checklist no device real (C33) — fica para o dono com o APK
  assinado do CI (o costume da casa: o artefacto do CI é o que se
  instala).
- Os 2 testes pesados de recursos (r039/streaming paralelo) correm NO
  CI (o veredicto autoritativo — as provas da sensibilidade da sandbox
  estão na MIGRATION.md §2-b desde a ETAPA 0).

## [ILLUSION-0] — 2026-11-28 — a migração (ETAPA 0)

O repo ativo passa a ser `criandojogodenovo-sketch/Illusion` — a
evolução do G.One VV. Registo completo das provas em `MIGRATION.md`.

### Feito
- Migração íntegra por mirror git: 5 ramos, 7555 objetos, histórico
  completo preservado (402 commits no `main`), destino inspecionado
  vazio antes do push, sem force-push, repo de origem intocado
  (verificado ref-a-ref depois).
- Verificação local da build inalterada (g++ 14.2): `test_core`
  0 falhas / exit 0 (1271 casos) · `c33_virtual` 1113 checks / 0 falhas ·
  `check_main.sh` OK · os 10 gates de documentação VERDE.
- Verificação no CI do repo novo (dispatch no `main` b7ea826): o
  C33 virtual VERDE; o core-tests vermelho por desvio do runner —
  o `ubuntu-latest` saltou de GCC 13.3 (out/2026, baseline verde)
  para GCC 15.2 (nov/2026) e dois testes de exatidão FP viraram
  (provas completas: MIGRATION.md §3-a).
- Pin `ubuntu-24.04` nos jobs `core-tests` e `c33-virtual`
  (repõe o compilador GNU 13.3.0 do baseline verde; zero linhas de
  produto mudaram — reversível, decisão D-0).
- O FECHO CONFIRMADO no CI do repo novo (commit f249af1):
  `core-tests` VERDE (a suíte completa no compilador do baseline) ·
  `c33-virtual` VERDE · `APK release` VERDE (unsigned) · o
  `verify-entry-symbols` vermelho SÓ no apksigner (a pendência D-6).
  No caminho, o sentinela ctx_state_curto apanhou o §0 novo do
  STATE.md acima do teto de 300 linhas (326) — comprimido ao estilo
  denso da casa (298) no mesmo fecho: o gate a funcionar como
  desenhado.
- Abertura da documentação da era nova: `MIGRATION.md`,
  `docs/ROADMAP-ILUSION.md` (o plano da reconstrução do editor em
  Kotlin/Compose — etapas 1..8, tudo PLANEADO), `CHANGELOG.md`,
  a secção §0 do `STATE.md` e o banner do `README.md`.

### Pendente (decisão do dono)
- D-6: os 4 secrets de assinatura no repo novo (o
  `verify-entry-symbols` fica vermelho sem eles — MIGRATION.md §3-b).
- D-0: endurecer os 2 testes de exatidão FP para reabrir o
  `ubuntu-latest` (MIGRATION.md §3-a).

### Não verificado nesta etapa
- O checklist no device real (C33) — não há APK novo assinado sem os
  secrets (D-6); a validação no device fica para o fecho da D-6 e as
  etapas do ROADMAP.
- Os ramos `estudo/primeiro-passo` e `proof/mutacao-R005/R006` não
  foram corridos no CI do repo novo (o GitHub só disparou workflow
  para o `forensics-087` no push em lote — MIGRATION.md §3-c).

## [G.One VV e anteriores]

O registo das versões 0.6.7 .. 0.12-W-1 (até `b7ea826`, vc 138)
continua em `docs/DIARIO.md` e `docs/arquivo/` — intocado.
