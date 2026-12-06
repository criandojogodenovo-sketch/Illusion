# RELATORIO-1.2.15.md — O AMBIENTE IMPLÍCITO COMPLETO: A VERIFICAÇÃO PONTA-A-PONTA (o Bloco C da fase de paridade)

> Campanha 1.2.15 · 2026-12-06 · branch `wip/paridade-1.2.13` (a FASE DE
> PARIDADE E REPARAÇÃO do dono — Bloco C de 8)
> **Identidade da build: versionCode 178 · versionName '1.2.15'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono: «WorldEnvironment, Clima, Dia/Noite, Nuvens: projecto
> novo cria o ambiente implícito visível e editável na Hierarquia;
> Inspector com todos os campos.»

## §0 Sumário em uma frase

O bloco é VERIFICAÇÃO (a substância nasceu na 1.2.10 — o TIC «Ambiente»
no starter de qualquer projeto novo, com o PIXEL do céu afervado — e na
1.2.13 — os 21 campos pela tabela de reflexão): a FASE 1.2.15 do
c33_virtual prova o CONJUNTO no caminho do device — o «Ambiente» na
HIERARQUIA do snapshot, os campos TODOS no Inspector (céu/horizonte/
zénite/sol/cobertura/vel. nuvens/hora do dia/ciclo auto/vel. ciclo/
altura nuvens/estrelas/lua/névoa/ambiente — 15 rótulos conferidos), as
NUVENS e o céu PROCEDURAL editáveis pela bridge com o eco, e o CICLO
DIA/NOITE a AVANÇAR em Play (a hora do dia sobe com o tempo de jogo).

## §1 O que foi feito

- **FASE 1.2.15 do c33_virtual** (9 checks NOVOS): o TIC «Ambiente»
  com Environment (o shape EXACTO do starter — a 13.9 já afervou o
  PIXEL do céu dele); o «Ambiente» na HIERARQUIA do snapshot (o
  «visível e editável na Hierarquia» do dono); os 15 rótulos dos
  campos no Inspector (o «Inspector com todos os campos»); a cobertura
  das nuvens escreve 0.9 com o eco; o céu procedural liga pela
  ESCOLHA; o ciclo dia/noite avança em Play (autoCycle+vel. 1 → a
  hora sobe); a reposição do ambiente de fábrica no fim.
- A SUBSTÂNCIA (recapitulada para a rastreabilidade): populateStarter
  (app/src/main/cpp/core/Project.cpp:119-130) cria o «Ambiente» em
  Qualquer projeto novo desde a 1.2.10 (os projetos ANTIGOS byte a byte);
  a tabela de reflexão (1.2.13) publica os 21 campos do Environment; o
  clima é a ESCOLHA nenhum/chuva/neve/trovoada (1.2.13) e o
  WeatherController/presets de chuva funcionam desde a 0.12-Y-F2.

## §2 Provas

- c33_virtual: **1212/0** (1204 + os 9 da FASE 1.2.15).
- Suite completa: **1503 testes — 1502 OK + a ambiental de sempre**
  (R-039 ENOSPC; o CI é o árbitro) — os pins do Environment (os 21 ids
  pela tabela) vivem na 1.2.13 (test_reflexao1213.cpp).
- Gates TODOS verdes DEPOIS da última edição de docs (§4).

## §3 Compat

NENHUMA linha de produto mudou neste bloco (só a verificação + a
versão) — o comportamento do Ambiente é o da 1.2.10/1.2.13 byte a byte.

## §4 Gates (verdes depois da última edição de docs)

docs_lint · docs_lint_state · R-078 (148) · gmesh_docs · ui_vocab ·
theme_hex · hierarchy · D20 · jni_parity · projects_ui · overlay ×2 ·
reload · glyph · check_main · link_parity · scope · release-identity
1.2.15/178.

## §5 O que testar no C33

1. **Projeto novo** — crie um projeto: o TIC «Ambiente» está na
   Hierarquia desde o 1.º frame e o céu É o skyColor dele (mude a «cor
   do céu» no Inspector e o fundo muda no frame seguinte).
2. **Os campos TODOS** — selecione o «Ambiente»: céu, cor do céu,
   horizonte, zénite, cor do sol, dir. do sol, cobertura, vel. nuvens,
   hora do dia, ciclo auto, vel. ciclo, altura nuvens, dens./brilho
   estrelas, fase/brilho da lua, névoa, cor da névoa, ambiente, ativo.
3. **O dia/noite** — ligue o «ciclo auto» e entre em Play: a hora do
   dia avança e o céu acompanha (a pausa congela).
4. **O clima por escolha** — crie uma «Chuva»: o campo «clima» do
   Inspector é um SELETOR (nenhum/chuva/neve/trovoada).

## §6 Dívida honesta

- O pixel-a-pixel do céu PROCEDURAL no C33 REAL (as nuvens visíveis)
  continua **não verificado sem o device** (o harness afirma os campos
  e o ciclo; a qualidade visual é do dono).
