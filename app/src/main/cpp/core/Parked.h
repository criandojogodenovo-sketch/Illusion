#pragma once
// core/Parked.h — 1.2.28 (HOTFIX DO BOOT · R-086): AS CAMADAS ESTACIONADAS.
//
// O PRINT DO DONO 1.2.27/190 NO C33: o boot pára DEPOIS do áudio
// («áudio oboe ATIVO» é a última linha; nunca chega ao 6/6, nunca diz
// FALHOU) com a viewport preta — DUAS aberturas no MESMO ponto. A
// 1.2.25 arrancava: a regressão está no que a 1.2.26/1.2.27 mexeram.
//
// A DECISÃO DO DONO (o hotfix 1.2.28): ESTACIONAR a Água, a Vegetação
// e a Corda — fora do BOOT, do menu «Criar TIC» e dos presets
// visíveis — até o caminho crítico voltar a ser limpo. O CÓDIGO FICA
// COMPLETO E COMPILADO (as tabelas V.ONI, os virtuals, os
// serializers, os componentes, os renderers — TUDO intocado; nada é
// apagado), só os PONTOS DE ENTRADA se desligam:
//   · o boot NÃO inicializa as camadas (não registam no gestor GL —
//     nem o boot nem o contextRecover as tocam);
//   · o catálogo da bridge NÃO publica os 3 presets (o diálogo
//     «Criar TIC» não os lista);
//   · o plusMenu C++ idem (a lista de 20 perde as 3 linhas).
// As CENAS ANTIGAS com esses componentes CARREGAM SEM CRASH (o
// serializer e as tabelas seguem inteiros) e a Consola AVISA
// «componente estacionado» pelo DrawDiag no 1.º draw (edge-triggered,
// uma linha por TIC — nunca spam).
//
// A REATIVAÇÃO é uma versão futura (a fila está no STATE §3): trocar
// os três `true` por `false` + repor as 3 linhas do bootLayers/menu é
// TODO o trabalho — este ficheiro é o ÚNICO interruptor.
#include "core/Types.h"

namespace vv {
namespace parked {

// 1.2.28: true = a camada está ESTACIONADA (dormente). A reativação
// futura troca para false e repõe os pontos de entrada (ver acima).
constexpr bool kAgua      = true;
constexpr bool kVegetacao = true;
constexpr bool kCorda     = true;

// o MOTIVO que a Consola mostra (o DrawDiag do 1.º draw e o catálogo
// que NÃO publica os presets — a mesma frase em todo o lado)
constexpr const char* kMotivo =
    "componente estacionado (1.2.28): fora do arranque e do menu "
    "«Criar TIC» até à reativação; as cenas antigas carregam sem erro";

// o rótulo curto do catálogo/plusMenu quando algo externo ainda
// perguntar pelo preset (defensivo — o catálogo simplesmente não
// publica; o createTic pelo nome continua a FUNCIONAR para os
// projectos/scripts antigos, o TIC nasce e o draw avisa)
constexpr const char* kRotulo = "estacionado (1.2.28)";

} // namespace parked
} // namespace vv
