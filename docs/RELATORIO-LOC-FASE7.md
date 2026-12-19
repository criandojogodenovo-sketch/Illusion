# RELATÓRIO LOC — ILLUSION ENGINE · FASE 7 (UI Interaction & Input Routing)

> A contagem de linhas de código EXIGIDA pela ordem da FASE 7 (§5), sobre a
> versão EXACTA do repositório no arranque da fase: a árvore rastreada do
> commit `2c5f7e9a9a2643dc2451e25b9ee9f75166f87e24` (a ponta publicada da
> `ui2/phase-6-integracao`, CI verde) — ANTES de qualquer alteração da FASE 7.
> Ferramenta: **cloc v2.13** (o executável Perl oficial do repositório
> AlDanial/cloc, transferido para a sandbox — `perl cloc.pl`, Perl 5.40.1);
> a sandbox não tinha `cloc` instalado, a alternativa documentada foi o
> script oficial corrido por Perl, sem alterações. NÃO existe contagem
> anterior fiável no repositório (nenhum RELATORIO-LOC antes deste) — esta
> é a PRIMEIRA linha de base formal; a comparação pedida pela ordem fica
> registada como pendente para a próxima contagem.

## §1 O método (nenhum ficheiro contado duas vezes)

A população contada é a LISTA DE FICHEIROS RASTREADOS do git
(`git ls-files`: 839 ficheiros) sobre o CONTEÚDO EXACTO do commit de
referência (materializado com `git archive 2c5f7e9` em pasta temporária —
porque o cloc lê a ÁRVORE VIVA e a árvore de trabalho já carrega as
edições da FASE 7; a contagem é sobre a versão EXACTA, como a ordem
manda). Os artefactos de build, `tests/build-obj*` e o histórico NÃO
entram; os binários .png/.ttf/.jar/.gmesh não são código e o cloc
ignora-os. O total vem de UMA passagem sobre a lista inteira; as
decomposições (§3) vêm de listas DISJUNTAS por directório — a soma das
buckets dá o total AO NÚMERO (237 102 = 81 877+32 384+7 157+75 411+
3 404+33 535+2 102+1 232), verificação feita à mão.

## §2 O TOTAL (a passagem única sobre os 839 ficheiros rastreados)

| Língua | Ficheiros | Vazias | Comentários | Código |
|---|---|---|---|---|
| C++ | 260 | 12 133 | 28 455 | 146 604 |
| C/C++ Header | 207 | 6 402 | 17 821 | 38 072 |
| Markdown | 148 | 5 273 | 12 | 35 074 |
| Kotlin | 15 | 328 | 873 | 5 689 |
| C | 1 | 625 | 913 | 4 046 |
| Python | 27 | 577 | 1 085 | 3 125 |
| Java | 7 | 151 | 613 | 1 880 |
| Text | 11 | 115 | 0 | 951 |
| CMake | 2 | 26 | 302 | 792 |
| YAML (o CI) | 1 | 56 | 220 | 418 |
| Bourne Shell | 4 | 34 | 160 | 179 |
| Gradle | 3 | 16 | 37 | 102 |
| XML | 6 | 7 | 84 | 75 |
| DOS Batch | 1 | 21 | 2 | 71 |
| JSON | 2 | 0 | 0 | 15 |
| Properties | 2 | 0 | 0 | 9 |
| **SOMA** | **697** | **25 764** | **50 577** | **237 102** |

Dos 839 ficheiros rastreados, 697 são texto/código contado; os 142 que
faltam são recursos BINÁRIOS (128 PNG de ícones/efeitos e capturas, a
fonte .ttf do fixture, o gradle-wrapper.jar, os .gmesh de fixture, o dump
de crash) — nada de código duplicado ou ignorado por artefacto de build.

## §3 As decomposições (buckets DISJUNTAS — a soma fecha o §2)

### 3.1 O núcleo da engine (app/src/main/cpp SEM o vendor)

| O quê | Ficheiros | Código |
|---|---|---|
| C++ implementação (.cpp) | 114 | 59 702 |
| C++ cabeçalhos (.h/.hpp) | 164 | 21 877 |
| CMake (a lista do APK) | 1 | 298 |
| **Total núcleo** | **279** | **81 877** |

### 3.2 As dependências de TERCEIROS (app/src/main/cpp/vendor)

| Biblioteca | Ficheiros | Código |
|---|---|---|
| astc-encoder | 36 | 18 602 |
| minimp3.h + peglib.h (single-header) | 2 | 5 733 |
| stb_vorbis | 2 | 4 050 |
| etcpak | 13 | 3 999 |
| **Total vendor** | **53** | **32 384** |

### 3.3 A casca Android (app/src/main/java)

| Língua | Ficheiros | Código |
|---|---|---|
| Kotlin | 15 | 5 689 |
| Java | 5 | 1 468 |
| **Total casca** | **20** | **7 157** |

### 3.4 A suíte de testes (tests/ SEM build-obj e SEM fixtures)

| O quê | Ficheiros | Código |
|---|---|---|
| C++ implementação (os test_*) | 120 | 69 758 |
| C++ cabeçalhos (o framework + stubs) | 21 | 5 146 |
| CMake (a lista da suíte) | 1 | 494 |
| Text (o .gitkeep do build) | 1 | 13 |
| **Total suíte** | **143** | **75 411** |

### 3.5 Os scripts e gates (scripts/ + ci/)

| O quê | Ficheiros | Código |
|---|---|---|
| Python (os gates + geradores) | 26 | 3 093 |
| Text (as listas do scope/forbidden) | 4 | 173 |
| Bourne Shell (check_main/link_parity/state) | 3 | 73 |
| C++ (gen_v1_fixtures.cpp) | 1 | 65 |
| **Total scripts+gates** | **34** | **3 404** |

### 3.6 A documentação

| O quê | Ficheiros | Código |
|---|---|---|
| docs/ (os relatórios das campanhas) — Markdown | 138 | 33 520 |
| docs/ (JSON das capturas) | 2 | 15 |
| Raiz (README/STATE/CODEMAP/…) — Markdown | 8 | 1 521 |
| Raiz — llms.txt + llms-full.txt | 2 | 581 |
| **Total documentação** | **150** | **35 637** |

**GERADO vs escrito à mão (a separação pedida):** a documentação GERADA
pelo alvo `voni_refgen` — `VONI_referencia.md` (640 linhas) + `llms.txt`
(20) + `llms-full.txt` (581) = **1 241 linhas de texto gerado**, contadas
NA documentação mas identificadas AQUI como geradas (a fonte única é o
VoniRegistry; a bijecção é vigiada pela sentinela R-013). O resto
(~34 396) é documentação escrita à mão. O ESTUDOS.md da raiz tem 23 bytes
(um título) e o cloc não o conta como Markdown — o registo fica aqui.

### 3.7 O build/config/glue (a cauda exacta que fecha o total)

| O quê | Ficheiros | Código |
|---|---|---|
| .github/workflows/release.yml (o CI) | 1 | 418 |
| tests-java/ (os 2 testes Java da casca) | 2 | 412 |
| gradlew (o wrapper de shell) | 1 | 106 |
| Gradle (build/settings/app) | 3 | 102 |
| XML (manifest + res) | 6 | 75 |
| gradlew.bat | 1 | 71 |
| tests/fixtures/make_png_fixtures.py | 1 | 32 |
| Properties | 2 | 9 |
| Text (a licença da fonte do fixture) | 1 | 7 |
| **Total glue** | **18** | **1 232** |

## §4 O C++ separado (implementação vs cabeçalhos — a vista pedida)

| Área | .cpp | .h/.hpp | C |
|---|---|---|---|
| Núcleo da engine | 114 · 59 702 | 164 · 21 877 | — |
| Suíte de testes | 120 · 69 758 | 21 · 5 146 | — |
| Vendor (terceiros) | 25 · 17 079 | 22 · 11 049 | 1 · 4 046 |
| **C++ TOTAL** | **260 · 146 604** | **207 · 38 072** | **1 · 4 046** |

(O scripts/gen_v1_fixtures.cpp — 65 linhas — está na bucket §3.5.)

## §5 O V.ONI (o formato)

NÃO existem ficheiros `.voni` na árvore rastreada (verificado:
`find . -name "*.voni"` devolve vazio) — a linguagem vive no RUNTIME da
engine (os `voni/*.cpp` contados no núcleo do §3.1: VoniRegistry,
VoniCompile, VoniVm, VoniTykers, VoniEngineHost, VoniHighlight/VoniDocs) e
a sua referência GERADA está no §3.6 (VONI_referencia.md, 640 linhas). Não
foi preciso contador personalizado: não há ficheiros no formato para
contar — o registo é a afirmação honesta, não uma contagem inventada.

## §6 A leitura honesta (o que os números dizem)

- **A suíte de testes (75 411) é MAIOR que o núcleo da engine sem vendor
  (81 877) quase ao nível de 1:0,92** — a casa de testes da engine (o
  CI exige `test_core` + `c33_virtual` verdes por release) é metade da
  disciplina do projeto; os relatórios das FASES 1–6 citam estas suítes
  caso a caso.
- **Os terceiros (32 384) ficam IDENTIFICADOS à parte** (§3.2) — nunca
  contados como trabalho próprio; o código de casa C++ (núcleo+suíte,
  implementação+cabeçalhos+CMake) é 157 288 linhas, fora os scripts.
- **A documentação (35 637) é uma linha de produto própria** — mais
  linhas que o Kotlin+Java+Python somados; o histórico das campanhas
  0.11/0.12/1.x está todo lá.
- **Kotlin (5 689) e Java (1 880) separados** como pedido; os 7 Java são
  a camada JNI/VvActivity + os 2 testes de casca (tests-java).
- **Zero dupla contagem**: as buckets são disjuntas por directório e a
  soma fecha o total exacto ao número (§1).

## §7 A comparação com contagens anteriores

Não existe nenhuma contagem LOC anterior no repositório (nenhum ficheiro
docs/RELATORIO-LOC*, nenhum registo em STATE/CODEMAP/CHANGELOG) — esta é
a PRIMEIRA linha de base formal, tirada na ponta da FASE 6 (`2c5f7e9`).
A comparação pedida fica marcada para a PRÓXIMA contagem. Para orientar
a próxima: a árvore de trabalho da FASE 7 já carrega +56 linhas de
código nos ficheiros rastreados (as edições do UIApp.cpp/UIApp.h desta
fase) + o teste novo (não rastreado até ao commit) — o número REAL só
será afirmado pela próxima contagem, não se inventa aqui.

*Contagem executada com cloc 2.13 sobre `git ls-files` materializado do
commit `2c5f7e9a9a2643dc2451e25b9ee9f75166f87e24` (branch
`ui2/phase-6-integracao`), no arranque da FASE 7 (antes do primeiro
commit da fase). Os totais por bucket foram verificados à mão contra a
passagem única (§1).*
