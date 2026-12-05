#pragma once
// ui/DialogRuntime.h — 1.2.12 (ADR-008 P3 · a FASE 5 do dono): o runtime
// do PAINEL DE DIÁLOGO em Play — a máquina de estados, o feed do dedo e
// o draw (o molde PlayWidgets da 1.2.7: o núcleo é PURO e host-afervel;
// o draw sai por UiContext).
//
// O PAINEL (o UiRuntime do ADR-008: «painel UiRuntime — os Control/Button
// e as ações declarativas já existem»): o vidro da casa ancorado ao FUNDO
// do ecrã com o NOME de quem fala, o TEXTO da fala (quebrado por palavras
// — o textwrap de sempre) e até 2 BOTÕES de opção lado a lado (os alvos
// de toque ≥40dp da regra da casa). A FALA sem opções visíveis AVANÇA por
// toque no painel; com opções o toque no painel NÃO avança (só a escolha
// anda — o contrato dos ramos).
//
// O DEDO (o critério do ADR-008 «a UI não rouba o dedo do joystick»): o
// feed SÓ reclama os dedos que NASCEM DENTRO do painel (a máscara de
// slots devolvida sai no preClaimed do feedTouchControls — o joystick
// segue LIVRE fora do painel; o MESMO protocolo do teclado do InputText).
//
// AS CONDIÇÕES E OS COMANDOS são TEXTO V.ONI da DialogComp e correm pela
// V.ONI do PRÓPRIO TIC do diálogo (o dlg::Host pede ao VoniSystem; os
// testes injetam hosts falsos — a lição do «teste da FUNÇÃO, não do
// ponteiro» da 1.2.11): a condição FALSA esconde a opção (o erro vira
// err e a opção esconde — nunca crash); os comandos correm ao ESCOLHER e
// o salto acontece NA MESMA (o erro do comando é logado pelo chamador).
//
// GL-free no núcleo (o draw é o único sítio com UiContext; os pins afiram
// a máquina, o feed e a GEOMETRIA — sem rasterizar).
#include "components/DialogComp.h"
#include "core/Handle.h"
#include "core/Types.h"
#include "platform/InputState.h"   // kMaxPointerSlots + os slots injetáveis
#include "ui/SafeArea.h"

#include <functional>
#include <string>

namespace vv {

class Scene;
class UiContext;

namespace dlg {

// as ligações à V.ONI (o main liga ao VoniSystem; os testes injetam)
struct Host {
    // avalia a CONDIÇÃO no contexto do TIC dono do diálogo ("" → true);
    // false do return = a condição FALHOU a avaliar (o err diz porquê)
    std::function<bool(const std::string& expr, bool& out,
                       std::string& err)>
        evalCond;
    // corre os COMANDOS da escolha ("" → true); false = erro (o err ensina)
    std::function<bool(const std::string& cmds, std::string& err)> runCmds;
};

// o estado do diálogo aberto (vive no main; morre ao sair do Play)
struct State {
    Handle owner{};         // o TIC do DialogComp (invalid = fechado)
    i32    line = -1;       // a linha corrente (-1 = fechado)
    bool   aVis = false;    // a opção A está visível (a condição deixou)
    bool   bVis = false;    // a opção B está visível
    u32    slot = 0;        // o dedo armado (o gesto de escolha)
    bool   armed = false;

    bool valid() const { return line >= 0 && owner.valid(); }
};

// ABRE o diálogo do TIC com esse NOME (o 1.º com DialogComp ativo); avalia
// as condições da 1.ª linha. err honesto: TIC não existe / sem DialogComp /
// sem falas. Um diálogo JÁ aberto é FECHADO (o novo manda — o último pedido
// é o rei, o MESMO contrato do openPlayInputText).
bool open(const Scene& scene, const std::string& ticName, State& st,
          const Host& host, std::string& err);

// FECHA (o dialogClose() da V.ONI, o fim das falas e o leavePlayMode)
void close(State& st);

// o nome do TIC do diálogo aberto ("" = nenhum — o dialogoAtivo() da V.ONI)
std::string activeName(const Scene& scene, const State& st);

// RE-AVALIA as condições das opções da linha CORRENTE (o open/advance/
// choose chamam; a condição falsa ou ERRADA esconde a opção — o erro vai
// para o log, nunca para o crash)
void refreshConds(const Scene& scene, State& st, const Host& host);

// AVANÇA para a linha SEGUINTE (a fala sem opções por toque; a última
// fecha) — PURO; re-avalia as condições da linha nova
void advance(const Scene& scene, State& st, const Host& host);

// ESCOLHE a opção 0 (A) ou 1 (B): corre os comandos, salta ao destino
// (-1 fecha; além do fim fecha — o dlgdata::resolveNext). A opção
// INVISÍVEL é recusada em silêncio (não havia botão — nunca um salto
// fantasma por um toque que o painel não mostrou).
void choose(const Scene& scene, State& st, u32 opt, const Host& host,
            std::string& err);

// ---- A GEOMETRIA (pura — o pin afere sem rasterizar) ----------------------
// o painel ancorado ao fundo: o vidro + o nome + até 3 linhas de texto +
// os 2 botões lado a lado (≥40dp no C33 — a regra da casa)
struct PanelLayout {
    f32 x = 0, y = 0, w = 0, h = 0;   // o rect do painel
    f32 pad = 0;                      // o acolchoamento interno
    f32 nameY = 0;                    // a baseline do NOME
    f32 textY = 0;                    // a baseline da 1.ª linha do texto
    f32 lineH = 0;                    // o passo de linha do texto
    u32 maxLines = 3;                 // as linhas visíveis (o resto corta)
    f32 btnY = 0, btnH = 0;           // os botões de opção
    f32 btnAx = 0, btnBx = 0, btnW = 0;   // os rects X dos 2 botões
    bool inside(f32 px, f32 py) const {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
    bool insideA(f32 px, f32 py) const {
        return px >= btnAx && px <= btnAx + btnW && py >= btnY &&
               py <= btnY + btnH;
    }
    bool insideB(f32 px, f32 py) const {
        return px >= btnBx && px <= btnBx + btnW && py >= btnY &&
               py <= btnY + btnH;
    }
};

// `two` = há botões para desenhar (a linha tem opções VISÍVEIS)
PanelLayout panelLayout(f32 sw, f32 sh, const safe::Insets& ins, bool two);

// ---- O FEED (o input puro; devolve a máscara de slots RECLAMADOS) ---------
// o protocolo do PlayWidgets: press DENTRO do painel ARMA (o slot é
// reclamado — o dedo não desce ao joystick); o release DENTRO escolhe a
// opção sob o dedo ou AVANÇA (fala sem opções). O press FORA do painel
// NÃO é reclamado (a máscara 0 — o joystick segue livre).
u32 feed(const Scene& scene, State& st, const InputState& in,
         const Host& host, f32 sw, f32 sh, const safe::Insets& ins,
         std::string& err);

// ---- O DRAW (UiContext — o único sítio com GL) ----------------------------
// o vidro da casa: o painel + o nome (text2) + o texto (text1, até
// maxLines por textwrap) + os botões (o ativo a brasa) + a linha do topo
void draw(const UiContext& uictx, const Scene& scene, const State& st,
          f32 sw, f32 sh, const safe::Insets& ins);

} // namespace dlg
} // namespace vv
