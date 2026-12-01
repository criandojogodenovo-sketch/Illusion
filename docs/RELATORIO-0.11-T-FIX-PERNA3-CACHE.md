# 0.11-T-FIX — PERNA 3 (a caça continuou): O CACHE STALE DO rangeIsFileBacked

> A campanha: docs/RELATORIO-0.11-T-FIX-ABERTURA.md (a corrupção de heap
> do corte paralelo do streaming — o §4.1 da 3.5a) · a Perna 1 (o contorno)
> fechou no RELATORIO-0.11-T-FIX-PERNA1.md · ESTE documento fecha O CANTO
> PROVADO da Perna 3 na sandbox do CI-local e declara o estado do resto.

## §0 Como a caça chegou aqui (2026-11-30, a sessão da F2)

A bateria completa (`test_core`) crashava de forma INTERMITENTE nesta
sandbox de 2 núcleos — o MESMO perfil do §4.1 documentado (o crash na
cidade `safstream_saf_importa_city` / no `regress_streaming_paralelo`,
sempre um `free()` de ponteiro selvagem). O F2 (FBX) estava commitado à
espera de gates verdes — o crash BARAVA o push. A caça reabriu com as
ferramentas da casa e outras três construídas na hora:

1. **O mini-runner** (`scripts/` da sessão, não commitado): um `main`
   com `--filter/--prefix/--then/--skip` sobre a MESMA suíte — corre a
   sequência EXATA de N casos e depois UM caso-alvo. A cidade passava
   ISOLADA (15×) e com prefixo completo (1315 casos antes) — o contexto
   completo do `test_core` era necessário.
2. **TSAN completo**: a cidade crasha DE FORMA DETERMINÍSTICA sob TSAN
   isolada — o backtrace nomeia a destruição do `std::map` do ~FakeSafIo
   e um free dentro do runtime do TSAN — **SEM data race reportada** (o
   perfil wild-write de sempre, confirmado).
3. **A auditoria fase a fase** (scratch de diagnóstico): o mapa do
   FakeSafIo está ÍNTEGRO no fim do teste — apagar os elementos UM A UM
   rebenta SEMPRE no `fake://doc/3`: o `operator delete` daquele nó
   entra no caminho ERRADO do alocador do TSAN — o ponteiro libertado
   NÃO é uma alocação dele.

## §1 A CAUSA PROVADA — o cache `thread_local` que sobrevivia ao munmap

O `rangeIsFileBacked` (FileApi.cpp, a Perna 1.3) guardava o último
intervalo verificado num cache `thread_local` de UMA entrada — o
`dropRange` perguntava bloco a bloco e janela a janela (o comentário
documenta o porquê). **O cache não morria com o mapeamento.** A cadeia:

1. um import mapeia o GLB (8 MB, file-backed) e droppa — o cache da
   thread fica := «[base, fim) é file-backed»;
2. o import ACABA — o `unmapFile64` larga o mapeamento — o REGISTRO
   continua vivo no cache;
3. o malloc recicla o buraco para heap/anónimas (o que o kernel faz com
   um intervalo dessmapeado);
4. um `dropRange` SEGUINTE com ponteiro lá dentro acerta o REGISTRO
   MORTO — o cache responde «file-backed» SEM reler o /proc —
   `madvise(MADV_DONTNEED)` CORRE sobre a anónima — **as páginas
   INTEIRAS ficam a ZERO**.

O passo 4 é um wild-write INVISÍVEL ao TSAN (é o KERNEL a escrever — não
há corrida de variáveis) e ao ASan (o alvo saiu da quarentena ou é
metadados do runtime — o CHECK `sanitizer_allocator_secondary.h:199`
com `h->map_size=0` era O RUNTIME DO ASAN zeroado pelo madvise).

### A prova (red → green, sem sanitizers)

O cenário montado por decreto: ficheiro de 8 MB mapeado → pergunta
(aquece o cache) → `unmapFile64` → uma anónima `MAP_FIXED` NO BURACO
(a reciclagem do malloc, garantida) → pergunta → drop.

- **SEM a cura** (binário da árvore antes do commit): a pergunta
  responde **TRUE** (o cache mente) e o drop ZEROA a anónima —
  reproduzível 2× (rc=2, o mesmo output).
- **COM a cura**: FALSE (a geração matou o registro) e o conteúdo
  intacto byte a byte.

O pin da casa: `fix_p1_cache_stale_morre_no_munmap`
(tests/test_fase35fix_p1.cpp — o §2).

## §2 A CURA (FileApi.cpp — o PONTO ÚNICO)

1. **A GERAÇÃO**: `gMapGeneration` (atómico global) sobe em CADA
   `unmapFile64` bem-sucedido; o cache do `rangeIsFileBacked` carimba a
   geração na resposta e só ACERTA se a geração for IGUAL — um unmap
   QUALQUER (desta ou de outra thread) mata TODOS os caches: a
   reciclagem de endereços nunca volta a mentir.
2. **O span confinado** (defesa em profundidade, sem vetor vivo
   conhecido — a ablação §3 absolveu o madvise do residual): o madvise
   só corre nas páginas INTEIRAS dentro de [addr, addr+len) — céu no
   início, chão no fim. O span antigo incluía as páginas parciais dos
   extremos (inócuas num mapeamento alinhado — a garantia vivia POR
   CONVENÇÃO do chamador); por construção o madvise agora NUNCA toca
   fora do range pedido.

## §3 O que a caça PROVOU sobre o RESIDUAL (o flake §4.1 de ≥7 workers)

O crash de 8 workers forçados do `regress_streaming_paralelo` SOBREVIVE
à cura e à **ablação total do madvise** (o madvise desligado por
decreto, a suíte crasha igual) — o residual NÃO é madvise. Provado
nesta sessão:

- é um wild-write de **dados de PESOS f32** (o CHECK do ASan mostra o
  header do chunk com `0x3e14f208bf346f0a` — bytes de pesos,
  DETERMINÍSTICOS entre corridas);
- aterra em **memória reciclada/saída da quarentena** (o ASan não o vê
  como UAF-write) e no runtime do ASan;
- é **sensível ao layout** (com `-rdynamic` crasha cru; sem, cala-se) —
  o write existe em TODOS os layouts, a cair em sítio inócuo na maioria;
- precisa do **contexto completo da suíte** (a cidade e a cena passam
  isoladas e com prefixos parciais; o `cena_sintetica` skinado de 70 k
  verts só crasha ASan quando o import-por-ranges o precede);
- **pré-existe na base 8ae3ebd** (a suíte completa da base crasha no
  MESMO teste nesta sandbox) — NÃO é da F1/F2: os pins de pele do F1
  passam limpos isolados sob ASan.

O teto de 4 workers (Perna 1.1) continua a conter o risco real no
device; a caça do residual segue ABERTA como o §4.1 de sempre — a
ferramenta nova desta sessão (o mini-runner + a técnica do prefixo) fica
documentada aqui para a próxima caçada.

## §4 Os gates desta reparação

- pin novo `fix_p1_cache_stale_morre_no_munmap` VERDE (red→green provado
  no §1);
- os 6 pins da Perna 1 TODOS VERDES (o contrato antigo intocado);
- `c33_virtual` **1113 checks, 0 falhas** (com o FileApi.o do
  `tests/build-c33` refeito no MESMO commit);
- a bateria completa SEM os crashes das manifestações ≤4-workers desta
  sandbox (a cidade e a cena sintética — os sítios que crashavam antes
  da cura passam 3/3 + ASan + quarentena grande);
- o residual ≥7 workers DECLARADO (§3) — a suíte completa o mostra ~1/3
  das corridas nesta sandbox de 2 núcleos, o MESMO comportamento da base.

## §5 Nada de ecrã real

A regra da campanha segue: a screenshot do Realme C33 é do dono.
