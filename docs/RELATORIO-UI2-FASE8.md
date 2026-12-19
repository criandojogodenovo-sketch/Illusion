# RELATÓRIO — ILLUSION UI 2.0 · FASE 8: HIERARQUIA E BIBLIOTECA

> Continuação directa da FASE 7 COMPLETA (branch `ui2/phase-7-interaction`,
> commit final `72f81e4c09bd9a5c356ece117563310f9a4b3a14` — a FASE 7
> (interacção) + o COMPLEMENTO (Inspector), CI verde no run `50452882757`).
> A FASE 8 cumpre o seu objectivo original — a **Hierarquia** (a árvore
> VIVA dos elementos) e a **Biblioteca** (os recursos REAIS) — sobre os
> sistemas de sempre, SEM dados fictícios, SEM estruturas paralelas.

## §1 O estado inicial verificado (a recuperação obrigatória)

- **Repositório**: `https://github.com/criandojogodenovo-sketch/Illusion`
  (o URL REAL — o do rodapé com a grafia trocada não existe; a MESMA lição
  das fases anteriores).
- **A base**: `ui2/phase-7-interaction` @ `72f81e4c` — o fetch devolveu
  EXACTAMENTE esta ponta; o CI da FASE 7-complemento (o run `50452882757`)
  está **completed / success** na API (o run do código + o run do docs —
  os 14 `ui2_ins_*` a correr de verdade no job do core).
- **Leitura completa**: os relatórios das FASES 1–7 (+ o INSPECTOR), o
  CODEMAP.md (396), o STATE.md (298), o ui2/ INTEIRO (incluindo o
  UIInspector da F7c) e o main.cpp (os pontos de integração).
- **A AUDITORIA prévia da ordem** (o «antes de cada fase»):
  - o UIDocument (F1) JÁ tinha as operações de organização COMPLETAS:
    `add_child`/`attach` (relações pai-filho), `move` (com a REGRAS: o
    ciclo recusado por `is_ancestor`, o alvo==pai recusado, as referências
    inválidas recusadas), `reorder` (a ordem dos irmãos — a z da F1), e
    `remove`/`detach` (a posse exclusiva em profundidade) — TODAS testadas
    na FASE 1 com os seus pins próprios;
  - o UIAsset (F4) JÁ resolvia as refs de imagem com o cache (validade
    incluída); o GpuAssets/GpuResources de sempre; o catálogo do projecto
    (`g_catalog.textures` — o refreshCatalog do main) era a lista REAL;
  - o Inspector da F7c JÁ tinha a via de ASSOCIAÇÃO: a propriedade
    «imagem» do Image com a validação por tipo (o set_text);
  - o que FALTAVA: a VISTA (a representação hierárquica com
    expandir/recolher), a SELECÇÃO sincronizada hierarquia↔inspector↔
    viewport, a BIBLIOTECA como ferramenta (listar/identificar/
    associar) e a exposição das operações de organização com a limpeza
    honesta das tabelas laterais.

## §2 As decisões arquitecturais (porquê assim)

1. **A vista é um SERVIÇO sobre a árvore VIVA** — o `ui2/UIHierarchyView`
   (TU puro) lê o UIDocument pela pré-ordem da F1 e achata o que vê; o
   estado de EXPANSÃO vive numa TABELA LATERAL de bits por UID (o MESMO
   padrão estrutural de F2/F3/F4/F5 — valores por identidade, por
   OPERAÇÃO, zero alocação). NÃO há uma segunda árvore: a hierarquia
   apresentada É o documento (o collect re-lê a árvore a cada operação).
2. **A selecção continua ÚNICA e PARTILHADA** — a linha marcada lê o UID
   seleccionado do **UIInspector** (o estado da F7c): hierarquia,
   inspector e viewport vêem o MESMO estado — nunca dois elementos
   «seleccionados» contraditórios (a ordem §3). O toque numa linha
   selecciona O ALVO DELA (o elemento do documento, nunca o botão-linha
   que é ferramenta); a selecção no viewport REVELA a linha escondida num
   ramo recolhido (o `reveal` expande os ancestrais).
3. **As operações de organização são AS DA F1** — `hier_create_child`
   (a fábrica da F5: as 4 tabelas numa operação), `hier_move`/`hier_
   reorder` (o UIDocument de sempre com as suas regras de integridade —
   o CICLO nunca passa) e `hier_remove` (a subárvore morre pela F1 e AS
   TABELAS LATERAIS ESQUECEM por UID — o contrato forget de F2/F3/F4/F5:
   nada de registos podres). A remoção no painel tem a GUARDA de
   auto-preservação (a raiz-bancada, o painel dos 17 que hospeda os
   botões de modo, e os painéis de ferramenta não saem — documentado).
4. **A biblioteca é o CATÁLOGO REAL + a resolução REAL** — o
   `ui2/UILibrary` (TU puro) é o MODELO da lista: o main entrega as refs
   do `g_catalog` (o scan liga-se ao `refreshCatalog` — 14 sítios), a
   validação de cada ref é a RESOLUÇÃO de sempre (a UIAsset/GpuAssets da
   F4: «valid» = resolve; a inválida fica MARCADA — a ordem §4 manda
   identificar os indisponíveis), e a FONTE do atlas é a entrada única
   da casa. NENHUM sistema de assets paralelo, NENHUM formato que o
   motor não resolve.
5. **A associação é pela via EXISTENTE** — tocar uma linha da biblioteca
   escreve a ref no elemento seleccionado pela propriedade «imagem» do
   **UIInspector** (o MESMO `set_text` da F7c): o Image actualiza, o
   renderer da F4 resolve a nova ref (o placeholder neutro nas inválidas
   — o caminho de sempre). As recusas são honestas: sem selecção, ou o
   seleccionado não é um Image (a ref fica INTACTA).
6. **O painel segue o documento de sempre** — um terceiro painel de
   vidro no canto INF.-ESQ. da ÁREA SEGURA (nunca sobrepõe o Inspector:
   o inspector fica no topo da janela 3D, as ferramentas no fundo do
   ecrã), com ABAS (hierarquia | biblioteca), uma barra de operações
   (+ − ^ v) e a lista num **Scroll da F5** — cujo PAN foi GENERALIZADO
   para QUALQUER Scroll do documento (o dos 17 de sempre + o novo: a
   MESMA matemática do feed, os alvos são os do próprio gesto — a
   auditoria provou que o código antigo era monoespecífico do scroll
   dos 17; a generalização preserva o caminho F6 EXACTO para o scroll
   original, afervado pelos 14 pins da F6 verdes sem uma linha mexida).
   As linhas da lista são POOLS FIXOS de botões (12 da hierarquia, 8 da
   biblioteca) ligados à vista por refresh — por OPERAÇÃO, nunca por
   frame; a seta ± discrimina pela ZONA à esquerda da linha (o MESMO
   padrão de zona do joystick da F7).

## §3 A implementação (os ficheiros)

```
CRIADOS (5):
app/src/main/cpp/ui2/UIHierarchyView.h/.cpp  (a vista achatada + as
        operações de organização com a limpeza das tabelas — ~230/~430 linhas)
app/src/main/cpp/ui2/UILibrary.h/.cpp        (o modelo da biblioteca — ~115/~150)
tests/test_ui2_hierarchy.cpp                 (13 casos — §5)

MODIFICADOS (4):
app/src/main/cpp/ui2/UIApp.h/.cpp           (o painel de ferramentas: as abas,
        a barra de operações, o scroll + os pools de linhas, o roteamento no
        release (as linhas/abas/operações), a generalização do pan do scroll,
        o reveal no press, o scan da biblioteca com o STASH do catálogo)
app/src/main/cpp/platform/main.cpp           (+14 blocos: o push do catálogo
        ao set_texture_catalog ao refreshCatalog — o ZERO da F6 virou o
        ÚNICO ponto de acoplamento novo, aditivo, o ciclo intacto)
app/src/main/cpp/CMakeLists.txt + tests/CMakeLists.txt (os TUs novos nos
        blocos de sempre — a regra §8.8 da F6)
```

O contrato público do UIApp fica EXACTO (init/feed/draw/dock/resize/term +
o set_texture_catalog novo). A raiz-bancada da F7c ganhou os offsets de
nascimento LIMPOS (o default MiddleCenter deslocava-a −160/−90 — o defeito
latente da F7c agora curado com o pin da posição).

## §4 A cobertura da ordem (o que cada número pediu)

| A exigência | O estado |
|---|---|
| Visualizar os elementos / identificar tipos | AS LINHAS: o nome REAL + o tipo canónico da paleta (a tabela da F5), a profundidade pela indentação |
| Relações pai-filho | A VISTA lê a árvore da F1 (as profundidades afervadas); o + cria a relação pela fábrica da F5 |
| Expandir/recolher | A TABELA lateral de bits por UID; a seta ± pela zona à esquerda (o padrão de zona da F7) |
| Seleccionar / sincronizar | A selecção PARTILHADA do Inspector: a linha marca o seleccionado (o highlight +25% branco — a modulação Active da F4); o toque na linha muda o inspector; o viewport revela a linha |
| Reflectir alterações estruturais | O collect re-lê a árvore VIVA a cada operação (criar/remover/reordenar/mover → o refresh seguinte mostra o estado REAL) |
| Criar relações / reorganizar / ordem / remoção | AS OPERAÇÕES da F1 expostas (hier_*): o ciclo recusado, a raiz protegida, as referências inválidas recusadas, a remoção segura com as tabelas esquecidas — tudo afervado |
| A biblioteca listar/identificar/navegar | A lista do catálogo REAL com a validade e as dimensões; a FONTE do atlas; os inválidos MARCADOS («(invalida)») |
| A associação pelos mecanismos existentes | O toque na linha escreve a «imagem» pelo set_text do Inspector (o MESMO caminho da F7c); recusa honesta nos não-Image |
| A actualização da biblioteca | O re-scan ligado ao refreshCatalog (o catálogo muda → a lista segue) |
| A integridade do documento | doc.validate() afervado após CADA operação (nos pins) |

## §5 Os testes (executados, não afirmados)

`tests/test_ui2_hierarchy.cpp` — 13 casos:

**O MODELO PURO (7):** a pré-ordem/profundidades/tipos · o expandir/
recolher (a recusa do UID morto) · a revelação (os ancestrais expandem, a
linha marca a selecção partilhada) · criar+reordenar (as 4 tabelas ligam; a
raiz não se reordena) · mover com as regras (o ciclo CycleDetected; as
referências inválidas) · a remoção segura (as tabelas esquecem; o
auto-clear do inspector) · a biblioteca (lista/validade/associação/recusas/
re-scan).

**O CAMINHO REAL (6):** o painel abre com o modo (as abas trocam) · a
sincronia (o viewport REVELA, a linha selecciona O ALVO, o inspector
muda o tipo mostrado) · a seta no painel (a zona) + o corpo selecciona ·
as operações reais (o + cria e selecciona, o − remove com a guarda, o
^/v reordenam) · a biblioteca real (o catálogo, o pan do scroll dos 17
revela a imagem, a associação pelo toque, a recusa honesta) · a regressão
(o claim persiste com as ferramentas ligadas) + o TERM/re-INIT limpos.

**AS MUTAÇÕES coladas (quebrar → vermelho → repor → verde):**
- **MUTAÇÃO A** (o reveal do press morto): `ui2_hier_sincronia` VERMELHO
  — «a linha do slider NAO esta visivel (o reveal falhou)».
- **MUTAÇÃO B** (a linha selecciona a SI em vez do alvo): 4 casos
  VERMELHOS (a linha 603/666 — a selecção errada).
- **MUTAÇÃO C** (o esquecimento das tabelas no remove morto):
  `ui2_hier_ops_remocao_segura` VERMELHO — os 3 find_* ≠ nullptr.
- **MUTAÇÃO D** (a validação da biblioteca morta — tudo «válido»):
  `ui2_bib_painel` VERMELHO — a marca «(invalida)» desapareceu.
- **MUTAÇÃO E** (o ferr_refresh do feed morto): **CRASH** no
  `ui2_hier_painel_abre` (as entradas nunca se ligaram — o nullptr).
- Repositas: **13/13 verdes**.

| Prova | Resultado |
|---|---|
| `test_ui2_hierarchy.cpp` (13 casos) | **13/13 OK** |
| A família ui2 INTEIRA (140 F1–F5 + 14 F6 + 14 F7 + 14 F7c + 13 F8) | **195/195 OK** |
| A família ui2 sob `-fsanitize=address,undefined` + `detect_leaks=1` | **195/195 OK — 0 erros/0 fugas/0 UB** (exit 0) |
| `test_core` completo (os 2 pesados documentados da sandbox saltados) | **1 501 casos, 0 FALHAS** (1 488 da F7c + 13 novos) |
| `python3 scripts/build_tests.py` (259 fontes) | **compila** |
| `sh scripts/check_main.sh` | **VERDE (exit 0)** |
| `sh scripts/link_parity.sh` | **LINK PARITY OK (139 TUs — os 2 TUs novos no braço ARM64)** |
| Gates Python (docs_lint(+state), ui_vocab, theme_hex, hierarchy, gizmo, jni_parity, projects_ui, overlay_layout, reload, glyph_source, release_identity) | **TODOS VERDES** |
| glslang_check | **NÃO VERIFICADO na sandbox** (nenhum shader tocado — o CI valida) |

## §6 As limitações restantes (honestas)

1. **As linhas da hierarquia são um POOL de 12** — o documento inteiro
   expandido (~44 nós) NÃO cabe: as entradas além da 12.ª não têm linha
   (a lista TRUNCA — o scroll dá às 12 primeiras o seu clip; a janela
   por deslocamento — mostrar a entrada N..N+11 conforme o pan — é a
   fase do editor completo; documentado com honestidade).
2. **O pan da lista pelas LINHAS não existe** — o press numa linha é o
   gesto da linha (seleccionar/toggle); o pan vive nas MARGENS do
   conteúdo (a faixa ao lado das linhas) — a limitação da interacção
   por zona única por linha (o padrão da casa: uma zona por componente).
3. **A remoção protegida** — a raiz, o painel dos 17 e os painéis de
   ferramenta não saem (a GUARDA de auto-preservação: as ferramentas
   vivem NELES); um editor dono-do-documento-moverte as levantará.
4. **A associação só por Image** (o único tipo com image_ref REAL — a
   honestidade por tipo da F7c); associar a outros tipos recusa calada.
5. **A biblioteca não REMOVE/reimporta recursos** (a gestão de ficheiros
   é a do projecto — o storage da casa); a lista é de CONSULTA e
   ASSOCIAÇÃO (o que a ordem §4-§5 pediu).
6. **A fonte é ÚNICA** (o atlas da casa — a entrada «F atlas 28px»); o
   motor não tem multi-fonte (a limitação REAL documentada).
7. **Sem drag-to-reparent no painel** (o move existe por API e é testado
   — o gesto de arrastar-para-o-pai é a fase do editor completo).
8. **Sem build Android na sandbox** (a prova é a suíte + a paridade 139
   TUs + o CI ARM64 — os 2 TUs novos são puros sem GL/Android).

## §7 A publicação (branch, commits, CI)

- **Branch**: `ui2/phase-7-interaction` (a sequência original da UI2
  preservada — as fases seguem NA MESMA branch de campanha; SEM merge
  para main, SEM force push).
- **O commit de código**: o diff toca em app/src/main/cpp/ui2/ (4 novos
  + UIApp) + o main.cpp (o push do catálogo) + os 2 CMakeLists + o teste
  novo; o núcleo F1–F5 segue com ZERO linhas no diff.
- **O CI**: o run do commit de código + o run do commit de docs (o selo
  final da casa — vigiados até VERDE antes do relatório ao dono).

**O estado final da FASE 8**: a Hierarquia é a ÁRVORE VIVA do documento
(a vista lê a F1, as operações são AS da F1 com a limpeza honesta, a
selecção é a PARTILHADA do Inspector, o viewport revela) e a Biblioteca
é o CATÁLOGO REAL com a validação REAL e a associação pela via EXISTENTE
— sem dados fictícios, sem estruturas paralelas: 13 pins, 5 mutações
coladas vermelho→verde (uma por CRASH), a família ui2 195/195 (ASan/UBSan
limpos), a suíte completa 1 501 casos sem FALHAS e os 182 pins das
F6/F7/F7c VERDES sem uma linha dos seus ficheiros mexida. A FASE 8 está
CONCLUÍDA.
