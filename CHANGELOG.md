# CHANGELOG.md — o registo da era ILLUSION

> Este changelog abre com a era ILLUSION (a migração do repo e o que
> vem depois). O histórico COMPLETO por versão da era G.One VV vive
> onde sempre viveu: `docs/DIARIO.md`, `docs/RELATORIO-*.md` e
> `docs/arquivo/` — nada disso foi reescrito. As convenções de
> verdade da casa seguem: nada de apresentar planeado como feito; o
> estado por sistema vive no STATE.md e o plano no
> docs/ROADMAP-ILUSION.md.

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
