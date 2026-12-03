# RELATORIO-1.2.6.md — A FASE A/B: colisores, restituição, eventos, raycast, factores e o 2.º botão

> Campanha 1.2.6 · 2026-12-03 · branch `integracao-1.2.4`
> **Identidade da build: versionCode 169 · versionName '1.2.6'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono: ADR-001 P1/P2 + ADR-004 P1 (a lista da FASE A/B).
> Fase fechada: aguarda CONTINUAR do dono (STATE.md §3).

## §1 O que foi feito (código de produto)

**1. O componente `Collider` (A.1)** — `components/Collider.h` (novo):
- Formas: **caixa (AABB local), esfera, cápsula, OBB** — as 4 de
  `physics/Shapes.h`; parâmetros LOCAIS (o MESMO contrato do BodyComp).
- **Vários por TIC**: a lista `shapes` (o ComponentStore é 1-por-tipo —
  o "vários" vive DENTRO do componente).
- Por forma: `center/halfExtents/radius/halfHeight/rot` + **`trigger`**
  (overlap SEM resposta física) + **`mask`** (u8, camadas, default 0xFF).
- O BodyComp **passa a usar os colisores do TIC**: com Collider, o 1.º
  SÓLIDO é a forma do corpo; os sólidos EXTRA são alvos estáticos (o
  skip por owner do `moveBody` protege o self); triggers NUNCA entram
  na resposta física. **TICs SÓ com Collider** (sem BodyComp) = alvos
  estáticos + triggers.
- **Migração byte-compat**: sem Collider, o caminho de sempre (o loader
  NÃO cria Collider implícito — duplicaria a forma; o pin dos defaults
  fora do ficheiro + o round-trip `dump == dump(load(dump))`).
- A derivação local→mundo é **PÚBLICA e ÚNICA**
  (`PhysicsSystem::deriveBody/shapeBody`) — o raycast deriva IGUAL à
  física.

**2. A restituição (A.2)** — `BodyComp.restitution` 0..1 (default 0 =
o de sempre, byte a byte; serializado "rest" SÓ quando != 0): no
contacto, reflete a componente normal da VELOCIDADE × (1+e) — **só
acima de `kRestitutionMinSpeed` (1 u/s)**: abaixo o corpo assenta
(**anti-jitter** — a bola para em vez de tremer).

**3. Os triggers e os EVENTOS (A.3)** — a pass de overlap (depois do
movimento): enter/exit por **diferença de conjunto** (o tick anterior
vive no `trigOverlaps` do BodyComp do mover; Handles, não nomes). Os
eventos chegam à V.ONI como **FUNÇÕES** (o registo central, entradas
NO FIM — a bijeção do prefixMatch do R-013):
- `hit(alvo?)` / `entered(alvo?)` / `exited(alvo?)` → Bool: houve
  evento NOVO do TIC dono do script (a leitura **CONSOME**; o filtro
  por nome não consome o pendente de outro);
- o uso idiomático é o `when(hit("moeda")) { ... }` (o condicional da
  linguagem — **NÃO existe `if`**, spec §6; os exemplos do registo
  ensinam a forma certa).
- O evento regista-se **no corpo que se move** (o mover); o alvo
  estático não recebe (documentado).

**4. O raycast (A.4)** — `raycast(x,y,z, dx,dy,dz, dist?, máscara?)` →
o NOME do TIC SÓLIDO mais próximo ao longo do raio ("" = nada; dist
default 20; máscara Int 0..255 filtra os colliders). Deriva IGUAL à
física (a fonte única §1); triggers nunca respondem ao raio.

**5. Os factores de material por TIC (A.6)** — `MeshRenderer`:
`metalFactor/roughFactor` (-1 = mantém o do .gmesh) + `emissFactor[3]`
+ o gate `matFactorsOn` (senão o (0,0,0) — um legítimo «desligar o
glow» — seria indistinguível do OFF). Aplicados ao **DrawProps** nos 4
sítios de composição do BlockMesh (`applyMatf`); **TICs com factores
SAEM do batch de instancing** (a fusão é por assinatura de material —
o override é do TIC). Inspector: `metal/rough/emissive/marfOn` +
serializer "matf" (só quando ligado). **NOTA honesta**: o FS de hoje
amostra o EMISSIVE (o setProps faz upload do uniform); o
metallic/roughness VIAJA no DrawProps mas o lit por blocos ainda não o
consome («sem shader novo» é a regra desta fase — o lit PBR completo é
fase futura, ADR-005).

**6. O 2.º botão «acao2» (B.8)** — `TouchControls`: `btn2RelX/RelY`
(-1 = default derivado: à ESQUERDA do jump), `btn2Size` + cor própria;
a MESMA máquina de slots (`ownsSlot`/`btn2Slot_`); `action("acao2")`;
desenhado no EditorUi com o rótulo «ACAO2»; serializado SÓ quando !=
default. **Acesso à V.ONI**: as props RTTI `acao` (o jump) e `acao2`
(`Search.tic.acao2` — leitura do estado do botão).

**7. O ADR-011 (A.7)** — `docs/adr/ADR-011-vento-perfis.md` (só
desenho, NADA implementado): o `WindTIC` como CAMPO consultável
(`windAt(pos, t)` — rajada + value-noise determinístico) + os perfis
de física por tipo (folha/árvore/corda/bola/água) — **o capim só
depois** (a regra do dono).

## §2 O que ficou ADIADO (com o motivo — nada escondido)

- **O gizmo de edição dos colisores na viewport** (o pedido dizia
  «editáveis no Inspector E por gizmo»): o gizmo de hoje é de
  TRANSFORM de TIC; um modo de arrasto de sub-formas é uma superfície
  nova de interação (risco médio-alto de UI). A edição no Inspector
  cobre a função. Fase futura no ADR-001.
- **O teste c33_virtual dos 3 toques simultâneos**: o c33_virtual é um
  harness de replay de 11k linhas SEM feed de toques direto — escrever
  às cegas (a sandbox não tem cmake — não compilo o alvo localmente)
  arrisca o CI inteiro. O cenário está aferrado no `test_joystick`
  (host: os 3 slots ao mesmo tempo, ownsSlot, soltar um não larga o
  outro) — o C33 físico decide o resto.
- **InputText (B.9)**: precisa do IME (a máquina do editor de
  script) + modelo de foco na UiRuntime + teclado nos 800×360 dp —
  superfície nova de UI; a regra «só se couber com baixo risco» diz
  ADIAR (o pedido permite: «senão, regista como adiado com motivo»).

## §3 Os pins novos (17)

`tests/test_physics.cpp` (7): `collider_estatico_bloca_e_gera_hit` ·
`collider_substitui_a_forma_do_corpo` · `restituicao_bola_quica_e_assenta`
· `restituicao_zero_nunca_quica` · `trigger_deixa_passar_e_gera_enter_exit`
· `fase_a_serializer_roundtrip_dos_novos_campos` ·
`fase_a_serializer_defaults_ficam_fora_do_ficheiro`.
`tests/test_voni.cpp` (5): `hit_evento_chega_e_consome_1x` ·
`hit_filtro_nome_o_posto_nao_consome` · `entered_exited_as_outras_duas_faces`
· `raycast_funcao_devolve_o_nome` · `raycast_erros_que_ensinam`.
`tests/test_wiring092.cpp` (2): `motor_hit_da_fisica_ao_script` ·
`motor_raycast_do_script_acha_a_parede`.
`tests/test_joystick.cpp` (2): `segundo_botao_tres_toques_simultaneos` ·
`segundo_botao_layout_default_e_campos_proprios`.
`tests/test_components.cpp` (1): o id do registry
`find("Collider") == 19` (SEMPRE NO FIM — os ids intactos).
+ **a tabela R-078 alargada** (Collider/BodyComp.rest/MeshRenderer
matf/TouchControls btn2) e a referência pública REGENERADA (+72 linhas).

## §4 A caça (os bugs apanhados pelos pins, passo a passo)

1. `BodyComp.h` usava `std::string` sem `<string>` (o header novo dos
   eventos) — a cura: os includes explícitos.
2. `using vv::phys::length` (não existe — é `vv::length`) + as
   definições-membro `deriveBody/shapeBody` ficaram DENTRO do namespace
   anónimo do PhysicsSystem.cpp (ILEGAL para membros) — reorganizadas
   para fora (os helpers dentro).
3. A especialização `storageOf<ColliderComp>` em falta (linker) —
   acrescentada ao bloco de especializações do ComponentStore.h.
4. **A LIÇÃO da linguagem**: os meus 1.ºs pins usavam `if (hit())` —
   **a V.ONI NÃO TEM `if`** (spec §6: nunca; o condicional é o
   `when(cond)`) e `v++nome` NÃO é exportado (só `v++@+nome`); e
   `raycast(...)` NU é um COMANDO (a lista fechada) — a expressão vive
   numa ATRIBUIÇÃO. Tudo corrigido com a forma idiomática (when + @+);
   os exemplos do registo corrigidos para `when(hit("moeda")) {...}`.
5. O pin do trigger falhava por DUAS causas minhas de TESTE: a bola
   pousava no chão → grounded → o damping matava a velocidade z
   (nunca chegava à zona) — a cura: gravidade 0 (flutua através); e o
   timing de entrada (z<2.3, não z<3).

## §5 A validação (evidências reais)

- **Baseline da 1.2.5** (o estado de partida): `test_core` completo =
  1399 OK + 1 falha AMBIENTAL (R-039 ENOSPC) + a flake conhecida do
  streaming (§0/§7 do STATE.md — pré-existente, documentada).
- **Pós-mudança**: ver a tabela final no `IMPLEMENTATION_STATUS.md`
  (a run `full_run_126` — a suite COMPLETA sem GONI_SKIP).
- Gates locais: ver o `IMPLEMENTATION_STATUS.md` (a lista com o
  resultado de cada um).
- **NÃO corrido aqui**: build Gradle/Kotlin (sem Android SDK — o
  `check_main.sh` cobre a sintaxe C++ dos TUs device-only), alvo
  `c33_virtual` (exige cmake; corre no CI), goldens no device, o C33
  físico. **Zero desempenho afirmado sem medição.**

## §6 Limitações declaradas

- O destroy/restituição/eventos são testados no HOST (determinísticos);
  o C33 físico não foi tocado (a lista §7 do relatório final manda).
- O metallic/roughness VIAJA no DrawProps mas o lit por blocos não o
  consome ainda (sem shader novo — regra da fase); o EMISSIVE tem
  efeito (o uniform existe e o setProps faz upload).
- Os eventos regista-se no MOVER; alvos estáticos não recebem hit().
- Re-arm do `when` não existe: eventos repetidos do MESMO nome pedem
  N blocos `when` (um por fonte) — decisão futura da linguagem.
- O Inspector da bridge edita a 1.ª forma do Collider (as extra são
  do serializer/cena; o gizmo é fase futura — §2).

## §7 Ficheiros mexidos

Produto: `components/Collider.h` (NOVO) · `components/BodyComp.h` ·
`components/TouchControls.{h,cpp}` · `components/MeshRenderer.h` ·
`core/ComponentStore.{h,cpp}` · `core/SceneSerializer.cpp` ·
`physics/PhysicsSystem.{h,cpp}` · `voni/Voni.h` ·
`voni/VoniEngineHost.{h,cpp}` · `voni/VoniVm.cpp` ·
`voni/VoniRegistry.cpp` · `render/BlockMesh.{h,cpp}` ·
`ui/EditorUi.cpp` · `editor-bridge/EditorBridge.cpp` ·
`platform/main.cpp` · `app/build.gradle` (vc 169/1.2.6).
Testes: `test_physics.cpp` · `test_voni.cpp` · `test_wiring092.cpp` ·
`test_joystick.cpp` · `test_components.cpp`.
Docs/meta: `docs/adr/ADR-011-vento-perfis.md` (NOVO) ·
`VONI_referencia.md` + `llms-full.txt` (regeneradas) · `STATE.md`
(299 linhas) · `CHANGELOG.md` · `CODEMAP.md` (399) ·
`scripts/check_inspector_props.py` (a tabela R-078) · este relatório ·
`IMPLEMENTATION_STATUS.md`.

## §8 A caça do CI (a run 47216095682 do 1.º push — e as curas)

O 1.º push (commit 38d27ec) ficou VERMELHO no job «Testes do core»
por DUAS causas (o c33_virtual ficou VERDE):
1. **GLYPH-SOURCE (R-008) — MEU**: 8 literais «acao2» sem acento. A
   cura: os RÓTULOS de UI acentuados («ação2 x/y/tamanho» na bridge —
   os propIds `btn2x/...` não mudam) + o identificador
   `action("acao2")`/props `acao/acao2` mantidos SEM acento — é o NOME
   DE API pedido pelo dono; o gate ganhou a isenção DOCUMENTADA (o
   MESMO precedente do «Audio NÃO está na lista — é identificador»).
2. **[CRASH sinal 11 no `safstream_saf_importa_city_em_blocos_pelo_fd_
   do_bridge`]**: a CORRIDA LATENTE do corte paralelo — DOCUMENTADA
   como ABERTA (STATE.md §0/§7 «o residual ≥7 workers segue ABERTO —
   pré-existente na base»; o workflow tem o passo TSAN §4.1
   continue-on-error por causa DELA). A MESMA família flakou duas
   vezes nas minhas runs locais (`regress_streaming_paralelo`, 3/3
   verde isolado na 1.2.5). O meu diff NÃO toca o caminho
   (streaming/SAF/GmeshV3Stream: zero ficheiros). O re-push corre de
   novo — se voltar a flakar, fica registado aqui com a data.
