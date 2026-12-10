#pragma once
// ui/DockBudget.h — 1.2.30 (R-088 · o print do dono 1.2.29): A MATEMÁTICA
// PURA do DOCK inferior, GL-free, afervel no CI (o molde do PlayWindow.h:
// a verdade viva é o dockClamp/dockDefaultFor do Kotlin
// EditorHeightBudget.kt; ESTE é o ESPELHO C++ que o harness pina — os DOIS
// lados têm de bater certo, o pin cruza-os).
//
// O PRINT DO DONO (C33 1600×720 px / 800×360 dp, a Consola aberta): «a
// viewport fica reduzida a uma faixa de ~100 px e a Hierarquia fica sem
// lista». A CAUSA (provada por leitura): o clamp da 1.2.29 tinha o CHÃO
// ACIMA do TETO no C33 — o chão (35% do ecrã + chrome ≈ 161dp; a Consola
// 204dp) PASSAVA o teto (50% do corpo ≈ 136dp) e o range degenerava num
// PONTO FIXO: o dock comia o corpo inteiro (viewport ~68dp ≈ a faixa do
// print; as colunas laterais espremidas = a Hierarquia sem lista).
//
// AS REGRAS NOVAS (cada uma com pin):
//   • o DEFAULT do dock = 38% do CORPO (a ordem do dono: «~38% da altura
//     por defeito» — no C33 ≈ 103dp com o corpo a 272dp);
//   • a VIEWPORT MÍNIMA = 160dp (a ordem do dono: «viewport mínima de
//     ~160dp» — o TETO do dock é corpo−160; o espaço 3D é sagrado, a
//     regra da casa);
//   • o TETO ABSOLUTO 80% do corpo (o precedente das janelas flutuantes
//     fica — nos ecrãs ALTOS o dono pode arrastar até 80% SE a viewport
//     mantiver os 160);
//   • o CHÃO do dock = chrome (42dp) + 2 linhas de conteúdo (56dp) = 98dp
//     — o chão de 35% do ECRÃ MORRE (era a metade da causa);
//   • o CHÃO da CONSOLA (204dp · R-086 «6 linhas») SOBREVIVE só quando
//     CABE sob o teto (corpo ≥ 364dp) — no C33 CEDE à viewport mínima
//     (a ordem nova da 1.2.30 é explícita; a leitura do log é o
//     diagnóstico, o dock recolhe-se a um toque).
#include "core/Types.h"

namespace vv { namespace dockbudget {

// o chrome do dock aberto (a pega 12 + a fila de separadores 30)
constexpr f32 CHROME_DP = 42.0f;
// o chão de conteúdo: o chrome + 2 linhas (~28dp cada)
constexpr f32 FLOOR_DP = 98.0f;
// o chão da CONSOLA (R-086: 6 linhas de log — pega+fila+filtro+6×18)
constexpr f32 CONSOLE_FLOOR_DP = 204.0f;
// A VIEWPORT MÍNIMA (a ordem do dono 1.2.30) e o DEFAULT de 38%
constexpr f32 VIEWPORT_MIN_DP = 160.0f;
constexpr f32 DEFAULT_PCT = 0.38f;
// o teto absoluto (o precedente das janelas da casa)
constexpr f32 CEIL_PCT = 0.80f;

// o DEFAULT: 38% do corpo, JÁ coerido ao range (o primeiro abrir do dock
// usa ISTO quando o dono ainda não arrastou — a escolha dele, gravada nas
// definições, ganha sempre)
inline f32 defaultFor(f32 bodyDp) {
    if (!(bodyDp > 0.0f)) return 0.0f;
    return bodyDp * DEFAULT_PCT;
}

// o CLAMP: devolve min/max do dock aberto (dp). O teto = corpo−160 (a
// viewport mínima manda) limitado a 80% do corpo; o chão cede ao teto
// quando não cabe (a viewport é sagrada — nunca o contrário).
inline void clamp(f32 bodyDp, bool console, f32& outMin, f32& outMax) {
    if (!(bodyDp > 0.0f)) { outMin = 0.0f; outMax = 0.0f; return; }
    f32 ceilAbs = bodyDp * CEIL_PCT;
    f32 ceilViewport = bodyDp - VIEWPORT_MIN_DP;
    f32 max = ceilAbs < ceilViewport ? ceilAbs : ceilViewport;
    if (max < 0.0f) max = 0.0f;
    f32 min = console ? (FLOOR_DP > CONSOLE_FLOOR_DP ? FLOOR_DP
                                                     : CONSOLE_FLOOR_DP)
                      : FLOOR_DP;
    // o chão da Consola SÓ quando cabe (no C33 cede à viewport mínima)
    if (console && min > max) {
        min = FLOOR_DP > max ? max : FLOOR_DP;
    }
    if (min > max) min = max;   // o chão comum cede ao teto (corpo baixo)
    outMin = min;
    outMax = max;
}

// a ALTURA APLICADA: o valor gravado (>= 0) coerido, ou o DEFAULT quando
// o guardado é o sentinel -1 («o dono ainda não escolheu»)
inline f32 applied(f32 savedDp, f32 bodyDp, bool console) {
    f32 lo = 0.0f, hi = 0.0f;
    clamp(bodyDp, console, lo, hi);
    const f32 base = savedDp >= 0.0f ? savedDp : defaultFor(bodyDp);
    if (base < lo) return lo;
    if (base > hi) return hi;
    return base;
}

}} // namespace vv::dockbudget
