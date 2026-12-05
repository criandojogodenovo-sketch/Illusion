# IMPLEMENTATION_STATUS.md — o estado da implementação (evidências reais)

> 1.2.11 (vc 174) · 2026-12-05 · regra da casa: **nada de apresentar
> planeado como feito** — cada linha abaixo tem evidência (teste corrido,
> comando, ficheiro:linha). A verdade é o código; este ficheiro é o índice
> das evidências da campanha corrente. O estado POR SISTEMA vive no
> STATE.md; a arquitetura e as próximas fases vivem nos ADRs (docs/adr/);
> o detalhe desta campanha no docs/RELATORIO-1.2.11.md.

## A campanha 1.2.11 — O CANVA E A ABA ÁUDIO (FECHADA no código; aguarda CONTINUAR do dono)

| Item | Estado | Evidência |
|---|---|---|
| A ABA UI estilo Canva (os 4 elementos ponta a ponta: botão/texto/imagem/joystick; a paleta com painel/vidro/containers/InputText/Scroll + «em breve» honesto; âncoras/snap/camadas/pincel de estilo) | **FEITO** | `app/src/main/java/vv/goni/editor/UiWorkspace.kt` (NOVO) + o botão «editor de UI» no `EditorTopBar.kt` + a janela no `EditorOverlay.kt` · pins `canva1211_bridge_uiAddElement_e_espelho_do_control` + a FASE 1.2.11 do c33_virtual (o uiAddElement cria, o rect move 100px exatos) |
| O CONTROL PUBLICADO EDITÁVEL pela bridge (o espelho do Inspector C++: x/y/w/h, âncoras, esticar+margens, rotação/pivô, cor/opacidade, texto/estilo, textura, containers, visível, ação/alvo/param, scroll — com a whitelist AFERRADA às MESMAS clamps) | **FEITO** | `editor-bridge/EditorBridge.cpp` (a publicação + o espelho de escrita) · sentinela **R-082** com a M-Cb COLADA (o ramo «ah» apagado → VERMELHO ×2; reposto → verde) |
| O uiTree no snapshot (os rects RESOLVIDOS pelo resolver do editor C++ — âncoras + safe-area + containers; a altura «ht»; o joystick/acao/acao2 do layoutFor TAMBÉM no canvas) | **FEITO** | `editor-bridge/EditorBridge.cpp` (o colecta+resolve + o putCtl) + o decode no `EditorClient.kt` · a colisão h/handle APARADA ao vivo pela FASE 1.2.11 do c33_virtual (a altura 72 virava 1.7e10) |
| A ABA ÁUDIO (clipes + pré-escuta + import .wav/.ogg/.mp3 + o MISTURADOR de 3 barramentos PERSISTIDO + o 3D mín/máx + o barramento por TIC + atribuir) | **FEITO** | `app/src/main/java/vv/goni/editor/AudioTab.kt` (NOVO — o 5.º separador do dock) + os hosts/comandos `audioBus`/`audioPreview` na bridge · pins `canva1211_bridge_audio_comandos_e_snapshot` + `canva1211_manifesto_settings_audio_verbatim` + a FASE 1.2.11 (grava E reabre aplicado) |
| Os BARRAMENTOS no AudioEngine (Bus + Voice.bus + busGain no mix; default 1 = byte a byte; o AudioPlayer.bus no .goni só != Efeitos; nome podre = Efeitos) | **FEITO** | `core/AudioEngine.h/.cpp` + `components/AudioPlayer.h` + `core/SceneSerializer.cpp` · pin `canva1211_mixer_bus_gain_no_mix` + `canva1211_audio_player_bus_serializacao` · sentinela **R-081** com a M-Ca COLADA (o busGain fora do mix → VERMELHO ×2) |
| O playSound com BARRAMENTO (o 4.º arg opcional "efeitos"/"musica"/"interface"; o default DELEGA no playSound de sempre — o host velho funciona) | **FEITO** | `voni/Voni.h` (playSoundBus NO FIM da vtable — a lição ABI) + `VoniVm.cpp` + `VoniRegistry.cpp` + `VoniEngineHost` + `VoniSystem` + o gancho no main · pin `canva1211_voni_playSound_barramento` · a referência REGENERADA (730 linhas) |
| O uiPressed() à V.ONI (o anel dos presses no Play; a leitura CONSOME 1×; o filtro pelo nome; morre com o Play; o host velho = o erro claro com linha) | **FEITO** | `platform/main.cpp` (o anel g_uiPresses + o registo no feedCanvasPlay + a morte no leavePlayMode) + o `pressedEvent` NO FIM da vtable + o comando no Vm · pin `canva1211_voni_uiPressed_consome_uma_vez` + a FASE 1.2.11 (o clique ACORDA o anel) |
| O slider/toggle/barra de vida | **ADIADO** («em breve» na paleta — kinds NOVOS do Control, o molde InputText/ScrollVert da 1.2.7; campanha própria) | registado no RELATORIO-1.2.11.md §2 |
| A gravação na aba Áudio | **FORA** (vive no editor clássico — a decisão do ADR-005 §4 mantém-se) | o ADR inalterado na parte |
| Pins novos | **FEITOS** | 7 (test_canva_audio1211.cpp) + 21 checks (FASE 1.2.11 do c33_virtual) + M-Ca/M-Cb VERMELHAS coladas (RELATORIO §4) |

### A validação (o que CORREU nesta sandbox — g++ 14.2, Linux, 2 cores)

| Verificação | Resultado |
|---|---|
| `test_core` COMPLETO | **1479 testes: 1478 OK · 1 falha AMBIENTAL** (R-039 ENOSPC — a MESMA da baseline 1.2.5..1.2.10); a flake do `regress_streaming_paralelo` (a CONHECIDA) verde isolada ×3 — o CI é o árbitro |
| `c33_virtual` | **1172/0** (os 21 checks novos da FASE 1.2.11) |
| O kotlinc 2.0.21 local (sem classpath) | Os 2 ficheiros novos + os 5 mexidos mostram SÓ o perfil unresolved-Compose esperado (o mesmo dos ficheiros verdes do CI; sem contentPadding no OutlinedTextField; o rememberSaveable do saveable — as lições da 1.2.10 aplicadas) |
| A referência V.ONI | `VONI_referencia.md` == `llms-full.txt` REGENERADOS (730 linhas — +9: o playSound com o bus + o uiPressed); a sentinela R-013 (a bijeção) VERDE |

## A campanha 1.2.9 — A ÁGUA SIMPLES E A VEGETAÇÃO (FECHADA no código; aguarda CONTINUAR do dono)

| Item | Estado | Evidência |
|---|---|---|
| O TIC Água (AguaComp id 21 NO FIM; a pegada |escala| XZ; cor/alpha/onda/ativa no Inspector; só não-default no .goni; o round-trip byte a byte) | **FEITO** | `components/WaterComp.h` (NOVO: o componente + clampFields + as puras `agua::waveHeightAt/surfaceAt` com as constantes λ/ω ÚNICAS) · `core/SceneSerializer.cpp` ("wave"/"alpha"/"cor"/"active") · `core/ComponentStore.{h,cpp}` · `editor-bridge/EditorBridge.cpp` (R-078) · pins `agua_o_serializer_grava_so_nao_default`, `agua_veg_o_registo_e_os_ids`, `agua_veg_o_clamp_e_a_defesa` |
| AS ONDAS no VS (padrão uWind×t — a fase VIAJA na direção do vento; a MESMA fórmula da CPU — física e visual NUNCA divergem; o Fresnel de 2 TERMOS céu+sol do SkyRenderer SEM render target; o alpha por distância; a LIÇÃO P0 highp int) | **FEITO** | `render/WaterShader.h` (NOVO: o GLSL réplica linha a linha + o Schlick F0=0.02 + os 2 termos) · `render/WaterRender.{h,cpp}` (NOVO: a grelha BLEND 8..64 no passe da geometria, DEPOIS dos blends, longe→perto; camada GL «agua») · `platform/main.cpp` (o passe no drawTics; a grade do céu içada ao escopo; o windTicNow no topo da geometria) · pins `agua_a_formula_e_pura_e_deterministica`, `agua_a_onda_viaja_na_direcao_do_vento`, `agua_o_teto_da_amplitude`, `agua_o_glsl_replica_a_formula`, `agua_o_render_da_agua` |
| A FLUTUAÇÃO do Rigid (a MESMA fórmula no tick; empuxo ∝ submersão + damping V + arrasto H — constantes ESTIMATIVAS a calibrar no C33; o relógio windTime — um só; fora da pegada = byte a byte) | **FEITO** | `physics/PhysicsSystem.cpp` (o passo 2 do Rigid: WaterArea + aguaFlutua lendo `agua::surfaceAt`) · pin `agua_a_flutuacao_e_a_mesma_formula` (a BANDA prova o corpo SEGUIR a onda; a M-Ab colada no RELATORIO §3) |
| A VEGETAÇÃO (VegetationComp id 22 NO FIM; capim/arbusto/árvore; o plantio DETERMINÍSTICO por semente com teto 512/TIC; a altura do terreno ATIVO; o render INSTANCIADO 1 draw/TIC; o vento do PERFIL folha/árvore no VS; o desenho procedural com discard no passe opaco) | **FEITO** | `components/VegetationComp.h` (NOVO: veg::vegCount/vegWindProfile/vegSize/vegPlant — as puras) · `render/VegetationShader.h` + `render/VegetationRender.{h,cpp}` (NOVOS: o billboard vertical + a réplica windFieldGL + o MASK; a camada GL «vegetacao») · `platform/main.cpp` (o plantio por frame no drawTics) · pins `veg_o_plantio_e_deterministico`, `veg_o_teto_de_contagem_por_area`, `veg_os_perfis_por_tipo`, `veg_o_serializer_so_nao_default`, `veg_o_render_instanciado`, `veg_o_glsl_replica_o_campo` |
| A `aguaAltura(x?, z?)` à V.ONI (a superfície da MESMA fórmula; o relógio da física; sem água: 0 — o silêncio; o virtual NO FIM + a referência REGENERADA) | **FEITO** | `voni/Voni.h` (o virtual NO FIM) · `voni/VoniEngineHost.{h,cpp}` (a leitura do 1.º TIC de água ativo + o windClock_) · `voni/VoniRegistry.cpp` (a entrada NO FIM) + `voni/VoniVm.cpp` (o despacho 0..2) · `VONI_referencia.md` == `llms-full.txt` REGENERADOS (721 linhas — +9) · pins `aguaaltura_*` (2) |
| Os PRESETS «Água»/«Vegetação» no «+» (kinds 18/19 NO FIM; o menu 3D 18 itens; o kPresetMeta + o kCompMeta da bridge) | **FEITO** | `core/Presets.{h,cpp}` (Count 20; a mancha 8×8 do preset Água) · `ui/EditorUi.cpp` (names[18] + kItems 18) · `platform/main.cpp` (as choices 17/18) · `editor-bridge/EditorBridge.cpp` (o kPresetMeta com os rótulos ACENTUADOS «Água»/«Vegetação» — a lição do crash da 1.2.8 aplicada) · pins `agua_veg_os_presets_do_menu` + os recalibrados (menu 18, registry 23, camadas 12, Count 20, R-060) |
| O PINCEL de vegetação no terreno | **ADIADO** (motivo no RELATORIO §2: a máquina TerrainSculpt é campanha própria — risco M; a plantação por Inspector entrega o ciclo) | registado no ADR-006 + BACKLOG |
| Os níveis NORMAL/REALISTA da água | **PROPOSTA** (o pedido: «só proposta no ADR») | `docs/adr/ADR-006-ambiente-agua-vegetacao.md` (o desenho com dependências + a obrigação de MEDIÇÃO no C33) |
| A LIGAÇÃO à qualidade | **PONTO DOCUMENTADO** (a auditoria §5: NÃO há controlo global — a SettingsPage diz «em breve»; o texPerfil é de TEXTURAS) | `docs/adr/ADR-006-…md` (as ÚNICAS portas: `veg::vegCount` e `WaterRender::segmentsOf` — um interruptor global liga ali) |
| O CUSTO (o bench no hospedeiro + os DrawStats) | **MEDIDO no CPU** (o GPU é do C33 — a lista §7) | `scripts/bench_agua_veg_host.cpp` (NOVO: waveHeightAt **12.4 ns**; vegPlant(503) **3.8 µs/frame**; o tick **+1.84 µs** com 40 a flutuar) · os DrawStats dos pins (a água default 384 índices/1 draw · o teto 64×64 = 24.576 · a vegetação 2048 vértices/1 draw) |
| Pins novos | **FEITOS** | 18 (a lista verbatim no RELATORIO-1.2.9.md §3) + as MUTAÇÕES M-Aa/Ab/Ac/Va/Vb VERMELHAS coladas (§3) |

### A validação (o que CORREU nesta sandbox — g++ 14.2, Linux, 2 cores)

| Verificação | Resultado |
|---|---|
| `test_core` COMPLETO **SEM GONI_SKIP** (build limpa — headers mudaram: `rm -rf tests/build-obj`) | **1464 testes: 1463 OK · 1 falha AMBIENTAL** (`sentinela_r039_…`: a fonte de 1754 MB → ENOSPC — a MESMA da baseline 1.2.5..1.2.8, pré-existente); **a flake do `regress_streaming_paralelo`** (a CONHECIDA da baseline) manifestou em 3 corridas completas no fim da fila (crash sinal 11 sob a carga do sandbox) e correu VERDE isolada ×3 — a evidência final é a suite inteira sem ela + ela isolada; o CI é o árbitro |
| O replay do dispositivo virtual | **c33_virtual: 1128 checks, 0 falhas — HARNESS VERDE** (corrido localmente: `python3 scripts/build_c33.py` + `./tests/build-obj-c33/c33_virtual`) |
| Gates locais: docs_lint (179) · docs_lint_state · inspector_props (**R-078: 114 campos**) · ui_vocab · glyph_source · hierarchy · theme_hex · dialog_lists · gmesh_docs · projects_ui · overlay ×2 · reload_concurrency · gizmo_camera (D20) · check_main.sh · jni_parity (12) · release_identity (**1.2.9/172 VERDE**) | **TODOS VERDES** (corridos a 2026-12-05) |
| **O LINK da .so do APK** | **AFERIDO LOCALMENTE** — a sonda `link_parity.sh`: as **136** fontes da lista do goni_vv ligam com `-Wl,--no-undefined` — **LINK OK** (os renderers novos entraram — a regra dos DOIS CMakeLists aplicada: `git grep WaterRender.cpp` → 2 listas) |
| `STATE.md` 297 (<300 ✓) · `CODEMAP.md` 399 (<400 ✓) | confirmados com `wc -l` ANTES do commit |
| **NÃO corrido aqui** | glslangValidator (não instalado na sandbox — o CI cobre) · empacotamento Gradle/Kotlin (o CI cobre) · o C33 físico — **zero desempenho GPU afirmado sem medição** (o CPU medido é do hospedeiro; o §4.1 do RELATORIO separa os números) |

## A campanha 1.2.8 — O VENTO E OS PERFIS (FECHADA; release v1.2.8-C33 publicada)

| Item | Estado | Evidência |
|---|---|---|
| O CAMPO: `windAt(w, pos, t)` (rajada com fase por lugar + value-noise 3D 2 oitavas cujo domínio VIAJA com o vento; módulo no trilho [0, 2·strength]; defaults 0 = **byte a byte**) | **FEITO** | `components/WindTIC.h` (os campos + windHash/windCorner/windNoise1/2/windGustPhase/windAt + os tetos no clampFields) · pins `vento_o_zero_e_o_global_de_sempre` (igualdade EXATA ×240 instantes), `vento_a_rajada_respeita_a_envolvente`, `vento_o_ruido_e_deterministico`, `vento_o_ruido_viaja_com_o_vento`, `vento_o_modulo_nunca_e_negativo` (o TRILHO ±strength), `vento_o_clamp_dos_tetos` |
| A MESMA fórmula no shader das partículas | **FEITO** | `render/ParticleShader.h` (windHashGL…windFieldGL — a réplica linha a linha; `p += windFieldGL(p, uTime) * localTime`; o uWind MORREU como uniform) + `fx::particlePosField` (a pura contrato) · `render/ParticleRenderer.{h,cpp}` (uWindDir ÚLTIMO 3f + uWindStrength/uWindGust/uWindNoise) · `platform/main.cpp` (o feed do 1.º WindTIC ativo) · pin `vento_o_glsl_replica_a_formula` (o fonte sem comentários tem o MESMO hash/cantos/drift/clamp) |
| Os PERFIS (a tabela kWindProfiles; o Inspector escolhe; o arrasto do Rigid converge ao vento; o balanço do Static na mola; Character FORA; o PlaySnapshot mata o balanço) | **FEITO** | `components/BodyComp.h` (o enum + a tabela + windProfile + o sway runtime) · `physics/PhysicsSystem.{h,cpp}` (windTime + windDragRigid + windSway; ω clamp 0.45/dt) · `core/PlaySnapshot.h` · `editor-bridge/EditorBridge.cpp` (a prop "windp" — R-078 105 campos) · pins `vento_o_nenhum_e_byte_a_byte` (== EXATO), `vento_a_folha_abana_e_assenta`, `vento_a_bola_deriva_e_a_folha_voa`, `vento_o_serializer_windp_so_nao_default` |
| A CORDA (verlet + restrições ×24 + «bate» nos sólidos/terreno + render POR LINHA + Inspector + o 16.º preset «Corda») | **FEITO** | `components/RopeComp.h` (NOVO; registry id 20 NO FIM) · `physics/PhysicsSystem.cpp` (o tick: prego = a origem do TIC; push-out esfera/caixa-OBB/cápsula + terrainRest) · `render/RopeRender.{h,cpp}` (NOVO: 1 draw GL_LINES com depth; a camada «ropes») · `core/SceneSerializer.cpp` ("rope": segs/len/r só não-default) · `ui/EditorUi.cpp` + `core/Presets.{h,cpp}` (o kind 17 NO FIM) · pins `corda_*` (8: prego/restrições/vento/bate/serializer/render/registo) |
| A V.ONI `windForce(x?, y?, z?)` (o módulo do campo; o relógio da FÍSICA — um vento só; Docs + referência REGENERADA) | **FEITO** | `voni/Voni.h` (o virtual NO FIM) · `voni/VoniEngineHost.{h,cpp}` (WindClockFn) · `core/VoniSystem.{h,cpp}` (setWindClockFn) · `platform/main.cpp` (← g_physics.windTime) · `voni/VoniRegistry.cpp` (a entrada NO FIM) + `voni/VoniVm.cpp` · `VONI_referencia.md` == `llms-full.txt` REGENERADOS (o alvo voni_refgen; 712 linhas) · pins `windforce_*` (2) |
| Pins novos | **FEITOS** | 21 (a lista verbatim no RELATORIO-1.2.8.md §3) + as MUTAÇÕES M-Va/Vb/Vc VERMELHAS coladas (§3) |

### A validação (o que CORREU nesta sandbox — g++ 14.2, Linux, 2 cores)

| Verificação | Resultado |
|---|---|
| `test_core` COMPLETO **SEM GONI_SKIP** (build limpa, 251 fontes) | **1446 OK · 1 falha AMBIENTAL** (`sentinela_r039_…`: a fonte de 1754 MB → errno 28/ENOSPC — a MESMA da baseline 1.2.5/1.2.6/1.2.7, pré-existente); **a flake do `regress_streaming_paralelo` NÃO manifestou desta vez** (a corrida sem skip completou — o fix_p1_streaming + o 500MB green OK; o CI é o árbitro) |
| A CAÇA: o crash `basic_string: construction from null` no `bridge_fila…` | **MORTO** — a causa: o `kPresetMeta[PresetKind::Count]` da bridge é ARRAY POSICIONAL e o 18.º kind (Rope) deixou o slot NULL (o catalogJson lia `std::string(nullptr)`); a entrada «Corda» foi acrescentada e o 21.º pin `corda_o_registo_e_o_id_20` aferra o registry. Apanhado PELA suite completa (os pins do bloco não viam o catálogo) |
| Gates locais: docs_lint (179 docs) · docs_lint_state · inspector_props (**R-078: 105 campos**) · ui_vocab · glyph_source · hierarchy · scope_check (o diff inteiro DENTRO do ci/scope.txt — zero caminhos novos) · check_main.sh · jni_parity · dialog_lists · gmesh_docs · release_identity (**1.2.8/171 VERDE**) · gizmo_camera (D20) · overlay ×2 · projects_ui | **TODOS VERDES** (corridos a 2026-12-04) |
| **O LINK da .so do APK** | **AFERIDO LOCALMENTE** — a sonda `apk_link_probe.py` (scripts/ da sandbox): as **134** fontes da lista do goni_vv compilam e LIGAM com `-Wl,--no-undefined` — **LINK OK** (o RopeRender entrou na lista: a lição da run vermelha da 1.2.7 aplicada) |
| `STATE.md` 299 (<300 ✓) · `CODEMAP.md` 399 (≤400 ✓) | confirmados com `wc -l` ANTES do commit |
| **NÃO corrido aqui** | glslangValidator (não instalado na sandbox — o CI cobre) · empacotamento Gradle/Kotlin (o CI cobre) · alvo c33_virtual (exige cmake; o CI cobre) · o C33 físico — **zero desempenho afirmado sem medição** |

## A campanha 1.2.6 — A FASE A/B (FECHADA; release v1.2.6-C33 publicada)

| Item | Estado | Evidência |
|---|---|---|
| **A.1** Componente `Collider` (formas box/esfera/cápsula/OBB + trigger + mask; vários por TIC; BodyComp usa os colisores; byte-compat; round-trip) | **FEITO** | `app/src/main/cpp/components/Collider.h` (novo) · `physics/PhysicsSystem.cpp` (a coleção: o 1.º sólido é a forma do corpo; extras = alvos; TICs só-Collider = estáticos) · `core/SceneSerializer.cpp` ("cols", só não-defaults) · `core/ComponentStore.{h,cpp}` (registry id 19 NO FIM) · pins `collider_*` + `fase_a_serializer_*` |
| **A.1 (gizmo)** edição por gizmo na viewport | **ADIADO** (motivo no RELATORIO §2: superfície nova de interação; o Inspector cobre) | — |
| **A.2** Restituição 0..1 (default 0; anti-jitter) | **FEITO** | `BodyComp.restitution` + `kRestitutionMinSpeed` · o reflexo em `moveBody` · pins `restituicao_*` (a bola quica E assenta) |
| **A.3** Triggers + eventos `hit()/entered()/exited()` à V.ONI | **FEITO** | a pass de overlap em `PhysicsSystem::tick` (enter/exit por diferença) · `voni/Voni.h` (`collisionEvent`, APPEND-ONLY) · `VoniVm.cpp` (evalFuncao) · `VoniRegistry.cpp` (3 entradas NO FIM) · pins `trigger_*`, `hit_*`, `entered_*`, `motor_hit_*` |
| **A.4** `raycast(x..dz, dist?, mask?)` à V.ONI | **FEITO** | `voni/Voni.h` (`raycast` virtual) · `VoniEngineHost.cpp` (deriva IGUAL à física: `PhysicsSystem::deriveBody/shapeBody`) · pins `raycast_*`, `motor_raycast_*` |
| **A.5** campo `mesh` editável (picker/valida/cache/persiste) | **JÁ EXISTIA — verificado + pins** | o seletor de meshes existe (`ui/EditorUi.cpp:3415` `MeshButton` → `st.assetMenu=1`); a troca determinística é o `applyAssetPick` (`platform/main.cpp`, os logs "mesh: troca …"); persiste no `meshPath`; o round-trip é o pin `fase_a_serializer_roundtrip` |
| **A.6** Factores de material por TIC (→ DrawProps, sem shader novo) | **FEITO** | `MeshRenderer` (`metalFactor/roughFactor/emissFactor/matFactorsOn`) · `render/BlockMesh.cpp` (`applyMatf` nos 4 sítios) · `platform/main.cpp` (o array por TIC + o batch EXCLUI TICs com factores) · bridge `metal/rough/emissive/marfOn` + R-078 · serializer "matf" · pin do round-trip |
| **A.7** ADR do vento (campo + perfis) | **FEITO (só desenho)** | `docs/adr/ADR-011-vento-perfis.md` (o capim só depois — a regra do dono) |
| **B.8** 2.º botão «acao2» (slots/ownsSlot/editável/serializa não-default) | **FEITO** | `components/TouchControls.{h,cpp}` (btn2* + `action("acao2")`) · `ui/EditorUi.cpp` (o desenho «ACAO2») · bridge `btn2x/btn2y/btn2size` + R-078 · serializer "btn2*" · props RTTI `acao`/`acao2` (`VoniEngineHost::propGet`) · pins `segundo_botao_*` |
| **B.8 (c33_virtual)** teste de 3 toques no harness de replay | **ADIADO** (motivo no RELATORIO §2: 11k linhas sem feed de toques; sem cmake local — escrever às cegas arrisca o CI; o cenário está aferrado no test_joystick a nível host) | — |
| **B.9** InputText na UI de jogo | **ADIADO** (motivo no RELATORIO §2: IME + modelo de foco + teclado nos 800×360 dp — não «baixo risco») | — |
| Referência pública regenerada (R-013) | **FEITO** | `voni_refgen` → `VONI_referencia.md` + `llms-full.txt` (+72 linhas, `git diff --stat`) |
| Pins novos | **FEITOS** | 17 (a lista verbatim no RELATORIO-1.2.6.md §3) + a contagem do registry 19→20 |

### A validação (o que CORREU nesta sandbox — g++ 14.2, Linux, 2 cores)

| Verificação | Resultado |
|---|---|
| `test_core` COMPLETO sem `GONI_SKIP` (build limpa, 247 fontes) | **1414 OK + a falha AMBIENTAL R-039 (ENOSPC, pré-existente)** — a run `full_final` (ver abaixo; a 1.ª run `full_run_126` deu 1414 OK + R-039 + 2 pins da CONTAGEM do registry (19→20 com o Collider — bumpados, a 2.ª run confirma) |
| Grupos isolados: `collider_` · `restituicao` · `trigger_` · `hit_` · `entered_` · `raycast_` · `motor_hit` · `motor_raycast` · `segundo_botao` · `fase_a_serializer` · `registry_registo` | **0 falhas em todos** (após a caça documentada no RELATORIO §4) |
| Gates locais (docs_lint · dialog_lists · inspector_props (tabela ALARGADA) · ui_vocab · theme_hex · hierarchy · gizmo_camera · gmesh_docs · jni_parity · check_main) | ver a linha do relatório final (corridos antes do commit) |
| `STATE.md` 299 linhas (<300 ✓) · `CODEMAP.md` 400 (≤400 ✓) | confirmados com `wc -l` |
| **NÃO corrido aqui** | build Gradle/Kotlin (sem Android SDK; o CI cobre) · alvo `c33_virtual` (exige cmake; o CI cobre) · o C33 físico — **zero desempenho afirmado sem medição** |

## A campanha 1.2.5 — ADRs + V.ONI FASE 1 (FECHADA; release v1.2.5-C33 publicada)

| Item | Estado | Evidência |
|---|---|---|
| 10 ADRs da arquitetura global | **FEITO** | `docs/adr/ADR-001..010-*.md` (10 ficheiros; cada um com contexto/problema/decisão/alternativas/consequências/dependências/compatibilidade/riscos/critérios de aceitação) |
| `destroy("alvo")` — soft, sandbox-safe | **FEITO** | `app/src/main/cpp/core/Scene.{h,cpp}` (`deactivate`/`revive`) · `voni/VoniEngineHost.cpp` (`destroyTic`) · `voni/VoniVm.cpp` (`cmdDestroy` + `kCommands`) · `core/PlaySnapshot.h` (`actives` + revive-no-restore) |
| `playSound(clip, volume?, loop?)` / `stopSound()` | **FEITO** | `voni/Voni.h` (virtuals append-only) · `voni/VoniEngineHost.{h,cpp}` (hooks `AudioPlayFn/AudioStopFn`) · `core/VoniSystem.{h,cpp}` (`setAudioFns`, `Run::voices`, `killVoices` nos 5 fins de run) · `platform/main.cpp` (`voniInstallHooks` → `audioClipFor` + `g_audioEngine`) · `voni/VoniRegistry.cpp` (3 entradas `Kind::Comando` com Docs) |
| Referência pública regenerada (R-013) | **FEITO** | `voni_refgen` corrido → `VONI_referencia.md` + `llms-full.txt` (+27 linhas cada, `git diff --stat`) |
| Pins novos | **FEITOS** | 15: 11 em `tests/test_voni.cpp` + 4 em `tests/test_wiring092.cpp` (a lista verbatim no RELATORIO-1.2.5.md §2) |

### A validação (o que CORREU nesta sandbox — g++ 14.2, Linux, 2 cores)

| Verificação | Resultado |
|---|---|
| Baseline PRÉ-mudança (árvore de partida) | `test_core` = **1 falha AMBIENTAL** (`sentinela_r039_50m_verts_ram_pico_512mb`: gera fonte de 1754 MB → errno 28/ENOSPC, disco da sandbox; **pré-existente, não é regressão**) |
| Pós-mudança, `test_core` completo (rebuild limpo, 247 fontes) | **1399 OK · 2 falhas COM CAUSA CONHECIDA** (a run `final_run4`, sem abort): (1) `sentinela_r039_…` — a ambiental ENOSPC da sandbox, pré-existente; (2) `ctx_codemap_ficheiros_existem` — afere `git ls-files` e `docs/adr/` ainda não estava commitado NA ALTURA DA RUN (passa no commit; verificável com `GONI_ONLY=ctx_codemap_ficheiros_existem`). Zero falhas novas da campanha; os 15 pins novos VERDES; a flake conhecida do streaming (ver linha seguinte) NÃO se manifestou nesta run. |
| Grupos isolados (`GONI_ONLY`): `destroy_` · `play_sound` · `stop_sound` · `voni_destroy_soft` · `voni_som` · `play_snapshot_repoe` · `regress_bije` · `ctx_codemap_curto` · `ctx_codemap_paths` | **0 falhas em todos** |
| `regress_streaming_paralelo` (a corrida latente CONHECIDA — §0/§7 do STATE.md, «o residual ≥7 workers segue ABERTO — pré-existente na base») | **3/3 VERDE em isolado**; numa das runs de suíte inteira nesta sandbox de 2 cores manifestou-se (SIGSEGV, aborta a run — o passo TSAN do CI é continue-on-error por isto mesmo). Nenhuma linha do caminho de streaming foi tocada nesta campanha. |
| Gates locais (os do job `core-tests`): `docs_lint_check` · `check_dialog_lists` · `check_inspector_props` · `ui_vocab_check` · `theme_hex_check` · `hierarchy_check` · `gizmo_camera_medidas` · `gmesh_docs_check` · `jni_parity` · `check_main.sh` | **TODOS VERDES** ( corridos a 2026-12-03 nesta sandbox) |
| **NÃO corrido aqui** (limitação da sandbox) | build Gradle/Kotlin do APK (sem Android SDK — `check_main.sh` cobre a sintaxe C++ dos TUs device-only com stubs) · alvo `c33_virtual` (exige cmake; a sandbox não tem — o CI corre) · goldens no device · **o Realme C33 físico** (é do dono) |

### O que NÃO foi implementado (por desenho — ver ADRs)

- Destroy REAL estrutural (remover o TIC da cena) — fase futura (ADR-003:
  exige snapshot de existência para o sandbox do Play).
- Som que sobreviva à run (`playSoundGlobal`), dicionários, classes, gravação
  por script, Blueprint visual — fases futuras (ADR-003/ADR-005/ADR-008).
- TODAS as outras fases dos ADRs (colisores P1/P2/P3, interpolação de
  render, 2.º botão, widgets, água, splines, NPC, veículos, diálogos,
  pack-player…) — **aguardam CONTINUAR do dono** (STATE.md §3).

## As próximas fases (a ordem recomendada — só com CONTINUAR do dono)

Fase A: o gizmo de edição dos colisores na viewport (ADIADO da 1.2.6,
ADR-001 §2) + input P2 (remapeamento por projeto — ADR-004). Fase B:
ADR-011 (o vento como campo `windAt` + os perfis). Fase C: água SIMPLES +
vegetação de capim (ADR-006). Fase D: NPC por waypoints + diálogos
(ADR-008). Fase E: carro + pack-player com splash «Powered by Illusion»
(ADR-008/010). Cada fase: pins + goldens + CI verde + relatório + PARAR.
