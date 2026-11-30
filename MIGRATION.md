# MIGRATION.md — o registo da migração G.One VV → ILLUSION

Aberto e fechado: 2026-11-28 · Baseline migrado: `main` @ `b7ea826`
(vc 138, campanha 0.12-W-1) · Repo de origem:
`criandojogodenovo-sketch/g.oni.vv` (intocado) · Repo ativo novo:
`criandojogodenovo-sketch/Illusion`

> Este ficheiro é o registo da ETAPA 0 do ILLUSION (a migração do
> repositório): o que foi copiado, o que foi verificado, os achados e as
> pendências que exigem decisão do dono. O plano das etapas seguintes
> (a reconstrução do editor em Kotlin/Compose) vive em
> `docs/ROADMAP-ILUSION.md`.

## §1 O que foi feito (o transporte)

- **Migração por mirror git** (`git clone --mirror` → `git push` de
  TODOS os refs): 5 ramos (`main`, `estudo/primeiro-passo`,
  `forensics-087`, `proof/mutacao-R005`, `proof/mutacao-R006`), zero
  tags (o repo de origem não tinha), 7555 objetos, 30,2 MB de pack.
- **Sem force-push**: o repo de destino foi INSPECIONADO primeiro e
  estava VAZIO (0 refs, 0 KB) — nada foi sobreposto.
- O repo de origem NÃO foi tocado (nenhum push, nenhum ramo apagado —
  verificado depois da migração, §4).

## §2 O que foi verificado (as provas)

**(a) Integridade git** — `git fsck --full` no mirror: LIMPO (0 erros,
0 dangling). Comparação ref-a-ref mirror↔destino depois do push:
**5/5 ramos com o MESMO SHA**. O `HEAD` do destino aponta a `main`
(b7ea826), como o default do repo de origem.

**(b) A build inalterada, no hospedeiro local** (Debian, g++ 14.2.0 —
o mesmo pin do `scripts/build_tests.py` da casa):

| Verificação | Resultado |
|---|---|
| `python3 scripts/build_tests.py` (234 fontes) | OK — `test_core` ligado |
| `./tests/build-obj/test_core` (a suíte do core, 1271 casos) | **0 falhas (exit 0)** |
| `python3 scripts/build_c33.py` + `c33_virtual` (o replay do device) | **1113 checks / 0 falhas — HARNESS VERDE** |
| `sh scripts/check_main.sh` (paridade dos TUs device-only) | OK |
| Os 10 gates Python (docs-lint, gmesh_docs, ui_vocab, theme_hex, hierarchy, gizmo_medidas, jni_parity, projects_ui, reload_concurrency, glyph_source) | **10/10 VERDE** |
| O ramo `forensics-087` construído pelo caminho do SEU CI (cmake `-DCMAKE_BUILD_TYPE=Release` = -O3) | suíte completa **0 falhas** no g++ 14.2 |

A NOTA do hospedeiro (o dito do não-verificado): os DOIS testes
pesados de recursos (o `sentinela_r039_50m_verts_ram_pico_512mb` —
gera ~5 GB em /tmp — e o `regress_streaming_paralelo`) são
SENSÍVEIS ao ambiente desta sandbox (4 GB de RAM, armazenamento
fino): o r039 deu ENOSPC aos 1,8 GB numa re-verificação tardia (a
escrita buffered passa; a escrita por blocos com fsync não) e o
streaming paralelo crashou UMA vez sob pressão — em ambas as
ocasiões a suíte completa tinha passado antes no MESMO binário e
passou no CI (3 corridas: o r039 verde nas três). O veredicto
autoritativo é o do CI — a regra da casa — e lá estão verdes.

**(c) O CI do repo novo (GitHub Actions)** — o `release.yml` corre no
repo Illusion. O push da migração só disparou workflow no ramo
`forensics-087` (o comportamento do GitHub no primeiro push em lote
para um repo vazio); o `main` foi corrido por `workflow_dispatch`
(2026-11-28, o mesmo `b7ea826`):

| Job | b7ea826 (dispatch, ubuntu-latest) | f249af1 (o fecho, ubuntu-24.04) | O porquê da coluna 2 |
| *(1.0.0, 2026-11-28: a pendência D-6 FECHADA — os 4 secrets configurados no repo novo com a keystore NOVA dedicada; o verify-entry-symbols volta a correr o apksigner COM chaves — ver docs/SIGNING.md e o RELATORIO-1.0.0.md §4: a identidade antiga NÃO era recuperável, as passwords são write-only)* | | | |
|---|---|---|---|
| C33 virtual (replay + sentinelas) | **SUCCESS** | **SUCCESS** | o replay 1113/0 confirma-se no CI |
| Testes do core (Linux) | FAILURE | **SUCCESS** (o pin §3-a + o hotfix do teto do STATE.md) | o desvio do runner — §3-a abaixo |
| APK release arm64 | SUCCESS (unsigned) | **SUCCESS** (unsigned) | sem secrets ainda — §3-b |
| verify-entry-symbols | FAILURE (apksigner) | FAILURE (apksigner — SÓ o passo 8; os símbolos e o manifest VERDES) | sem secrets ainda — §3-b (D-6 do dono) |
| init-keystore | FAILURE (artefato do dispatch) | skipped (push) | só corre em `workflow_dispatch` COM os inputs da keystore; o dispatch da migração ia sem inputs — não é defeito do repo |

O FECHO (f249af1, o commit do hotfix do teto): a suíte do core VERDE
no CI do repo novo — o pin ubuntu-24.04 (GNU 13.3.0, o compilador do
baseline verde de out/2026) e o §0 do STATE.md comprimido ao índice
curto da casa (298 linhas; o ctx_state_curto tinha apanhado as 326).
O único vermelho restante é o apksigner do verify-entry-symbols — a
pendência D-6 do dono, não um defeito.

## §3 Os achados (reportados sem filtro)

**(a) O DESVIO DO RUNNER — ubuntu-latest passou de GCC 13.3 para GCC
15.2 e dois testes de exatidão FP viraram.** As provas, todas do
MESMO commit `b7ea826` (main):

| Quando | Onde | Compilador | `fase375b_quad_mask_pixel` | Suíte |
|---|---|---|---|---|
| 2026-10-26 | CI do repo de ORIGEM (run 40275206966) | GNU 13.3.0 | OK | 0 falhas — CI VERDE |
| 2026-11-28 | Hospedeiro local (esta migração) | GNU 14.2.0 (-O1 e -O3) | OK | **0 falhas** |
| 2026-11-28 | CI do repo NOVO (ubuntu-latest) | GNU 15.2.0 | **FALHOU** (test_fase375b_impostors.cpp:517, `memcmp` de 4 bytes) | 1 falha |

O mesmo padrão no ramo `forensics-087` (fa63074): VERDE no repo de
origem em 2026-10-02 (GNU 13.x), VERDE local (g++ 14.2, -O3 do cmake),
VERMELHO no ubuntu-latest novo (GNU 15.2.0) noutro teste de exatidão
geométrica (`prim_winding_concorda_com_as_normais`, test_prims.cpp:123).

**A conclusão**: NÃO é regressão do código nem da migração — é o
toolchain do `ubuntu-latest` que mudou entre outubro e novembro de
2026, expondo duas sensibilidades FP latentes em testes que exigem
exatidão bit-a-bit.

**A medida tomada (decisão D-0, reversível)**: os dois jobs que
compilam C++ do hospedeiro (`core-tests`, `c33-virtual`) passam a
correr em `ubuntu-24.04` — a imagem cujo GCC (13.3.0) é EXATAMENTE o
do baseline verde de outubro. ZERO linhas de produto mudaram. A
reabertura do `ubuntu-latest` exige endurecer os dois testes de
exatidão para compiladores novos — trabalho do dono quando quiser
(D-0 no ROADMAP §12).

**(b) OS SECRETS DE ASSINATURA NÃO MIGRAM COM O GIT.** O APK de
release é assinado com os secrets do repo
(`VV_KEYSTORE` base64 + `VV_STORE_PW` + `VV_KEY_ALIAS` + `VV_KEY_PW`)
e o `verify-entry-symbols` verifica a assinatura com `apksigner`. No
repo novo estes secrets NÃO existem (por desenho: GitHub não copia
secrets entre repos) — o `build-release` segue e produz APK UNSIGNED
(o comportamento previsto no `app/build.gradle`), e o
`verify-entry-symbols` fica vermelho no passo da assinatura.

**A ação do dono (decisão D-6)**: criar os 4 secrets nas definições
do repo Illusion (Settings → Secrets and variables → Actions) com os
mesmos valores do repo de origem. Até lá, o vermelho do
`verify-entry-symbols` é a consequência DOCUMENTADA da falta de
secrets — não esconder, não contornar.

**(c) O primeiro push em lote só disparou CI num ramo.** O GitHub
correu workflows só para o `forensics-087`; os outros 4 ramos
ficaram sem corrida automática (comportamento do GitHub no primeiro
push multi-ramo para um repo vazio). O `main` foi verificado por
dispatch (§2-c) e os ramos restantes ficam ao alcance de um dispatch
quando o dono os quiser corridos.

## §4 O repo de origem (intocado, verificado)

Depois da migração, o `git ls-remote` do `g.oni.vv` mostra os MESMOS
5 ramos com os MESMOS SHAs de antes (`main` b7ea826,
`estudo/primeiro-passo` fff15bd, `forensics-087` fa63074,
`proof/mutacao-R005` 193fc31, `proof/mutacao-R006` 3957863). O repo
de origem é ARQUIVO — o desenvolvimento ativo vive no Illusion a
partir daqui.

## §5 O que NÃO mudou (o contrato da preservação)

Nenhuma linha de produto foi alterada na migração: o núcleo C++ (core,
render, assets, physics, components, math, voni, platform), o lado
Java, os formatos (.goni/.gmesh/.gtex), a suíte de testes, os gates
e o workflow seguem EXATAMENTE como no `b7ea826` da 0.12-W-1. As
únicas alterações acompanhantes desta etapa são documentais + o pin
`ubuntu-24.04` dos dois jobs de testes Linux (§3-a) + o alargamento
do `ci/scope.txt` para os ficheiros novos da raiz (MIGRATION.md,
CHANGELOG.md) — tudo justificado nos respetivos sítios.

## §6 As pendências (o índice do que falta ao dono)

| ID | Pendência | Onde |
|----|-----------|------|
| D-6 | Criar os 4 secrets de assinatura no repo Illusion | §3-b |
| D-0 | Decidir quando endurecer os 2 testes FP e reabrir o ubuntu-latest | §3-a |
| — | Os ramos estudo/proof: dispensar ou correr por dispatch | §3-c |
| — | A identidade ILLUSION/Elegen Script no produto (ícone, nome, docs) é trabalho da Etapa 2 do ROADMAP | docs/ROADMAP-ILUSION.md |
