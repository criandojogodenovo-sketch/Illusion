// ui/UiRuntime.cpp — runtime da UI criável (0.7.0): desenho, hit-test e ações.
//
// O desenho é 100% tema mono (quads + glifos do atlas; sem cores novas — as
// cores dos elementos são DADOS do utilizador, o default é o token PANEL).
// Tudo é afervel no CI: os testes leem os batches (solids/glyphs) e aferem
// geometria, z-order e ausência de sobreposição.
#include "ui/UiRuntime.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "core/Scene.h"
#include "ui/UiContext.h"
#include "platform/EngineLog.h"   // 0.8.9: erros LEGÍVEIS nos guards do resolver
#include <cmath>

namespace vv {
namespace ui {

// 0.8.6: declarações antecipadas (definidas no fundo do ficheiro)
bool uiRotatedRectHit(const UiRect& r, f32 rotDeg, f32 px, f32 py);
UiRect uiGizmoCornerRect(const UiRect& r, u32 corner, f32 size);
UiRect uiGizmoRotateHandleRect(const UiRect& r, f32 size);
f32 uiGizmoSnapRot(f32 deg);

namespace {

// (0.8.6: os tokens kLine/kText duplicados foram REMOVIDOS — o desenho usa
// os tokens do tema de UiContext.h direto: UMA fonte de verdade)

bool inRect(const UiRect& r, f32 x, f32 y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

// 0.8.6 — RAII da rotação por elemento (set/clear emparelhados; o clear
// corre MESMO com break/early-return dentro do switch)
struct ScopedQuadXform {
    UiContext& ui;
    ScopedQuadXform(UiContext& u, f32 cx, f32 cy, f32 radDeg) : ui(u) {
        ui.setQuadXform(cx, cy, radDeg * 0.01745329252f);
    }
    ~ScopedQuadXform() { ui.clearQuadXform(); }
    ScopedQuadXform(const ScopedQuadXform&) = delete;
    ScopedQuadXform& operator=(const ScopedQuadXform&) = delete;
};

} // namespace

// ---- menu (composto 0.7.3 — mas a geometria já serve o hit-test 0.7.0) -----

u32 menuLineCount(const UiElement& e) {
    if (e.text.empty()) {
        return 0;
    }
    u32 n = 1;
    for (char c : e.text) {
        if (c == '\n') {
            ++n;
        }
    }
    return n;
}

bool menuLineAt(const UiElement& e, u32 row, std::string& outLabel,
                std::string& outTarget) {
    if (row >= menuLineCount(e)) {
        return false;
    }
    u32 cur = 0;
    const char* start = e.text.c_str();
    const char* end = start;
    for (const char* p = start;; ++p) {
        if (*p == '\n' || *p == '\0') {
            if (cur == row) {
                end = p;
                break;
            }
            start = p + 1;
            ++cur;
        }
    }
    std::string line(start, static_cast<size_t>(end - start));
    const size_t gt = line.find('>');
    if (gt == std::string::npos) {
        outLabel = line;          // sem '>' → o alvo é o próprio label
        outTarget = line;
    } else {
        outLabel = line.substr(0, gt);
        outTarget = line.substr(gt + 1);
    }
    return true;
}

UiRect menuItemRect(const UiElement& e, const UiRect& base, u32 row) {
    const u32 n = menuLineCount(e);
    if (n == 0) {
        return base;
    }
    // 0.7.4: espaçamento entre itens — o rowH encolhe para os (n−1) vãos
    // caberem dentro do h do menu (spacing 0 = 0.7.3 exato: h/n por linha)
    const f32 gaps = static_cast<f32>(n - 1u) * (e.spacing > 0.0f ? e.spacing : 0.0f);
    const f32 rowH = base.h > gaps ? (base.h - gaps) / static_cast<f32>(n)
                                   : base.h / static_cast<f32>(n);
    return {base.x, base.y + static_cast<f32>(row) * (rowH + e.spacing),
            base.w, rowH};
}

// ---- 0.7.4: LAYOUT RESOLVER (containers + paridade — FONTE ÚNICA) -------------

namespace {

// estado do resolver (memo de tamanhos + guard de ciclos)
struct Resolver {
    const UiCanvas* c;
    f32 sw, sh;
    safe::Insets ins;
    CanvasLayout* out;
    // 0.8.4: limite do BUFFER do chamador — o resolver NUNCA escreve out[i]
    // com i >= cap (os painéis do editor usam arrays fixos de 32; escrever
    // além era CORRUPÇÃO DE MEMÓRIA — o "ecrã preto ao adicionar UI" do C33
    // quando o canvas passa 32 elementos)
    u32 count = 0;
    std::vector<f32> sizeW, sizeH;   // tamanho EFETIVO (eixo de conteúdo auto)
    std::vector<u8>  state;          // 0 = intocado, 1 = EM CURSO (ciclo), 2 = pronto
    // 0.8.9 (CRASH-PROOF): guard de ciclo do PLACEAT. O sizeOf SEMPRE teve
    // guard (state 1 = em curso devolve o tamanho manual), mas o placeAt
    // recursivo NÃO tinha NENHUM — um parent cíclico (ex.: container com
    // "colocar em" a SI PRÓPRIO, que o seletor permitia) recursava
    // INFINITAMENTE: stack exhaustion → SIGSEGV (crash-1790830406.dump do
    // C33). placing[i]=1 marca o CAMINHO atual; repetição = ciclo → ERRO
    // LEGÍVEL no log e o elemento fica órfão (rect zerado), NUNCA crash.
    std::vector<u8>  placing;
    u32  cyclesAborted = 0;          // contagem (teste do CI + diagnóstico)
};

// limite de profundidade dos traversals recursivos do resolver (0.8.9,
// CRASH-PROOF): uma cadeia legítima nunca excede `count` elementos; a
// margem é defesa extra. Ao atingir, ERRO LEGÍVEL em vez de stack overflow.
constexpr u32 kLayoutMaxDepth = 64;

// filhos de `i` = elementos com parent == nome do container i (ordem do
// array). O chamador itera o array todo (canvases pequenos; O(n²) ok).
inline bool isChildOf(const UiElement& child, const Resolver& r, i32 ci) {
    return !child.parent.empty() &&
           child.parent == r.c->elements[static_cast<size_t>(ci)].name;
}

// tamanho EFETIVO do elemento i (containers: eixo de conteúdo AUTO —
// recursivo nos filhos; ciclo/guard devolve o tamanho manual)
// 0.8.9: depth guard explícito (o state já guarda ciclos; o cap guarda
// cadeias absurdas — qualquer traversal recursivo do core tem teto).
void sizeOf(Resolver& r, i32 i, u32 depth = 0) {
    if (i < 0 || static_cast<u32>(i) >= r.count) {
        return;   // 0.8.4: fora do buffer do chamador — nem medi-lo
    }
    if (depth > kLayoutMaxDepth) {
        ++r.cyclesAborted;
        elog::error("ui: layout — profundidade > %u no elemento %d (cadeia "
                    "de parents demasiado longa); tamanho manual",
                    kLayoutMaxDepth, static_cast<int>(i));
        return;
    }
    if (r.state[static_cast<size_t>(i)] != 0u) {
        return;   // pronto (2) ou em curso (1 = ciclo → tamanho manual)
    }
    r.state[static_cast<size_t>(i)] = 1;
    const UiElement& e = r.c->elements[static_cast<size_t>(i)];
    f32 w = e.w, h = e.h;
    if (uiElementIsContainer(e.kind)) {
        // filhos visíveis (invisíveis COLAPSAM — não ocupam lugar)
        f32 content = 0.0f;
        u32 n = 0;
        // 0.8.4: só elementos dentro do cap do chamador (os vetores têm count)
        for (u32 j = 0; j < r.count; ++j) {
            const UiElement& ch = r.c->elements[j];
            if (!isChildOf(ch, r, i) || !ch.visible) {
                continue;
            }
            sizeOf(r, static_cast<i32>(j), depth + 1);
            content += (e.kind == UiElement::Kind::VBox) ? r.sizeH[j]
                                                         : r.sizeW[j];
            ++n;
        }
        const f32 total = 2.0f * e.pad + content +
                          (n > 0 ? static_cast<f32>(n - 1) * e.spacing : 0.0f);
        if (n > 0) {   // vazio mantém o tamanho manual (placeholder)
            if (e.kind == UiElement::Kind::VBox) {
                h = total;   // VBox: h AUTO, w manual
            } else {
                w = total;   // HBox: w AUTO, h manual
            }
        }
    }
    r.sizeW[static_cast<size_t>(i)] = w;
    r.sizeH[static_cast<size_t>(i)] = h;
    r.state[static_cast<size_t>(i)] = 2;
}

// dispõe o elemento i no rect dado (recursivo: containers dispõem filhos).
// Container INVISÍVEL: os filhos continuam a ser dispostos (rects válidos)
// mas TODOS ficam shown=false — escondidos em cascata.
// 0.8.9 (CRASH-PROOF): GUARD DE CICLO + PROFUNDIDADE. O placeAt recursivo
// não tinha NENHUM guard (o comentário antigo "o resolver guarda ciclos"
// só era verdade para o sizeOf): um parent cíclico (container pai de si
// próprio, ou A→B→A) recursava infinitamente até exaurir a stack — o
// SIGSEGV do crash-1790830406.dump. Agora: elemento JÁ no caminho atual
// (placing=1) = ciclo → ERRO LEGÍVEL no log, o ciclo fica por dispor
// (rect zerado = órfão, como o passo 3 já tratava) e a app SEGUE VIVA.
void placeAt(Resolver& r, i32 i, const UiRect& rect, bool parentShown,
             i32 parentIdx, u32 depth = 0) {
    if (i < 0 || static_cast<u32>(i) >= r.count) {
        return;   // 0.8.4: fora do buffer do chamador — NUNCA escrever out[i]
    }
    if (r.placing[static_cast<size_t>(i)] != 0u) {
        ++r.cyclesAborted;
        elog::error("ui: layout — CICLO de parents no elemento '%s' "
                    "(parent='%s'); elemento deixado por dispor "
                    "(sem crash — verifique 'colocar em')",
                    r.c->elements[static_cast<size_t>(i)].name.c_str(),
                    r.c->elements[static_cast<size_t>(i)].parent.c_str());
        return;   // ciclo: ABORTA com erro legível, NÃO recursa
    }
    if (depth > kLayoutMaxDepth) {
        ++r.cyclesAborted;
        elog::error("ui: layout — profundidade > %u no elemento '%s'; "
                    "elemento deixado por dispor",
                    kLayoutMaxDepth,
                    r.c->elements[static_cast<size_t>(i)].name.c_str());
        return;
    }
    const UiElement& e = r.c->elements[static_cast<size_t>(i)];
    const bool shown = parentShown && e.visible;
    CanvasLayout& L = r.out[static_cast<size_t>(i)];
    L.rect = rect;
    L.parentIdx = parentIdx;
    L.laid = parentIdx >= 0;
    L.shown = shown;
    if (!uiElementIsLayoutParent(e.kind)) {
        return;
    }
    r.placing[static_cast<size_t>(i)] = 1;   // 0.8.9: marca o CAMINHO atual
    const u32 placedHere = r.cyclesAborted;  // (diagnóstico: abortos deste ramo)
    // dispõe os filhos dentro do rect (ordem do array = ordem do layout)
    // 0.8.4: só elementos dentro do cap do chamador (os vetores têm count)
    const f32 sp = e.spacing;
    // 1.2.7 (ADR-005 P2): o ScrollVert dispõe como o VBox (coluna) MAS o
    // arranque desloca por −scroll (o viewport é FIXO — o h NÃO é auto) e
    // os filhos que caem FORA do rect ficam ao clip do draw (drawCanvas
    // recorta os filhos ao rect do pai) e ao clip do hit-test
    const bool scrollParent = e.kind == UiElement::Kind::ScrollVert;
    if (e.kind == UiElement::Kind::VBox || scrollParent) {
        f32 y = rect.y + e.pad - (scrollParent ? e.scroll : 0.0f);
        for (u32 j = 0; j < r.count; ++j) {
            const UiElement& ch = r.c->elements[j];
            if (!isChildOf(ch, r, i) || !ch.visible) {
                continue;
            }
            const f32 cw = r.sizeW[j];
            const f32 chh = r.sizeH[j];
            f32 x = rect.x + e.pad;
            if (e.align == UiElement::Align::Center) {
                x = rect.x + (rect.w - cw) * 0.5f;
            } else if (e.align == UiElement::Align::End) {
                x = rect.x + rect.w - e.pad - cw;
            }
            placeAt(r, static_cast<i32>(j), {x, y, cw, chh}, shown,
                    static_cast<i32>(i), depth + 1);
            y += chh + sp;
        }
    } else {   // HBox
        f32 x = rect.x + e.pad;
        for (u32 j = 0; j < r.count; ++j) {
            const UiElement& ch = r.c->elements[j];
            if (!isChildOf(ch, r, i) || !ch.visible) {
                continue;
            }
            const f32 cw = r.sizeW[j];
            const f32 chh = r.sizeH[j];
            f32 y = rect.y + e.pad;
            if (e.align == UiElement::Align::Center) {
                y = rect.y + (rect.h - chh) * 0.5f;
            } else if (e.align == UiElement::Align::End) {
                y = rect.y + rect.h - e.pad - chh;
            }
            placeAt(r, static_cast<i32>(j), {x, y, cw, chh}, shown,
                    static_cast<i32>(i), depth + 1);
            x += cw + sp;
        }
    }
    r.placing[static_cast<size_t>(i)] = 0;   // 0.8.9: sai do caminho atual
    (void)placedHere;
}

} // namespace

void resolveCanvasLayout(const UiCanvas& c, f32 sw, f32 sh,
                         const safe::Insets& ins,
                         CanvasLayout* out, u32 cap) {
    // 0.8.4 (fix do "ecrã preto ao adicionar UI" no C33): o resolver opera
    // SEMPRE dentro de cap — o buffer do chamador é autoridade (os editores
    // passam arrays fixos de 32; os runtimes passam vectors do tamanho da
    // cena). Antes, os loops abaixo iteravam n e o placeAt escrevia out[i]
    // além do fim do array = corrupção de stack/heap com 33+ elementos.
    const u32 n = static_cast<u32>(c.elements.size());
    const u32 count = n < cap ? n : cap;
    for (u32 i = 0; i < count; ++i) {
        out[i] = CanvasLayout{};   // zera (órfãos ficam com rect zerado até ao fallback)
    }
    if (n == 0 || count == 0) {
        return;
    }
    Resolver r{&c, sw, sh, ins, out, count,
                std::vector<f32>(count, 0.0f), std::vector<f32>(count, 0.0f),
                std::vector<u8>(count, 0), std::vector<u8>(count, 0), 0};
    // 1) tamanhos efetivos (memo + guard de ciclo) — até ao cap do chamador
    for (u32 i = 0; i < count; ++i) {
        sizeOf(r, static_cast<i32>(i));
    }
    // 2) posicionamento: TOPO primeiro (parent vazio OU pai inexistente),
    //    depois os filhos recursivamente via placeAt
    for (u32 i = 0; i < count; ++i) {
        const UiElement& e = c.elements[i];
        if (!e.parent.empty()) {
            const i32 pi = c.findElement(e.parent);
            // 1.2.7: o ScrollVert também dispõe filhos (uiElementIsLayoutParent)
            if (pi >= 0 &&
                uiElementIsLayoutParent(c.elements[static_cast<size_t>(pi)].kind)) {
                continue;   // filho legítimo — disposto pelo placeAt do pai
            }
        }
        // topo: âncoras próprias + tamanho efetivo no eixo de conteúdo
        UiRect rect = elementRect(e, sw, sh, ins);
        rect.w = r.sizeW[i];
        rect.h = r.sizeH[i];
        placeAt(r, static_cast<i32>(i), rect, true, -1);
    }
    // 3) órfãos/nao-dispostos (ciclos, pais invisíveis, pais mortos): ficam
    //    como TOPO (âncoras próprias, tamanho efetivo) — determinístico
    //    FASE 9 (loop ASan): o loop era `i < n` (TODOS os elementos) mas
    //    r.sizeW/r.sizeH/r.out têm tamanho `count` (o cap do chamador é a
    //    autoridade — 0.8.4) — com 33+ elementos e cap 32 o passo 3 lia/
    //    escrevia FORA dos buffers (stack no editor). O loop é o CAP.
    for (u32 i = 0; i < count; ++i) {
        if (!c.elements[i].parent.empty() && !r.out[i].laid) {
            const UiElement& e = c.elements[i];
            UiRect rect = elementRect(e, sw, sh, ins);
            rect.w = r.sizeW[i];
            rect.h = r.sizeH[i];
            placeAt(r, static_cast<i32>(i), rect, true, -1);
            r.out[i].laid = false;   // órfão de facto (o Inspector mostra)
        }
    }
}

// ---- desenho -------------------------------------------------------------------

// 0.7.4 — tint de textura de FUNDO: branco × alpha do elemento (a textura
// mostra as cores PRÓPRIAS; o alpha do elemento permite translucidez —
// antes o Image passava e.color ESCURO como tint e a imagem ficava quase
// preta)
static const f32* texTint(const UiElement& e) {
    static f32 t[4];
    t[0] = t[1] = t[2] = 1.0f;
    t[3] = e.color[3] < 0.0f ? 0.0f : e.color[3];
    return t;
}

bool drawElement(UiContext& uictx, const UiElement& e, const UiRect& r,
                 bool sel, UiElement::State st) {
    if (!e.visible || r.w <= 0.0f || r.h <= 0.0f) {
        return false;
    }
    const f32 line[4] = {theme::LINE[0], theme::LINE[1], theme::LINE[2], 1.0f};
    const f32 text[4] = {theme::TEXT[0], theme::TEXT[1], theme::TEXT[2], 1.0f};
    // 1.2.22 (Bloco C): A BRASA (#FF5A1F — o preenchimento dos widgets de
    // valor; o MESMO token do tema — zero hex novo, a lei das cores)
    const f32 brasa[4] = {theme::kTheme.accent[0], theme::kTheme.accent[1],
                          theme::kTheme.accent[2], 1.0f};
    // 0.7.4 — ESCALA DO CONTEXTO (paridade editor↔Play): no viewport 2D o
    // rect chega ESCALADO e TODOS os insetes/espessuras constantes deste
    // desenho escalam com ele (10*k, 20*k, molduras*k...) — o mini-canvas é
    // o Play REDUZIDO ao pixel; no Play k = 1 (comportamento 0.7.3 exato)
    const f32 k = uictx.textScale();

    // 1.3.7 (AUDITORIA-UI §1/§4-C3) — OS ESTILOS REAIS no MESMO código do
    // Play: o RAIO (panelRounded/frameRounded — os primitivos da casa já
    // existiam para o CHROME do editor; agora o JOGO os usa), a SOMBRA (o
    // quad translúcido deslocado por baixo — a simulação honesta, zero
    // blur) e o ESTADO Down (o botão ARMADO acende brasa — o feedback que
    // faltava). radius=0/shadow=0 = o desenho de sempre, byte a byte.
    const bool rounded = e.radius > 0.0f;
    const f32 rad = e.radius * k;   // o raio ESCALA com o contexto (paridade)
    auto drawShadow = [&]() {
        if (e.shadow <= 0.0f) return;
        const f32 o = e.shadow * k;
        const f32 sh[4] = {0.0f, 0.0f, 0.0f, 0.35f};
        if (rounded) {
            uictx.panelRounded(r.x + o, r.y + o, r.w, r.h, rad, sh);
        } else {
            uictx.panel(r.x + o, r.y + o, r.w, r.h, sh);
        }
    };
    auto drawFill = [&](const f32 col[4]) {
        if (rounded) {
            uictx.panelRounded(r.x, r.y, r.w, r.h, rad, col);
        } else {
            uictx.panel(r.x, r.y, r.w, r.h, col);
        }
    };
    auto drawFrame = [&](f32 t, const f32 col[4]) {
        if (rounded) {
            uictx.frameRounded(r.x, r.y, r.w, r.h, t, rad, col);
        } else {
            uictx.frame(r.x, r.y, r.w, r.h, t, col);
        }
    };
    // 1.3.7 — o ESTADO (as TRÊS caras): Normal (a de sempre) · Down (o dedo
    // em cima do botão ARMADO — o fill mistura a BRASA 25% e a moldura
    // ACENDE) · Hot (o cursor por cima — clareia 12%; no toque não vive,
    // fica para o editor). O print «sem feedback» morre AQUI.
    const bool down = st == UiElement::State::Down;
    const bool hot = st == UiElement::State::Hot;
    f32 fillS[4];
    auto stateFillInto = [&](const f32 col[4]) -> const f32* {
        for (int i = 0; i < 4; ++i) fillS[i] = col[i];
        const f32 mix = down ? 0.25f : (hot ? 0.12f : 0.0f);
        if (mix > 0.0f) {
            for (int i = 0; i < 3; ++i) {
                fillS[i] = col[i] * (1.0f - mix) + brasa[i] * mix;
            }
        }
        return fillS;
    };
    // a moldura do elemento COM ESTADO (Button/Menu: o Down acende a BRASA)
    const f32* const stateFrameColor = down ? brasa : text;

    // 0.8.6 — ROTAÇÃO do elemento (não-containers): TODOS os quads emitidos
    // abaixo (fundo/textura/texto) giram à volta do centro do rect. O clip
    // dos filhos/scroll continua axis-aligned (documentado).
    // 1.2.7: o ScrollVert também é pai de LAYOUT (filhos axis-aligned)
    const bool rotated = e.rot != 0.0f && !uiElementIsLayoutParent(e.kind);
    const ScopedQuadXform xform(uictx, r.x + r.w * 0.5f, r.y + r.h * 0.5f,
                                rotated ? e.rot : 0.0f);

    // 0.8.6 — TEXTO COM TIPOGRAFIA do elemento (fitted + fonte/estilo):
    // caminho comum de todos os textos DO elemento (o chrome do editor
    // continua pelo labelFitted normal)
    const bool styled = e.fontScale != 1.0f ||
                        e.textStyle != UiElement::TextStyle::Normal;
    auto fText = [&](f32 x, f32 baseY, const char* s, f32 maxW) {
        if (!styled) {
            uictx.labelFitted(x, baseY, s, text, maxW);
            return;
        }
        const f32 fs = e.fontScale;
        char buf[256];
        textfit::ellipsize(s, maxW,
                           [&](const char* t) {
                               return uictx.fontWidth(t) * fs;
                           },
                           buf, sizeof(buf));
        uictx.labelStyled(x, baseY, buf, text, fs,
                          static_cast<u8>(e.textStyle));
    };
    // métricas ESCALADAS pela fonte do elemento (centragens verticais)
    auto fMetrics = [&]() {
        const TextMetrics tm = uictx.textMetrics();
        if (!styled) {
            return tm;
        }
        return TextMetrics{tm.ascent * e.fontScale, tm.descent * e.fontScale};
    };

    switch (e.kind) {
        case UiElement::Kind::Panel:
            // 0.7.4: textura de fundo OPCIONAL (tex: no Inspector — ref em
            // e.image). Com textura: quad texturizado + moldura; sem
            // resolver/textura: fill sólido honesto (nunca finge)
            drawShadow();
            if (!e.image.empty() &&
                uictx.imageQuad(r.x, r.y, r.w, r.h, e.image, texTint(e))) {
                drawFrame(1.0f * k, line);
                break;
            }
            drawFill(e.color);
            drawFrame(1.0f * k, line);
            break;

        case UiElement::Kind::Label: {
            // 0.7.4 — SÓ TEXTO por default: fundo TRANSPARENTE (alpha 0;
            // o fix do C33 "Label com fundo claro fixo"). Fundo OPCIONAL:
            // alpha > 0 desenha o painel com a cor COM ALPHA do elemento.
            if (e.color[3] > 0.001f) {
                drawShadow();
                drawFill(e.color);
            }
            // texto centrado verticalmente, fitted à largura (nunca sai);
            // 1.3.7 — o INSET é PROP (default 10 = o gramado de sempre)
            const TextMetrics tmE = fMetrics();
            const f32 baseline =
                r.y + (r.h - tmE.block()) * 0.5f + tmE.ascent;
            fText(r.x + e.inset * k, baseline, e.text.c_str(),
                  r.w - 2.0f * e.inset * k);
            break;
        }

        case UiElement::Kind::Button: {
            // 0.7.4: textura de fundo OPCIONAL (tex: — como o Panel); sem
            // textura mantém o fill ESCURO default do botão (C33).
            // 1.3.7: sombra + raio + o ESTADO Down (o botão ARMADO acende
            // a BRASA — o feedback que faltava no print)
            drawShadow();
            const bool textured =
                !e.image.empty() &&
                uictx.imageQuad(r.x, r.y, r.w, r.h, e.image, texTint(e));
            if (!textured) {
                drawFill(stateFillInto(e.color));
            }
            drawFrame(2.0f * k, stateFrameColor);
            const TextMetrics tmE = fMetrics();
            const f32 baseline =
                r.y + (r.h - tmE.block()) * 0.5f + tmE.ascent;
            fText(r.x + e.inset * k, baseline, e.text.c_str(),
                  r.w - 2.0f * e.inset * k);
            break;
        }

        case UiElement::Kind::Image:
            // quad de textura do projeto (ref "image"); o resolver é
            // partilhado (o main liga ao GpuAssets). SEM imagem escolhida
            // ou carga falhada → PLACEHOLDER claro: moldura + "(sem imagem)"
            // centrado (0.7.4 — o fix do C33 do gap crítico do Image)
            drawShadow();
            if (uictx.imageQuad(r.x, r.y, r.w, r.h, e.image, texTint(e))) {
                break;   // textura emitida (batch de imagens do UiContext)
            }
            drawFill(e.color);
            drawFrame(2.0f * k, line);
            if (e.image.empty()) {
                const TextMetrics tm = uictx.textMetrics();
                const f32 tw = uictx.fontWidth("(sem imagem)");
                uictx.labelFitted(
                    r.x + (r.w - tw) * 0.5f,
                    r.y + (r.h - tm.block()) * 0.5f + tm.ascent,
                    "(sem imagem)", text, r.w - 8.0f * k);
            } else {
                // ref definida mas carga falhou — o placeholder HONESTO com
                // o nome da ref (sabe-se O QUE faltou carregar)
                const TextMetrics tm = uictx.textMetrics();
                uictx.labelFitted(r.x + 8.0f * k,
                                  r.y + (r.h - tm.block()) * 0.5f + tm.ascent,
                                  e.image.c_str(), text, r.w - 16.0f * k);
            }
            break;

        case UiElement::Kind::Menu: {
            // lista vertical de botões (uma linha por item do texto).
            // 0.7.4: espaçamento entre itens (spacing), fundo das linhas
            // ON/OFF (alpha do elemento: 0 = só texto) e alinhamento do
            // texto nas linhas (start/center/end — default start = 0.7.3).
            // 1.3.7: sombra do bloco + o ESTADO Down acende a moldura da
            // LINHA armada (o menu ARMADO responde antes do release)
            drawShadow();
            const u32 n = menuLineCount(e);
            const bool rowBg = e.color[3] > 0.001f;
            const TextMetrics tm = uictx.textMetrics();
            for (u32 i = 0; i < n; ++i) {
                std::string label, target;
                menuLineAt(e, i, label, target);
                const UiRect row = menuItemRect(e, r, i);
                if (rowBg) {
                    uictx.panel(row.x, row.y, row.w, row.h,
                                stateFillInto(e.color));
                    uictx.frame(row.x, row.y, row.w, row.h, 1.0f * k,
                                down ? brasa : line);
                }
                const f32 baseline =
                    row.y + (row.h - tm.block()) * 0.5f + tm.ascent;
                const f32 tw = uictx.fontWidth(label.c_str()) * e.fontScale;
                f32 tx = row.x + e.inset * k;
                if (e.align == UiElement::Align::Center) {
                    tx = row.x + (row.w - tw) * 0.5f;
                } else if (e.align == UiElement::Align::End) {
                    tx = row.x + row.w - e.inset * k - tw;
                }
                if (e.align == UiElement::Align::Start) {
                    fText(tx, baseline, label.c_str(),
                          row.w - 2.0f * e.inset * k);
                } else {
                    fText(tx, baseline, label.c_str(), row.w);   // já centrado
                }
            }
            break;
        }

        case UiElement::Kind::Card: {
            // panel + borda + label (título no topo); 1.3.7 — sombra+raio
            drawShadow();
            drawFill(e.color);
            drawFrame(2.0f * k, text);
            const TextMetrics tmE = fMetrics();
            const f32 titleH = tmE.block() + 12.0f * k;
            uictx.panel(r.x, r.y + titleH, r.w, 1.0f * k, line);
            const f32 baseline = r.y + (titleH - tmE.block()) * 0.5f + tmE.ascent;
            fText(r.x + e.inset * k, baseline, e.text.c_str(),
                  r.w - 2.0f * e.inset * k);
            break;
        }

        case UiElement::Kind::Article: {
            // texto multilinha com wrap pela largura (greedy por palavras);
            // 1.3.7 — sombra+raio+inset PROP
            drawShadow();
            drawFill(e.color);
            const TextMetrics tmE = fMetrics();   // 0.8.6: métricas do elemento
            const f32 rowH = tmE.block() + 4.0f * k;
            f32 cy = r.y + 8.0f * k;
            const char* p = e.text.c_str();
            char word[96];
            char lineBuf[256];
            lineBuf[0] = '\0';
            const f32 maxW = r.w - 2.0f * e.inset * k;
            while (*p && cy + tmE.block() <= r.y + r.h) {
                // palavra seguinte
                int wl = 0;
                while (*p && *p != ' ' && *p != '\n' && wl < 95) {
                    word[wl++] = *p++;
                }
                word[wl] = '\0';
                const bool hardBreak = (*p == '\n');
                while (*p == ' ' || *p == '\n') {
                    ++p;
                }
                char candidate[256];
                if (lineBuf[0]) {
                    std::snprintf(candidate, sizeof(candidate), "%s %s",
                                  lineBuf, word);
                } else {
                    std::snprintf(candidate, sizeof(candidate), "%s", word);
                }
                if (lineBuf[0] &&
                    uictx.fontWidth(candidate) * e.fontScale > maxW) {
                    // linha cheia → emite e começa nova com a palavra
                    fText(r.x + e.inset * k, cy + tmE.ascent, lineBuf, maxW);
                    cy += rowH;
                    std::snprintf(lineBuf, sizeof(lineBuf), "%s", word);
                } else {
                    std::snprintf(lineBuf, sizeof(lineBuf), "%s", candidate);
                }
                if (hardBreak) {
                    fText(r.x + e.inset * k, cy + tmE.ascent, lineBuf, maxW);
                    cy += rowH;
                    lineBuf[0] = '\0';
                }
            }
            if (lineBuf[0] && cy + tmE.block() <= r.y + r.h) {
                fText(r.x + e.inset * k, cy + tmE.ascent, lineBuf, maxW);
            }
            break;
        }

        case UiElement::Kind::VBox:
        case UiElement::Kind::HBox:
            // 0.7.4 — CONTAINERS: fundo OPCIONAL (alpha > 0) + moldura fina;
            // os FILHOS são desenhados pelo chamador (drawCanvas/viewport 2D)
            // com os rects do resolver e o CLIP do rect do pai
            if (e.color[3] > 0.001f) {
                drawShadow();
                drawFill(e.color);
                drawFrame(1.0f * k, line);
            }
            break;

        case UiElement::Kind::InputText: {
            // 1.2.7 (ADR-005 P1) — o CAMPO: fundo + moldura + o texto (o
            // VALOR vive em e.text — vazio desenha o campo vazio; o caret e
            // o anel de FOCO são do drawInputFocus do Play, que conhece o
            // TIC focado — aqui o draw é puro do elemento).
            // 1.3.7 — sombra + o RAIO do kRadiusField no NASCIMENTO
            drawShadow();
            drawFill(e.color);
            drawFrame(2.0f * k, line);
            if (!e.text.empty()) {
                const TextMetrics tmE = fMetrics();
                const f32 baseline =
                    r.y + (r.h - tmE.block()) * 0.5f + tmE.ascent;
                fText(r.x + e.inset * k, baseline, e.text.c_str(),
                      r.w - 2.0f * e.inset * k);
            }
            break;
        }

        case UiElement::Kind::ScrollVert:
            // 1.2.7 (ADR-005 P2) — o VIEWPORT: fundo opcional como os
            // containers; os FILHOS desenham CLIPADOS ao rect (drawCanvas) e
            // o THUMB vive no drawCanvas (precisa do contentH do resolver)
            if (e.color[3] > 0.001f) {
                drawShadow();
                drawFill(e.color);
                drawFrame(1.0f * k, line);
            }
            break;

        // 1.2.22 (Bloco C · os «em breve» do print do dono 1.2.19): os
        // widgets de VALOR — desenhados com os QUADS da casa (panel/frame):
        // nada de shaders novos, o orçamento do C33 manda.
        case UiElement::Kind::Slider: {
            // o TRILHO: a faixa central (h/4) + o BOTÃO (h/2) na posição do
            // valor — a fração (value−vmin)/(vmax−vmin) clampada (o vmax<=vmin
            // degrada a 0 — a defesa honesta, nunca NaN). 1.3.7: sombra + o
            // raio NO CORPO e NO BOTÃO (radius>0 — o botão REDONDO de sempre
            // quando o dono quer; 0 = o quadrado mono como antes)
            drawShadow();
            drawFill(e.color);
            drawFrame(1.0f * k, line);
            const f32 span = e.vmax - e.vmin;
            const f32 frac = span > 0.0001f
                ? (e.value - e.vmin) / span
                : 0.0f;
            const f32 f = frac < 0.0f ? 0.0f : (frac > 1.0f ? 1.0f : frac);
            const f32 cy = r.y + r.h * 0.5f;
            const f32 trackH = r.h * 0.25f;
            const f32 fillW = (r.w - 8.0f * k) * f;
            // o trilho CHEIO (a parte percorrida — a brasa) e o VAZIO (LINE)
            uictx.panel(r.x + 4.0f * k, cy - trackH * 0.5f, fillW, trackH,
                        brasa);
            uictx.panel(r.x + 4.0f * k + fillW, cy - trackH * 0.5f,
                        (r.w - 8.0f * k) - fillW, trackH, line);
            // o BOTÃO: um quadrado h/2 centrado na posição (a moldura TEXT);
            // com RAIO → a PILARINA da casa (o círculo h/2 honesto)
            const f32 knobS = r.h * 0.5f;
            const f32 knobX = r.x + 4.0f * k + fillW - knobS * 0.5f;
            if (rounded) {
                uictx.panelPill(knobX, cy - knobS * 0.5f, knobS, knobS, text);
            } else {
                uictx.panel(knobX, cy - knobS * 0.5f, knobS, knobS, text);
                uictx.frame(knobX, cy - knobS * 0.5f, knobS, knobS, 1.0f * k,
                            line);
            }
            break;
        }

        case UiElement::Kind::Toggle: {
            // o INTERRUPTOR: a pill (h) dividida em duas metades — o
            // «trilho» ON/OFF (a brasa quando value>0.5, LINE quando off) +
            // o BOTÃO na metade corrente. 1.3.7: com RAIO o corpo é a PILARINA
            // (panelPill) e o botão REDONDO de verdade (o comentário antigo
            // confessava «a casa desenha QUADRADOS» — agora SÓ QUANDO se
            // quer quadrado: radius=0 continua o mono de sempre)
            drawShadow();
            if (rounded) {
                uictx.panelPill(r.x, r.y, r.w, r.h, e.color);
            } else {
                uictx.panel(r.x, r.y, r.w, r.h, e.color);
                uictx.frame(r.x, r.y, r.w, r.h, 1.0f * k, line);
            }
            const bool on = e.value > 0.5f;
            const f32 halfW = r.w * 0.5f;
            uictx.panel(r.x + 2.0f * k, r.y + 2.0f * k,
                        halfW - 2.0f * k, r.h - 4.0f * k,
                        on ? brasa : line);
            const f32 knobS = r.h - 8.0f * k;
            const f32 knobX = on ? r.x + r.w - knobS - 4.0f * k
                                 : r.x + 4.0f * k;
            if (rounded) {
                uictx.panelPill(knobX, r.y + (r.h - knobS) * 0.5f, knobS,
                                knobS, text);
            } else {
                uictx.panel(knobX, r.y + (r.h - knobS) * 0.5f, knobS, knobS,
                            text);
                uictx.frame(knobX, r.y + (r.h - knobS) * 0.5f, knobS, knobS,
                            1.0f * k, line);
            }
            break;
        }

        case UiElement::Kind::HealthBar: {
            // a BARRA: a moldura LINE + o preenchimento pela fração 0..1
            // (a brasa; clampada — a defesa honesta) — o formato clássico
            // do HUD (o valor escreve-se por V.ONI/Inspector em Play).
            // 1.3.7: sombra + raio no CORPO e no FILL
            drawShadow();
            drawFill(e.color);
            drawFrame(1.0f * k, line);
            const f32 frac = e.value < 0.0f ? 0.0f
                : (e.value > 1.0f ? 1.0f : e.value);
            const f32 fillW = (r.w - 4.0f * k) * frac;
            if (fillW > 0.0f) {
                if (rounded) {
                    uictx.panelRounded(r.x + 2.0f * k, r.y + 2.0f * k, fillW,
                                       r.h - 4.0f * k, rad * 0.5f, brasa);
                } else {
                    uictx.panel(r.x + 2.0f * k, r.y + 2.0f * k, fillW,
                                r.h - 4.0f * k, brasa);
                }
            }
            break;
        }
    }

    if (sel) {
        // moldura de seleção do editor (mono: frame ACCENT tracejado — sem
        // tracejado no quad batch: frame contínuo fino)
        const f32 accent[4] = {0.9607843f, 0.9607843f, 0.9607843f, 1.0f};
        uictx.frame(r.x, r.y, r.w, r.h, 2.0f * k, accent);
    }
    return true;
}

// desenha o canvas inteiro (FONTE ÚNICA de layout: o resolver). Os FILHOS de
// containers desenham com o CLIP do rect do pai (nada transborda — o Play
// recorta na borda do ecrã, o editor recorta no mini-ecrã: paridade).
// 1.3.7: `elemStates` (opcional) carrega o ESTADO visual por elemento
// (u8 do UiElement::State — o Down do botão ARMADO do Play)
u32 drawCanvas(UiContext& uictx, const UiCanvas& c, f32 sw, f32 sh,
               const safe::Insets& ins, const u8* elemStates) {
    std::vector<CanvasLayout> L(c.elements.size());
    resolveCanvasLayout(c, sw, sh, ins, L.data(),
                        static_cast<u32>(c.elements.size()));
    u32 drawn = 0;
    for (size_t i = 0; i < c.elements.size(); ++i) {
        const UiElement& e = c.elements[i];
        if (!L[i].shown || L[i].rect.w <= 0.0f || L[i].rect.h <= 0.0f) {
            continue;
        }
        if (L[i].parentIdx >= 0) {
            // FILHO: desenha dentro do clip do PAI (retângulo do container)
            const UiRect& pr = L[static_cast<size_t>(L[i].parentIdx)].rect;
            const UiContext::ScopedClip clip(uictx, pr);
            if (drawElement(uictx, e, L[i].rect, false,
                            elemStates
                                ? static_cast<UiElement::State>(
                                      elemStates[i])
                                : UiElement::State::Normal)) {
                ++drawn;
            }
        } else {
            if (drawElement(uictx, e, L[i].rect, false,
                            elemStates
                                ? static_cast<UiElement::State>(
                                      elemStates[i])
                                : UiElement::State::Normal)) {
                ++drawn;   // só os DESENHADOS contam (invisíveis não)
            }
        }
        // 1.2.7 (ADR-005 P2) — o THUMB do ScrollVert: o indicador discreto
        // da casa (scroll::indicator — 3px à direita, altura proporcional
        // ao rácio visível). O contentH sai do RESOLVER (o fundo do último
        // filho + pad − o topo do viewport + scroll — os rects dos filhos
        // JÁ vêm deslocados por −scroll, por isso o +e.scroll repõe o total)
        if (e.kind == UiElement::Kind::ScrollVert) {
            f32 bottom = L[i].rect.y;
            for (size_t j = 0; j < c.elements.size(); ++j) {
                if (L[j].parentIdx == static_cast<i32>(i) && L[j].shown &&
                    L[j].rect.y + L[j].rect.h > bottom) {
                    bottom = L[j].rect.y + L[j].rect.h;
                }
            }
            const f32 contentH = bottom - L[i].rect.y + e.scroll + e.pad;
            if (scroll::maxOffset(contentH, L[i].rect.h) > 0.0f) {
                f32 bx, by, bw, bh;
                scroll::indicator(L[i].rect, contentH, e.scroll,
                                  bx, by, bw, bh);
                const f32 line[4] = {theme::LINE[0], theme::LINE[1],
                                     theme::LINE[2], 1.0f};
                uictx.panel(bx, by, bw, bh, line);
            }
        }
    }
    return drawn;
}

// ---- hit-test --------------------------------------------------------------------

CanvasHit hitTestCanvas(const Scene& scene, f32 x, f32 y, f32 sw, f32 sh,
                        const safe::Insets& ins) {
    CanvasHit hit;   // o ÚLTIMO que contém o ponto ganha (topo do z-order)
    scene.forEachActive([&](const Tic& t) {
        if (!t.visible) {
            return;   // canvas de TIC invisível não hit-testa (não desenha)
        }
        const UiCanvas* c =
            scene.components().uiCanvases().find(t.handle);
        if (!c) {
            return;
        }
        // 0.7.4: o hit-test usa o MESMO RESOLVER do desenho (containers
        // incluídos — paridade estrutural editor↔Play)
        std::vector<CanvasLayout> L(c->elements.size());
        resolveCanvasLayout(*c, sw, sh, ins, L.data(),
                            static_cast<u32>(c->elements.size()));
        for (size_t i = 0; i < c->elements.size(); ++i) {
            const UiElement& e = c->elements[i];
            if (!L[i].shown) {
                continue;   // invisível (ou dentro de container escondido)
            }
            const UiRect r = L[i].rect;
            // 0.8.6: elemento RODADO → hit no espaço do rect (inversa exata)
            if (!uiRotatedRectHit(r, e.rot, x, y)) {
                continue;
            }
            // 1.2.7 (ADR-005 P2): filho de VIEWPORT só acerta DENTRO do
            // viewport — o clip do draw também é do hit (um botão rolado
            // PARA FORA não é clicável através da borda do scroll)
            if (L[i].parentIdx >= 0 &&
                c->elements[static_cast<size_t>(L[i].parentIdx)].kind ==
                    UiElement::Kind::ScrollVert) {
                const UiRect& vp =
                    L[static_cast<size_t>(L[i].parentIdx)].rect;
                if (!inRect(vp, x, y)) {
                    continue;
                }
            }
            if (e.kind == UiElement::Kind::Button) {
                hit.valid = true;
                hit.tic = t.handle;
                hit.element = static_cast<i32>(i);
                hit.menuItem = -1;
            } else if (e.kind == UiElement::Kind::InputText) {
                // 1.2.7 (ADR-005 P1): o campo foca com o toque (o Play abre
                // o teclado in-app; o hit é o MESMO contrato do Button)
                hit.valid = true;
                hit.tic = t.handle;
                hit.element = static_cast<i32>(i);
                hit.menuItem = -1;
            } else if (e.kind == UiElement::Kind::Menu) {
                const UiRect row = menuItemRect(e, r, 0);
                const UiRect last = menuItemRect(e, r, menuLineCount(e) - 1u);
                if (y >= row.y && y < last.y + last.h) {
                    // linha = floor((y − topo) / (rowH + spacing)) — a MESMA
                    // geometria do menuItemRect
                    const f32 step = row.h + e.spacing;
                    const i32 rowIdx = step > 0.0f
                        ? static_cast<i32>((y - r.y) / step) : 0;
                    if (rowIdx >= 0 &&
                        static_cast<u32>(rowIdx) < menuLineCount(e)) {
                        hit.valid = true;
                        hit.tic = t.handle;
                        hit.element = static_cast<i32>(i);
                        hit.menuItem = rowIdx;
                    }
                }
            }
        }
    });
    return hit;
}

// ---- ações declarativas ------------------------------------------------------------

namespace {

// procura um elemento por NOME em todos os canvases (o alvo das ações
// Show/Hide/Toggle pode estar em QUALQUER canvas da cena)
UiElement* findElementAnywhere(Scene& scene, const std::string& name,
                               Handle& outOwner) {
    UiElement* found = nullptr;
    scene.forEachActive([&](Tic& t) {
        if (found) {
            return;
        }
        if (UiCanvas* c = scene.components().uiCanvases().find(t.handle)) {
            const i32 idx = c->findElement(name);
            if (idx >= 0) {
                found = &c->elements[static_cast<size_t>(idx)];
                outOwner = t.handle;
            }
        }
    });
    // 0.12-B — a ÁRVORE: os alvos Show/Hide/Toggle também se procuram pelos
    // TICs de UI (o NOME do TIC é a identidade do elemento — o MESMO
    // contrato dos nomes do canvas)
    if (!found) {
        scene.forEachActive([&](Tic& t) {
            if (found) {
                return;
            }
            if (Control* ctl = scene.components().controls().find(t.handle)) {
                if (t.name == name) {
                    found = &ctl->elem;
                    outOwner = t.handle;
                }
            }
        });
    }
    return found;
}

} // namespace

// ---- 0.12-B — a ÁRVORE de UI (UIRoot + filhos Control) ----------------------

namespace {

// mapa slot→Tic* numa passagem (o parent do Tic é ÍNDICE DE SLOT — resolver
// por Handle direto exigiria a generation certa, que o slot esconde)
void slotMap(const Scene& scene, std::vector<const Tic*>& out) {
    u32 maxSlot = 0;
    scene.forEachActive([&](const Tic& t) {
        if (t.handle.index > maxSlot) {
            maxSlot = t.handle.index;
        }
    });
    out.assign(static_cast<size_t>(maxSlot) + 1u, nullptr);
    scene.forEachActive([&](const Tic& t) {
        if (t.handle.index < out.size()) {
            out[t.handle.index] = &t;
        }
    });
}

} // namespace

bool collectUiTree(const Scene& scene, f32 sw, f32 sh, const safe::Insets& ins,
                   UiTreeView& out, bool respectTicVisibility) {
    out = UiTreeView{};
    Handle root = Handle::invalid();
    scene.forEachActive([&](const Tic& t) {
        if (!root.valid() &&
            scene.components().uiRoots().find(t.handle) != nullptr) {
            root = t.handle;
        }
    });
    if (!root.valid()) {
        return false;
    }
    out.root = root;
    const i32 rootSlot = static_cast<i32>(root.index);

    std::vector<const Tic*> bySlot;
    slotMap(scene, bySlot);

    // 1) todos os TICs com Control sob o raiz (ordem de slot = a de sempre).
    //    A cadeia de pais sobe SÓ por TICs COM Control (um filho 3D do raiz
    //    não entra na vista).
    std::vector<Handle> kids;
    std::vector<const Control*> ctrls;
    scene.forEachActive([&](const Tic& t) {
        const Control* ctl =
            scene.components().controls().find(t.handle);
        if (!ctl) {
            return;
        }
        i32 p = t.parent;
        u32 guard = 0;
        bool under = false;
        while (p >= 0 && guard++ < 256) {
            if (p == rootSlot) {
                under = true;
                break;
            }
            const Tic* pt = static_cast<size_t>(p) < bySlot.size()
                ? bySlot[static_cast<size_t>(p)] : nullptr;
            if (!pt ||
                scene.components().controls().find(pt->handle) == nullptr) {
                break;   // pai ausente ou 3D — não é da árvore
            }
            p = pt->parent;
        }
        if (!under) {
            return;
        }
        kids.push_back(t.handle);
        ctrls.push_back(ctl);
    });
    if (kids.empty()) {
        return true;   // raiz sem filhos — árvore válida e vazia
    }

    // 2) mapa slot→índice + nome dos CONTAINERS (o parent por NOME do
    //    resolver 0.7.4) — o joystick tem rect DERIVADO do TouchControls
    std::vector<i32> indexOfSlot;
    for (const Handle& h : kids) {
        if (h.index >= indexOfSlot.size()) {
            indexOfSlot.resize(static_cast<size_t>(h.index) + 1u, -1);
        }
    }
    for (size_t i = 0; i < kids.size(); ++i) {
        indexOfSlot[kids[i].index] = static_cast<i32>(i);
    }
    out.tics = kids;
    out.canvas.elements.resize(kids.size());
    const f32 aw = sw - ins.left - ins.right;
    const f32 ah = sh - ins.top - ins.bottom;
    for (size_t i = 0; i < kids.size(); ++i) {
        const Tic* t = scene.get(kids[i]);
        const Control* ctl = ctrls[i];
        if (!t) {
            continue;
        }
        UiElement& m = out.canvas.elements[i];
        m = ctl->elem;
        m.name = t->name;   // o nome TIC é a identidade (hierarquia/alvos)
        m.parent.clear();
        if (t->parent != rootSlot && t->parent >= 0 &&
            static_cast<size_t>(t->parent) < indexOfSlot.size() &&
            indexOfSlot[static_cast<size_t>(t->parent)] >= 0) {
            // o pai é OUTRO elemento da árvore: só PAIS DE LAYOUT dispõem
            // (VBox/HBox da 0.7.4 + o ScrollVert da 1.2.7 — ADR-005 P2)
            const Tic* pt = bySlot[static_cast<size_t>(t->parent)];
            const Control* pc =
                pt ? scene.components().controls().find(pt->handle) : nullptr;
            if (pc && (pc->elem.kind == UiElement::Kind::VBox ||
                       pc->elem.kind == UiElement::Kind::HBox ||
                       pc->elem.kind == UiElement::Kind::ScrollVert)) {
                m.parent = pt->name;
            }
        }
        if (ctl->isJoystick()) {
            // rect DERIVADO do TouchControls (a MESMA matemática do editor
            // 0.7.3 — layoutFor sobre a área útil); o rect nunca sincroniza
            if (const TouchControls* tc =
                    scene.components().touchControls().find(kids[i])) {
                const TouchControls::Layout jl = tc->layoutFor(aw, ah);
                m.anchorH = UiElement::AnchorH::Left;
                m.anchorV = UiElement::AnchorV::Top;
                m.ox = jl.joyCX - jl.joyR;
                m.oy = jl.joyCY - jl.joyR;
                m.w = jl.joyR * 2.0f;
                m.h = jl.joyR * 2.0f;
                m.kind = UiElement::Kind::Panel;   // NUNCA passa no drawElement
                m.visible = false;                 // o draw dele é o de sempre
            }
        }
        // visibilidade: a do elemento E a do TIC (o Play respeita as duas;
        // o editor passa respectTicVisibility=false — vê o que edita)
        if (respectTicVisibility && !t->visible) {
            m.visible = false;
        }
    }
    return true;
}

u32 drawUiTree(UiContext& uictx, const Scene& scene, f32 sw, f32 sh,
               const safe::Insets& ins, Handle downTic, i32 downElem) {
    UiTreeView v;
    if (!collectUiTree(scene, sw, sh, ins, v, true)) {
        return 0;
    }
    // o raiz invisível esconde a árvore TODA (o mesmo contrato do canvas:
    // TIC invisível não desenha em Play)
    const Tic* rootTic = scene.get(v.root);
    if (!rootTic || !rootTic->visible) {
        return 0;
    }
    // 1.3.7 — o ESTADO Down do elemento ARMADO (o feedCanvasPlay arma o
    // botão no touch-down; o draw acende a brasa ANTES do release — o
    // feedback do print). Só o índice dado acende (os outros Normal).
    std::vector<u8> states;
    if (downElem >= 0 && downTic.valid()) {
        states.assign(v.canvas.elements.size(),
                      static_cast<u8>(UiElement::State::Normal));
        for (size_t i = 0; i < v.tics.size() && i < states.size(); ++i) {
            if (v.tics[i] == downTic &&
                static_cast<i32>(i) == downElem) {
                states[i] = static_cast<u8>(UiElement::State::Down);
            }
        }
    }
    return drawCanvas(uictx, v.canvas, sw, sh, ins,
                      states.empty() ? nullptr : states.data());
}

// 1.3.7 (AUDITORIA-UI §4-C1) — O PREVIEW DO CANVA: a árvore desenhada pelo
// MESMO código do Play (o drawElement), resolvida no PALCO e ESCALADA ao
// alvo (o modelo do viewport 2D do editor C++: rects*k + ScopedTextScale +
// clip). O chamador (main.cpp, o hook uiPreview) junta os JOYSTICKS
// (drawTouchControlsAt — a mesma cara do Play) e faz o readback do PNG.
// O Canva Compose BLITA a imagem — o «rectângulo vazio» do print morre.
u32 drawUiTreePreview(UiContext& uictx, const Scene& scene, f32 sw, f32 sh,
                      const safe::Insets& ins, f32 targetW) {
    if (sw <= 0.0f || sh <= 0.0f) {
        return 0;
    }
    UiTreeView v;
    if (!collectUiTree(scene, sw, sh, ins, v, false)) {
        return 0;   // o EDITOR vê o que edita (os invisíveis contam)
    }
    // a escala do alvo (o palco inteiro cabe na largura pedida)
    const f32 k = (targetW > 0.0f && sw > targetW) ? targetW / sw : 1.0f;
    std::vector<CanvasLayout> L(v.canvas.elements.size());
    resolveCanvasLayout(v.canvas, sw, sh, ins, L.data(),
                        static_cast<u32>(v.canvas.elements.size()));
    // o clip do PALCO escalado (nada sangra — a paridade do mini-ecrã)
    const UiContext::ScopedClip clipPalco(
        uictx, {0.0f, 0.0f, sw * k, sh * k});
    const UiContext::ScopedTextScale ts(uictx, k);
    u32 drawn = 0;
    for (size_t i = 0; i < v.canvas.elements.size(); ++i) {
        const UiElement& e = v.canvas.elements[i];
        if (!L[i].shown || L[i].rect.w <= 0.0f || L[i].rect.h <= 0.0f) {
            continue;
        }
        const UiRect rs{L[i].rect.x * k, L[i].rect.y * k,
                        L[i].rect.w * k, L[i].rect.h * k};
        if (L[i].parentIdx >= 0) {
            const UiRect& pr =
                L[static_cast<size_t>(L[i].parentIdx)].rect;
            const UiContext::ScopedClip clipP(
                uictx, {pr.x * k, pr.y * k, pr.w * k, pr.h * k});
            if (drawElement(uictx, e, rs)) {
                ++drawn;
            }
        } else {
            if (drawElement(uictx, e, rs)) {
                ++drawn;
            }
        }
    }
    return drawn;
}

CanvasHit hitTestUiTree(const Scene& scene, f32 x, f32 y, f32 sw, f32 sh,
                        const safe::Insets& ins) {
    CanvasHit hit;
    UiTreeView v;
    if (!collectUiTree(scene, sw, sh, ins, v, true)) {
        return hit;
    }
    const Tic* rootTic = scene.get(v.root);
    if (!rootTic || !rootTic->visible) {
        return hit;
    }
    // o MESMO hit-test do canvas sobre o espelho (Button/Menu, topo ganha) —
    // mas o handle devolvido é o do TIC FILHO (a árvore é de TICs)
    std::vector<CanvasLayout> L(v.canvas.elements.size());
    resolveCanvasLayout(v.canvas, sw, sh, ins, L.data(),
                        static_cast<u32>(v.canvas.elements.size()));
    for (size_t i = 0; i < v.canvas.elements.size(); ++i) {
        const UiElement& e = v.canvas.elements[i];
        if (!L[i].shown) {
            continue;
        }
        const UiRect r = L[i].rect;
        if (!uiRotatedRectHit(r, e.rot, x, y)) {
            continue;
        }
        // 1.2.7 (ADR-005 P2): filho de viewport só acerta DENTRO dele (o
        // MESMO clip do hitTestCanvas — paridade canvas/árvore)
        if (L[i].parentIdx >= 0 &&
            v.canvas.elements[static_cast<size_t>(L[i].parentIdx)].kind ==
                UiElement::Kind::ScrollVert) {
            const UiRect& vp = L[static_cast<size_t>(L[i].parentIdx)].rect;
            if (!inRect(vp, x, y)) {
                continue;
            }
        }
        if (e.kind == UiElement::Kind::Button) {
            hit.valid = true;
            hit.tic = v.tics[i];
            hit.element = static_cast<i32>(i);
            hit.menuItem = -1;
        } else if (e.kind == UiElement::Kind::InputText) {
            // 1.2.7 (ADR-005 P1): o campo da ÁRVORE foca com o toque
            hit.valid = true;
            hit.tic = v.tics[i];
            hit.element = static_cast<i32>(i);
            hit.menuItem = -1;
        } else if (e.kind == UiElement::Kind::Slider ||
                   e.kind == UiElement::Kind::Toggle) {
            // 1.2.22 (Bloco C · os widgets de valor): o slider/toggle da
            // árvore respondem ao toque (o feed deles arma/alterna; a
            // inclusão aqui impede que o hit passe ATRAVÉS deles ao que
            // estiver por baixo — o MESMO contrato do botão)
            hit.valid = true;
            hit.tic = v.tics[i];
            hit.element = static_cast<i32>(i);
            hit.menuItem = -1;
        } else if (e.kind == UiElement::Kind::Menu) {
            const UiRect row = menuItemRect(e, r, 0);
            const UiRect last = menuItemRect(e, r, menuLineCount(e) - 1u);
            if (y >= row.y && y < last.y + last.h) {
                const f32 step = row.h + e.spacing;
                const i32 rowIdx = step > 0.0f
                    ? static_cast<i32>((y - r.y) / step) : 0;
                if (rowIdx >= 0 &&
                    static_cast<u32>(rowIdx) < menuLineCount(e)) {
                    hit.valid = true;
                    hit.tic = v.tics[i];
                    hit.element = static_cast<i32>(i);
                    hit.menuItem = rowIdx;
                }
            }
        }
    }
    return hit;
}

bool uiElementFromHit(const Scene& scene, const CanvasHit& hit, UiElement& out) {
    if (!hit.valid) {
        return false;
    }
    const Tic* t = scene.get(hit.tic);
    if (!t) {
        return false;
    }
    // árvore (0.12-B): o hit aponta para um TIC filho com Control
    if (const Control* ctl = scene.components().controls().find(hit.tic)) {
        out = ctl->elem;
        out.name = t->name;
        return true;
    }
    // canvas legado (compat 0.7.0): o hit aponta para o elemento do canvas
    if (const UiCanvas* c = scene.components().uiCanvases().find(hit.tic)) {
        if (hit.element >= 0 &&
            hit.element < static_cast<i32>(c->elements.size())) {
            out = c->elements[static_cast<size_t>(hit.element)];
            return true;
        }
    }
    return false;
}

UiActionResult applyUiAction(Scene& scene, const UiElement& e,
                             const UiActionCtx& ctx,
                             const char* targetOverride) {
    UiActionResult out;
    const std::string target =
        targetOverride ? std::string(targetOverride) : e.target;

    switch (e.action) {
        case UiElement::Action::None:
            break;

        case UiElement::Action::ShowPanel:
        case UiElement::Action::HidePanel:
        case UiElement::Action::TogglePanel: {
            Handle owner{};
            UiElement* tgt = findElementAnywhere(scene, target, owner);
            if (!tgt) {
                std::snprintf(out.toast, sizeof(out.toast),
                              "elemento '%s' não existe", target.c_str());
                std::snprintf(out.log, sizeof(out.log),
                              "ui: ação %s — alvo '%s' não encontrado",
                              uiActionName(e.action), target.c_str());
                out.wantToast = true;
                break;
            }
            switch (e.action) {
                case UiElement::Action::ShowPanel:   tgt->visible = true;  break;
                case UiElement::Action::HidePanel:   tgt->visible = false; break;
                default:                             tgt->visible = !tgt->visible; break;
            }
            out.acted = true;
            std::snprintf(out.toast, sizeof(out.toast), "%s: %s %s",
                          target.c_str(),
                          tgt->visible ? "mostrado" : "escondido",
                          uiActionName(e.action));
            std::snprintf(out.log, sizeof(out.log),
                          "ui: %s %s (%s)", uiActionName(e.action),
                          target.c_str(), tgt->visible ? "visível" : "escondido");
            break;
        }

        case UiElement::Action::LoadScene:
        case UiElement::Action::TransitionScene: {
            // 0.7.1: o carregamento vive no CHAMADOR (projeto/transição);
            // aqui decide-se se a cena existe (toast honesto se não). Sem
            // callback loadScene a ação NÃO finge sucesso — o toast diz o
            // que falta. Scene.Load = troca INSTANTÂNEA; Scene.Transition =
            // fade/slide conforme o param do elemento.
            const bool trans = e.action == UiElement::Action::TransitionScene;
            if (target.empty()) {
                std::snprintf(out.toast, sizeof(out.toast), "ação sem alvo");
                out.wantToast = true;
                break;
            }
            if (ctx.sceneExists && !ctx.sceneExists(target, ctx.user)) {
                std::snprintf(out.toast, sizeof(out.toast),
                              "cena '%s' não existe", target.c_str());
                std::snprintf(out.log, sizeof(out.log),
                              "ui: cena '%s' FALHOU — não existe no projeto",
                              target.c_str());
                out.wantToast = true;
                break;
            }
            if (!ctx.loadScene) {
                std::snprintf(out.toast, sizeof(out.toast),
                              "cena '%s': sem carregador", target.c_str());
                std::snprintf(out.log, sizeof(out.log),
                              "ui: cena '%s' existe — loadScene não ligado",
                              target.c_str());
                out.wantToast = true;
                break;
            }
            const SceneSwap style =
                !trans ? SceneSwap::Instant
                       : (uiElementTransition(e) == UiElement::Transition::Slide
                              ? SceneSwap::Slide
                              : SceneSwap::Fade);
            ctx.loadScene(target, style, ctx.user);
            out.acted = true;
            std::snprintf(out.toast, sizeof(out.toast),
                          trans ? "cena: %s (%s)" : "cena: %s",
                          target.c_str(),
                          style == SceneSwap::Slide ? "slide" : "fade");
            std::snprintf(out.log, sizeof(out.log),
                          "ui: cena '%s' a carregar (%s)", target.c_str(),
                          style == SceneSwap::Instant ? "instantaneo"
                          : style == SceneSwap::Slide ? "slide" : "fade");
            break;
        }

        case UiElement::Action::Spawn: {
            PresetKind kind = PresetKind::Count;
            if (target == "PlayerBody3D")        kind = PresetKind::PlayerBody3D;
            else if (target == "CharacterBody3D") kind = PresetKind::CharacterBody3D;
            else if (target == "StaticBody3D")    kind = PresetKind::StaticBody3D;
            else if (target == "RigidBody3D")     kind = PresetKind::RigidBody3D;
            if (kind == PresetKind::Count || !ctx.spawnPreset) {
                std::snprintf(out.toast, sizeof(out.toast),
                              "preset '%s' invalido", target.c_str());
                std::snprintf(out.log, sizeof(out.log),
                              "ui: spawn '%s' FALHOU — preset invalido",
                              target.c_str());
                out.wantToast = true;
                break;
            }
            const Handle h = ctx.spawnPreset(kind, ctx.user);
            if (!h.valid()) {
                std::snprintf(out.toast, sizeof(out.toast), "spawn falhou");
                out.wantToast = true;
                break;
            }
            out.acted = true;
            std::snprintf(out.toast, sizeof(out.toast), "spawn: %s",
                          target.c_str());
            std::snprintf(out.log, sizeof(out.log), "ui: spawn %s criado",
                          target.c_str());
            break;
        }
    }
    return out;
}


// ---- 0.8.6 — GIZMOS de UI (escalar/rodar) + hit-test rodado -----------------

// hit-test de um rect RODADO: o ponto é ANTI-rotacionado à volta do centro
// e testado axis-aligned (a inversa exata do que o desenho faz)
bool uiRotatedRectHit(const UiRect& r, f32 rotDeg, f32 px, f32 py) {
    if (rotDeg == 0.0f) {
        return inRect(r, px, py);
    }
    const f32 cx = r.x + r.w * 0.5f;
    const f32 cy = r.y + r.h * 0.5f;
    const f32 rad = rotDeg * -0.01745329252f;   // inversa = -ângulo
    const f32 ca = std::cos(rad), sa = std::sin(rad);
    const f32 dx = px - cx, dy = py - cy;
    const f32 lx = cx + dx * ca - dy * sa;   // ponto no espaço do rect
    const f32 ly = cy + dx * sa + dy * ca;
    return inRect(r, lx, ly);
}

// handles nos CANTOS do rect (screen px): 0=TL 1=TR 2=BL 3=BR — centrados
UiRect uiGizmoCornerRect(const UiRect& r, u32 corner, f32 size) {
    static const f32 sx[4] = {0.0f, 1.0f, 0.0f, 1.0f};
    static const f32 sy[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    const f32 cx = r.x + r.w * sx[corner & 3];
    const f32 cy = r.y + r.h * sy[corner & 3];
    return {cx - size * 0.5f, cy - size * 0.5f, size, size};
}

// pega de ROTAÇÃO: acima do topo-centro, a 26 px do rect (handle "solto")
UiRect uiGizmoRotateHandleRect(const UiRect& r, f32 size) {
    const f32 cx = r.x + r.w * 0.5f;
    const f32 cy = r.y - 26.0f;
    return {cx - size * 0.5f, cy - size * 0.5f, size, size};
}

// snap 15° (o MESMO passo do snap de rotação dos gizmos 3D)
f32 uiGizmoSnapRot(f32 deg) {
    return std::round(deg / 15.0f) * 15.0f;
}

} // namespace ui
} // namespace vv
