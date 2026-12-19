# REDESIGN-UX-UI.md — o REDESIGN COMPLETO UX/UI (mobile-first)

Data: 2026-12-19 · Branch: `redesign/ux-ui-mobile-first` · Base: `c744252`
(a ponta da campanha UI2 FASES 1–9 + a auditoria forense) · Missão: «MOBILE-
FIRST, RESPONSIVE, ENGINE-PRESERVING» — o telemóvel como experiência
PRÓPRIA, não uma versão encolhida do desktop.

> A verdade é o código — este documento INDEXA o que o código faz, com as
> evidências e as limitações HONESTAS (o que não foi medido/validado está
> dito como tal). A FASE 1 completa vive em
> docs/AUDITORIA-INICIAL-REDESIGN-UX-UI.md (a auditoria por leitura de
> código, os 10 problemas com causa, o mapa de dependências). A FASE 15
> (docs/AUDITORIA-REDESIGN-FASE-15.md) AUDITOU ESTE DOCUMENTO contra o
> código: 8 desvios reais foram curados e AS NÚMEROS/AFIRMAÇÕES AQUI EM
> BAIXO foram corrigidos nessa fase (os slots a 64dp, os alvos a 40dp, a
> amostragem por poll, a fronteira do «limpar vista», o parse do nível
> pela TAG e o PLAY de apresentação exclusiva).

## §1 O ESTADO INICIAL (o resumo da auditoria)

O editor vivia num overlay Kotlin/Compose (a era ILLUSION 1.0–1.2.1) sobre
a engine C++ pela ponte `editor-bridge` (protocolo 2: 32 comandos
assíncronos + snapshots ≤10 Hz + o rect do viewport AUTORITÁTICO da UI). A
apresentação 1.2.1 era BINÁRIA: dock (largo) OU gavetas (estreito) — no
telemóvel PORTRAIT (360dp úteis) as gavetas de ~320dp cobriam ~89% da
viewport e a barra de topo concentrava ~11 elementos numa linha
scrollable. A identidade era o OLHO hiper-realista animado (9 PNGs,
7.6 MB) — o briefing manda o TRIÂNGULO e PROÍBE o olho. Os 10 problemas
com causa ficheiro:linha estão no §4 da auditoria inicial.

## §2 A IDENTIDADE VISUAL (a FASE 2 do briefing)

**A paleta (a referência da missão, a FONTE ÚNICA no IllusionTheme.kt):**

| Token | Valor | Uso |
|---|---|---|
| `sapphire` | #00A8FF | o azul PRINCIPAL — a cor de ACÇÃO (botões, focos, selecção, arestas da marca) |
| `sapphireDeep` | #0066FF | o azul SECUNDÁRIO — a profundidade (núcleo da marca, contêiner activo) |
| `bg` | #1A1F2E | o fundo escuro de referência (o chão de tudo) |
| `textPrimary` | #FFFFFF | o branco de referência (o texto primário) |
| escada derivada | panel #1F2537 · panelAlt #232B41 · element #202839 · elevated #293348 · border #2A3450 | as tonalidades secundárias da MESMA família azul-frio — o ajuste de contraste que o briefing permite |

Contraste verificado no papel: #FFFFFF sobre #1A1F2E ≈ 14.9:1 (AAA);
#00A8FF sobre #1A1F2E ≈ 6.6:1 (AA); #9AA6C0 (texto 2.º) ≈ 6.9:1 (AA).
O violeta sai da linguagem (a missão: «azul como cor de acção») — os 2
usos migram para `sapphireSoft`/`electric`. O editor C++ clássico MANTÉM
o seu ui/Theme.h (o fallback por contrato — só o overlay muda de identidade).

**O logótipo (o briefing 4.1: «preservar o conceito triangular; NÃO
utilizar um olho»):** a marca é o TRIÂNGULO ERECTO composto:

- o ANEL ORBITAL (o contorno triangular externo, azul secundário — roda
  lento, 0.40°/s: a volta em 15 min — o motor vivo);
- a MARCA erecta (as arestas grossas no azul principal — a identidade
  ESTÁVEL: o que roda é a órbita, nunca a marca);
- o CONTRA-GIRO (o triângulo interno INVERTIDO, azul claro — roda ao
  contrário: a geometria impossível que dá o nome à engine);
- o NÚCLEO cheio (azul secundário) que respira ±3%;
- os TRÊS pontos de luz nos vértices;
- o HALO subtil (a luz por trás — 14 anéis concêntricos, SEM Brush por
  frame).

Os RECURSOS: `hub/TriangleBackground.kt` (o fundo animado do hub —
VECTORIAL num único Canvas: zero PNGs, zero alocação por frame, o MESMO
molde de performance do olho: FloatState lido só na fase de desenho, UMA
corotina de frames, partículas pré-alocadas, paralaxe observada sem
consumir, giroscópio só com o dedo quieto, ON_PAUSE dorme, o modo
reduzido desenha UMA vez — a preferência HubMotion SOBREVIVE à troca);
`scripts/illusion_triangle_gen.py` (o identity estático); 
`scripts/ils_triangle_icon_gen.py` (o launcher: o adaptativo com o
gradiente vertical main→deep + o monochrome branco dos themed icons +
o legacy composto). Os 9 PNGs do olho (7.6 MB) foram ARQUIVADOS em
`docs/arquivo/identidade-olho/` (git mv — a história fica, o peso sai do
APK do perfil C33 de 4 GB).

## §3 A ARQUITECTURA MOBILE-FIRST (a FASE 3 do briefing)

**A regra: os breakpoints pela ÁREA ÚTIL** (largura do corpo APÓS os
insets — «não escolher breakpoints arbitrários sem analisar a área útil
real»; a FASE 15 §3.2 pôs o BoxWithConstraints DENTRO do contentor com o
padding — a medida é o corpo REAL), nunca pelo modelo do dispositivo. O
`EditorAdaptive`:

| Classe | Decisão | Apresentação |
|---|---|---|
| TELEMÓVEL | corpo < 600dp | A viewport É o ecrã; UM painel de cada vez em FOLHA; a NAVEGAÇÃO INFERIOR de 52dp |
| TABLET | 600–840dp | As GAVETAS laterais de sempre (sem scrim) + as ferramentas na região inferior com abas |
| DESKTOP | ≥840dp E o dock cabe | O DOCK profissional: hierarquia-esq + viewport-centro + inspector-dir (PEGAS de redimensionamento + tectos dinâmicos) + ferramentas em baixo |

A ALTURA entra nas decisões de cada classe (a folha usa o corpo que
sobra; a gaveta é tão alta quanto o corpo) — a largura decide a classe
porque é ela que paga os pisos dos painéis laterais. A ROTAÇÃO do C33
(portrait 360dp ↔ landscape 800dp) troca a classe SEM perder a escolha:
os MESMOS booleans (`hierarchyOpen`/`inspectorOpen`) desenham GAVETA no
tablet e FOLHA no telemóvel — zero migração de estado.

**O TELEMÓVEL (o briefing §5.1 à letra):**
- a barra de topo COMPACTA: [☰ menu] [ILLUSION · projecto/cena · ●dirty]
  | [undo][redo][guardar] | [▶︎/⏸/■] — as acções secundárias (Animação,
  Debugger, Performance, UI clássica C++, sair) vivem no menu ☰; os
  TOGGLES DOS PAINÉIS saem da barra (vivem na navegação inferior);
- a VIEWPORT recebe a maior prioridade espacial: todo o corpo quando
  nenhum painel está aberto (o Model de Medida continua a garantir
  ≥50% no dock — a lei da casa intacta);
- UM PAINEL DE CADA VEZ: a folha ocupa temporariamente o espaço
  principal («sem destruir o estado da Viewport» — a selecção/câmara/rect
  seguem no motor; a folha fecha e o buraco volta: abrir Hierarquia →
  seleccionar → fechar → abrir Inspector → editar → voltar — o fluxo
  EXACTO do briefing §5.1, com a SELECÇÃO PRESERVADA pela engine);
- a NAVEGAÇÃO INFERIOR adaptada à largura: **64dp de largura EFECTIVA
  por aba** (IllusionDims.navTabW — a FASE 15 §3.3 corrigiu os 56dp do
  cálculo que prometiam abas que não cabiam: a 360dp o «Mais» ficava
  cortado): 320dp → 4 abas+Mais (320 exacto) · 360 → 4+Mais · 400 →
  5+Mais · ≥448 → as 7 directas — zero overflow.

**O DESKTOP (§5.3) mantém a organização profissional** (hierarquia à
esquerda, viewport ao centro, inspector à direita, ferramentas em baixo
com abas) — a barra larga 1.2.0 de sempre GANHA as abas Debugger e
Performance. **O TABLET (§5.2)** usa as gavetas recolhíveis de sempre +
a região inferior opcional.

**O que NÃO mudou (a regra «engine-preserving»):** o EditorMeasure 1.2.1
(hier 20%/160dp · insp 24%/280dp · viewport NUNCA <50% — o invariante da
lei da casa e a prioridade espacial da missão), o ViewportHole/
ViewportGeometry (os toques injectados no InputState da engine + o rect
AUTORITÁTIVO com o eco/republish), a janela OverlayHost (ecrã inteiro,
insets UMA vez, cutout shortEdges), o fallback «UI clássica C++», a
ponte editor-bridge (32 comandos — ZERO novos: tudo o que os painéis
precisam já existia), o EditorClient. **Zero linhas C++ da engine foram
mexidas.**

## §4 OS PAINÉIS (as FASES 5–8 do briefing)

- **Hierarquia** (§7): a LazyColumn virtualizada de sempre (cenas
  grandes), a pesquisa com os pais abertos, o colapso por nó, o olho da
  visibilidade, as acções reais (renomear/duplicar/reparent à raiz/
  apagar com confirmação), a criação pelo CATÁLOGO da engine — GANHA o
  TOQUE PROLONGADO para as acções contextuais (o ⋮ fica; o long-press é
  o gesto natural do telemóvel).
- **Inspector** (§8): o nome/visibilidade/Transform (9 campos com commit
  por campo), os componentes com as props EDITÁVEIS com as clamps da
  engine, o só-leitura MARCADO, as secções colapsáveis — INTACTO (só
  muda de CONTÊINER: dock/gaveta/folha) — e a UI2-INTEGRAÇÃO
  (docs/AUDITORIA-CORRECCAO-UI2-INTEGRACAO.md) acrescentou o fluxo que
  faltava: os campos MESH/TEX/HDRI (só-leitura até então — sem comando
  de atribuição na bridge) ganharam a LINHA assignável (40dp) + o
  seletor do projeto + o browser do HDRI público: a escolha viaja pelos
  comandos aditivos assignMesh/assignTex/importHdri ao MESMO
  applyAssetPick/importHdriToEnv dos seletores C++ (undo+auto-bind+
  normalização na engine; o snapshot seguinte confirma).
- **Assets** (§11): a navegação real por ProjectStorage (SAF), o
  breadcrumb, a grelha/lista com as miniaturas da engine, a pesquisa, o
  filtro por tipo, a ordenação, as operações reais (criar/renomear/mover/
  copiar/apagar), o import com o progresso real — INTACTO.
- **Consola** (§11): GANHA os CHIPS de nível directos (tudo|I|W|E — o
  ciclo às cegas saiu) e a LIMPEZA DA VISTA honesta (corta no índice
  GLOBAL da linha: o futuro entra, o presente sai da vista; a 1.ª
  linha nova ENTRA — a fronteira `>=` curada pela FASE 15 §3.6; o
  ficheiro da engine nunca é tocado; o contador segue honesto) — e o
  NÍVEL das linhas lê-se pela TAG REAL do engine.log
  (" I/GONI"/" W/GONI"/" E/GONI" — a FASE 15 achou o índice fixo
  10/11 que nunca casou com o prefixo: os chips/cores/«últimas E/W»
  não apanhavam NENHUMA linha).
- **Debugger** (NOVO, §11): a leitura HONESTA do snapshot — ponte/
  protocolo/eco do rect, projecto/cena/play/gizmo/selecção/dirty/último
  save/undo-redo/snap, contadores da consola, o job de import, as
  últimas linhas E/W REAIS e a última falha de ficheiro da bridge. NADA
  é fabricado; o que não existe mostra «—».
- **Performance** (NOVO, §11/§12): a DrawStats REAL (fps/tics/verts/
  draws/instâncias — a FONTE ÚNICA da engine) + a CURVA do fps como
  HISTÓRIA das leituras do lado da UI (o anel fixo de 90; **UMA
  AMOSTRA POR POLL do snapshot** — o contador pollSeq do EditorClient,
  curado pela FASE 15 §3.5: o SideEffect da 1.ª versão empurrava uma
  amostra por RECOMPOSIÇÃO e duplicava medições ao arrastar/abrir;
  reabrir o painel recomeça a história da sessão — a nota do painel
  diz-no) + o progresso do import.
- **Animação**: o estado REAL do AnimationPlayer (leitura) de sempre — a
  timeline de edição continua declarada como roadmap (sem sistema
  fingido).

## §5 A INTERACÇÃO POR TOQUE (a FASE 4)

O long-press contextual na hierarquia (acima); os alvos ≥40dp (a lei do
toque da casa aferrada em TODOS os novos controlos — a navegação a
64dp de largura/aba, os chips e o X da folha a 40dp: a FASE 15
encontrou 4 controlos novos abaixo da lei e subiu-os a
IllusionDims.touchMin — os 32dp herdados da 1.2.0 na barra flutuante
ficam como dívida declarada); o scroll independente por painel (cada
painel tem o seu LazyColumn/verticalScroll — nunca um scroll
compartilhado); o teclado nunca bloqueia a viewport (os campos dos
painéis ficam nas folhas/gavetas, o buraco é da engine); os conflitos
gesto/selecção continuam IMPOSSÍVEIS por construção (os toques do buraco
viajam pelo InputState da engine — o orbit/pinch/gizmo por baixo; os
toques dos painéis ficam nos composables opacos; as pegas de arrasto
consomem o próprio gesto). **O PLAY MODE (a FASE 15 §5)**: com o
play.active da engine, o overlay compõe APENAS o buraco — o jogo é o
ecrã inteiro, a barra de play da engine (pausar/stop, na safe-area) fica
visível e INTERACTIVA pelos toques que o buraco encaminha pelo MESMO
InputState; o STOP repõe o editor exacto (o estado nunca se perde).

## §6 OS COMPONENTES REUTILIZÁVEIS (a FASE 9)

O sistema de desenho partilhado: `IllusionTokens` (a fonte única das
cores — o gate R-030 aferra: ZERO hex fora do tema), `IllusionIcons`
(os ImageVector desenhados à mão — GANHOU menu/more/bug/gauge),
`IllusionTheme` (o esquema material3 + a tipografia densa de sempre +
`IllusionDims` com o `bottomNavH` novo), `PanelHeader`/`SectionTitle`/
`EmptyState`/`HorizontalDividerColor` (os cabeçalhos fortes/estados
vazios com acção real — partilhados pelos painéis), `ToolIcon`/
`PlayControls`/`ViewportToolbar` (a barra de vista flutuante),
`LevelChip` (o novo chip de filtro), a folha `PanelSheet` + a
`BottomNavigationTools` (a apresentação adaptativa). Sem duplicação:
os painéis vivem UMA vez cada e mudam de contêiner conforme a
classe — zero cópias de HierarchyPanel/InspectorPanel.

## §7 OS FICHEIROS MODIFICADOS (o diff real da campanha)

| Ficheiro | Acção |
|---|---|
| editor/IllusionTheme.kt | a paleta 2.0 (#00A8FF/#0066FF/#1A1F2E) + bottomNavH/touchMin |
| hub/TriangleBackground.kt | NOVO — o fundo triangular vectorial (substitui EyeBackground.kt, 450 linhas, removido) |
| editor/EditorOverlay.kt | a arquitectura 3.0: EditorAdaptive + a folha + a navegação inferior + as regiões de sempre |
| editor/EditorTopBar.kt | a barra compacta (compact=true) + a larga com as abas novas + o indicador da bridge no StatusBar |
| editor/DebuggerPanel.kt | NOVO — a leitura honesta do snapshot |
| editor/PerformancePanel.kt | NOVO — a DrawStats + a curva medida pela UI |
| editor/ConsolePanel.kt | os chips de nível + a limpeza da vista |
| editor/HierarchyPanel.kt | o long-press contextual (combinedClickable) |
| editor/IllusionIcons.kt | +4 ícones (menu/more/bug/gauge) |
| editor/OverlayDiagnostics.kt | +paneMode (a classe no logcat) |
| ProjectManagerActivity.kt | TriangleBackground + a tagline sapphireSoft + os textos da marca |
| editor/CreateTicDialog.kt | violet→electric (o token saiu da linguagem) |
| res/ (mipmap-* + drawable-nodpi + values) | o launcher e o identity triangulares (os geradores novos) + o fundo #1A1F2E |
| docs/arquivo/identidade-olho/ | os 9 PNGs do olho ARQUIVADOS (git mv) |
| scripts/ (illusion_triangle_gen.py + ils_triangle_icon_gen.py) | NOVO — os geradores da identidade |
| scripts/ (overlay_layout_check.py + projects_ui_check.py) | recalibrados ao triângulo (a INTENÇÃO segue) |
| tests/ (test_012y.cpp + test_fase_y0_icone.cpp) | os pins da cor recalibrados COM NOTA (0A0A0C→05060A→1A1F2E) |
| CODEMAP.md / STATE.md | actualizados (398<400 / 298<300) |
| docs/AUDITORIA-INICIAL-REDESIGN-UX-UI.md | NOVO — a FASE 1 |

## §8 AS FUNCIONALIDADES PRESERVADAS vs ALTERADAS

**Preservadas (por contrato da missão):** TODA a edição real (selecção/
transform/componentes com clamps/undo/redo/save/duplicate/reparent/
reparent à raiz/visibilidade/criação pelo catálogo), o browser de assets
com as operações SAF reais, o import com progresso, a consola real com
pesquisa/filtro, o play/pause/stop, os gizmos/snap/repor câmara pela
bridge, os toques injectados no InputState (orbit/pinch/gizmo/tap-pick
por baixo), o fallback «UI clássica C++», a UI2 C++ intocada, o rect do
viewport autoritativo com o eco, o modelo de medida (invariante ≥50%),
os insets uma vez, a instrumentação OverlayDiag. **ZERO funcionalidade
foi removida.**

**Alteradas:** a identidade (olho→triângulo, por ORDEM do briefing), a
paleta (a referência da missão), a apresentação no telemóvel (a folha +
navegação inferior em vez das gavetas de 320dp), a barra de topo no
telemóvel (compacta), os chips da consola, o ganho do Debugger/
Performance (NOVOS, dados reais), o long-press, o indicador da bridge no
StatusBar.

## §9 OS TESTES E OS RESULTADOS REAIS

| Validação | Resultado |
|---|---|
| A suíte C++ COMPLETA local (1511 casos + os novos) | VERDE (0 falhas; GONI_SKIP=010m,r039,streaming_paralelo — os saltos DOCUMENTADOS da casa: a R-039 exige 7.4GB+ livres em disco, a sandbox tem 6.9GB — limitação FÍSICA da sandbox, NÃO do código) |
| Os pins recalibrados (icon_ia_mipmaps, y0_background, y0_escala, ctx_codemap_*) | VERDES um a um (a LEI do y0_escala INTACTA — a arte entrou na janela [51..55]%: 51.9–53.2%) |
| Os gates Python (overlay/projects/theme-hex/ui-vocab/hierarchy/glyph/docs-lint) | TODOS VERDES localmente |
| O CI (os 5 jobs: core-tests → c33-virtual → build-release → verify-entry-symbols) | o commit da identidade FECHOU com 12 falhas nos pins da identidade antiga (o CI FUNCIONOU — apanhou a divergência); o commit da arquitectura (com as recalibrações) — o resultado FINAL colado no §12 |
| A compilação Kotlin + o APK arm64 | **VERDE no CI** (o run final 50491431555 do `1407b25`: o job «APK release arm64 (assinado via secrets)» SUCCESS — o Kotlin do redesign COMPILOU, o APK montado e assinado) |
| O gate verify-entry-symbols | **VERDE no CI** (os símbolos ANativeActivity_onCreate/android_main/JNI verificados no .so arm64 do APK montado) |
| A validação VISUAL em ecrã real (screenshots por dispositivo/orientação/densidade) | NÃO EXECUTÁVEL na sandbox (sem SDK/emulador) — ver §10 |
| **A FASE 15 (a segunda auditoria independente)** | 8 desvios CONFIRMADOS com ficheiro:linha e CURADOS (docs/AUDITORIA-REDESIGN-FASE-15.md): suíte local **1517/0** (+6 testes comportamentais da consola/play); o gate novo `scripts/fase15_check.py` + a bateria de mutações 9/9 vermelho→verde colada; a reconciliação CI↔documentos no §12 |

**O CICLO ITERATIVO da FASE 12 (AUDITAR→IDENTIFICAR→REPRODUZIR→CORRIGIR→
TESTAR→REAUDITAR) correu de VERDADE por 3 rondas de CI:** a ronda 1
(085683e) FECHOU VERMELHA com 12 falhas nos pins da identidade antiga
(o CI FUNCIONOU — apanhou a divergência no acto); a ronda 2 (887feda)
apanhou 2 erros de compilação Kotlin (o Long==Int do indicador + o
cursor privado do anel) e o teto do STATE em 300 (o pin ctx_state_curto
exige <300); a ronda 3 (1407b25) **FECHOU VERDE INTEIRA** — as 4
correcções não introduziram regressões (a suíte completa + o c33-virtual
+ o APK + os símbolos, tudo verde na MESMA ronda). **A regressão zero:** a família ui2 (202 casos), os pins da bridge
(13+7+3), os sentinelas R-NNN e os pins do editor C++ correm na MESMA
suíte — VERDE (o C++ intocado). O OverlayLayout gate recalibrado AFERRA
o modelo de medida INTACTO (as expressões `!wide &&` e os literais
HIER_PCT/INSP_PCT/VIEWPORT_MIN_PCT continuam a ser postos a ferros).

## §10 AS LIMITAÇÕES HONESTAS

1. **Sem SDK/emulador na sandbox/CI para o Compose**: a validação VISUAL
   (os requisitos §13 do briefing: screenshots por ecrã/orientação/
   densidade, painéis abertos/fechados, teclado aberto) NÃO correu — a
   compilação Kotlin real acontece no job build-release do CI; a prova
   em ecrã (o Realme C33 do dono) fica como na 1.2.1: «as screenshots/
   logcat são do dono». O código foi construído para os invariantes
   aferíveis (gates + pins) e a INSTRUMENTAÇÃO (OverlayDiag.layout +
   paneMode + a cadeia viewport-enviado/eco/USADO) entrega ao dono a
   evidência de execução para o diagnóstico em ecrã real.
2. **As referências visuais do briefing (Grupo A/B) não acompanharam a
   sessão** (a pasta upload/ veio vazia) — a referência autoritativa
   foram as descrições textuais (a paleta, o triângulo, os problemas B).
3. **O fps da curva da Performance é medição DO LADO DA UI** (as leituras
   do snapshot a 10 Hz — o rótulo diz-no painel; NÃO é instrumentação da
   engine nem substituto do profiler C++).
4. **O Debugger não faz breakpoints/inspecção de memória da engine** —
   não existe essa instrumentação publicada; o painel mostra o estado
   REAL que a ponte publica (e é honesto sobre isso).

## §11 O TRABALHO FUTURO (as pendências declaradas)

- O PIN do dono no C33 real (o APK assinado do CI + o logcat
  ILLUSION/OVERLAY com a `classe:` e a cadeia de medida) — o caminho da
  1.2.1: a evidência de execução em ecrã vem do dispositivo.
- Os comandos de consola faltantes (consoleFetch para além do tail de
  200; consoleClear na ENGINE — hoje a limpeza é da vista), o fsReadText
  (assimétrico do fsWriteText), os comandos de câmara (setCameraPos/
  focus/frameSelected) — extensões ADITIVAS da bridge para futuras
  iterações (o protocolo sobe de 2 para 3 quando o snapshot mudar de
  forma incompatível).
- A timeline de keyframes (a Etapa 5 do ROADMAP de sempre — sem sistema
  fingido).
- A acentuação PT nos .kt NÃO é aferida pelo glyph_source (só .cpp/.h/
  .java) — os literais novos desta campanha foram escritos com a
  acentuação da casa por revisão manual.

## §12 A ENTREGA (a FASE 14) — com a RECONCILIAÇÃO da FASE 15

- **Branch**: `redesign/ux-ui-mobile-first` (base `c744252`, NÃO tocada
  a main — a regra «sem merge para main sem autorização»; sem force
  push; sem operações destrutivas).
- **Commits** (a partir da base `c744252`): `48d9487` (docs: a
  AUDITORIA-INICIAL — a FASE 1) · `459458e` (docs: a evidência da
  suíte) · `085683e` (feat: a IDENTIDADE — a FASE 2) · `067c7f1`
  (feat: a ARQUITECTURA MOBILE-FIRST — a FASE 3+4+8) · `887feda` (fix:
  os 2 erros Kotlin + este REDESIGN-UX-UI — a FASE 13) · `1407b25`
  (fix: o STATE ao teto) · `7b9d76c` (o fecho documental — a FASE 14)
  · `e8f373c` (fix: o STATE que o fecho deixou em 302).
- **A CADEIA CI REAL (a reconciliação da FASE 15 — lida da API do
  GitHub):** `085683e` → run 160 FALHOU (os 12 pins da identidade
  antiga — o CI FUNCIONOU) · `067c7f1` → run 161 FALHOU · `887feda`
  → run 162 FALHOU (os 2 erros Kotlin + o teto do STATE) ·
  `1407b25` → run **163/50491431555 SUCESSO** (o verde integral:
  core+c33+APK+símbolos) · `7b9d76c` (o FECHO) → run 164 **FALHOU
  nos Testes do core** (o STATE ficou em 302>300; os jobs do APK
  ficaram SKIPPED) · `e8f373c` → run **165/50493447148 SUCESSO** —
  **o VERDE FINAL da campanha pertence a `e8f373c`**, não ao fecho
  `7b9d76c` nem ao run 163. A versão anterior deste parágrafo
  atribuía o verde ao fecho — corrigido pela auditoria da FASE 15
  (docs/AUDITORIA-REDESIGN-FASE-15.md §8, com os IDs e os jobs de
  cada run).

— o fim da campanha do REDESIGN UX/UI; a engine segue preservada; a
FASE 15 aferiu-a de novo e curou os 8 desvios que o fecho deixou.
