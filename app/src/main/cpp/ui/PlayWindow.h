#pragma once
// ui/PlayWindow.h — 1.2.29 (o Play em janela sobreposta): a MATEMÁTICA
// PURA da janela de Play, GL-free, afervel no CI (o molde do
// SafeArea.h/EditorHeightBudget: as decisões de layout vivem em funções
// puras que o harness pina SEM device).
//
// O PEDIDO DO DONO: tocar no Play (o triângulo verde) abre o jogo NUMA
// JANELA SOBREPOSTA ao editor — o jogo corre + a UI de jogo + o toque é
// do PROJETO dentro da janela; o Stop fecha e repõe o editor EXATO; o
// editor por baixo fica PAUSADO (um scrim sólido — NUNCA blur por frame,
// a proibição do briefing).
//
// O MODELO (a auditoria da 1.2.29): o editor já É este modelo — a UI
// Compose desenha os painéis com um BURACO e publica o rect do buraco à
// engine (`viewportRect`), que recorta o pass 3D (glViewport+scissor),
// o aspect e o pick por ELE. A janela de Play é o MESMO buraco com um
// CANAL PRÓPRIO (`playWindowRect`): enquanto o Play corre com a janela
// publicada, o jogo renderiza/escuta DENTRO do rect; SEM rect publicado
// (o Play clássico de sempre, o harness c33_virtual, a UI C++) o
// comportamento é o de ANTES byte a byte — coexistência, nunca rutura.
//
// AS REGRAS (cada uma com o pin no harness):
//   • sane: finito e >= 1px (o contrário da sanidade aqui é lixo da
//     bridge — a engine segue no Play clássico);
//   • clamp: o rect vive DENTRO do content-rect (o MESMO contrato do
//     clampViewportToContent do editor: a janela nunca sai do ecrã);
//   • toLocal: o toque em coords da SUPERFÍCIE vira coords DA JANELA (o
//     hit-test da UI de jogo desenha no espaço local dela); toque FORA
//     da janela não é do jogo (devolve false — a UI Compose fica com
//     ele: o chrome do Stop/Pausa);
//   • fit: a proporção das DEFINIÇÕES DO PROJECTO (auto|4:3|16:9|18:9|
//     1:1) cabe na área útil (a MESMA matemática da UI Compose — uma
//     só verdade, duplicada AQUI só para o pin do CI);
//   • aspectFromLabel/aspectLabel: a tabela «auto|4:3|16:9|18:9|1:1»
//     (o id do settings.goni é o w*100+h — «16:9» = 1609; 0 = auto).
#include <cmath>
#include <cstring>
#include "core/Types.h"

namespace vv { namespace playwin {

// a proporção da janela de jogo (Definições do Projecto). 0 = «auto»
// (o ecrã inteiro — o comportamento de sempre). Os códigos são w*100+h
// (4:3 = 403, 16:9 = 1609, 18:9 = 1809, 1:1 = 101) — inteiros estáveis
// para o settings.goni («playAspect=1609»), NUNCA floats em texto.
inline f32 aspectValue(i32 id) {
    switch (id) {
        case 403:  return 4.0f / 3.0f;
        case 1609: return 16.0f / 9.0f;
        case 1809: return 2.0f;         // 18:9
        case 101:  return 1.0f;
        default:   return 0.0f;         // auto / desconhecido
    }
}

inline i32 aspectId(const char* label) {
    if (!label) return 0;
    if (std::strcmp(label, "4:3") == 0) return 403;
    if (std::strcmp(label, "16:9") == 0) return 1609;
    if (std::strcmp(label, "18:9") == 0) return 1809;
    if (std::strcmp(label, "1:1") == 0) return 101;
    return 0;   // «auto» e desconhecidos: o ecrã de sempre
}

inline const char* aspectLabel(i32 id) {
    switch (id) {
        case 403:  return "4:3";
        case 1609: return "16:9";
        case 1809: return "18:9";
        case 101:  return "1:1";
        default:   return "auto";
    }
}

// sanidade do rect publicado (o molde da bridge: finito e >= 1px).
inline bool sane(f32 x, f32 y, f32 w, f32 h) {
    return std::isfinite(x) && std::isfinite(y) &&
           std::isfinite(w) && std::isfinite(h) && w >= 1.0f && h >= 1.0f;
}

// o clamp ao CONTENT-RECT (o MESMO contrato do clampViewportToContent:
// a janela pode encolher mas NUNCA sai do ecrã útil). Devolve false se
// o content em si é degenerado (< 2px) — a engine segue no Play clássico.
inline bool clampToContent(f32 x, f32 y, f32 w, f32 h,
                           f32 cw, f32 ch, f32 out[4]) {
    if (cw < 2.0f || ch < 2.0f || !sane(x, y, w, h)) {
        return false;
    }
    f32 cx = x, cy = y, cwid = w, chei = h;
    if (cx < 0.0f) { cwid += cx; cx = 0.0f; }
    if (cy < 0.0f) { chei += cy; cy = 0.0f; }
    if (cx + cwid > cw) { cwid = cw - cx; }
    if (cy + chei > ch) { chei = ch - cy; }
    if (cwid < 2.0f || chei < 2.0f) {
        return false;   // ficou degenerado depois do clamp
    }
    out[0] = cx; out[1] = cy; out[2] = cwid; out[3] = chei;
    return true;
}

// o toque da SUPERFÍCIE em coords DA JANELA. false = o toque nasceu
// FORA da janela (não é do jogo — a UI Compose fica com ele).
inline bool toLocal(f32 winX, f32 winY, f32 winW, f32 winH,
                    f32 sx, f32 sy, f32& outX, f32& outY) {
    const f32 lx = sx - winX;
    const f32 ly = sy - winY;
    if (lx < 0.0f || ly < 0.0f || lx >= winW || ly >= winH) {
        return false;
    }
    outX = lx;
    outY = ly;
    return true;
}

// A PROPORÇÃO CABE: o maior rect com a proporção `aspect` dentro da
// área útil (aw × ah), com MARGENS (a moldura da janela). aspect <= 0
// = auto: a área útil inteira. A UI Compose faz ESTA matemática para
// desenhar a janela; AQUI fica o pin do CI (os dois lados têm de bater
// certo — a janela publicada TEM a proporção pedida).
inline void fit(f32 aspect, f32 aw, f32 ah, f32& outW, f32& outH) {
    if (aspect <= 0.0f || aw <= 1.0f || ah <= 1.0f ||
        !std::isfinite(aspect)) {
        outW = aw > 0.0f ? aw : 0.0f;
        outH = ah > 0.0f ? ah : 0.0f;
        return;
    }
    f32 w = aw;
    f32 h = w / aspect;
    if (h > ah) {
        h = ah;
        w = h * aspect;
    }
    outW = w;
    outH = h;
}

// 1.2.30 (R-088 · o print do dono 1.2.29): AS FAIXAS DO SCRIM — o scrim
// que pausa o editor NÃO PODE TAPAR O JOGO. O PlayWindowOverlay de antes
// pintava `.background(bg α0.80)` NO ECRÃ INTEIRO e a Column da janela
// `.background(panel)` POR CIMA do buraco — o interior da janela ficava
// AZUL-ESCURO do painel (o Compose a tapar; o motor desenhava lá em
// baixo). A cura: o scrim são 4 FAIXAS (topo/fundo/esquerda/direita) que
// cobrem o ecrã MENOS o rect do buraco (o MESMO modelo das faixas de
// insets da raiz do editor: «pinta só as faixas reservadas; o centro
// revela a superfície nativa»). O ESPELHO Kotlin é o playScrimBands do
// EditorHeightBudget.kt — os DOIS lados pinados pelo harness (a soma das
// faixas + o buraco = o ecrã; nenhuma faixa toca o buraco).
//   out[4][4] = {{x,y,w,h} × 4: topo, fundo, esquerda, direita}
// false = rect degenerado/fora (o chamador pinta o scrim CHEIO de antes).
inline bool scrimBands(f32 sw, f32 sh, f32 hx, f32 hy, f32 hw, f32 hh,
                       f32 out[4][4]) {
    if (sw < 2.0f || sh < 2.0f || !sane(hx, hy, hw, hh)) {
        return false;
    }
    // o clamp do buraco ao ecrã (o contrato do clampToContent: a janela
    // nunca sai da superfície — as faixas nascem do rect JÁ contido)
    f32 bx = hx, by = hy, bw = hw, bh = hh;
    if (bx < 0.0f) { bw += bx; bx = 0.0f; }
    if (by < 0.0f) { bh += by; by = 0.0f; }
    if (bx + bw > sw) { bw = sw - bx; }
    if (by + bh > sh) { bh = sh - by; }
    if (bw < 2.0f || bh < 2.0f) {
        return false;   // o buraco engoliu o ecrã — sem scrim (janela
                        // cheia: o caso «auto» do Play clássico)
    }
    // topo: toda a largura acima do buraco
    out[0][0] = 0.0f;      out[0][1] = 0.0f;
    out[0][2] = sw;        out[0][3] = by;
    // fundo: toda a largura abaixo do buraco
    out[1][0] = 0.0f;      out[1][1] = by + bh;
    out[1][2] = sw;        out[1][3] = sh - (by + bh);
    // esquerda: a coluna à esquerda do buraco (só a ALTURA dele)
    out[2][0] = 0.0f;      out[2][1] = by;
    out[2][2] = bx;        out[2][3] = bh;
    // direita: a coluna à direita do buraco
    out[3][0] = bx + bw;   out[3][1] = by;
    out[3][2] = sw - (bx + bw); out[3][3] = bh;
    return true;
}

}} // namespace vv::playwin
