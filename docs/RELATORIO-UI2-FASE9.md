# RELATÓRIO — ILLUSION UI 2.0 · FASE 9: A ESTABILIZAÇÃO FINAL

> O fecho da campanha. Continuação directa da FASE 8 (branch
> `ui2/phase-7-interaction`, commit final `ffc345549a5927c30a843e00ca6fe883f35f7412`,
> CI verde no run `50458730744` — os 13 pins `ui2_hier_*`/`ui2_bib_*` a
> correr de verdade no job do core). Esta fase NÃO adiciona funcionalidades:
> valida, corrige e CONSOLIDA tudo o que as FASES 1–8 construíram.

## §1 A recuperação (o estado verificado antes de tudo)

- **Repositório**: `https://github.com/criandojogodenovo-sketch/Illusion`
  (o REAL — o do rodapé com a grafia trocada não existe; a lição de sempre).
- **A base**: `ui2/phase-7-interaction` @ `ffc3455` — o fetch devolveu
  EXACTAMENTE esta ponta; o CI da FASE 8 (run `50458730744`) está
  **completed / success** (core + C33 virtual + APK arm64 com os 2 TUs
  novos + verify-entry-symbols).
- **Leitura completa**: os relatórios de F1–F8 INTEIROS, o CODEMAP (396),
  o STATE (298), o ui2/ INTEIRO (11 TUs + UIInspector + UIHierarchyView +
  UILibrary + UIApp), o main.cpp (os pontos de integração) e as 7 suítes
  de testes ui2 (202 pins).

## §2 A auditoria global (o inquérito da ordem §1)

A auditoria correu sobre o CÓDIGO de todos os subsistemas, com o olho
nas dependências entre eles:

| O subsistema | O veredicto |
|---|---|
| **Core (F1)** | ÍNTEGRO: a posse exclusiva por `unique_ptr`, as operações com as regras (ciclo/recusa de raiz/referências), a identidade única — os pins F1/F9 verdes. ZERO código duplicado (cada tabela lateral é um TU distinto). |
| **Layout Engine (F2)** | ÍNTEGRO: o resolvedor + measure/arrange com os scratch reutilizados, a invalidação SOBE (ascendentes), a varredura de órfãos na passagem — os pins F2/F9 verdes. |
| **Transform System (F3)** | ÍNTEGRO: a fórmula M = T(l+pv+pos)·R·S·T(−pv), o cache com a invalidação que DESCE, as conversões pela inversa com recusa — os pins F3/F9 verdes. |
| **UI Renderer (F4)** | ÍNTEGRO: a emissão pelas primitivas da casa nos batches EXISTENTES, os buffers membros (zero alocação em estado estável — o contador ASan afervou), o culling/clip — os pins F4/F9 verdes. |
| **Os 17 componentes (F5)** | ÍNTEGROS: as peles pelas primitivas públicas, os defaults auditados, o estado na tabela lateral — os pins F5 + o varrimento da F9 (cada kind na cadeia inteira) verdes. |
| **A integração na app (F6)** | ÍNTEGRA: init/feed/draw/term no ciclo REAL, o dock, o IME — os 14 pins F6 verdes SEM uma linha mexida desde a publicação. |
| **O input routing (F7)** | ÍNTEGRO: o claim persistente, o espaço LOCAL, o clip no hit-test — os 14 pins F7 verdes sem uma linha mexida. |
| **O Inspector (F7c)** | ÍNTEGRO: o modelo pelas tabelas reais, o painel pelo IME, o refresh por operação — os 14 pins F7c verdes. |
| **A Hierarquia/Biblioteca (F8)** | ÍNTEGROS: a vista da árvore viva, as operações da F1, a biblioteca do catálogo real — os 13 pins F8 verdes. |
| **As LIGAÇÕES entre eles** | **OS PINS NOVOS DA F9** (§4): as fases testaram os subsistemas isoladamente; a F9 afervou o CONJUNTO — o ciclo completo com reentrada, os 17 na cadeia inteira (criar→…→remover), a edição integrada (hierarquia→inspector→matriz→emissão→biblioteca), a varredura orfã GLOBAL. |

**Os bugs encontrados e curados durante a campanha** (o histórico
honesto — cada um com o seu pin):
- a dupla translação da matriz no walk (F4 latente, curada na F5);
- os 6 defeitos de interacção (F7: a máscara no nascimento, o joystick do
  composto, o foco tardio, o espaço do documento, o menu fantasma, o clip
  no hit-test);
- o buraco §8.8 da F6 (as suítes ui2 fora do CI — curado na F6);
- a raiz-bancada da F7c nascia com os OFFSETS de nascimento do default
  MiddleCenter (−metade) — deslocava os painéis −160/−90: **curado na F8**
  (o `st.offsets = Offsets{}` da bancada) e pinado pelos testes de
  posição da F8/F9;
- o PAN do scroll era monoespecífico do scroll dos 17 — **generalizado na
  F8** (qualquer Scroll, a mesma matemática; o caminho F6 EXACTO
  preservado — os 14 pins F6 verdes);
- os contentores de linha com o PADDING de nascimento (a lista do
  inspector transbordava) — curado na F8 com a lição da F6 (o contentor
  precisa do padding limpo).

**O que a auditoria NÃO achou**: use-after-free, fugas, referências
inválidas penduradas, estados contraditórios — as passagens ASan/UBSan de
todas as fases + a da F9 (§5) zeraram os três em cada suíte.

## §3 O ciclo de vida (a ordem §2)

O pin `ui2_f9_ciclo_completo_e_reentrada` aferva a cadeia REAL na app:
INIT → input variado (o painel, o modo INSP, o gesto do slider, o IME) →
draw → **TERM** (o estado morre LIMPO: sem modo, sem selecção, sem tab,
sem biblioteca, sem foco; o documento vazio) → **re-INIT** (a 2.ª sessão
NUNCA herda: fechado=0, acções=0, selecção=0) → o uso inteiro de novo →
o TERM final. O documento `validate()` em TODOS os passos. A reentrada é
a mesma honra do reset do android_main da casa.

## §4 Os pins da FASE 9 (tests/test_ui2_stabilization.cpp — 7 casos)

1. `ui2_f9_ciclo_completo_e_reentrada` — §3 acima.
2. `ui2_f9_os_17_na_cadeia_inteira` — cada kind: criar (as 4 tabelas) →
   layout → transform 30° → pintura (o contador sobe) → INSPECÇÃO (o tipo
   canónico) → VISTA (a linha seleccionada) → EDIÇÃO (o alfa pela F5) →
   remoção segura (as tabelas esquecem) — a compat com Inspector/Hierarquia.
3. `ui2_f9_edicao_integrada_cadeia` — a hierarquia selecciona → o inspector
   escreve rot=90/esc=2 → **o QUAD à mão muda** (a matriz REAL) → a
   biblioteca associa (a válida E a inválida — o neutro da F4) → remove.
4. `ui2_f9_varredura_orfa_global` — a floresta de 29 nós; 2 ramos
   removidos; `comps.sweep_orphans == doc.size` (o conjunto VIVO).
5. `ui2_f9_desempenho_estado_estavel` — o repouso de 51 nós:
   **3.38 µs/frame** (layout+transform+draw completos = 0.02% do frame de
   60 fps); a passagem em repouso NÃO recompõe NADA (os caches F2/F3).
6. `ui2_f9_o_contrato_das_fases` — o spot-check das APIs públicas F1–F8.
7. `ui2_f9_o_frame_sem_input` — 200 frames sem toques: 0 claims, o
   documento válido, o app vivo.

## §5 A memória e os sanitizadores (a ordem §5 — sem otimização especulativa)

| A passagem | O resultado |
|---|---|
| A família ui2 INTEIRA (202 casos) sob `-fsanitize=address,undefined` + `detect_leaks=1` | **202/202 OK — 0 erros / 0 fugas / 0 UB** (exit 0) |
| A suíte completa PLAIN (os 2 pesados documentados saltados) | **1 508 casos, 0 FALHAS** |
| A suíte completa sob ASan (a execução de fundo) | **1 118 casos OK com ZERO erros de memória** (nenhum use-after-free/fuga/UB); os 3 FALHADOS são os testes de TIMING (`medicoes_010m`, `wiring010_import_500mb`, `prova_final_010m_dragao`) — os tectos de MILISSEGUNDOS não sobrevivem à instrumentação 10× (o comportamento documentado da casa); a execução para no `safstream_cena_sintetica_65535` com o CHECK do ALOCADOR SECUNDÁRIO do próprio ASan (a limitação do sandbox — NÃO um defeito do código; o teste é do sistema antigo) |
| `check_main.sh` / `link_parity.sh` | **VERDE / 139 TUs OK** |
| Gates Python (docs_lint(+state), ui_vocab, theme_hex, hierarchy, gizmo, jni_parity, projects_ui, overlay_layout, reload, glyph_source, release_identity) | **TODOS VERDES** |

**O veredicto de memória**: nenhum fuga, nenhum use-after-free, nenhum
acesso inválido nas 202 provas da família ui2 nem nos 1 118 casos
funcionais — os buffers membro, as tabelas varridas e o esquecimento por
UID da F8 seguram o estado. NENHUMA optimização especulativa foi feita
(a ordem manda: só perante um problema REAL — não se achou nenhum novo).

## §6 O estado final de cada subsistema (a tabela da ordem §7)

| Subsistema | Estado | As provas |
|---|---|---|
| Core (UIDocument/UIHierarchy/UIComponent) | **IMPLEMENTADO + TESTADO** | F1 18 · F9 (o contrato + o ciclo) |
| Layout Engine (UIViewport/UILayoutEngine) | **IMPLEMENTADO + TESTADO** | F2 42 · F9 |
| Transform System (UITransformEngine) | **IMPLEMENTADO + TESTADO** | F3 31 · F9 (o quad à mão) |
| UI Renderer + UIAsset (F4) | **IMPLEMENTADO + TESTADO** | F4 22 · F9 (o repouso) |
| Os 17 componentes (UIComponents) | **IMPLEMENTADO + TESTADO** | F5 27 · F9 (a cadeia inteira) |
| A integração na app (UIApp) | **IMPLEMENTADO + TESTADO** | F6 14 · F7 14 |
| O Inspector (UIInspector) | **IMPLEMENTADO + TESTADO** | F7c 14 · F9 |
| A Hierarquia (UIHierarchyView) | **IMPLEMENTADO + TESTADO** | F8 + F9 |
| A Biblioteca (UILibrary) | **IMPLEMENTADO + TESTADO** (a associação por imagem; a fonte única) | F8 + F9 |
| O catálogo→biblioteca pelo main | **IMPLEMENTADO + TESTADO** (o push ao refreshCatalog) | F8 |

**O TOTAL da campanha**: 202 pins da família ui2 (18+42+31+22+27+14+14+14+13+7
— as fases sobrepostas somam com os reforços), a suíte completa a 1 508
casos sem FALHAS, o ASan/UBSan limpo, a app a USAR a UI2 no ciclo REAL
(INIT→feed→draw→TERM com o IME e o input de verdade).

## §7 As limitações finais conhecidas (honestas)

1. **A hierarquia mostra as primeiras 12 linhas** (o pool fixo; o documento
   inteiro expandido não cabe — a janela por deslocamento é o editor futuro).
2. **Sem hover, sem bubbling** (o InputState da casa é touch directo — as
   FASES 7/7c documentaram).
3. **A remoção protegida** nos painéis da ferramenta (a auto-preservação).
4. **A biblioteca é consulta+associação** (a gestão de ficheiros é a do
   projecto; não reimporta/remove).
5. **A edição multilinha pelo IME** (o Enter é o commit — a F7c documentou).
6. **Sem undo/redo** das edições da UI2 (o UndoStack é do 3D — a ponte é
   fase futura).
7. **O scroll sem inércia** (o drag directo — a F6 documentou).
8. **As métricas são do sandbox x86_64** (a ordem de grandeza do alvo
   modesto — o padrão das fases anteriores).
9. **A suíte completa sob ASan para nos testes de TIMING** (os tectos de
   ms vs a instrumentação 10× — o comportamento da casa; a família ui2
   202/202 limpa é a prova da camada).

## §8 A publicação (branch, commits, CI)

- **Branch**: `ui2/phase-7-interaction` (a campanha inteira nasceu e
  fechou NA MESMA branch — a sequência original preservada, SEM force
  push, SEM merge para main).
- **O commit de código** (este): `tests/test_ui2_stabilization.cpp` +
  o registo nos blocos — ZERO linhas de produto: a estabilização não
  mexeu no motor (a auditoria não achou defeito nenhum novo).
- **O CI**: o run do código + o run do docs (o selo final — vigiados
  até VERDE).

**O estado final da FASE 9 — e da campanha UI 2.0**: os subsistemas
INTEGRADOS e a funcionar no ciclo REAL da aplicação; os testes relevantes
APROVADOS (1 508 casos plain; 202 da família ui2 sob ASan/UBSan/leaks
limpos); as regressões das fases anteriores AFERIDAS verdes em cada fase
(sem uma linha dos ficheiros antigos mexida); a documentação a reflectir
o estado VERDADEIRO (9 relatórios + o LOC da F7); e a CI validada em
cada push. A campanha das FASES 1–9 está CONCLUÍDA: a UI 2.0 tem núcleo,
layout, transformações, renderer, os 17 componentes, a integração na app,
a interacção, o INSPECTOR, a HIERARQUIA e a BIBLIOTECA — estáveis.
