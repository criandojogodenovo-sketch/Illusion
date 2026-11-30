# SCRIPT-EXEMPLOS-C33.md — o que correr no Realme C33 (Tarefa 2)

> Pedido do dono: indicar quais dos 18 exemplos correr no telemóvel
> (mínimo: um com `allmoments`, um que cria e destrói um TIC, um com
> input por toque), com o resultado esperado de cada.
>
> **Prova honesta primeiro:** os 18 scripts de referência da Fase A
> NÃO estão no remoto (a branch e os docs da Fase A não existem — ver
> `docs/SCRIPT-NOME-INVENTARIO.md §0`; a árvore não tem NENHUM
> ficheiro `.voni`). Em vez de fingir uma seleção, este documento
> entrega 6 scripts NOVOS, escritos apenas com entradas do registo
> central da linguagem (`VONI_referencia.md`, gerada de
> `app/src/main/cpp/voni/VoniRegistry.cpp` no commit `1a887b9`,
> ILLUSION 1.2.2 vc 159). Cada comando abaixo está no registo; nada
> aqui usa sintaxe fora dele.
>
> Base do device: Realme C33, 1600×720 px, 800×360 dp, landscape,
> Android 13, arm64-v8a, GPU PowerVR GE8320.

## §0 Como instalar e correr (passos no C33)

1. Instalar o APK assinado do CI (a regra da casa é o APK SEMPRE o
   artefacto assinado do CI — STATE.md §4; o pedido de «APK de debug»
   ficou a dever-se a essa regra: o CI publica
   `goni-vv-1.2.2-release-signed`, que é o que vai para o device).
2. Criar/abrir um projeto novo (a cena pode ficar vazia; cada exemplo
   indica os TICs que precisa).
3. No painel de Assets → Elegen Script → «Novo»: nomear (ex.:
   `pulso.voni`), colar o script, guardar.
4. Anexar o script ao TIC indicado em cada exemplo (componente
   script).
5. Entrar em PLAY (os relógios e o camdrag correm em Play; a física
   também só avança em Play).
6. Ler o resultado: as linhas do `View P` saem no log com o prefixo
   `voni:` (a consola do editor / o engine.log). O HUD da barra
   inferior mostra «N FPS · N TICs» (ui/BottomPanel.cpp:293) — os
   contadores de TICs são a prova visual do spawn.

## §1 E1 «pulso» — allmoments e o passo fixo (MÍNIMO 1 de 3)

Prova: `allmoments` corre por passo fixo de simulação (Time.cpp
acumulador + `maxStepsPerFrame`; o voni tick corre no passo fixo por
main.cpp), `Deltatime.Increment` soma dt real, e o `every` não tem
drift (carrega o resto para o ciclo seguinte). É também a sonda de
regressão da classe de crash conhecida no C33 («%d com Float»: o `View
P` universal imprime Num por um caminho de formatação próprio — se
rebentar, é essa classe de bug).

Anexar a: qualquer TIC (ex.: um box ao centro).

```
v++tempo=0
v++pulsos=0

central main {
  allmoments {
    Deltatime.Increment(tempo, 1)
    every(1) {
      pulsos+=1
      View P tempo
      View P pulsos
    }
  }
}
```

**Resultado esperado:** um par de linhas `voni:` por segundo (tempo e
pulsos). Após ~10 s de Play: `tempo ≈ pulsos` (±0,2 de margem) e
`pulsos = 10` (11 com o pulso do arranque). A taxa NÃO depende do FPS:
a 30 ou 60 fps a contagem por segundo é a mesma — é essa a prova do
passo fixo. Se `tempo` crescer mais depressa que os segundos reais (ou
pular), o `every`/dt está com drift — falha.

## §2 E2 «população» — criar e (por agora) esconder um TIC (MÍNIMO 2 de 3)

Prova: `spawn` cria TICs reais em runtime (nomes únicos, active/visible,
HUD conta), propriedades por pontos escrevem em handles (`visible`),
e `Explode.TIC.et` esconde o TIC dono.

**Prova honesta que limita este exemplo:** a V.ONI desta árvore NÃO
tem `destroy` (grep em `app/src/main/cpp/voni/` = zero casas; o
briefing afirmava «destroy() é uma função» — NÃO verificado no
remoto; o que existe é `Explode.TIC.et`, que esconde o dono). O
«destruir» deste exemplo é `visible=false` num handle; a falta de um
destroy real está registada como essencial na Fase B. O HUD conta
TICs pelo conjunto vivo — a contagem não baixa com `visible=false`;
a prova visual é o objeto sair do viewport.

Anexar a: qualquer TIC (ex.: um box em (0, 0, 0)); a cena pode estar
só com ele.

```
v#caixa1:TIC=spawn("box", 0, 1.5, -3)
v#caixa2:TIC=spawn("box", 2, 1.5, -3)
v#caixa3:TIC=spawn("box", -2, 1.5, -3)

central main {
  on moment {
    View P caixa1
    View P caixa2
    View P caixa3
  }
  allmoments {
    after(3) {
      caixa3.visible=false
      View P "caixa3 escondida"
    }
    after(5) {
      caixa3.visible=true
      View P "caixa3 de volta"
    }
  }
}
```

**Resultado esperado:** ao entrar em Play, 3 boxes surgem nas posições
(0/2/−2, 1.5, −3) e o HUD sobe de N para N+3 TICs; o log tem 3 linhas
com os nomes únicos criados (padrão `base.001` do spawn). Aos 3 s a
caixa da esquerda desaparece do viewport («caixa3 escondida»); aos 5 s
volta («caixa3 de volta»). Nenhum crash ao fim de 30 s.

## §3 E3 «câmara de toque» — input por toque (MÍNIMO 3 de 3)

Prova: o caminho de toque do C33 alimenta o camdrag por script. Prova
honesto: o input por toque ACESSÍVEL AO SCRIPT hoje é o `camdrag` (o
arrasto do dedo — yaw 360°, pitch −20..70, «só lê o que os controlos
de toque não reclamaram», só em Play). O joystick/botão do
`TouchControls` alimenta a física (Character), não é lido por script —
falta registada na Fase B.

Cena: TIC «jogador» (um box) com ESTE script; um TIC «camera» com a
câmara. Entrar em Play.

```
linker(camera)to(jogador)=RF(cam)

tyker(camera_jogo){ find(cam) camrig(8, 3, 6) camdrag(0.3) limit(3, 12) }
```

**Resultado esperado:** a câmara assenta a ~8 unidades do jogador a
altura 3 e olha para ele; arrastar o dedo NO VIEWPORT roda a câmara
(yaw contínuo; pitch travado em −20..70 — a tentativa de passar dos
limites «gruda»); a distância nunca sai de 3..12 (arrasto com duas
vias de zoom clampado pelo limit); tocar nos painéis do editor
(hierarquia/inspector) NÃO roda a câmara — o camdrag só consome o que
os controlos de toque não reclamaram. Se a câmara rodar com toques
fora do viewport, é a classe de bug do claim de toque — falha.

## §4 E4 «relógios» — after/when/every (extra)

Prova: os três relógios do registo no mesmo script — `after` dispara
1×, `when` é edge (1× na 1.ª frame verdadeira, mesmo com a condição a
continuar verdadeira), `every` repete.

Anexar a: qualquer TIC.

```
v#vida:Int=100

central main {
  allmoments {
    after(2) { View P "portao aberto (2s)" }
    after(4) { vida=0 }
    when(vida <= 0) { View P "fim" }
    every(1) { View P "pulso" }
  }
}
```

**Resultado esperado:** «pulso» a cada segundo; «portao aberto (2s)»
uma vez aos 2 s; aos 4 s «fim» EXATAMENTE uma vez (a condição continua
verdadeira nos frames seguintes e NÃO repete — é a prova do edge);
os «pulso» continuam depois. Falha se «fim» se repetir a cada frame.

## §5 E5 «decisão e funções» + o erro que ensina (extra)

Prova: `fn` com tipos, `exist/notexist`, `option` com cadeia `and`,
e o comportamento de erro SEM crash (`sqrt` de negativo é erro legível
com linha — nunca aborta a app).

Anexar a: qualquer TIC.

```
fn dobro(n:Num):Num { return n*2 }

v#nivel:Int=2

central main {
  on moment {
    View P dobro(21)
    exist(1 > 2) { View P "impossivel" }
    notexist{ View P "1 nunca passa de 2" }
    option(nivel) {
      and 1(View P "facil") stopand
      and 2(View P "normal") stopand
      notoption{ View P "outro" }
    }
  }
}
```

**Resultado esperado (duas partes):**
1. O script acima corre e loga 3 linhas: `42`, «1 nunca passa de 2»,
   «normal» (o caso 1 e o notoption ficam calados — prova da cadeia).
2. NO SEPARADO, um segundo script com a linha `v++r=sqrt(-1)`: a app
   NÃO crasha; o painel de erros mostra o erro legível com a LINHA da
   origem e o script morre sem levar a cena atrás. Este é o teste de
   resistência do contrato «erros SEMPRE com linha, nunca crash» no
   device físico.

## §6 E6 «seguilo» — linkers e tykers por frame (extra)

Prova: dois linkers para o mesmo RF, dois tykers independentes, os
componentes contínuos `orbit` (90°/s) e `copy` (espelho por frame).

Cena: TIC «alvo» (box), TIC «seguidor» (box pequeno), TIC «espelho»
(box pequeno). Script no «alvo».

```
linker(seguidor)to(alvo)=RF(principal)
linker(espelho)to(alvo)=RF(principal)

tyker(orbita){ find(principal) orbit(3, 90) }
tyker(espelho){ find(principal) copy(escala) }
```

**Resultado esperado:** o «seguidor» orbita o «alvo» num círculo do
plano XZ de raio 3 a 90°/s (volta completa em 4 s); mudar a ESCALA do
«alvo» no Inspector em Play faz o «espelho» acompanhar no frame
seguinte. Falha se um tyker interferir com o outro (os dois coexistem
no mesmo RF).

## §7 A ordem de execução sugerida e a folha de verificação

Ordem: E1 → E2 → E4 → E5 (1.ª parte) → E5 (2.ª parte, o erro) → E3 →
E6. Os três obrigatórios do briefing são E1 (allmoments), E2 (criar/
esconder TIC) e E3 (input por toque).

| # | Script | O que prova | Verde se | Falha se |
|---|---|---|---|---|
| E1 | pulso.voni | allmoments no passo fixo + dt + every sem drift | tempo ≈ pulsos após 10 s, taxa independente do FPS | tempo salta ou drifta |
| E2 | populacao.voni | spawn + handles + visible | +3 TICs no HUD, caixa3 some/volta aos 3/5 s | crash, nomes duplicados ou objeto não volta |
| E3 | camara.voni | caminho de toque → camdrag/camrig/limit | arrasto roda yaw/pitch clamped; painéis não rodam | câmara roda por toque fora do viewport |
| E4 | relogios.voni | after 1× · when edge 1× · every contínuo | «fim» exatamente 1× | «fim» repete |
| E5 | decisao.voni | fn/exist/notexist/option + erro com linha | 42 · cadeia correta · sqrt(−1) sem crash | crash na app ou erro sem linha |
| E6 | seguelo.voni | RFs, 2 tykers, orbit + copy | órbita 90°/s + espelho de escala | tykers interferem |

## §8 O que estes exemplos NÃO cobrem (honestidade)

- **destroy real de TIC** não existe na linguagem desta árvore (só
  spawn/esconder) — falta essencial na Fase B;
- **eventos de colisão** por script não existem (dependem dos
  colisores editáveis — `BodyComp` existe como componente mas não é
  editável no Inspector hoje);
- **áudio por script** não existe (sem comando de som no registo);
- **joystick/botão por script** não existe (o TouchControls alimenta a
  física, não a VM);
- os números do §7 são esperados de comportamento do registo, não de
  sessões no device físico — a tabela do §7 é para o dono preencher
  no C33; NADA aqui está verificado em ecrã real.

## §9 O APK

O APK de teste sai do CI (job `build-release`) e é o
`goni-vv-1.2.2-release-signed` — assinado com a keystore da casa
(secrets VV_*), verificado por apksigner + o gate native_apk_check +
release-identity + verify-entry-symbols. O pedido textual de «APK de
debug» cumpre-se com a EXCEÇÃO documentada da regra da casa (STATE.md
§4: o APK no device é SEMPRE o artefacto assinado do CI); um debug
build local não passaria nos gates e não teria a identidade
build_info/CrashHandler. O pré-lançamento de teste é publicado no
GitHub Releases marcado como pre-release.
