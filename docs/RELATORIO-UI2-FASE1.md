# RELATÓRIO — ILLUSION UI 2.0 · FASE 1: UI CORE

> Continuação directa da auditoria da FASE 0 (aprovada). O núcleo novo vive
> em `app/src/main/cpp/ui2/` — independente de OpenGL, Android, JNI e
> Jetpack Compose; o sistema antigo (UiCanvas/Control/TouchControls/
> UiContext/UiRuntime/UiEditor/Gizmo) segue intocado e funcional.

## §1 O que a FASE 1 entrega (os 9 objectivos)

| # | Objectivo | Estado |
|---|-----------|--------|
| 1 | UIDocument (documento + fachada) | Feito — `ui2/UIDocument.h/.cpp` |
| 2 | UIComponent (nó da árvore) | Feito — `ui2/UIComponent.h/.cpp` |
| 3 | UIHierarchy (posse da árvore + registo por UID) | Feito — `ui2/UIHierarchy.h/.cpp` |
| 4 | Identificadores estáveis e únicos | Feito — `ui2/UID.h/.cpp` (UID 64-bit + gerador monotónico por documento + forma textual round-trip + `reserve()` para a carga futura) |
| 5 | Relações pai/filho | Feito — `parent()` observação + `children()` posse exclusiva em profundidade |
| 6 | Adicionar/remover/mover/reordenar | Feito — `add_root`/`add_child`/`attach_*`/`remove`/`detach`/`move`/`reorder` |
| 7 | Validação da árvore + prevenção de ciclos | Feito — `validate()` (DFS profunda) + `CycleDetected` em `move`/auto-attach |
| 8 | Regras de posse/referências/ciclo de vida | Feito — 5 regras no cabeçalho de `UIComponent.h`, cumpridas por construção (`unique_ptr` em cascata) |
| 9 | Testes unitários independentes do renderer | Feito — `tests/test_ui2_core.cpp`, 18 casos, zero dependências de GL |

## §2 Arquitectura da FASE 1

Quatro TU puros, namespace `vv::ui2`, sem UM único include da engine (só
C++17 standard — verificado: nenhum header de `core/`, `ui/`, `render/`,
`platform/` entra no `ui2/`):

- **UID** — valor imutável 64-bit; 0 = nulo; gerador monotónico POR
  DOCUMENTO (uniqueness por documento; a colisão entre documentos é
  detectada e recusada com `IdCollision`).
- **UIComponent** — identidade (UID/tipo/nome) + ligações (pai cru de
  observação, filhos por posse exclusiva) + estado de ciclo de vida
  (`Detached`/`Attached`). Nada de layout/render — chega nas fases seguintes.
- **UIHierarchy** — possui a raiz e o REGISTO por UID (índice de
  apontadores de observação, consultas O(1); mantido POR OPERAÇÃO, nunca
  por frame — zero cópias da árvore). Operações validadas: attach/detach/
  destroy/reparent/reorder; falhas sem excepções, com motivo em
  `last_error()` (`OpError`).
- **UIDocument** — ponto de entrada: possui o gerador e a hierarquia;
  FÁBRICA única de componentes; a árvore inteira morre com ele
  (destruição em profundidade segura).

Regras de posse (o coração da FASE 1): a criação é só pela fábrica; a
posse flui sempre por `unique_ptr` (documento→raiz→filhos); `parent()` é
observação; a remoção sai sempre pelas operações do documento; e um
attach recusado NÃO rouba a posse ao chamador (parâmetro in-out) — a
base do undo/redo futuro.

## §3 Ficheiros criados (9)

```
app/src/main/cpp/ui2/UID.h          (77 linhas)
app/src/main/cpp/ui2/UID.cpp        (54 linhas)
app/src/main/cpp/ui2/UIComponent.h  (131 linhas)
app/src/main/cpp/ui2/UIComponent.cpp(57 linhas)
app/src/main/cpp/ui2/UIHierarchy.h  (113 linhas)
app/src/main/cpp/ui2/UIHierarchy.cpp(244 linhas)
app/src/main/cpp/ui2/UIDocument.h   (114 linhas)
app/src/main/cpp/ui2/UIDocument.cpp (84 linhas)
tests/test_ui2_core.cpp              (616 linhas, 18 casos)
```

## §4 Ficheiros modificados (2 — o ponto de integração pedido)

- `app/src/main/cpp/CMakeLists.txt` — as 4 fontes do `ui2/` entram no
  alvo `goni_vv` (lista plana da casa). A engine ainda NÃO referencia o
  núcleo: nenhum include novo fora do `ui2/`; as fases seguintes ligam-no.
- `tests/CMakeLists.txt` — as 4 fontes + `test_ui2_core.cpp` entram no
  alvo `test_core` da suíte do host (compiladas directamente pelo
  `scripts/build_tests.py`, o padrão da casa).

Ficheiros eliminados: NENHUM (proibição respeitada — UiCanvas, Control,
TouchControls, UiContext, UiRuntime, editor Compose, gizmos, gameplay:
intocados).

## §5 Testes executados (provas)

| Prova | Resultado |
|-------|-----------|
| `tests/test_ui2_core.cpp` isolado (18 casos) | **18/18 OK** |
| O mesmo sob `-fsanitize=address,undefined` | **OK, 0 fugas/0 UB** (inclui a destruição do documento com árvore de 11 nós) |
| `python3 scripts/build_tests.py` (suíte inteira: 241 fontes) | **OK — compila** |
| `test_core` completo (1326 casos registados; GONI_SKIP=regress_streaming_paralelo,sentinela_r039 — os 2 pesados documentados da sandbox) | **0 teste(s) com falha** |
| `sh scripts/check_main.sh` | **VERDE** |
| `sh scripts/link_parity.sh` (todos os TUs da APP com stubs) | **LINK PARITY OK (129 TUs)** — os 4 do ui2 entraram |
| Gates Python: scope, glyph_source, theme_hex, ui_vocab, hierarchy, projects_ui, overlay_layout, reload_concurrency, docs_lint, gmesh_docs, gizmo_camera_medidas | **TODOS VERDES** |

Os 18 casos cobrem os 12 cenários OBRIGATÓRIOS da ordem: documento vazio ·
raiz · filhos · vários níveis · remover componente · remover subárvore ·
reordenar irmãos · rejeitar ciclos (move para descendente, para si próprio,
auto-attach) · rejeitar referências inválidas · identificadores únicos
(100 emissões + 50 com remoções sem reciclagem) · destruição do documento ·
operações inválidas (raiz dupla, `RootExists`; já anexado,
`AlreadyAttached`; nulo, `NullComponent`; índice fora, `IndexOutOfRange`) —
mais 6 de reforço: destacar/reanexar, mover entre pais, colisão de UIDs
entre documentos (`IdCollision`), nomes ≠ identidade, travessia pré-ordem
com interrupção, gerador/forma textual do UID.

## §6 Limitações conhecidas (honestas)

1. **Sem build Android na sandbox** (sem SDK/NDK): a prova de compilação
   da APP é a paridade no hospedeiro (129 TUs ligam) + os gates; o job NDK
   do CI confirma no push (o ui2/ é C++17 puro — o risco residual é
   mínimo, mas NÃO verificado em arm64 nesta sessão).
2. **A API é mínima por desenho**: sem índice no `attach_child`/`move`
   (anexam ao FIM dos filhos; reordenar é separado — o par
   move+reorder compõe o arrastar-e-soltar); sem observadores/callbacks
   de mutação (chegam com o UICommand do undo/redo); sem
   `NoRoot`/enum extra sem uso real (tudo o que existe é funcional).
3. **Ciclos por attach são estruturalmente impossíveis na FASE 1**
   (gerador único por documento + estados destacados); a guarda vive em
   `move`/auto-attach e a colisão de UID (caso multi-documento) é
   recusada com `IdCollision`. Quando a FASE 8 (carga/serialização)
   introduzir subárvores estranhas, a verificação de ciclo por identidade
   precisa de revisão.
4. **Livros da casa não tocados**: CODEMAP/STATE/CHANGELOG ficaram como
   estavam — o registo da campanha UI 2.0 vive nestes relatórios
   (RELATORIO-UI2-*), por a ordem da FASE 1 não os pedir e o dono não
   ter autorizado misturá-los com as campanhas da 1.2.x.

## §7 Riscos para a FASE 2 (Layout Engine)

- O registo por UID é O(subárvore) em attach/detach — aceitável (por
  operação, nunca por frame); a FASE 2 tem de manter essa disciplina.
- A ordem dos filhos é já a ordem z futura — o layout engine não a pode
  violar (só `reorder` mexe nela).
- `parent()` cru exige que o editor Compose nunca guarde o ponteiro para
  além do frame de posse — o contrato está no cabeçalho; a ponte da FASE 6
  (UIEditorBridge) terá de o respeitar (UIDs na fronteira, nunca ponteiros
  crus — a regra já saiu da auditoria).

## §8 Critérios de aceitação (a lista da ordem)

| Critério | Veredicto |
|----------|-----------|
| O núcleo compila | SIM (suíte 241 fontes + paridade 129 TUs) |
| Os testes passam | SIM (18/18 isolado; 0 falhas na suíte inteira) |
| A árvore mantém a integridade | SIM (validate() afervado após CADA operação em todos os casos) |
| Sem dependências desnecessárias do sistema antigo | SIM (zero includes da engine no ui2/) |
| O projecto principal continua a compilar | SIM no hospedeiro (link_parity 129 TUs; NDK fica para o CI) |
| Nenhuma funcionalidade antiga quebrada | SIM (suíte inteira 0 falhas; nada do antigo foi tocado) |

**A FASE 1 está concluída. Não avancei um único passo para a FASE 2.**
