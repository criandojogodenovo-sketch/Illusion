#pragma once
// ui/PlayWidgets.h — 1.2.7 (ADR-005 P1/P2): o runtime de INPUT dos widgets
// de JOGO em Play — o foco/escrita do InputText (teclado in-app) e o drag do
// ScrollVert. GL-free no núcleo (o draw sai por UiContext — os testes leem
// os batches); a cena e o InputState são as dependências (host-afervel).
//
// O INPUTTEXT (P1): o toque no campo FOCa (inputTextAt — o hit-test da
// árvore) e o main abre o TECLADO IN-APP de sempre (o drawTextInput do
// editor, purpose 19 — o MESMO keyboardLayout: uma só fonte de geometria).
// A escrita é AO VIVO: inputTextSync aplica o delta do buffer ao Control
// por writeInputText (o hook onInput filtra/recusa tecla a tecla); o anel
// de foco + o caret são do drawInputFocus (o drawElement do campo é puro).
// O DEDO DO TECLADO NUNCA VAI AO JOYSTICK: playKbClaimedSlots devolve a
// máscara dos slots nascidos DENTRO do diálogo — o main passa-a ao
// feedTouchControls (o joystick segue LIVRE fora do diálogo — o critério
// do ADR-005 «escrever não rouba o dedo do joystick»).
//
// O SCROLLVERT (P2): o conteúdo vive nos FILHOS (parent = nome do TIC
// scroll — o resolver dispõe como o VBox com offset −scroll); o drag é a
// máquina PURA scroll::State do ScrollMath de sempre (F4.1 — beginDrag/
// dragTo/endDrag com clamp severo); o TAP (< kTapPx) re-despacha à ação do
// botão filho sob o dedo (o protocolo «drag em qualquer sítio = scroll,
// tap num item = ação» do ScrollMath). O valor vive em elem.scroll (o
// .goni transporta-o só quando != 0).
#include "ui/UiRuntime.h"   // UiActionCtx + collectUiTree/hit-test da árvore
#include "platform/InputState.h"   // kMaxPointerSlots + os slots injetáveis

namespace vv {

class UiContext;

namespace ui {

// ---- InputText (P1): o foco + a escrita ao vivo ---------------------------

// o TIC do Control InputText sob o toque (invalid = nenhum) — o FOCO do Play
Handle inputTextAt(const Scene& scene, f32 x, f32 y, f32 sw, f32 sh,
                   const safe::Insets& ins);

// aplica o delta do buffer do teclado AO VIVO ao Control (cresce = teclas
// novas; encolhe = APAGA; writeInputText passa PELO hook onInput — o hook
// pode FILTRAR o texto ou RECUSAR a tecla). Devolve o texto ACEITE (o que o
// campo TEM agora — o hook pode ter editado); TIC morto/sem Control devolve
// o `lastAccepted` tal qual. O chamador resincroniza o buffer do teclado por
// ESTE valor: tecla recusada = o buffer VOLTA ao aceite (a tecla "salta").
std::string inputTextSync(Scene& scene, Handle tic, const char* buf,
                          const std::string& lastAccepted);

// o anel de foco + o caret no campo focado (desenhado por cima do canvas em
// Play; `nowS` = o relógio em segundos — o caret pisca: 0.6s ligado/1s).
// Devolve false se o TIC morreu/é inválido (o chamador desarma o foco).
bool drawInputFocus(UiContext& uictx, const Scene& scene, Handle tic,
                    f32 sw, f32 sh, const safe::Insets& ins, double nowS);

// a máscara de slots do TECLADO in-app (o rect do diálogo do keyboardLayout
// — o MESMO teclado do editor): press/down DENTRO do diálogo é do teclado —
// o main exclui-os do feedTouchControls (o joystick segue livre FORA dele)
u32 playKbClaimedSlots(const InputState& in, f32 sw, f32 sh,
                       const safe::Insets& ins);

// ---- ScrollVert (P2): o drag do conteúdo ----------------------------------

// o viewport de scroll sob o ponto (o TIC dono + o rect + os limites)
struct ScrollView {
    Handle tic{};             // o TIC do Control ScrollVert (invalid = nenhum)
    UiRect viewport{};        // o rect do viewport no ecrã
    f32   contentH = 0.0f;   // a altura TOTAL do conteúdo (filhos + pads)
    f32   maxOff    = 0.0f;  // scroll::maxOffset(contentH, viewport.h)
    bool  valid() const { return tic.valid(); }
};
ScrollView scrollAt(const Scene& scene, f32 x, f32 y, f32 sw, f32 sh,
                    const safe::Insets& ins);

// o estado do drag (a máquina scroll::State + o dono do gesto; UM dedo por
// vez — o último press ganha, o protocolo de 1 dedo do ScrollMath F4.1)
struct ScrollDrag {
    scroll::State st;    // a matemática pura de sempre (offset/clamp/tap)
    Handle tic{};         // o TIC do Control ScrollVert em drag
    u32   slot = 0;       // o slot do dedo dono
    bool  armed = false;  // um gesto em curso
    f32   viewportH = 0.0f;   // cache (o drag continua fora do viewport)
    f32   contentH  = 0.0f;
};

// alimenta o drag: press dentro de um viewport ARMA o gesto (o slot é
// RECLAMADO — os botões FILHO não armam; o TAP re-despacha a AÇÃO deles no
// release com deslocação < kTapPx); o move escreve elem.scroll CLAMPADO no
// Control (a fonte da verdade — o resolver lê-o no frame seguinte).
// Devolve a máscara de slots reclamados. `preClaimed` = o teclado/etc.
u32 feedScrollDrag(Scene& scene, const InputState& in, ScrollDrag& drag,
                   f32 sw, f32 sh, const safe::Insets& ins,
                   const UiActionCtx& ctx, u32 preClaimed = 0);

// ---- Slider/Toggle (1.2.22 · Bloco C — os widgets de VALOR) ---------------

// o estado do gesto (UM dedo por vez — o molde do ScrollDrag): o SLIDER
// arrasta (o move escreve elem.value pela fração do rect no ecrã) e o
// TOGGLE alterna no RELEASE (o protocolo press→release do botão de sempre)
struct ValueWidgetDrag {
    Handle tic{};             // o TIC do Control Slider em drag
    u32   slot = 0;           // o slot do dedo dono
    bool  armed = false;      // um drag de slider em curso
    UiRect rect{};            // o rect do slider (cache — o drag continua fora)
    // o TOGGLE armado no press (o flip acontece no release do MESMO TIC)
    Handle toggleTic{};       // o TIC do Control Toggle armado
    u32   toggleSlot = 0;     // o slot do dedo do toggle
    bool  toggleArmed = false;
};

// alimenta os widgets de valor em Play: press num Slider ARMA o drag (o
// slot é RECLAMADO — o dedo não vai ao joystick) e o move escreve
// elem.value = vmin + fração×(vmax−vmin) CLAMPADA (a fonte da verdade);
// press num Toggle ARMA-o e o RELEASE NO MESMO TIC alterna elem.value
// 0↔1 (o protocolo do botão — nada dispara se o dedo sair). Devolve a
// máscara de slots reclamados. `preClaimed` = o teclado/scroll/etc.
u32 feedValueWidgets(Scene& scene, const InputState& in,
                     ValueWidgetDrag& drag, f32 sw, f32 sh,
                     const safe::Insets& ins, u32 preClaimed = 0);

} // namespace ui
} // namespace vv
