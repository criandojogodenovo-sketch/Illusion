// ui/DialogRuntime.cpp — 1.2.12 (ADR-008 P3 · a FASE 5): o runtime do
// painel de diálogo (a implementação do contrato em DialogRuntime.h).
//
// A LIÇÃO DA CASA aplicada: (1) a GEOMETRIA é dp() — a lei R-018 (o
// deslocamento escala com a densidade como TODO o layout); (2) o wrap do
// texto é o textwrap de sempre (por PALAVRAS — o pin afere as linhas);
// (3) o painel SÓ reclama os dedos que NASCEM dentro dele (o critério do
// ADR-008 — o joystick segue livre fora); (4) as condições falhadas
// ESCONDEM a opção e o erro sobe (nunca crash — o padrão do clampFields).
#include "ui/DialogRuntime.h"

#include "core/Scene.h"
#include "core/Tic.h"
#include "platform/EngineLog.h"
#include "ui/TextFit.h"
#include "ui/Theme.h"
#include "ui/UiContext.h"

#include <cstdio>
#include <vector>

namespace vv {
namespace dlg {

namespace {

// encontra o 1.º TIC ATIVO com DialogComp pelo nome (o padrão Wind/Água)
const Tic* dialogTicByName(const Scene& scene, const std::string& name) {
    const Handle h = scene.find(name);
    if (!h.valid()) {
        return nullptr;
    }
    const Tic* t = scene.get(h);
    if (!t) {
        return nullptr;
    }
    if (!scene.components().dialogs().find(t->handle)) {
        return nullptr;
    }
    return t;
}

const DialogComp* compOf(const Scene& scene, const State& st) {
    if (!st.valid()) {
        return nullptr;
    }
    const Tic* t = scene.get(st.owner);
    if (!t) {
        return nullptr;
    }
    return scene.components().dialogs().find(t->handle);
}

// avalia UMA condição de opção: "" = visível; a condição verdadeira =
// visível; FALSA ou ERRO = escondida (o err sobe para o log do chamador
// — o painel nunca crasha por uma condição mal escrita)
bool condShows(const Host& host, const std::string& cond, bool& vis,
               std::string& err) {
    vis = true;
    if (cond.empty() || !host.evalCond) {
        return true;   // sem condição (ou sem host de testes) = sempre
    }
    bool out = false;
    std::string cerr;
    if (!host.evalCond(cond, out, cerr)) {
        err = cerr;
        vis = false;   // erro = esconde (o honesto; o err ensina no log)
        return false;
    }
    vis = out;
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// A MÁQUINA (abrir/fechar/avançar/escolher — puro; os pins afiram tudo)
// ---------------------------------------------------------------------------

bool open(const Scene& scene, const std::string& ticName, State& st,
          const Host& host, std::string& err) {
    err.clear();
    const Tic* t = dialogTicByName(scene, ticName);
    if (!t) {
        // o erro ENSINA (o padrão do playSound: o caminho + o que fazer)
        err = "dialog(): o TIC '" + ticName +
              "' não existe ou não tem componente de diálogo (cria-o com o "
              "preset «Diálogo» no menu «+»)";
        return false;
    }
    const DialogComp* dc = scene.components().dialogs().find(t->handle);
    if (!dc) {
        err = "dialog(): o TIC '" + ticName + "' perdeu o componente";
        return false;
    }
    if (dc->falas.empty()) {
        err = "dialog(): o diálogo '" + ticName +
              "' não tem falas (acrescenta-as na aba Diálogos)";
        return false;
    }
    st.owner = t->handle;
    st.line = 0;
    st.armed = false;
    refreshConds(scene, st, host);
    return true;
}

void close(State& st) {
    st.owner = Handle::invalid();
    st.line = -1;
    st.armed = false;
    st.aVis = false;
    st.bVis = false;
}

std::string activeName(const Scene& scene, const State& st) {
    if (!st.valid()) {
        return "";
    }
    const Tic* t = scene.get(st.owner);
    return t ? t->name : "";
}

void refreshConds(const Scene& scene, State& st, const Host& host) {
    const DialogComp* dc = compOf(scene, st);
    st.aVis = false;
    st.bVis = false;
    if (!dc || st.line < 0 ||
        static_cast<size_t>(st.line) >= dc->falas.size()) {
        return;
    }
    const DialogComp::Fala& f = dc->falas[static_cast<size_t>(st.line)];
    bool vis = false;
    std::string cerr;
    if (!condShows(host, f.condA, vis, cerr)) {
        elog::warn("dlg: a condição A '%s' falhou (%s) — a opção esconde",
                   f.condA.c_str(), cerr.c_str());
    }
    st.aVis = vis && !f.optA.empty();
    vis = false;
    cerr.clear();
    if (!condShows(host, f.condB, vis, cerr)) {
        elog::warn("dlg: a condição B '%s' falhou (%s) — a opção esconde",
                   f.condB.c_str(), cerr.c_str());
    }
    st.bVis = vis && !f.optB.empty();
}

void advance(const Scene& scene, State& st, const Host& host) {
    const DialogComp* dc = compOf(scene, st);
    if (!dc) {
        close(st);
        return;
    }
    const i32 next = st.line + 1;
    if (next < 0 || static_cast<size_t>(next) >= dc->falas.size()) {
        close(st);   // a última fala — a conversa acabou
        return;
    }
    st.line = next;
    refreshConds(scene, st, host);
}

void choose(const Scene& scene, State& st, u32 opt, const Host& host,
            std::string& err) {
    err.clear();
    const DialogComp* dc = compOf(scene, st);
    if (!dc || st.line < 0 ||
        static_cast<size_t>(st.line) >= dc->falas.size()) {
        close(st);
        return;
    }
    const DialogComp::Fala& f = dc->falas[static_cast<size_t>(st.line)];
    const bool vis = opt == 0 ? st.aVis : st.bVis;
    const std::string& rot = opt == 0 ? f.optA : f.optB;
    if (!vis || rot.empty()) {
        return;   // a opção não estava aí — o toque não era dela
    }
    // os COMANDOS da escolha correm ANTES do salto (a escolha manda; o
    // erro do comando é reportado MAS o salto acontece — o jogador escolheu)
    const std::string& cmds = opt == 0 ? f.cmdA : f.cmdB;
    if (!cmds.empty()) {
        if (!host.runCmds || !host.runCmds(cmds, err)) {
            // o err sobe (o chamador loga); a conversa SEGUE
        }
    }
    const i32 dest = dlgdata::resolveNext(opt == 0 ? f.nextA : f.nextB,
                                          dc->falas.size());
    if (dest < 0) {
        close(st);
        return;
    }
    st.line = dest;
    refreshConds(scene, st, host);
}

// ---------------------------------------------------------------------------
// A GEOMETRIA (dp — a lei R-018; o pin afere no C33 1600×720@2.0)
// ---------------------------------------------------------------------------

PanelLayout panelLayout(f32 sw, f32 sh, const safe::Insets& ins, bool two) {
    PanelLayout L;
    const f32 uw = sw - ins.left - ins.right;
    const f32 uh = sh - ins.top - ins.bottom;
    if (uw <= 0.0f || uh <= 0.0f) {
        return L;   // o ecrã degenerado — o painel some (nunca NaN)
    }
    L.pad = theme::dp(10.0f);
    L.w = uw * 0.92f;
    L.x = ins.left + (uw - L.w) * 0.5f;
    L.lineH = theme::dp(20.0f);
    L.maxLines = 3;
    // o botão de opção: ≥40dp de alvo (a regra da casa) — no C33 (2.0)
    // são 46dp reais de altura e ~43% da largura útil por botão
    L.btnH = theme::dp(46.0f);
    const f32 nameH = theme::dp(18.0f);
    const f32 textH = L.lineH * static_cast<f32>(L.maxLines);
    L.h = L.pad * 2.0f + nameH + textH + theme::dp(6.0f) +
          (two ? L.btnH + theme::dp(8.0f) : 0.0f);
    // o teto: o painel nunca passa de metade do ecrã (o jogo continua
    // visível por trás — o diálogo NÃO pausa o mundo)
    if (L.h > uh * 0.5f) {
        L.h = uh * 0.5f;
    }
    L.y = ins.top + uh - L.h;
    L.nameY = L.y + L.pad + theme::dp(13.0f);
    L.textY = L.nameY + nameH;
    L.btnY = L.y + L.h - L.pad - L.btnH;
    L.btnW = (L.w - L.pad * 3.0f) * 0.5f;
    L.btnAx = L.x + L.pad;
    L.btnBx = L.x + L.w - L.pad - L.btnW;
    return L;
}

// ---------------------------------------------------------------------------
// O FEED (o protocolo PlayWidgets: armar no press DENTRO; agir no release)
// ---------------------------------------------------------------------------

u32 feed(const Scene& scene, State& st, const InputState& in,
         const Host& host, f32 sw, f32 sh, const safe::Insets& ins,
         std::string& err) {
    err.clear();
    if (!st.valid()) {
        return 0;   // sem diálogo — nada reclamado (o jogo segue)
    }
    const DialogComp* dc = compOf(scene, st);
    if (!dc) {
        close(st);
        return 0;
    }
    const bool two = st.aVis || st.bVis;
    const PanelLayout L = panelLayout(sw, sh, ins, two);
    // o release do gesto armado (o MESMO protocolo do g_playUi: armar no
    // press, agir no release DENTRO, desarmar quando o dedo sai)
    if (st.armed) {
        if (!in.down(st.slot)) {
            // o release (ou o cancel): o gesto morre aqui — o toque
            // AGIU só se o dedo largou dentro do painel
            f32 x = 0.0f;
            f32 y = 0.0f;
            in.pos(st.slot, x, y);
            if (in.released(st.slot) && L.inside(x, y)) {
                if (L.insideA(x, y) && st.aVis) {
                    choose(scene, st, 0, host, err);
                } else if (L.insideB(x, y) && st.bVis) {
                    choose(scene, st, 1, host, err);
                } else if (!two) {
                    advance(scene, st, host);   // a fala sem opções avança
                }
                // com opções, o toque no CORPO não anda (só a escolha)
            }
            st.armed = false;
            return 1u << st.slot;
        }
        return 1u << st.slot;   // o gesto em curso mantém o slot preso
    }
    // o press NOVO dentro do painel ARMA (o slot é reclamado — o dedo
    // nunca desce ao joystick por trás do diálogo)
    for (u32 s = 0; s < kMaxPointerSlots; ++s) {
        if (!in.pressed(s)) {
            continue;
        }
        f32 x = 0.0f;
        f32 y = 0.0f;
        in.pos(s, x, y);
        if (L.inside(x, y)) {
            st.armed = true;
            st.slot = s;
            return 1u << s;
        }
    }
    return 0;   // o press FORA do painel NÃO é reclamado (o joystick livre)
}

// ---------------------------------------------------------------------------
// O DRAW (o vidro da casa; o texto quebrado por palavras)
// ---------------------------------------------------------------------------

void draw(const UiContext& uictx, const Scene& scene, const State& st,
          f32 sw, f32 sh, const safe::Insets& ins) {
    if (!st.valid()) {
        return;
    }
    const DialogComp* dc = compOf(scene, st);
    if (!dc || st.line < 0 ||
        static_cast<size_t>(st.line) >= dc->falas.size()) {
        return;
    }
    const DialogComp::Fala& f = dc->falas[static_cast<size_t>(st.line)];
    const bool two = st.aVis || st.bVis;
    const PanelLayout L = panelLayout(sw, sh, ins, two);

    UiContext& ui = const_cast<UiContext&>(uictx);   // o draw muta os batches
    // o painel: o vidro da casa + a linha do topo (a assinatura do cristal)
    ui.panelRounded(L.x, L.y, L.w, L.h, theme::dp(theme::kRadiusCard),
                    theme::kTheme.surface);
    ui.glassTopLine(L.x, L.y, L.w);
    // o NOME de quem fala (o acento da brasa — o destaque único)
    if (!f.who.empty()) {
        ui.labelStyled(L.x + L.pad, L.nameY, f.who.c_str(),
                       theme::kTheme.accent, 1.0f, 1u);
    }
    // o TEXTO da fala: o wrap por palavras (o MESMO das Docs) — as linhas
    // que cabem desenham, as outras cortam honestas (o teto maxLines)
    {
        const f32 maxW = L.w - L.pad * 2.0f;
        std::vector<textwrap::Line> lines;
        textwrap::wrap(f.text.c_str(), maxW,
                       [&ui](const char* s) {
                           return ui.fontWidth(s);
                       },
                       lines);
        u32 shown = 0;
        for (const textwrap::Line& ln : lines) {
            if (shown >= L.maxLines) {
                break;
            }
            char buf[512];
            const u32 len = ln.len < sizeof(buf) - 1
                                ? ln.len
                                : static_cast<u32>(sizeof(buf) - 1);
            std::snprintf(buf, sizeof(buf), "%.*s", static_cast<int>(len),
                          f.text.c_str() + ln.begin);
            ui.label(L.x + L.pad,
                     L.textY + L.lineH * static_cast<f32>(shown), buf,
                     theme::kTheme.text1);
            ++shown;
        }
    }
    // as OPÇÕES: 2 botões lado a lado (o ativo a brasa — o gradiente
    // accent→accent2 do design system; o inativo nem desenha)
    if (two) {
        auto putOpt = [&](f32 bx, const char* rot) {
            ui.panelRoundedGradientV(bx, L.btnY, L.btnW, L.btnH,
                                     theme::dp(theme::kRadiusCard),
                                     theme::kTheme.accent,
                                     theme::kTheme.accent2);
            ui.labelStyled(bx + L.btnW * 0.5f -
                               ui.fontWidth(rot) * 0.5f,
                           L.btnY + L.btnH * 0.5f + theme::dp(6.0f), rot,
                           theme::kTheme.accentInk, 1.0f, 1u);
        };
        if (st.aVis && !f.optA.empty()) {
            putOpt(L.btnAx, f.optA.c_str());
        }
        if (st.bVis && !f.optB.empty()) {
            putOpt(L.btnBx, f.optB.c_str());
        }
    }
}

} // namespace dlg
} // namespace vv
