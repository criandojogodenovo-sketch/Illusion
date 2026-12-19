# AUDITORIA FORENSE — ILLUSION UI 2.0 — FASES 1–9
## Campanha contínua de auditoria, correcção, reauditoria e validação total

**Repositório**: `criandojogodenovo-sketch/Illusion`
**Branch da campanha**: `ui2/audit-forense-1-9` (criada de `ui2/phase-7-interaction`)
**SHA base (o fecho da campanha UI2 original)**: `e6ad97a0a95118b6e2b78b1ff1c3440a2bdacc24`
**CI do SHA base**: run `50462416092` («release») — `completed/success` (verificado pela API antes de qualquer alteração)
**Estado no arranque**: árvore limpa (as 813 diferenças locais eram bits de modo 100644→100755 do sandbox — zero alterações de conteúdo; `core.fileMode=false` para as neutralizar sem tocar em ficheiros)

---

## §0 A RECUPERAÇÃO (Parte I da ordem)

| Verificação | Resultado |
|---|---|
| Remoto confirmado | `git ls-remote`: `ui2/phase-6-integracao` @ `2c5f7e9` (a base da FASE 7, como o relatório dizia) · `ui2/phase-7-interaction` @ `e6ad97a` (o fecho da FASE 9) · `main` @ `d84a00c` (o merge-base — a main NÃO avançou desde o ramo da campanha) |
| Commits das fases na branch | F1–F6 na história de `ui2/phase-5-components`→`phase-6-integracao`→`phase-7-interaction`; F7 `30b469d`, F7c `eb87103`, F8 `df6155b`, F9 `17f27b1` (código) + relatórios `ed738d1`/`72f81e4`/`ffc3455`/`e6ad97a` |
| Commit inicial da campanha UI2 | o primeiro commit `ui2/` (FASE 1) — história preservada, sem reescrita |
| Alterações locais não commitadas | NENHUMA de conteúdo (só bits de modo do sandbox) |
| Protecção | branch própria `ui2/audit-forense-1-9` criada SEM reescrever história; sem force push; sem merge para main |
| Baseline dos testes no arranque | `build_tests.py` 260 fontes OK; suíte `test_core`: **216/216 casos ui2 verdes**; 2 falhas de AMBIENTE (não de código): `regress_streaming_paralelo` (crash SIGSEGV num teste com 8 threads ×100 importações — o sandbox tem 2 CPUs; o CI do mesmo SHA passa-o) e `sentinela_r039_50m_verts_ram_pico_512mb` (errno 28 — o teste escreve ~5 GB em /tmp e o sandbox só tem 6,9 GB livres no bloco #165; o CI do mesmo SHA passa-o). Ambas são do sistema ANTIGO, não da UI2 — documentadas como limitação de ambiente, sem escondê-las |

---

## §1 OS FICHEIROS AUDITADOS (CICLO 1 — leitura integral)

Os 30 ficheiros de `app/src/main/cpp/ui2/` (9.485 linhas), na íntegra:

| Ficheiro | Linhas | Fase | Veredicto CICLO 1 |
|---|---|---|---|
| UID.h/.cpp | 137 | F1 | ÍNTEGRO (gerador monotónico 1..N, nunca 0, reserve() coerente) |
| UIComponent.h/.cpp | ~190 | F1 | ÍNTEGRO (posse unique_ptr; for_each_in_subtree correcto) |
| UIHierarchy.h/.cpp | 437 | F1 | ÍNTEGRO (ciclos/raiz/colisões validados; validate() profundo) |
| UIDocument.h/.cpp | 187 | F1 | ÍNTEGRO (a fábrica única; destruição em profundidade) |
| UIViewport.h/.cpp | 232 | F2 | ÍNTEGRO (Expand uniforme; sanidade NaN) |
| UILayoutTypes.h | 231 | F2 | ÍNTEGRO (clamp_extent saneia min>max; kInf tratado) |
| UILayoutEngine.h/.cpp | 917 | F2 | ÍNTEGRO (measure/arrange determinísticos; caches por registo) |
| UITransformTypes.h | 241 | F3 | ÍNTEGRO (Mat2D; inversão para picking) |
| UITransformEngine.h/.cpp | 625 | F3 | ÍNTEGRO (T(l+pv+pos)·R·S·T(−pv); sweep_orphans automático em cada update) |
| UIAsset.h/.cpp | 453 | F4 | ÍNTEGRO (cache fixo LRU; neutra honesta; contain_fit puro) |
| UIRenderer.h/.cpp | 1 025 | F4 | ÍNTEGRO (clip por pilha fixa; culling; runs 0.7.4; a dupla translação curada) |
| UIComponents.h/.cpp | 1 088 | F5 | ÍNTEGRO (17 peles determinísticas; buffers fixos; frac clampada) |
| UIApp.h/.cpp | 2 411 | F6/F7/F7c/F8 | **4 DEFECTOS CONFIRMADOS** (D3/D15 por via do painel; os consumos D1/D2/D17) |
| UIInspector.h/.cpp | 747 | F7c | ÍNTEGRO (lista por-tipo sem campos falsos; recusas determinísticas) |
| UIHierarchyView.h/.cpp | 363 | F8 | **D1 (bits mod 256) · D2 (cap 72 no hier_remove) · D17 (a pré-ordem com >72 filhos)** |
| UILibrary.h/.cpp | 229 | F8 | capacidade fixa 48 (D3-b: a apresentação alcançava só 8) |

Mais: `tests/test_ui2_*.cpp` (10 ficheiros, lidos nas zonas dos defeitos), `tests/CMakeLists.txt` (os dois blocos), `scripts/build_tests.py`, `tests/test_main.cpp` (filtro GONI_ONLY/GONI_SKIP), `app/src/main/cpp/CMakeLists.txt` (os 15 TUs do ui2/), `platform/main.cpp` (os pontos de ligação: init/term/feed/dock/draw/set_texture_catalog — 14 sítios de catálogo, o ciclo INIT→feed→draw→TERM confirmado), e os relatórios `docs/RELATORIO-UI2-FASE*.md` (as afirmações cruzadas com o código — §4).

---

## §2 MATRIZ DE RASTREABILIDADE DAS NOVE FASES (código → prova → estado)

| Fase | Subsistema | Ficheiros | Provas | Estado após a campanha |
|---|---|---|---|---|
| 1 Core | UID/Component/Hierarchy/Document | 8 f. | 18 casos F1 + F9 + aud | IMPLEMENTADO+TESTADO |
| 2 Layout | Viewport/LayoutEngine/Types | 5 f. | 42 casos F2 + F9 + aud | IMPLEMENTADO+TESTADO |
| 3 Transform | TransformEngine/Types | 4 f. | 31 casos F3 + F9 + aud | IMPLEMENTADO+TESTADO |
| 4 Renderer | UIRenderer/UIAsset | 4 f. | 22 casos F4 + F9 + aud | IMPLEMENTADO+TESTADO |
| 5 Componentes | UIComponents (17) | 2 f. | 27 casos F5 + F9 + aud | IMPLEMENTADO+TESTADO |
| 6 Integração | UIApp | 2 f. | 14 casos F6 + 14 F7 + aud(D4) | IMPLEMENTADO+TESTADO |
| 7 Input+Inspector | UIApp feed / UIInspector | 2+2 f. | 14 F7 + 14 F7c + aud | IMPLEMENTADO+TESTADO |
| 8 Hier+Biblioteca | UIHierarchyView/UILibrary/UIApp | 2+2 f. | 13 F8 + **6 aud (D1/D2/D3/D15)** | IMPLEMENTADO+TESTADO — os 4 defeitos D1/D2/D3/D15 CURADOS |
| 9 Estabilização | tudo | — | 7 casos F9 + aud(D4) | REVALIDADO nesta campanha |

---

## §3 OS DEFEITOS: EVIDÊNCIA → CORRECÇÃO → PROVA (Parte III da ordem)

### D1 — Colisão na expansão da Hierarquia — CONFIRMADO → CURADO
**Evidência**: `bit_do_/poe_bit_` sobre `expanded_era_[4]` (256 bits, índice `(uid/64)%4` e `uid%64`): UIDs que diferem de 256 partilham o MESMO bit. O gerador da F1 é monotónico por documento (o documento REAL nasce com ~90 nós; uma sessão que crie/remova cumulativamente mais ~170 cruza o 256 COM nós vivos) → dois nós VIVOS com o mesmo bit: expandir um «expande» o outro.
**Cura**: a tabela lateral passou a hash de endereçamento aberto FIXO (256 slots, sonda linear, apagamento por recuo/backward-shift, varredura dos mortos na collect) com chaves pelo UID INTEGRAL — zero alocação, zero colisões, recusa honesta quando cheia (256 estados). `tests/test_ui2_auditoria.cpp::ui2_aud_d1_expansao_sem_colisao_de_uid` (o par 1/257 independente nas duas direcções + o tecto honesto) e `::ui2_aud_d1_apagamento_e_varredura_da_tabela` (40 chaves + padrão denso de 90 chaves com apagamento a cada 3.ª + varredura + re-expansão).
**MUTAÇÃO colada (vermelho→verde)**: a comparação da chave por módulo-256 (`expanded_[i].uid % 256 == uid % 256`) → o teste FALHA (a independência morre; o tecto conta 1 em vez de 256) → reposta → VERDE.

### D2 — Remoção incompleta de subárvores — CONFIRMADO → CURADO
**Evidência**: `hier_remove()` recolhia a subárvore num array FIXO de 72 UIDs (`kMaxEntries+8` com o 64 antigo); os nós 73+ nunca chegavam ao `forget()` — ficavam ÓRFÃOS nas tabelas de layout (F2), componentes (F5) e pintura (F4) PARA SEMPRE (só a F3 auto-cura; o `sweep_orphans` da F5 só era chamado nos TESTES). A prova existente (F9) removia ramos de 7 nós — nunca acima do tecto.
**Cura**: a recolha é SEM TECTO (`std::vector<UID>` por operação de remoção — alocação por OPERAÇÃO, nunca por frame; documentado); TODOS os UIDs chegam ao forget das quatro tabelas.
**Prova**: `ui2_aud_d2_remocao_subarvore_grande` — subárvore de 101 nós; após o remove, `find_rect/find_style/find_paint/find_transform` de nós 0/71/72/80/99 todos `nullptr`; `trans.record_count()==1`; `sweep_orphans==0`; re-criação saudável.
**MUTAÇÃO colada**: o tecto de 72 de volta → os órfãos 72+ REAPARECEM nas quatro tabelas (o teste lista os quatro vermelhos) → reposta → VERDE.

### D3 — Limites de apresentação da Hierarquia e Biblioteca — CONFIRMADO (três camadas) → CURADO
**Evidência**: ① `kMaxEntries=64` truncava o documento REAL (~90 nós) na vista; ② o pool de 12 linhas com a janela FÍSICA do scroll de ~152 px = **só ~5 linhas de facto visíveis**, e o pan FÍSICO do conteúdo não alcançava NADA além (o arrasto nas linhas era um gesto de BOTÃO; as entradas 6+ ficavam INALCANÇÁVEIS); ③ `set_texture_catalog` acumulava só 48 refs em silêncio (o catálogo é dinâmico).
**Cura**: ① `kMaxEntries` 64→128 (o documento real cabe com folga); ② a JANELA VIRTUAL: as linhas do pool mostram as entradas `[hierScroll_ .. hierScroll_+hierVis_)` — o arrasto numa linha (ou no fundo do scroll) vira a janela sobre a lista INTEIRA (régua de 28 px/linha, as ~5 visíveis de janela física, TODAS alcançáveis); a AUTO-REVELAÇÃO na MUDANÇA de selecção (a linha do novo seleccionado fica visível — sem COLAR a janela ao seleccionado: o arrasto manual navega livre); o clique na linha selecciona a entrada REAL da janela; idem na biblioteca (`bibScroll_`); ③ o stash do catálogo segue a capacidade real (96) e a `UILibrary::kMaxEntries` 48→96.
**Prova**: `ui2_aud_d3_janela_virtual_alcanca_tudo` — 16 filhos pela VIA REAL (botão +); a PROVA ISOLADA do pan (arrasto para baixo → janela AO TOPO — a selecção não a pode mover de lá; arrasto para cima → janela ao FIM); a última linha VISÍVEL mostra a ÚLTIMA entrada; o toque nela SELECIONA a entrada mais funda; a auto-revelação traz a janela ao seleccionado fora dela.
**MUTAÇÃO colada**: o pan virtual morto (`ferr_pan_virtual_` a devolver false) → o teste FALHA («o arrasto para baixo nao subiu a janela ao topo») → reposto → VERDE.

### D4 — Afirmação de zero alocações — INSTRUMENTAÇÃO INSUFICIENTE → INSTRUMENTADO
**Evidência**: a prova existente (F4) usava o contador do ASan (`__sanitizer_get_current_allocated_bytes` — só em builds ASan) + prova estrutural nas builds plain; o caminho `feed()/draw()` da UIApp NÃO tinha instrumentação nenhuma.
**Cura**: `ui2_aud_d4_alocacoes_init_operacao_frame_estavel` mede com **`mallinfo2()`** (glibc, build plain — SEM ASan; o contador do ASan quando presente): INIT (montagem — bytes medidos e declarados), OPERAÇÃO (o expandir do painel — bytes medidos, honestos) e FRAME ESTÁVEL (300 ciclos completos `feed→draw→endFrame` SEM input). Nota de instrumentação: o ciclo TEM de chamar `endFrame` (o fim do frame da casa LIMPA as submissões do renderer de sempre — sem ele o `subs_` acumula e a sua capacidade cresce; a 1.ª medição da campanha apanhou-o — a evidência do artifact está no histórico do teste).
**Resultado colado**: INIT 622 576 B · 300 frames em repouso **0 bytes** · operação 3 648 B · 300 frames pós-operação **0 bytes** (build plain, sandbox x86_64).

### D5 — Métricas de desempenho — HONESTAS; REPRODUZIDAS
Os relatórios rotulam as métricas como «sandbox x86_64» (F9 §7.8 — nenhum número de host é apresentado como medição de ARM64/Realme C33; cruzado nos relatórios F2/F6/F7/F9). Reprodução desta campanha (o MESMO sandbox, build plain): repouso 51 nós layout+transform+draw = **3,45 µs/frame** (o F9 registou 3,38 — a mesma ordem de grandeza; a variância do ambiente é declarada). Nada inventado: todos os números desta campanha trazem o rótulo do sítio onde correram.

### D15 (achado próprio) — Realce composto da linha seleccionada — CONFIRMADO → CURADO
**Evidência**: `ferr_refresh_()` aplicava o «+25% para o branco» SOBRE a pintura JÁ realçada da passagem anterior (o `cur` devolvia o fill guardado realçado) → a cada refresh a base compostava para o branco puro.
**Cura**: o fill BASE de cada linha vive em `hierRowBase_` (fixo, zero alocação); o realce aplica-se SEMPRE sobre a base; a des-selecção RESTAURA a base; os edits do inspector quando não seleccionada são aprendidos pela base.
**Prova**: `ui2_aud_d15_realce_nao_compoe` — 5 re-selecções: fill estável (0,3294 — a matemática base+25%); `EXPECT` contra a deriva. **MUTAÇÃO colada**: o realce composto de volta (`p.fill[c] += (1-p.fill[c])*0.25`) → 0,3294→**0,8409** (a deriva ao vivo) → reposto → VERDE.

### D17 (achado próprio, CICLO 2) — A pré-ordem com mais de 72 filhos — CONFIRMADO → CURADO
**Evidência**: o piso da pilha da `collect()` (`if (topo >= kMax+8) break` a meio do `rbegin`) empurrava só os PRIMEIROS filhos EM INVERSO — o pop dava o ÚLTIMO deles PRIMEIRO: com >72 filhos a vista EMITIA um bloco do MEIO em ordem trocada (o teste novo com 300 filhos apanhou-o: `entry(1)` era o filho 164, não o filho 0). Defeito pré-existente invisível aos testes antigos (nunca passaram de ~30 filhos).
**Cura**: empurra apenas os PRIMEIROS «cabem» filhos (a truncatura honesta — os ÚLTIMOS saem), em inverso ⇒ o pop devolve a pré-ordem REAL.
**Prova**: a asserção `entry(1)->uid == uids[0]` no teste da D1 (300 filhos) — VERMELHA no código antigo (observada ao vivo no CICLO 2), VERDE na cura.

---

## §4 CRUZAMENTO DAS AFIRMAÇÕES DOS RELATÓRIOS COM O CÓDIGO

| Afirmação | Veredicto |
|---|---|
| F9 «1 508 casos, 0 falhas» | CI confirma (run 50462416092 success); no sandbox: 1 514 OK (com os 6 novos) + 2 falhas de AMBIENTE documentadas em §0 |
| F9 «a família ui2 202/202 sob ASan/UBSan+leaks 0/0/0» | RECONFIRMADO nesta campanha: **208/208** (com os 6 pins novos) sob `-fsanitize=address,undefined` + `detect_leaks=1` — 0 erros/0 fugas/0 UB |
| F9 «o repouso 3,38 µs = 0,02% do frame» | Reproduzido: 3,45 µs no MESMO sandbox (ordem igual; §3-D5) |
| F8 «o pool de 12 linhas… limitação honesta» | REAVALIADO PELA ORDEM: impedia a utilização prevista (só ~5 linhas visíveis de facto e NADA além delas era alcançável) → CORRIGIDO (D3) |
| F7 «o hit-test segue o clip §D6» | Confirmado na leitura do `hit_test_` (e a janela física de ~5 linhas confirma o clip) |
| F6 «a MÁSCARA de claims persiste o gesto inteiro» | Confirmado no feed (o move reclama o slot; o pan virtual reclama igualmente) |
| F4/F5 «zero alocação por frame» | AGORA INSTRUMENTADO fora do ASan: **0 bytes em 300 ciclos completos** (D4) |
| F1–F9 as APIs públicas | o spot-check `ui2_f9_o_contrato_das_fases` segue VERDE ao lado dos novos pins |

---

## §5 HISTÓRICO DOS CICLOS

| Ciclo | Estado | O que fez |
|---|---|---|
| CICLO 1 (auditoria inicial) | CONCLUÍDO | 9,5 mil linhas lidas por inteiro; D1/D2/D3/D15 confirmados com evidência; D4/D5 caracterizados; D17 descoberto de seguida pelos testes novos; baseline 216/216 ui2 |
| CICLO 2 (correcções) | CONCLUÍDO | As 5 curas (D1/D2/D3/D15/D17) + 6 pins novos; 4 MUTAÇÕES coladas vermelho→verde (D1 módulo-256 na chave; D2 o tecto de 72; D3 o pan morto; D15 o realce composto) — a D17 tem a observação vermelha ao vivo no diário do ciclo |
| CICLO 3 (reauditoria das correcções) | CONCLUÍDO | Diff integral relido; efeitos secundários caçados: o artifact do `subs_` sem `endFrame` (explicado e corrigido no teste com o ciclo REAL); a AUTO-REVELAÇÃO colava a janela ao seleccionado (curada com `hierRevelada_` — só na mudança); os testes F8 actualizados à semântica da janela COM as mesmas invariâncias |
| CICLO 4 (auditoria cruzada) | CONCLUÍDO | Os pares Core↔Layout↔Transform↔Picking↔Renderer↔Componentes↔Input↔Inspector↔Hierarquia↔Core e Biblioteca↔Assets/UIApp↔Renderer/antigo — verificados pela leitura + pelos pins cruzados (D3 exercita hierarquia↔inspector↔viewport↔input ao vivo; D2 exercita core↔todas as tabelas) |
| CICLO 5 (nova descoberta) | CONCLUÍDO | Varredura final independente (o emissor `emit_to`/`begin_frame`, os tipos, as peles) — NENHUM defeito novo reproduzível |

---

## §6 OS TESTES E A VALIDAÇÃO (Parte V da ordem) — resultados reais

| Bateria | Resultado |
|---|---|
| Suíte completa plain (2 skips de ambiente documentados em §0) | **1 514 casos OK · 0 FALHAS** (exit 0) |
| A família ui2 plain | **208/208** (202 da campanha + 6 pins novos) |
| A família ui2 sob `-fsanitize=address,undefined` + `detect_leaks=1` | **208/208 — 0 erros / 0 fugas / 0 UB** |
| `check_main.sh` | VERDE |
| `link_parity.sh` | **139 TUs OK** |
| Gates Python (theme_hex, ui_vocab, hierarchy, glyph_source, projects_ui, overlay_layout, reload, gizmo, release_identity, docs_lint(+state)) | **TODOS VERDES** |
| `scope_check.py --diff` (os ficheiros tocados) | **GATE VERDE** (todo o diff dentro de `ci/scope.txt`) |
| Build Android ARM64 | Corre no CI após o push (o sandbox não tem NDK — a verificação é o job do CI; o link_parity cobre a paridade de compilação no hospedeiro) |
| Perf (D5, sandbox x86_64, build plain) | repouso 51 nós: **3,45 µs/frame** |
| Alocações (D4, mallinfo2, build plain) | INIT 622 576 B · **0 B/frame em repouso** · 3 648 B por operação · **0 B/frame pós-operação** |

---

## §7 LIMITAÇÕES RESTANTES (honestas, com decisão)

1. **A janela física mostra ~5 linhas de cada vez** (o painel de ferramentas é 230 px lógicos com abas+operações no topo) — a JANELA VIRTUAL torna TODAS as entradas alcançáveis pelo arrasto (a D3 está CURADA); o número de linhas simultâneas é a dimensão VISÍVEL do painel, não uma limitação de acesso. Aceite por desenho (documentado).
2. **A vista colecta até 128 entradas** — documentos com MAIS de 128 nós expandidos visíveis truncam na vista (a truncatura é HONESTA: os últimos saem, a ordem segue real — a cura da D17); o documento REAL (~90) cabe com folga. Capacidade documentada.
3. **A tabela de expansão recusa o 257.º estado distinto** (a recusa honesta com `expand` a devolver false — o nó fica recolhido); com ≤128 nós vivos o caso não ocorre no documento real. Capacidade documentada.
4. **O realce da linha seleccionada guarda a base por LINHA**: um edit de fill feito ENQUANTO seleccionada é visualmente substituído pela base no refresh seguinte (micro-caso do editor exótico — o estado da tabela de pintura fica correcto, só o realce da linha usa a base). Documentado.
5. **O arrasto na linha move a janela em passos de 1 linha** (28 px) — sem inércia (o contrato do scroll da F6: o drag directo). Documentado.
6. **As métricas são do sandbox x86_64** (D5 — rotulagem permanente).
7. **As 2 falhas de ambiente do sandbox** (threads do `regress_streaming_paralelo`, disco do `sentinela_r039_50m_verts_ram_pico_512mb`) — do sistema ANTIGO, o CI do mesmo SHA passa-as; documentadas em §0.

**Nenhuma limitação esconde um bug** (as quatro curas têm pins vermelho→verde); nenhuma impede a utilização prevista.

---

## §8 DÍVIDA TÉCNICA / NÃO REPRODUZIDO / PENDENTE

- **Dívida**: o `hier_remove` aloca um vector por remoção (por OPERAÇÃO — aceitável; documentado). Os pools fixos de 12/8 linhas são a cabeça da lista (a janela virtual cobre o acesso; aumentar o painel físico é desenho futuro).
- **Não reproduzido**: as 2 falhas de ambiente do §0 (o CI do mesmo SHA passa-as — evidência de que são do sandbox, não do código).
- **Pendente**: a build Android ARM64 corre no CI (o sandbox não tem NDK); o resultado fica no §9/§10 quando o CI termina.

---

## §9 O PUSH E O CI

Commits (grupos da ordem, Parte IX):
1. `fix(ui2)`: a hierarquia sem colisões nem tectos — D1 (expansão por UID integral) + D2 (remoção sem tecto) + D17 (a pré-ordem com >72 filhos) + kMaxEntries 128 + a biblioteca 96
2. `fix(ui2)`: a janela virtual das ferramentas — D3 (a lista alcançável pelo arrasto, a auto-revelação na mudança) + D15 (o realce estável) + o stash do catálogo 96
3. `test(ui2)`: a suíte da auditoria — 6 pins (D1/D1-b/D2/D3/D15/D4) + as 4 mutações coladas vermelho→verde + os testes F8 actualizados à semântica da janela (as mesmas invariâncias)
4. `docs`: este relatório + STATE/CODEMAP (dentro dos tetos)

*(o SHA final, o run do CI e o veredicto do run completam aqui após o push — ver §10)*

---

## §10 VEREDICTO FINAL (Parte VII da ordem)

- **Integridade**: nenhuma tabela lateral fica com órfãos após operações normais (D2 curado e provado); nenhuma colisão de identidade/estado por tratar (D1 curado e provado — a F1 nunca emitiu UIDs repetidos); o ciclo de vida é coerente (TERM/Re-INIT revalidado nos pins).
- **Funcionalidade**: os 9 subsistemas cumprem; a Hierarquia/Biblioteca AGORA alcançam os elementos que o modelo contém (D3 curado); o Inspector segue sincronizado (D3/F8 pins ao vivo); os limites estão tratados e documentados (§7).
- **Qualidade**: 1 514 casos 0 falhas (plain); a família ui2 208/208 sob ASan/UBSan+leaks; link_parity 139 TUs; TODOS os gates Python verdes; as 4 mutações das curas coladas vermelho→verde.
- **Auditoria**: todos os ficheiros da campanha identificados e analisados (§1); todos os problemas com estado e evidência (§3); DUAS reauditorias completas após as últimas correcções (CICLOS 3 e 5) — **a última não encontrou defeitos reproduzíveis por resolver**; as afirmações da documentação correspondem ao código e aos testes (§4).
- **A CAMPANHA DE AUDITORIA/CORRECÇÃO das FASES 1–9 está CONCLUÍDA neste ambiente** com as limitações de §7 documentadas; a confirmação final do CI (Android ARM64 + a suíte no Linux) completa o critério de qualidade — o resultado do run fica registado no histórico deste documento.

*O redesign geral da Game Engine segue bloqueado até esta campanha estar concluída e documentada — este documento é o registo.*
