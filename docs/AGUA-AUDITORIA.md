# AGUA-AUDITORIA.md — auditoria da água (TIC Água) — pedido do dono

> Pedido: auditar água com o quadro «TIC Água: plano/área, ondas
> (Gerstner), normais animadas, Fresnel, reflexo/refracção com custo
> controlado, espuma nas margens, profundidade e cor, flutuação de
> objectos. Três níveis (simples, normal, realista) ligados ao sistema
> de qualidade existente.» DOCUMENTO APENAS — nenhum código tocado; a
> implementação só arranca com confirmação (regra §5 do STATE.md).
>
> Base verificada: commit `1a887b9` (ILLUSION 1.2.2, vc 159, branch
> `flegen-script-game-core`). Device alvo: Realme C33 (1600×720 px,
> 800×360 dp, landscape, Android 13, GPU PowerVR GE8320, GLES 3.0).
> Methodology: greps amplos na árvore inteira + leitura dos módulos
> citados; tudo o que é custo futuro está marcado como ESTIMATIVA a
> medir (o bench R-017 e o raster_z2 são os instrumentos — os números
> só valem no C33 físico).

## §0 O estado real: NÃO existe água na engine (prova)

Greps amplos sobre `app/src/main/cpp`, `tests/` e docs por
`água|water|Gerstner|Fresnel|refra|espuma|foam|buoyancy|flutua` devolvem
exatamente três famílias de casas, nenhuma é água de cena:

1. «marca de água» (watermark) em comentários do streaming
   (`app/src/main/cpp/assets/GmeshV3Stream.cpp:352,408`);
2. a FRESNEL do vidro da UI — o efeito de borda dos painéis do editor
   (`app/src/main/cpp/ui/UiContext.cpp:953,1017`) — é UI 2D, não cena;
3. nomes de ficheiros de relatórios sem conteúdo de água.

E o circuito completo confirma por ausência: não há TIC/material/shader
de água, não há primitiva de plano (a migração 0.8.10 REMOVEU as
primitivas «cilindro/cone/plano/triangulo/torus/capsula» — carregam
como cube com aviso, `app/src/main/cpp/render/Primitives.h:10-11`;
só existem `esfera` e `box`), não há força de flutuação no
PhysicsSystem, não há render target de cena para reflexo/refracção.
**Veredicto: a especificação do dono é 100% trabalho novo; o que
existe é a BASE sobre a qual ela se constrói (§1).**

## §1 A base existente que a água reusa (tudo com ficheiro:linha)

| Base | Onde | Para que serve na água |
|---|---|---|
| Material transparente (alphaMode BLEND + alphaCutoff, depthMask false) e ordenação de blend longe→perto por z de NDC | 0.11-M (`docs/RELATORIO-0.11-M-MATERIAIS.md`; draw em dois passes) | a água transparente ENCAIXA no passe de blend existente sem novo pipeline |
| Vertex shader com deslocamento temporal (`uWind * localTime`) | clima 0.12-Y-F2 (RELATORIO-0.12-Y-F2-WEATHER.md) | a precedência de ondas no VS já existe como padrão |
| Céu procedural com sol fixo bit-a-bit (kSunDirDefault) + uThunderFlash + highp forçado | 0.12-W-1 + o achado GPU P0 (int/uint MEDIUMP no FS nunca desenhava no GPU real) | o reflexo BARATO (nível simples/normal) lê a cor do céu+sol na fórmula — zero render targets; a lição P0 é um RISCO direto em shaders de água (contagens int no FS) |
| PBR com os 4 factors + slots do glTF | 0.12-Y-C | baseColor/metálico/rugosidade parametrizam a superfície |
| Mesh por blocos + frustum cull por bloco + LOD por distância + impostor | 0.10-M PASSO 4 + 0.11-T 3.5a | um plano de água grande culle/LODa como qualquer mesh (o impostor NUNCA em TIC com bandeira nova — decisão futura) |
| FBO básico single-sample com blit | `app/src/main/cpp/render/ViewportFbo.h` (SÓ para o scaling do viewport Compose) | prova que a casa já manipula FBO — mas NÃO há RT de cena POR FRAME: reflexo/refracção realista é infraestrutura nova (L) |
| PhysicsSystem: esfera/caixa/cápsula, gravidade 18 u/s², grounded, damping; `enabled` só em Play | `app/src/main/cpp/physics/PhysicsSystem.h:47-86` | a flutuação é uma força no tick — o corpo já existe; falta a altura da água e o gancho |
| BodyComp (corpo do TIC) | `app/src/main/cpp/components/BodyComp.h` | o objeto que flutua precisa de corpo — e HOJE não é editável no Inspector (a falta dos colisores editáveis que o dono já declarou) |
| Partículas + WindTIC + presets de clima | 0.12-Y-F1/F2 | respingo/chuva na superfície ficam para depois (o clima já CONFIGURA emissores) |
| DrawStats (a ÚNICA fonte dos números de render) | `app/src/main/cpp/render/DrawStats.h` | o custo da água aparece no HUD «FPS · TICs · bl n/m» e no bench |
| Perfil de texturas por projeto texPerfil 0/1/2 (sem redução/equilibrado/agressiva) com override por asset | 0.10-M PASSO 5A (settings.goni) | o GANCHO real de qualidade que existe hoje (§5) |
| Bench (R-017) + golden images (F5, R-074) + raster_z2 (píxeis lidos no hospedeiro) | 0.12-Z2 | a PROVA de custo e de imagem: medir antes de prometer, goldens re-baselinadas |
| Settings «Qualidade · em breve» e «não tem um controlo de qualidade global» | `app/src/main/java/vv/goni/settings/SettingsPage.kt:169,180` | A VERDADE sobre «o sistema de qualidade existente»: só há o perfil de TEXTURAS e a adaptação do alcance da câmara — um controlo global de qualidade NÃO existe (decisão do dono, §5) |

## §2 A tabela da auditoria (item da spec × estado × base × nível mínimo)

| Item da spec | Estado | Base que reusa | Onde entra primeiro |
|---|---|---|---|
| Plano/área | falta (não há primitiva plano) | Primitives + Material + blocos | nível SIMPLES: box achatado como TIC Água; o PLANO como primitiva nova é a cura limpa (M) |
| Ondas (Gerstner) | falta | padrão uWind×tempo do VS | SIMPLES: 2 ondas seno no VS; NORMAL: Gerstner 3-4 ondas; REALISTA: Gerstner com choppy + deriva |
| Normais animadas | falta | PBR (slot normal do glTF existe como textura estática) | SIMPLES: derivada analítica das ondas; NORMAL: derivada Gerstner + normal map .gtext a deslocar; REALISTA: + camada de detalhe |
| Fresnel | falta na cena (a única Fresnel do repo é da UI de vidro) | céu+sol do SkyRenderer | SIMPLES: aproximação de 2 termos (custo ~zero); REALISTA: com RT |
| Reflexo/refracção com custo controlado | falta | ViewportFbo (padrão de FBO) | SIMPLES/NORMAL: céu+sol na fórmula (ZERO RT); REALISTA: RT à meia-resolução com 1 passe extra culled — INFRA NOVA (L), custo MEDIDO no C33 antes de aceitar (bench R-17 + DrawStats); em GPU tiled (GE8320) o passe extra é o risco maior — meia-res e culling duro são obrigatórios |
| Espuma nas margens | falta | — | SIMPLES: bandas por crista de onda; margem REAL precisa comparar o depth (infra nova de depth texture — não existe) OU máscara pintada por projeto (decisão §6) |
| Profundidade e cor | falta | alphaMode BLEND | SIMPLES: cor fixa + alpha por distância; NORMAL: cor por «profundidade» falsa (alpha por distância da câmara); REALISTA: fog/absorção por depth real (depende da infra de depth) |
| Flutuação de objectos | falta | PhysicsSystem + A MESMA fórmula de onda em CPU | a cura é o §4: a função de onda vive NUMA casa só (C++) e o VS consome a MESMA fórmula — física e visual nunca divergem |

## §3 Os três níveis (o que cada um INCLUI e o que NÃO inclui)

| Nível | Inclui | NÃO inclui (honestidade) | Infra nova |
|---|---|---|---|
| **SIMPLES** | TIC Água (box achatado/plano) + material transparente + cor + 2 ondas seno no VS + normais por derivada + Fresnel barato com céu+sol + flutuação CPU (§4) + bandas de espuma por crista | sem RT, sem depth real, sem refração verdadeira, sem espuma de margem real | primitiva plano (ou box), o comando no registo e o gancho no tick |
| **NORMAL** | tudo do SIMPLES com Gerstner 3-4 ondas + normal map animado + Fresnel com sol (specular na direção do sol) + cor por distância | sem reflexo de OBJETOS (só céu/sol), sem depth real | a função Gerstner partilhada CPU/GPU |
| **REALISTA** | tudo do NORMAL + reflexo PLANO por RT à meia-res (1 passe extra culled) + refracção por RT + espuma por depth + absorção/por profundidade real | sem oceano infinito, sem caustics, sem interação objeto-água avançada (salpicos) | RT de cena por frame (color+depth) — o L da casa; CUSTO MEDIDO ANTES no C33 |

Regra transversal dos três níveis: o nível escolhe-se POR PROJETO no
settings.goni (§5), o .goni transporta (compat: campo novo OPCIONAL
com default — regra §4 do STATE.md), e cada nível é UMA sub-fase com
pins + goldens re-baselinadas + a mutação vermelho→verde.

## §4 A flutuação (o desenho concreto, para valer como proposta)

1. A MESMA fórmula de onda vive em C++ (uma casa só, ex.: um módulo
   de água no core) e o VS consome os MESMOS parâmetros — a física e o
   visual nunca divergem (o padrão da casa: fonte única, como o
   DrawStats e o registo VONI).
2. A TIC Água expõe `alturaNoPonto(x, z)` ao Host (o script e a física
   leem por ali — é a query de altura que a Fase B §6 pede).
3. No tick da física (só em Play — `enabled`), para corpo com corpo
   dentro da área da água: profundidade = alturaNoPonto − pos.y do
   corpo; empuxo proporcional à submersão + damping vertical + uma
   fração de arrasto horizontal (ESTIMATIVA de constantes a calibrar
   no C33 com o bench — nada de números inventados).
4. O corpo que flutua é o BodyComp — e a sua EDIÇÃO no Inspector é
   exatamente o sistema de colisores editáveis que o dono declarou não
   existir: a flutuação SEM colisores editáveis funciona com o corpo
   default do TIC, mas o jogo fino precisa da campanha de colisores.

## §5 Qualidade: o que «ligado ao sistema de qualidade existente» significa HOJE

- O sistema de qualidade real que existe é o PERFIL DE TEXTURAS
  (texPerfil 0/1/2 no settings.goni, override por asset — 0.10-M 5A)
  e a adaptação do alcance da câmara à cena.
- A página Settings diz literalmente «Qualidade · em breve» e «não
  tem um controlo de qualidade global» (SettingsPage.kt:169,180) —
  NÃO há um interruptor global para onde ligar os níveis de água.
- **Proposta (decisão do dono):** campo `aguaNivel=0/1/2` OPCIONAL no
  settings.goni (default 1 = normal — compat garantida), editável no
  Inspector da TIC Água com override por TIC, e UM segundo passo
  opcional: um controlo global de qualidade na Settings que mapeie
  texPerfil + aguaNivel + LOD juntos. O auto-degrau por FPS (medir
  com o bench; baixar o nível se o FPS caia) fica REGISTADO como
  ideia a validar — nunca automático sem o dono ver os números.

## §6 Riscos específicos do C33 (GE8320, 1600×720)

1. **GPU tiled:** um passe extra de cena (RT) quebra o binning — em
   meia-resolução com culling duro é viável, mas o número só vale
   medido no device (o mesmo princípio do A-4: medir antes de
   construir). O nível REALISTA não se declara pronto sem a medição.
2. **A lição P0 dos shaders:** int/uint MEDIUMP no FS nunca desenharam
   no GPU real (0.12-W-1) — qualquer shader de água nasce com highp
   nas contagens e goldens re-baselinadas no raster real.
3. **Ordenação de transparência:** a água é transparente e pode
   coexistir com BLEND do 0.11-M — a ordem longe→perto já existe; a
   água entra como mais um item do passe, com a NORMA de não abrir
   exceções à ordem.
4. **Depth texture:** o repo não lê depth hoje — espuma de margem real
   e absorção por profundidade REAL dependem dessa infraestrutura
   nova (por isso a §3 marca as curas alternativas por máscara).
5. **Primitiva plano:** sem ela, «plano/área» nasce como box achatado
   (funciona para o nível SIMPLES; o plano novo é a cura limpa e é
   compat — campos novos opcionais).

## §7 Classificação das faltas da água (classe, esforço, dependências)

| Item | Classe | Esforço | Dependências |
|---|---|---|---|
| TIC Água + material transparente + cor + plano/área | essencial | M | primitiva plano (ou box na fase 1) |
| Ondas SIMPLES (2 seno) + normais por derivada | essencial | S/M | TIC Água |
| Fresnel barato (céu+sol) | essencial | S | ondas |
| Flutuação (fórmula CPU partilhada + gancho no tick) | essencial | M | ondas + BodyComp (edição fina = colisores editáveis, fora deste pedido) |
| Gerstner NORMAL + normal map animado | importante | M | função partilhada CPU/GPU |
| Espuma por crista / máscara | importante | S/M | ondas |
| Cor por distância (profundidade falsa) | importante | S | material |
| RT reflexo+refracção REALISTA (meia-res) | importante | L | infra RT nova; custo MEDIDO no C33 antes |
| Espuma por depth + absorção por depth | opcional | M/L | infra de depth texture |
| Auto-degrau por FPS | opcional | S/M | bench + decisão do dono |
| Plano como primitiva nova | importante | S/M | compat (campos opcionais) |

## §8 Ordem de implementação proposta (aguarda confirmação)

1. **TIC Água SIMPLES** — plano (ou box achatado) + material
   transparente + cor + 2 ondas seno + normais derivadas + Fresnel
   céu+sol + espuma por crista. Justificação: fecha o ciclo visual
   com ZERO infra nova, usa o passe de blend e o padrão uWind que
   existem, e é o mínimo jogável no C33.
2. **Flutuação** — a fórmula partilhada CPU/GPU + `alturaNoPonto` +
   o gancho no tick. Justificação: é o que transforma a água em
   jogabilidade (o objecto boia), reusa o PhysicsSystem e é o
   pré-requisito honesto de tudo o que vem depois (espuma de margem,
   raycast de superfície).
3. **Gerstner NORMAL** — 3-4 ondas + normal map animado + Fresnel com
   sol + cor por distância. Justificação: sub-fase de shader com
   goldens — o salto visual sem RT.
4. **Medição do custo RT no C33** — uma sub-fase SÓ de medição (bench
   + DrawStats + o dono no device) que decide se o REALISTA entra e
   com que resolução. Justificação: o princípio da casa (medir antes
   de construir) e o risco tiled do GE8320.
5. **REALISTA** — RT meia-res reflexo+refracção, se e como a medição
   autorizar; espuma/depth conforme a infra de depth texture.
6. **Níveis no settings + override por TIC** — `aguaNivel` opcional +
   Inspector + (se o dono quiser) o controlo global na Settings.

Cada passo: UM commit, pins + sentinelas, goldens re-baselinadas,
STATE.md no mesmo commit (regra §6), CI verde, screenshot do C33 do
dono antes de «concluído».

## §9 O que este documento NÃO é

- Não é implementação — nenhum ficheiro de render/física foi tocado.
- Não contém números de custo: todas as medições de FPS/tempo ficam
  para o C33 físico com o bench (R-017) e o DrawStats; as estimativas
  aqui são QUALITATIVAS (qual custo é maior que qual) e estão
  marcadas.
- Não decide o controlo global de qualidade (SettingsPage diz «em
  breve» — é uma decisão do dono que este documento não toma).
