#pragma once
// render/DrawDiag.h — O DIAGNÓSTICO DO «PORQUÊ NÃO DESENHA» (1.2.14 · a
// fase de paridade do dono · Bloco B).
//
// O PRINT do dono (C33 1.2.9): «Água, Vegetação e Corda: aparecem na
// Hierarquia, NADA se vê» — e a Consola não dizia PORQUÊ. A regra da
// casa (a filosofia R-078 aplicada ao render): o que falha, AVISA —
// nunca falha em silêncio.
//
// O contrato: o passe de draw de CADA TIC especial (água/vegetação/
// corda) reporta o MOTIVO de não desenhar; o report é EDGE-TRIGGERED
// (só loga na MUDANÇA de estado — 1 linha quando o motivo nasce, 1
// quando recupera; NADA de spam por frame). O motivo viaja pelo
// engine.log — a Consola do editor lê-o pelo tail do snapshot (o
// caminho que JÁ existe; zero protocolo novo).
//
// O glifo de altifalante e o áudio entram pelo MESMO molde: o TIC de
// áudio com autoplay sem clip (ou clip que não abriu) ganha a linha
// honesta na Consola — o dono deixa de ouvir «nada» sem saber porquê.
//
// GL-free / Android-free: compila na suíte do CI Linux (os pins afervel
// o edge-trigger e o texto do motivo SEM GPU).
#include "core/Types.h"

namespace vv {
namespace drawdiag {

// reporta o estado de UM TIC no passe de draw.
//   key      — o raw do handle (index | generation<<32); 0 = o SLOT
//              GLOBAL do componente (o renderer morto afeta TODOS)
//   ticName  — o nome do TIC (só para a linha do log)
//   comp     — o componente («Água», «Vegetação», «Corda», «Áudio»)
//   reason   — o MOTIVO de não desenhar, ou nullptr se desenhou (a
//              recuperação loga 1× e limpa)
// A chamada é BARATA quando o estado não muda (um strcmp).
void report(u64 key, const char* ticName, const char* comp,
            const char* reason);

// 1.2.20 (Bloco A · o print do dono: «draws 0, nada se vê»): a linha
// POSITIVA — o 1.º draw do TIC (e cada RECUPERAÇÃO depois de um motivo)
// loga O QUE O PASSE FEZ: draws, vértices, posição e escala. O dono VÊ
// na Consola a diferença entre «desenhou mas está fora do enquadramento»
// (pos/escala na linha) e «não desenhou» (a linha do motivo acima).
// Edge-triggered: 1 linha por nascimento/recuperação — nada por frame.
// 1.2.26 (Bloco 1): a NOTA opcional — o EXTRA do passe (p.ex. «512
// plantas» na vegetação, o «shader simples» do fallback) viaja NA MESMA
// linha (o dono lê a contagem real de instâncias sem abrir o log).
void reportDrawn(u64 key, const char* ticName, const char* comp,
                 u32 drawCalls, u32 vertices, const f32 pos[3],
                 const f32 scale[3], const char* note = nullptr);

// o ÚLTIMO motivo reportado da chave (nullptr = desenhou/limpo) — os pins
const char* lastReasonOf(u64 key);
// 1.2.26: a ÚLTIMA NOTA da linha positiva da chave (nullptr = sem nota)
// — os pins do «512 plantas» e do fallback leem-na
const char* lastNoteOf(u64 key);

// limpa o mapa (os pins recomeçam o mundo)
void resetForTest();

// quantas entradas vivem no mapa (o teto do alocador estático)
u32 entryCountForTest();

} // namespace drawdiag
} // namespace vv
