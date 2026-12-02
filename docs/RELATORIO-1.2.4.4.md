# RELATORIO-1.2.4.4.md — o travamento do C33: o stress de 200, o detector e o que se corrigiu (só o provado)

**Versão: 1.2.4.4 · versionCode 167** (app/build.gradle:39-40) · base:
`integracao-1.2.4` 3eab36f (a 1.2.4.3/166, já instalada no C33). O dono:
«o editor trava (viewport e/ou UI deixam de reagir) até sair e voltar a
entrar. É intermitente e acontece depois de várias acções, incluindo
criar um TIC Player — não assumir que depende do tipo de TIC. Não
declarar causa sem prova». Este relatório separa **PROVADO** de **NÃO
CONFIRMADO** e corrige SÓ o provado.

## §1 O que o stress de 200 PROVOU (e o bug que apanhou)

O harness (`tests/c33_virtual.cpp`, fase «STRESS DE 200») repete
{criar, apagar, desfazer, refazer, mudar seleção} **200×** com os
presets **PlayerBody3D / DirectionalLight / WorldEnvironment**
misturados (i%3), TODOS pelo caminho REAL da bridge (enqueueCommand →
frameTick → snapshot), com a fiação EXTRAÍDA do android_main
(`installEditorBridgeHost()` — a MESMA Host, zero duplicação). A cada 20
passos: tempo do frame, latência do «toque aceite» (o comando até o
snapshot O REFLETIR), pico da fila da bridge, entradas do undo,
VmRSS e threads. A curva sai no stress-curve.csv (o artefacto do CI) e
na figura `stress-1.2.4.4-curva.png`.

**A 1.ª run ficou VERMELHA com um bug REAL e determinístico**:
`refazer=0` (de 200). PROVADO em código: o push do apagar grava
(before=TIC, after=VAZIO); o **redo** aplicava o lado VAZIO pelo
`restoreTic`, caía na «re-criação» (`scene.get(current)` morto →
`find("")` → `scene.create("")`) e **nascia um TIC ZUMBI "" por ciclo
criar→apagar→desfazer→refazer** — o apagado nunca voltava a morrer
(UndoStack.cpp: `redo` restaurava o vazio; o handle re-criado pelo undo
estava só na cena, nunca na op). **O mecanismo alimenta o teu sintoma**:
cada ciclo enche a cena de vazios → o JSON do snapshot (a 10 Hz) e a
hierarquia crescem sem o dono criar nada → tudo abranda até SAIR E
VOLTAR A ENTRAR (que limpa os zumbis) — o perfil exato do «colar»
intermitente, independente do tipo de TIC (o ciclo funciona com
Player, luz e WorldEnvironment). NÃO CONFIRMADO no device: que ESTE era
o único motor do teu travamento — o detector (§3) + o `stats.tics` do
GoniPerf confirmam-no em 10 minutos de uso real.

**A correção (a LÁPIDE)**: `snapIsTombstone()` (UndoStack.h) marca o
lado vazio; o `undo` de um CREATE e o `redo` de um DELETE **apagam de
verdade**; o undo passa a GUARDAR o handle re-criado na op (o redo achava
o TIC às cegas pelo handle morto). A 2.ª run: **VERDE, 1128 checks, 0
falhas — criados/apagados/desfazer/refazer/seleções = 200/200/200/200/200**.

## §2 A CURVA (a 2.ª run, com o fix)

frame do motor: média 19.0→20.2 ms estável (máx 23–79 ms — os picos do
hospedeiro, sem tendência); **latência do toque aceite: ~22.3–23.2 ms
estável (NUNCA deixou de ser aceite em 1000 comandos)**; **pico da fila
da bridge = 1 em todo o stress** (a UI nunca afogou a engine); **undo
satura no teto de desenho (64 = 2 stacks × 64)**; **VmRSS plana**
(76228 kB do 1.º ao último checkpoint — e ~14 MB abaixo da 1.ª run,
porque os zumbis deixaram de existir); threads = 1 (o hospedeiro é
monothread — a contagem REAL de threads vive no GoniPerf do device).
Veredicto: **nenhuma métrica cresce sem parar no caminho da lógica** —
com o fix do zumbi, o stress limpa o suspeito lógico e deixa o resto
para o detector do device.

## §3 O DETECTOR DE TRAVAMENTO EMBUTIDO (o pedido do dono, «como o capturador de crashes»)

- **Gatilhos**: o tick do motor não avança **>1 s** (`perf.tick` do
  snapshot — o contador que nunca zera) OU a main não bate **>3 s**
  (o heartbeat do Choreographer). O «toque não aceite >2 s» vive na
  mesma família: o motor parado É o toque perdido — o dump traz o anel
  dos comandos que ficaram por drenar.
- **O dump** (`c33-last-freeze.txt` no filesDir, AtomicFile do MESMO
  molde do crash): a **sonda da bridge NÃO BLOQUEANTE** (`try_lock` —
  `held=true` = o mutex PRESO noutro lado, a pista; com o lock em mão: a
  fila + o **ANEL dos últimos 8 comandos** (120 chars cada, escrito no
  enqueue) + o installed), a memória nativa/Java, a janela de perf, as
  **stacks de TODAS as threads Java** (24 frames) e as **threads
  nativas** de `/proc/self/task` (estado + wchan + nome — o que se lê
  SEM parar o processo; backtraces nativas completas exigiriam
  parar/detach, que é o que o detector NÃO pode fazer).
- **O Hub mostra no arranque seguinte** (ProjectManagerActivity): o
  cartão do crash e a seguir o cartão «Travamento anterior do ILLUSION»
  — Copiar / Apagar / Fechar, o mesmo ritual de sempre. 1 dump por
  episódio (10 s de cortesia), o último fica.
- Tudo em `runCatching` — o detector não pode ser a vítima do que
  diagnostica.

## §4 AUDITORIA DE BLOQUEIOS (estática, PROVADO em código)

| Mutex | Quem toca | Aninhamento | Espera sem timeout? |
|---|---|---|---|
| bridge `mtx` (EditorBridge) | main JNI (enqueue/probe/ping), engine (drain+publish), poll Kotlin (snapshot) | → `elog.g_mu` (readTail no publish) | NÃO (todas lock_guard curtos; a sonda usa try_lock) |
| `elog.g_mu` (EngineLog) | todos | FOLHA (nunca toma outro) | NÃO |
| ImeQueue `mu` | main JNI + engine | nenhum | NÃO |
| Saf `mu_` | main JNI + engine (IO no comando) | nenhum | NÃO |
| ProjectSlot `mu_`+cv | main JNI (push) + boot (waitFor) | nenhum | NÃO — `wait_for` COM timeout |
| áudio (Oboe/AudioOut/gravador) | thread de áudio + engine/main | nenhum | NÃO |
| jobs (Import/Thumb/blackbox/Sav) | worker + join no FIM do frame (o padrão da casa: worker + atómico done + join do terminado) | nenhum | NÃO (nunca join bloqueante no frame) |
| `synchronized` Java | CrashCapture.save (raro) | nenhum | — |

**Veredicto PROVADO: sem ciclo de locks (a única ordem é bridge→elog,
que é acíclica), sem espera sem timeout no código da casa; as esperas
`wait`/`manage_*` do vendor astc só vivem dentro do encoder de texturas
(fora do frame path).** NÃO CONFIRMADO: um bloqueio de GL/EGL do driver
no device (o detector decide — `held=false` + a thread do render em
`D` no dump = a pista do driver; `held=true` = a pista da bridge).

## §5 IMPORTAÇÃO (o pedido: a pasta + nunca bloquear a main)

PROVADO: o `fsImport` é um COMANDO — corre dentro do `execCommand`, na
**thread da ENGINE** (a main só enfileira, microssegundos sob mutex
curto). O trabalho pesado (a conversão para os formatos próprios) corre
nos **workers** do padrão da casa (ImportJob: `std::thread` + atómicos +
join do job TERMINADO no fim do frame seguinte — nunca um join
bloqueante no frame). **As pastas**: os meshes importados ficam em
`assets/` como `.gmesh`, as texturas em `textures/` como `.gtext`, os
arquivos extraem-se para os seus diretórios (o ZIP extraí ≠ importar);
os HDRIs (equirect PNG) ficam em `textures/hdri_<nome>.png` com colisão
sufixada. NÃO CONFIRMADO: a duração REAL da conversão no C33 (o log
`orçamento` do ImportJob no engine.log diz — mandar junto com o GoniPerf).

## §6 CONFLITO DE INTERFACES (o editor C++ clássico e o overlay)

PROVADO: **partilham estado POR DESENHO** — `g_editor` (EditorState:
seleção/overlays/playMode/paused) e `g_scene` são a ÚNICA fonte; os
comandos da bridge (select/setTransform/sculptSet/…) mutam o MESMO
estado que os menus C++ e o overlay flag (`setOverlay`) só esconde o
DESENHO dos painéis C++ (EditorLayout), não isola estado. Não há DUPLA
fonte nem duplicação de seleção. Risco teórico restante: o duplo consumo
de toques (o C++ UI vs a injeção da Compose) — governado pelos rects/mode
do frame; NÃO CONFIRMADO como causa de travamento (o detector decide).

## §7 SCRIPT NO INSPECTOR (o pedido: Player e TIC vazio)

PROVADO em código: a secção só nascia COM o componente Script, e o
`scriptAttach` **recusa sem ele** («Escolhe um TIC com componente
Script», ScriptBridge) — um Player ou TIC vazio ficava SEM a porta, em
silêncio. **Corrigido**: o Inspector agora mostra a secção «Elegen
Script» com o botão **«Anexar componente Script»** quando o TIC não tem
o componente (o MESMO caminho do «Adicionar componente»; anexado, o
fluxo inteiro Escolher de Assets / Criar novo / Abrir no editor /
Executar-Parar aparece na recomposição seguinte). NÃO CONFIRMADO no
ecrã real (a build segue à espera do screenshot do C33 — nada de
«confirmado» sem fotografia).

## §8 PROVADO vs NÃO CONFIRMADO (o mapa limpo)

- PROVADO: o redo do apagar criava zumbis (refazer=0×200 → fix → 200×200
  verdes, 1128 checks); a curva sem crescimento (§2); a auditoria de
  locks sem ciclo/sem espera infinita (§4); a importação nunca na main
  (§5); o estado partilhado C++/overlay por desenho (§6); o buraco da
  secção Script (§7, corrigido).
- NÃO CONFIRMADO: (a) que o zumbi era O motor do teu travamento (o
  `stats.tics` crescer sem edições no GoniPerf confirma); (b) bloqueio
  de GL/EGL do driver; (c) a duração real da conversão de imports no
  C33; (d) o comportamento do detector no device (a primeira captura
  real é o teste).

## §9 O gate R-079 + as provas de mutação

O stress de 200 corre em TODA a run do CI (o job C33 virtual) com os
gates de crescimento (o frame dentro de 3×+10 ms, a memória +128 MB,
o undo ≤128, as threads ±2, os 1000 gestos aceites) e o guard do
WorldEnvironment sob stress. Provas: **M-79A** (o guard FORA — a árvore
1.2.4.2 simulada) → VERMELHO no «o 2.º WorldEnvironment é RECUSADO»;
**M-79B** (fuga de 256 KB/comando injetada no enqueue) → VERMELHO no
«a memória NÃO cresce sem parar». Coladas em /tmp e no
docs/REGRESSOES.md (R-079).

## §10 O que te peço do C33 (a 1.2.4.4/167 instalada)

1. Usar o editor até travar — o **cartão «Travamento anterior»** aparece
   no arranque seguinte: **COPIAR e mandar** (tem a sonda, os últimos
   comandos e as stacks — é o dump que decide a causa final).
2. As linhas `adb logcat -s GoniPerf` de ANTES e DEPOIS (o `tics` a
   crescer sem edições confirma o zumbi; o tick parado confirma o
   travamento).
3. Os screenshots: o Inspector de um Player com a secção «Elegen Script»
   (a porta nova) e a lista do «Criar TIC» visível (a cura da 1.2.4.2
   segue à espera da fotografia).
