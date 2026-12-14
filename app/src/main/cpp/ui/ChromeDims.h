#pragma once
// ui/ChromeDims.h — 1.3.6 (a ordem do dono «editor de densidade e
// layout»): A ESCALA DE DENSIDADE do chrome do editor, GL-free, afervel
// no CI. A verdade viva é o IllusionDims do Kotlin
// (IllusionTheme.kt — a Compose resolve o dp); ESTE é o ESPELHO C++ que o
// harness pina (o molde do DockBudget.h — os DOIS lados têm de bater
// certo, o pin da FASE 1.3.6 cruza-os).
//
// O PRINT DO DONO (C33 1600×720 px / 800×360 dp): «botões/campos
// demasiado grandes» e os rótulos do dock truncados a «Á…». A ORDEM
// expressa: a ESCALA ÚNICA de espaçamento 4/8/12, os 3 níveis de texto,
// as LINHAS de 32-36dp, os alvos de toque >= 40dp e os ícones 20/24dp.
// As medidas são em DP — o ecrã do dono é 800×360dp (1600×720 px a 2x,
// a régua da FASE 1.3.6 do c33_virtual afere os DOIS).
namespace vv { namespace chromedims {

// a ESCALA de espaçamento (o 4/8/12 da ordem; o espaço de ZONA/irmão/secção)
constexpr float SPACE_XS_DP = 4.0f;
constexpr float SPACE_SM_DP = 8.0f;
constexpr float SPACE_MD_DP = 12.0f;

// as LINHAS (a banda 32-36 da ordem; a compacta dos cabeçalhos, a padrão
// das linhas de lista/inspector)
constexpr float ROW_COMPACT_DP = 32.0f;
constexpr float ROW_STD_DP = 34.0f;

// o ALVO DE TOQUE mínimo (a lei da casa — a LARGURA total da linha conta;
// a fila do dock honra-o pela largura, o botão pelo quadrado)
constexpr float TOUCH_MIN_DP = 40.0f;

// os ÍCONES (o 20 da fila compacta — os separadores do dock; o 24 do
// botão padrão — NÃO cresce com o ecrã)
constexpr float ICON_SM_DP = 20.0f;
constexpr float ICON_MD_DP = 24.0f;

// o chrome estrutural (a régua do audit 1.3.6 — ficheiro:linha no
// RELATORIO-1.3.6.md §1): a barra de topo 46, a de estado 22, a fila do
// dock 30 e a pega 12 (o chrome do DockBudget), os 3 NÍVEIS de texto
// (11/13/20sp do IllusionType do Kotlin — label/body/title)
constexpr float TOPBAR_DP = 46.0f;
constexpr float STATUS_DP = 22.0f;
constexpr float DOCK_PEEK_DP = 30.0f;
constexpr float DOCK_HANDLE_DP = 12.0f;
constexpr float TEXT_LABEL_SP = 11.0f;
constexpr float TEXT_BODY_SP = 13.0f;
constexpr float TEXT_TITLE_SP = 20.0f;

// a AFERIÇÃO no 800×360dp do dono (a FASE 1.3.6 do c33_virtual): o
// ORÇAMENTO de altura do ecrã inteiro — a barra de topo + a de estado
// cercam o CORPO (360 − 46 − 22 = 292) e o corpo VIEWPORT+DOCK segue o
// DockBudget (teto = corpo − 160; default 38%)
constexpr float AUDIT_W_DP = 800.0f;
constexpr float AUDIT_H_DP = 360.0f;
constexpr float AUDIT_PX_X = 1600.0f;   // o mesmo ecrã a 2x (o print)
constexpr float AUDIT_PX_Y = 720.0f;

inline float auditBodyDp() { return AUDIT_H_DP - TOPBAR_DP - STATUS_DP; }

// as LARGURAS do EditorMeasure (a régua da hierarquia/inspector no
// 800dp: 20%/24% com os pisos 160/180 — o pin afere que a viewport do
// MEIO fica com >= 50% de 800)
constexpr float HIER_PCT = 0.20f;
constexpr float HIER_MIN_DP = 160.0f;
constexpr float HIER_MAX_DP = 300.0f;
constexpr float INSP_PCT = 0.24f;
constexpr float INSP_MIN_DP = 180.0f;
constexpr float INSP_MAX_DP = 280.0f;
constexpr float VIEWPORT_MIN_PCT = 0.50f;
constexpr float HANDLES_DP = 20.0f;

inline float hierAt(float screenW) {
    float w = screenW * HIER_PCT;
    return w < HIER_MIN_DP ? HIER_MIN_DP : (w > HIER_MAX_DP ? HIER_MAX_DP : w);
}
inline float inspAt(float screenW) {
    float w = screenW * INSP_PCT;
    return w < INSP_MIN_DP ? INSP_MIN_DP : (w > INSP_MAX_DP ? INSP_MAX_DP : w);
}
inline float viewportAt(float screenW) {
    return screenW - hierAt(screenW) - inspAt(screenW) - HANDLES_DP;
}

} }  // namespace vv::chromedims
