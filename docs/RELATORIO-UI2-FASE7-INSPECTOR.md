# RELATÓRIO — ILLUSION UI 2.0 · FASE 7-COMPLEMENTO: O INSPECTOR

> Continuação directa da FASE 7 publicada (branch `ui2/phase-7-interaction`,
> commit final `ed738d1c6e5028e79df1e6628da8c7095b2434b9`, CI verde no run
> `50407677030`). Este COMPLEMENTO cumpre o objectivo ORIGINAL da fase —
> o **Inspector** — sem descartar nem reescrever o trabalho de Interacção/
> Input Routing da FASE 7 anterior: os 14 pins `ui2_f7_*` seguem verdes
> SEM UMA LINHA dos seus ficheiros alterada (a prova da regressão zero),
> e a auditoria do complemento (§2) distinguiu o que estava CORRECTO no
> trabalho anterior (preservado) do que faltava (implementado aqui).

## §1 O estado inicial verificado (a recuperação obrigatória)

- **Repositório**: `https://github.com/criandojogodenovo-sketch/Illusion`
  (o URL real — o do rodapé das ordens com a grafia trocada NÃO existe,
  devolve 404; prevalece o estado REAL do remoto, a MESMA lição do §1
  das FASES 6 e 7).
- **A base**: `ui2/phase-7-interaction` @ `ed738d1c` — o fetch devolveu
  EXACTAMENTE esta ponta; o CI da FASE 7 (o run `50407677030`) está
  **completed/success** na API. As FASES 1–6 seguem verdes por baixo.
- **Leitura completa**: os RELATORIO-UI2-FASE1..7.md, o FASE-6-INTEGRACAO
  .md, o CODEMAP.md (396 linhas), o STATE.md (297), o ui2/ INTEIRO
  (UID/UIComponent/UIHierarchy/UIDocument/UIViewport/UILayoutEngine/
  UITransformEngine/UIAsset/UIRenderer/UIComponents/UIApp) e os testes
  da família ui2 todos.
- **Sem trabalho local não publicado**: o clone tinha 813 ficheiros
  «modificados» — todo o ruído de permissões (100644→100755, zero
  inserções/deleções); o `core.fileMode false` silenciou-o.

## §2 A auditoria (o que JÁ existia vs o que faltava)

| O ponto pedido pela ordem | O veredicto da auditoria |
|---|---|
| Seleccionar um elemento e consultar as suas propriedades | NÃO EXISTIA: o feed da F6/F7 faz o hit-test e conduz os gestos, mas NENHUM estado de selecção existia — o `Hit{uid}` do press morria com o gesto. O Inspector era o objectivo ORIGINAL da FASE 7 que o prompt anterior (interacção) não tocara. |
| A auditoria ao trabalho de Input Routing pedido (§6 da ordem) | LIDA E PRESERVADA: os 6 defeitos provados e curados pela F7 (claim persistente, joystick do composto, foco no 1.º toque, espaço LOCAL, menu em linha real, clip no hit-test) seguem TODOS no UIApp — o presente complemento re-verificou os 28 casos `ui2_f6_*`/`ui2_f7_*` VERDES sem alterar uma linha dos seus ficheiros. NENHUM problema novo foi encontrado no caminho do input: só lhe foi ACRESCENTADO o ramo de selecção (aditivo, sob opt-in). |
| As transformações editáveis (Position/Rotation/Scale) | O SISTEMA existia COMPLETO (FASE 3: TransformStyle, matrizes, cache, invalidação) — faltava a FERRAMENTA que lê/escreve por propriedade. Implementado pelo `set_transform` do motor (o caminho seguro que invalida o nó E a subárvore — NUNCA uma segunda matriz). |
| As propriedades dos 17 componentes | As TABELAS existiam (ComponentStyle da F5, PaintStyle da F4, LayoutStyle da F2) — faltava a LISTA por tipo + a escrita por chave. Implementado com a matriz por tipo do §5 (só o que o tipo REALMENTE suporta). |
| A sincronização de selecção (viewport ↔ inspector) | NÃO EXISTIA. Implementado: o press selecciona (o alvo do gesto), o toque no vazio limpa (o deselect da casa), o refresh actualiza o painel por OPERAÇÃO (nunca por frame), o elemento removido auto-limpa. |
| A edição e consistência | Implementado com recusa determinística: NaN/lixo/chave Info/chave não-suportada RECUSAM (o estado fica intacto); o Enter COMMIT escreve na tabela REAL e o refresh mostra o valor CANÓNICO (com os clamps do sistema). |

**A conclusão honesta da auditoria**: o trabalho anterior estava CORRECTO
para o que prometia (interacção dos 17) e o núcleo F1–F5 estava COMPLETO
para o Inspector — o que faltava era a CAMADA de inspecção/selecção/edição,
que este complemento acrescenta SEM duplicar sistema nenhum (§3).

## §3 As decisões arquitecturais (porquê assim)

1. **O modelo é um SERVIÇO sobre as tabelas REAIS** — o `ui2/UIInspector`
   (novo TU puro C++17, a disciplina das F1–F5: zero GL, zero Android)
   lê o nome/tipo/pais/filhos do UIDocument (F1), o rect-base do
   UILayoutEngine (F2), o TransformStyle do UITransformEngine (F3), a
   pintura do UIRenderer (F4) e o estado do UIComponentStyles (F5). A
   escrita segue os CAMINHOS SEGUROS de sempre: `set_transform` (que
   INVALIDA o nó e a subárvore — o cache da F3 respeitado),
   `style_of`+`invalidate`/`set_style` do layout, `set_paint`, `style_of`.
   **NÃO há segunda árvore, segunda matriz, segunda tabela de estado.**
2. **O painel é o documento de sempre** — o UIDocument da FASE 6 ganhou a
   RAIZ-BANCADA: um Panel invisível que enche a área segura e cujos filhos
   são o painel de vidro dos 17 (o `painelDemo_` — a MESMA ancoração, os
   MESMOS números de sempre) e o painel do INSPECTOR (o novo, acodado ao
   canto sup.-esq. da janela 3D pelo MESMO dock). Um documento tem UMA
   raiz (a FASE 1) — a bancada é a forma honesta de ter DOIS painéis
   janelas no mesmo motor: invisível não emite (F4) nem reclama toques
   (F6) — os painéis filhos reclamam os SEUS rects, como sempre.
3. **O OPT-IN preserva a regressão zero** — o botão `insp:on/off` da barra
   do painel dos 17 liga o modo: SEM ele ligado o feed segue o caminho
   F6/F7 EXACTO (nenhuma escrita de selecção, nenhum painel extra, nenhum
   claim novo — os 28 testes antigos seguem verdes sem uma linha mexida).
   O painel do Inspector também não estorva os testes que tocam fora: ele
   só EXISTE (visível) com selecção activa.
4. **A selecção é do press, como a casa** — o Unity-tap: o alvo do GESTO
   é o elemento seleccionado; o toque no vazio limpa (o MESMO contrato
   do `viewportTapClearsSelection` do editor antigo). As ferramentas do
   PRÓPRIO painel do inspector não seleccionam (o inspector não inspeciona
   a si mesmo — o `is_inspector_uid_`).
5. **A edição pelo caminho do IME de sempre** — os campos são TextInput
   da F5 (o foco/Active/IME/Enter o caminho REAL da F6); o foco LIMPA o
   campo (o select-all do teclado móvel), o **Enter é o COMMIT**: o texto
   parseia-se ESTRICTO (a cadeia inteira tem de ser o número; lixo recusa
   e o refresh repõe o valor real — «Se a edição não corrompe o estado
   interno»), a escrita vai pela chave ao UIInspector → à tabela REAL, e
   o refresh seguinte mostra o valor CANÓNICO (com os clamps do sistema).
6. **O refresh é por OPERAÇÃO** — o `inspDirty_` marca-se quando a
   selecção/estado do SELECIONADO muda (o press, o gesto do slider ao
   vivo, o toggle virado, o IME a escrever no seleccionado, o commit); o
   fim do feed refresca UMA vez. Nada por frame parado (o alvo C33: o
   caminho do feed sem interacção segue o atalho da F2 — µs).

## §4 A implementação (os ficheiros)

```
CRIADOS (3):
app/src/main/cpp/ui2/UIInspector.h    (~135 linhas — o modelo puro)
app/src/main/cpp/ui2/UIInspector.cpp  (~460 linhas — a leitura/escrita pelas
                                        tabelas REAIS, a recusa determinística)
tests/test_ui2_inspector.cpp          (~1000 linhas, 14 casos — §6)

MODIFICADOS (4):
app/src/main/cpp/ui2/UIApp.h          (+~60 linhas: o painelInsp_ e os campos,
                                        os ForTest do inspector, o transForTest)
app/src/main/cpp/ui2/UIApp.cpp        (+~420 linhas líquidas: a raiz-bancada,
                                        o painel do inspector (11 linhas de
                                        rótulo+campo pelo Row/Label/TextInput
                                        da F5), o dock do canto sup.-esq.,
                                        a selecção no press, o commit no Enter
                                        do IME, o refresh por operação, o
                                        opt-in btnInsp_, o term() limpo)
app/src/main/cpp/CMakeLists.txt       (o TU novo no alvo da app)
tests/CMakeLists.txt                  (o TU + o teste nos DOIS blocos — a
                                        regra da casa desde a cura §8.8 da F6)
```

O contrato público do UIApp fica EXACTO (init/feed/draw/dock/resize/term —
nenhum chamador do main.cpp mudou: o diff do main.cpp é ZERO). O
`rootRectForTest` segue a devolver O SÍTIO DO PAINEL DOS 17 (agora o filho
`painelDemo_` — os MESMOS números de sempre; a raiz é a bancada invisível).

## §5 A LISTA por tipo (a honestidade exigida: nada de campos falsos)

| Grupo | As propriedades (a chave → o tipo) |
|---|---|
| Identificação (todos) | nome (Text) · tipo (Info) · uid (Info) · pai (Info) · filhos (Info) |
| Geometria-base (todos) | rect.x/y/w/h (Info numérico — o rect ARRANJADO da F2 é DERIVADO; a edição de posição é a da TRANSFORMAÇÃO) |
| Transformação (todos) | pos.x · pos.y · rot · esc.x · esc.y (Float) · piv.x · piv.y (Float 0..1) |
| Aparência (todos) | alfa (0..1) · visivel (0/1) · raio · borda.px · fill.r/g/b/a (Float — a ComponentStyle.alpha e a PaintStyle da F4) |
| Por-tipo: texto | Button/Label/Card/Article/Menu/TextInput/TouchControls: texto (Text) |
| Por-tipo: imagem | Image: imagem (Text — a image_ref REAL) |
| Por-tipo: valor | Slider/Toggle/HealthBar/Scroll: valor · vmin · vmax (Float) |
| Por-tipo: texto métrica | os portadores de texto/inset: inset · esc.fonte (Float) · alinh (0..2 → HAlign) |
| Por-tipo: contentor | Column/Row: espac (Float) |
| Por-tipo: dimensão | largura/altura (Float) SÓ quando o eixo é Fixed (o número REAL; um eixo Stretch/Hug NÃO tem número — a lista OMITE) |
| Estado (runtime) | Joystick/TouchControls: knob.x/y (Info — a leitura do gesto, não editável pelo painel) |

O PAINEL da app apresenta o núcleo desta lista (nome, tipo, pos.x/y, rot,
esc.x/y, alfa, texto, valor, imagem — as linhas por-tipo ESCONDEM quando o
tipo não suporta: o Slider NÃO tem linha de «texto» no ecrã); a API do
modelo expõe a lista INTEIRA (o editor futuro liga o resto — §7).

## §6 Os testes (executados, não afirmados)

`tests/test_ui2_inspector.cpp` — 14 casos em DUAS alturas (o padrão da casa):

**O MODELO PURO (6 — o UIInspector com os motores próprios):**
1. `ui2_ins_leitura_das_propriedades_reais` — cada valor à mão (nome/tipo/
   pai/rect/identidade-transform/valor/alfa/fill).
2. `ui2_ins_lista_por_tipo_sem_campos_falsos` — o Label TEM texto, o
   Slider NÃO; o Image TEM imagem, o Toggle NÃO tem texto; o knob é Info
   (não editável); o Painel vazio de estado por-tipo.
3. `ui2_ins_edicao_de_transformacao_pela_real` — pos/rot/esc escrevem, o
   TransformStyle guarda, `needs_update` sobe, o update limpa, o QUAD sai
   à MÃO (a fórmula M = T(l+pv+pos)·R·S·T(−pv) da F3 afervada nos cantos).
4. `ui2_ins_escritas_invalidas_recusam` — NaN/chave Info/chave
   desconhecida/tipo trocado RECUSAM; o estado fica INTEIRO; o UID 999
   recusa.
5. `ui2_ins_edicao_de_estado_pintura_e_layout` — o texto com o truncamento
   ao char[96] da F5; o alfa clamp01; o NOME (a F1 — o nó); o raio/borda/
   fill.a (a F4); o visivel; o espac e a largura/altura (a F2 — com a
   invalidação; um eixo Stretch TIRA a «largura» da lista).
6. `ui2_ins_sincronia_da_seleccao` — A→B mudam a lista; o REMOVIDO
   auto-limpa (collect 0, selecção 0); o select do morto recusa.

**O CAMINHO REAL (8 — o #include platform/main.cpp, o frame() REAL):**
7. `ui2_ins_optin_nasce_desligado_e_o_botao_liga` — nasce OFF e escondido;
   o press fora NÃO reclama (o F7 teste 12 vivo); o botão liga SEM painel.
8. `ui2_ins_seleccao_no_viewport_e_painel_refresca` — o toque no slider
   selecciona O SLIDER; o painel aparece; o TIPO na linha só-leitura; os
   campos com os valores REAIS (0.6/0); a linha de texto ESCONDIDA (o
   Slider não tem), a de valor visível.
9. `ui2_ins_edicao_de_transformacao_no_painel_real` — o foco limpa o
   campo, o IME escreve "90", o Enter COMMIT: o rotation_deg REAL do
   slider é 90 E o QUAD pela global em cache sai RODADO (a matriz REAL,
   não um valor solto); o campo mostra o canónico "90".
10. `ui2_ins_edicao_de_texto_e_valor_do_elemento` — o rótulo do botão muda
    pelo campo «texto»; o toggle virado pelo toque mostra "0" no campo e a
    edição RELIGA-O (0→1 pela tabela REAL da F5).
11. `ui2_ins_invalidos_e_a_limpeza_no_vazio` — o "abc" no rot recusa e o
    refresh repõe "0"; o toque no VAZIO limpa a selecção e ESCONDE o painel.
12. `ui2_ins_sincronia_viva_durante_o_gesto` — o arrasto do slider muda o
    valor e o campo «valor» SEGUE (o refresh por operação ligado ao gesto).
13. `ui2_ins_regressao_interaccao_com_o_insp_ligado` — com o modo LIGADO:
    o claim PERSISTE no arrasto (1u no press E no move), a selecção segue
    o slider, o desligar mata a selecção e o painel, o press fora segue
    0 claims, e o slider continua interactivíssimo com o painel visível.
14. `ui2_ins_term_mata_a_sessao_e_o_reinit_renasce_limpo` — o TERM mata o
    modo e a selecção; o re-INIT renasce DESLIGADO e FUNCIONA de novo.

**AS MUTAÇÕES coladas (quebrar → vermelho → repor → verde — o padrão da casa):**
- **MUTAÇÃO A** (o `insp_commit_` do Enter morto): **3 casos vermelhos** —
  `edicao_de_transformacao_no_painel_real` (a rotação nunca chega ao
  TransformStyle: linha 703), `edicao_de_texto_e_valor_do_elemento` (o
  rótulo nunca muda: 751), `invalidos_e_a_limpeza_no_vazio` (o "abc"
  nunca é reposto: 807).
- **MUTAÇÃO B** (a selecção no press morta): **7 casos vermelhos** —
  TODOS os que dependem de inspecção: `seleccao_no_viewport` (635),
  `edicao_de_transformacao_no_painel_real` (686), `edicao_de_texto_e_
  valor` (742), `invalidos` (793), `sincronia_viva` (839), `regressao_
  com_o_insp_ligado` (880), `term_mata_a_sessao` (945).
- **MUTAÇÃO C** (o guarda `is_inspector_uid_` morto — o campo do painel
  roubaria a selecção ao focar): **os MESMOS 7 casos vermelhos** (a
  selecção trocaria de alvo ao tocar nas ferramentas do painel — a linha
  635/686… falha pelo UID trocado).
- **MUTAÇÃO D** (o refresh no fim do feed morto): **5 casos vermelhos** —
  o painel nunca aparece (640), o campo nunca mostra o foco/valor (690/
  744), o "abc" nunca é reposto (807), a sincronia viva morre (857).
- Repositas todas: **14/14 verdes** (a suíte completa 1488/0).

| Prova | Resultado |
|---|---|
| `test_ui2_inspector.cpp` (14 casos) | **14/14 OK** |
| A família ui2 INTEIRA (140 F1–F5 + 14 F6 + 14 F7 + 14 F7c) | **182/182 OK** |
| A família ui2 sob `-fsanitize=address,undefined` + `detect_leaks=1` | **182/182 OK — 0 erros/0 fugas/0 UB** (exit 0) |
| `test_core` completo (GONI_SKIP=os 2 pesados documentados da sandbox) | **1 488 casos, 0 FALHAS** (1 474 da F7 + 14 novos) |
| `python3 scripts/build_tests.py` (256 fontes) | **compila** |
| `sh scripts/check_main.sh` | **VERDE (exit 0)** |
| `sh scripts/link_parity.sh` | **LINK PARITY OK (137 TUs — o UIInspector.cpp é o TU novo no APK)** |
| Gates Python: docs_lint(+state), ui_vocab, theme_hex, hierarchy, gizmo, jni_parity, projects_ui, overlay_layout, reload, glyph_source, release_identity | **TODOS VERDES** |
| scope-check | **VERDE** (o diff toca SÓ em app/src/main/cpp/ui2/ + tests/ + docs/ + CODEMAP/STATE — TODOS no ci/scope.txt) |
| glslang_check | **NÃO VERIFICADO na sandbox** (a ferramenta não existe aqui; NENHUM shader tocado — o CI valida) |

## §7 As limitações restantes (honestas)

1. **O painel mostra o NÚCLEO da lista** (nome/tipo/pos/rot/esc/alfa/
   texto/valor/imagem): vmin/vmax/inset/esc.fonte/alinh/espac/largura/
   altura/raio/borda/fill.* ficam na API do modelo (afervados em teste
   puro), não em campos do ecrã — a fase do editor completo liga-os.
2. **A edição de TEXTO multilinha**: o Enter é o COMMIT (o MESMO papel do
   campo da F6) — o «\n» não entra pelo IME; os textos multilinha (Menu/
   Article) editam-se por API, não pelo campo.
3. **Sem teclado físico/hover** (touch-only, o InputState da casa — a
   limitação da F7 segue).
4. **O painel do inspector tem ALTURA FIXA (410)** — 11 linhas; com a
   linha por-tipo escondida sobra espaço; um documento com propriedades
   muito maiores (a Hierarquia da FASE 8) pedirá o Scroll dentro do
   painel (a fase própria).
5. **O rect-base é Info (não editável)** — a posição EDITÁVEL é a da
   TRANSFORMAÇÃO (pos.x/y, o offset visual da F3); editar a ANCORAGEM da
   F2 (anchors/offsets/modos) fica para a fase do editor de layout (o
   modo por eixo é a parte que muda a GEOMETRIA-base, não a pele).
6. **Sem Undo/Redo** das edições do Inspector (o UndoStack da casa é do
   documento 3D — a ponte é fase futura).
7. **As métricas**: o refresh é por OPERAÇÃO (µs, ~20 escritas de texto
   num campo fixo — a ordem de grandeza do `set_texto` da F6); o caminho
   do feed SEM o modo ligado segue o atalho da F2 EXACTO (afervado pelo
   teste 13: o claim/máscara seguem os números da F7).
8. **Sem build Android na sandbox** (sem SDK/NDK): a prova é a suíte +
   a paridade (137 TUs) + o CI ARM64 (o UIInspector.cpp é TU puro sem
   GL/Android — o mesmo padrão de risco das fases anteriores).

## §8 A publicação (branch, commits, CI)

- **Branch**: `ui2/phase-7-interaction` (o complemento COMPLETA a FASE 7
  na MESMA branch — a sequência original da UI2 preservada; SEM merge para
  main, SEM force push).
- **O commit de código**: o diff toca SÓ em app/src/main/cpp/ui2/ (2
  ficheiros novos + UIApp.h/.cpp) + os 2 CMakeLists + o teste novo — o
  núcleo F1–F5 segue com ZERO linhas no diff (o UIInspector é TU NOVO,
  não altera nenhum existente), o main.cpp ZERO.
- **O CI**: o run do commit de código + o run do commit de docs (o selo
  final da casa — vigiados até VERDE antes do relatório ao dono; o
  veredicto colado no fecho).

**O estado final do COMPLEMENTO**: o Inspector deixou de ser uma
promessa e passou a FERRAMENTA: a selecção pelo toque REAL do viewport, a
leitura das propriedades REAIS dos elementos (com a lista honesta por
tipo), a edição das transformações que chega à MATRIZ de verdade (o quad
afervado), a edição de texto/valor/alfa/raio pela tabela REAL da F5, a
sincronização viva durante o gesto, a recusa determinística dos inválidos
e a sessão limpa no TERM — com 14 pins, 4 mutações coladas vermelho→verde,
a família ui2 182/182 (ASan/UBSan limpos), a suíte completa 1 488 casos
sem FALHAS e os 28 pins das F6/F7 VERDES sem uma linha mexida. A FASE 7 —
interacção + INSPECTOR — está CONCLUÍDA.
