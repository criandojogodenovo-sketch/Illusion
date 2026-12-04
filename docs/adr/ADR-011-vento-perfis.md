# ADR-011 — O vento como CAMPO (WindTIC) e os perfis de física por tipo

- **Estado:** ACEITE · IMPLEMENTADO NA 1.2.8 (RELATORIO-1.2.8.md): o WindTIC é CAMPO (windAt com rajada com fase por lugar + value-noise 3D de 2 oitavas cujo domínio VIAJA com o vento — a leitura física de «com t·noiseSpeed»; módulo nunca negativo) · a MESMA fórmula no VS das partículas (windFieldGL — réplica linha a linha; o uWind morreu como uniform) · os perfis de física (folha/árvore/bola no BodyComp com a tabela kWindProfiles; o arrasto do Rigid converge à velocidade do vento; o balanço do Static na mola subamortecida; Character FORA — o input manda) · a CORDA verlet (RopeComp id 20 + restrições ×24 + «bate» nos sólidos/terreno + render por linha GL_LINES com depth) · o windForce() à V.ONI com o relógio da física (um vento só) · o capim/vegetação (ADR-006) fica para a FASE 2 do dono
- **Data:** 2026-12-03 · **Fontes:** pedido da FASE A.7; `components/WindTIC.h` (o vento global 0.12-Y-F2); ADR-006 (vegetação)

## Contexto

O `WindTIC` existe hoje como vento GLOBAL uniforme: direção + força + active,
lido pelo VS das partículas pelo uniform `uWind` (o clima da 0.12-Y-F2). O
que NÃO existe: o vento como CAMPO ESPACIAL (varia com o lugar e o tempo) e
qualquer efeito do vento na FÍSICA (greps `wind` em physics/ = 0).

## Problema

O dono quer capim/erva a mexer, folhas, cordas e água a ondular com o vento —
cada um destes reage de FORMA DIFERENTE ao mesmo vento. Sem um contrato
único de «ler o vento num ponto» + perfis por tipo, cada sistema inventaria
a sua própria física de vento (a duplicação que a casa proíbe — §4 STATE.md).

## Decisão (o desenho proposto)

1. **O `WindTIC` vira CAMPO consultável** (pergunta: «qual é o vento em
   (x, y, z, t)?»):
   - Campos existentes: `dir` (Vec3 normalizado), `strength` (u/s), `active`.
   - NOVOS: `gustStrength` (rajada máx, u/s), `gustFreq` (Hz), `noiseScale`
     (u — a escala espacial do ruído), `noiseSpeed` (1/s).
   - A FUNÇÃO (pura, GL-free, host-testável — o MESMO sítio de sempre):
     `windAt(const WindTIC&, const Vec3& pos, f32 t) → Vec3`
     = `dir × (strength + rajada + ruído)` onde:
     - rajada = `gustStrength × (0.5 + 0.5·sin(2π·gustFreq·t + fase(pos)))`
       (a fase por lugar evita a rajada «sincronizada» de toda a cena);
     - ruído = value-noise 3D barato (hash inteiro + interpolação trilinear
       de 8 cantos, 2 oitavas) amostrado em `pos·(1/noiseScale)` com
       `t·noiseSpeed` — determinístico, sem dependências.
   - O VS das partículas passa a receber `windAt(pos do vértice)` por
     uniform (o mesmo `uWind` de hoje para compat; o cálculo por vértice
     fica na CPU que o empurra — a versão GLSL do value-noise é fase
     seguinte SE a medição do C33 pedir).
2. **Os PERFIS DE FÍSICA POR TIPO** (a lista do dono): um enum + tabela
   pura `WindProfile` que diz COMO cada corpo reage ao vento:
   | Perfil | Área efetiva | Arrasto | Amortec. own-freq | Massa escala |
   |---|---|---|---|---|
   | `folha` | alta (tudo exposto) | alto | oscila forte | ×0.1 |
   | `árvore` | alta no topo, tronco rígido | médio | oscila suave (sway) | ×1 |
   | `corda` | segmentos (verlet N pontos) | médio | propaga ao longo | ×0.2 |
   | `bola` | π·r² frontal | baixo (rola/desliza) | — | ×1 |
   | `água` | superfície (GERSTNER) | — | onda = vento·tempo | — |
   - O `BodyComp` ganha `windProfile` (u8, default `nenhum` = o vento NUNCA
     afeta a física — byte-compat total).
   - A física aplica: força = `windAt(pos do TIC) × área × arrasto /
     massa` no tick fixo (um vector add por corpo — barato); a oscilação
     (folha/árvore) é uma mola amortecida para o reposo (a honesta: NÃO é
     cada folha — é o CORPO/cluster inteiro a abanar).
   - A corda (verlet) e a água (Gerstner) ficam como FASES PRÓPRIAS — os
     perfis definem o CONTRATO (a assinatura do vento), as malhas vêm depois.
3. **O capim** (ADR-006): emissor de quads cujo VS curva pelo
   `windAt(pos)` com o perfil `folha` — SÓ DEPOIS disto existir e estar
   aferrado por pins (a regra do dono).

## Alternativas

- **Cada sistema lê o WindTIC diretamente à sua maneira:** rejeitado —
  duplicação e incoerência (a folha e o capim a mexer-se diferente com o
  mesmo vento).
- **Ruído em textura 3D (GPU):** adiado — a textura 3D no GE8320 tem custo
  e o value-noise de 2 oitavas na CPU basta para os volumes desta engine.

## Consequências

- **Positivas:** um contrato só (`windAt`) serve partículas, física,
  capim e água; os perfis são DADOS (a tabela é aferrável por pins).
- **Negativas:** o vento afeta a física só quando o perfil é != `nenhum`
  (opt-in por corpo — o default custa ZERO em tick).

## Dependências

`WindTIC` (existe) · o tick fixo da física (ADR-002) · os pins de
determinismo (o value-noise é puro — tabelas de teste).

## Compatibilidade

Campos novos com defaults = o vento de hoje (uniforme, sem rajada, sem
ruído: `gustStrength=0` deixa a fórmula reduzir ao `dir×strength` de
sempre). `windProfile=nenhum` = a física de sempre byte a byte.

## Riscos

- O custo por corpo por tick (um hash + trilinear): medir no CI (bench
  R-017) com 200 corpos com perfil — sem medição, sem promessa.
- A mola amortecida pode tremer no passo fixo de 1/60 se a frequência
  própria for alta — clamp da frequência ao passo (a defesa de sempre).

## Critérios de aceitação (da fase futura que o implementar)

- Pin puro: `windAt` com ruído/rajada ZEROS == o vento global de sempre
  (igualdade exata); com rajada, a envolvente respeita
  `strength..strength+gust`; o noise é determinístico (2 chamadas iguais
  == mesmo valor).
- Pin de física: uma bola `folha` deriva com o vento, uma `bola` quase
  não; `nenhum` não se mexe (byte a byte o tick sem vento).
- Pin do capim (o último): um campo de capim com `WindTIC` ativo curva
  para a direção do vento (golden) e o custo por frame fica dentro do
  orçamento medido no CI.
