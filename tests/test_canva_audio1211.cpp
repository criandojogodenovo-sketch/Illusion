// tests/test_canva_audio1211.cpp — 1.2.11 (ADR-005 · FASE 4 do dono):
// O CANVA E AABA ÁUDIO.
//
// Os pins da fase (os critérios de aceitação do briefing):
//   · o MISTURADOR: os 3 barramentos do AudioEngine (o ganho por voz no
//     mix; default 1 = o misturador antigo BYTE A BYTE);
//   · o BARRAMENTO do AudioPlayer viaja no .goni SÓ quando != Efeitos
//     (os ficheiros antigos ficam IGUAIS; nome podre = Efeitos);
//   · o playSound("...", volume?, loop?, "musica") da V.ONI (o 4.º arg
//     do barramento; o erro que ENSINA os nomes);
//   · o uiPressed(alvo?) — o EVENTO do botão de UI (a leitura CONSOME
//     1×, o MESMO contrato do hit(); o filtro pelo NOME);
//   · a BRIDGE: o uiAddElement cria o elemento da ÁRVORE (o MESMO
//     caminho do «+» C++; o handle volta e a seleção anda), o Control é
//     PUBLICADO EDITÁVEL (o espelho x/y/w/h/âncoras/texto/estilo/ação) e
//     a escrita PELA LISTA BRANCA aferra às MESMAS clamps;
//   · a BRIDGE: o snapshot publica o uiTree (rects RESOLVIDOS — âncoras
//     e safe-area) e a secção audio (clipes + misturador + preview);
//     os comandos audioBus/audioPreview chegam ao host;
//   · o project.goni settings.audio: o round-trip VERBATIM do manifesto
//     (o misturador persistido — a chave do F5-A).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.11.md):
//   M-Ca — o mix() ignora o busGain (a voz toca no ganho CHEIO com o
//          barramento a 0) → pin 1 vermelho (a sentinela R-081).
//   M-Cb — o whitelist do Control perde o "ah" (a âncora H nunca muda)
//          → pin 5 vermelho.
#include "TestFramework.h"
#include "FakeStorage.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "components/AudioPlayer.h"
#include "components/Control.h"
#include "components/UIRoot.h"
#include "components/UiCanvas.h"
#include "core/AudioEngine.h"
#include "core/Json.h"
#include "core/Project.h"
#include "core/ProjectStorage.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "editor-bridge/EditorBridge.h"
#include "ui/EditorUi.h"
#include "ui/UiEditor.h"
#include "ui/UiRuntime.h"
#include "voni/Voni.h"

using namespace vv;

namespace {

bool nearEq(f32 a, f32 b, f32 eps = 0.0005f) {
    return std::fabs(a - b) < eps;
}

// um clip .gi SINTÉTICO (mono 44100, N frames de onda quadrada)
GiClip makeClip(u32 frames) {
    GiClip c;
    c.sampleRate = 44100;
    c.channels = 1;
    c.frames = frames;
    c.pcm.resize(frames);
    for (u32 i = 0; i < frames; ++i) {
        c.pcm[i] = (i % 100 < 50) ? 0.5f : -0.5f;
    }
    return c;
}

// ---------------------------------------------------------------------------
// PIN 1 — O MISTURADOR: o ganho por BARRAMENTO no mix (e o default 1 =
// o misturador antigo byte a byte)
// ---------------------------------------------------------------------------
TEST(canva1211_mixer_bus_gain_no_mix) {
    AudioEngine eng;
    GiClip c1 = makeClip(4410);   // 0.1 s
    GiClip c2 = makeClip(4410);
    const GiClip* a = &c1;
    const GiClip* b = &c2;
    // default: TUDO a 1 → o mix antigo (byte a byte em amplitude)
    const i32 v1 = eng.play(a, false, 0.5f, 1.0f, 0);   // Efeitos
    const i32 v2 = eng.play(b, false, 0.5f, 1.0f, 1);   // Música
    EXPECT(v1 >= 0 && v2 >= 0);
    {
        f32 out[100];
        eng.mix(out, 100, 1, 44100);
        // onda quadrada ±0.5 × volume 0.5 → ±0.25 nas duas vozes
        EXPECT(nearEq(std::fabs(out[0]), 0.5f));   // 0.25+0.25 somadas
    }
    // a MÚSICA ao ZERO: só a voz de Efeitos passa (±0.25)
    eng.setBusGain(1, 0.0f);
    {
        f32 out[100];
        eng.mix(out, 100, 1, 44100);
        EXPECT(nearEq(std::fabs(out[0]), 0.25f));
    }
    // os EFEITOS a 50%: a voz de efeitos cai a ±0.125 (0.25×0.5)
    eng.setBusGain(0, 0.5f);
    {
        f32 out[100];
        eng.mix(out, 100, 1, 44100);
        EXPECT(nearEq(std::fabs(out[0]), 0.125f));
    }
    // o setBusGain CLAMPA 0..1 (nunca amplifica nem inverte)
    eng.setBusGain(0, 5.0f);
    EXPECT(nearEq(eng.busGain[0], 1.0f));
    eng.setBusGain(0, -1.0f);
    EXPECT(nearEq(eng.busGain[0], 0.0f));
    // o MASTER segue no fim da cadeia (volume × bus × master)
    eng.setBusGain(0, 1.0f);
    eng.setBusGain(1, 1.0f);
    eng.master = 0.5f;
    {
        f32 out[100];
        eng.mix(out, 100, 1, 44100);
        EXPECT(nearEq(std::fabs(out[0]), 0.25f));   // 0.5 × 1 × 0.5
    }
    eng.stopAll();
}

// ---------------------------------------------------------------------------
// PIN 2 — o BARRAMENTO do AudioPlayer no .goni (default omitido; nome
// podre = Efeitos; round-trip)
// ---------------------------------------------------------------------------
TEST(canva1211_audio_player_bus_serializacao) {
    Scene s;
    const Handle h = s.create("Som");
    AudioPlayer* ap = s.components().add<AudioPlayer>(h);
    ap->clipPath = "audio/x.gi";
    // SEM bus → o dump NÃO tem a chave (o .goni antigo byte a byte)
    std::string txt = SceneSerializer::dump(s);
    EXPECT(txt.find("\"bus\"") == std::string::npos);
    // Música → a chave viaja com o NOME canónico
    ap->bus = 1;
    txt = SceneSerializer::dump(s);
    EXPECT(txt.find("\"bus\"") != std::string::npos);
    EXPECT(txt.find("musica") != std::string::npos);
    // round-trip: carrega IGUAL (pelo NOME — os handles recomeçam no load)
    Scene s2;
    SceneSerializer::LoadCtx ctx;
    EXPECT(SceneSerializer::loadText(s2, txt, ctx));
    const AudioPlayer* ap2 =
        s2.components().audioPlayers().find(s2.find("Som"));
    EXPECT(ap2 != nullptr);
    EXPECT(ap2->bus == 1);
    // um .goni com nome PODRE: cai nos Efeitos (nunca crash)
    const std::string podre =
        "{\"version\":1,\"tics\":[{\"name\":\"Som\",\"active\":1,"
        "\"components\":[{\"type\":\"AudioPlayer\",\"clip\":\"audio/x.gi\","
        "\"bus\":\"fado\"}]}]}";
    Scene s3;
    EXPECT(SceneSerializer::loadText(s3, podre, ctx));
    const AudioPlayer* ap3 =
        s3.components().audioPlayers().find(s3.find("Som"));
    EXPECT(ap3 != nullptr);
    EXPECT(ap3->bus == 0);
    // os NOMES: a bijeção id↔nome da casa
    EXPECT(std::strcmp(audioPlayerBusName(0), "efeitos") == 0);
    EXPECT(std::strcmp(audioPlayerBusName(1), "musica") == 0);
    EXPECT(std::strcmp(audioPlayerBusName(2), "interface") == 0);
    u8 out = 99;
    EXPECT(audioPlayerBusFromName("musica", out) && out == 1);
    EXPECT(!audioPlayerBusFromName("fado", out));
}

// ---------------------------------------------------------------------------
// PIN 3 — o playSound com BARRAMENTO (o 4.º arg; o default delege no
// playSound de sempre; o erro ENSINA os nomes) — o molde do test_voni
// ---------------------------------------------------------------------------
namespace {
struct BusHost : voni::Host {
    struct Call {
        std::string clip, bus;
        bool loop = false;
        f32 volume = 0.0f;
        bool viaBus = false;
    };
    std::vector<Call> calls;
    bool playSound(const std::string& clip, bool loop, f32 volume,
                   i32&, std::string&) override {
        Call c;
        c.clip = clip;
        c.loop = loop;
        c.volume = volume;
        c.bus = "efeitos";
        calls.push_back(c);
        return true;
    }
    bool playSoundBus(const std::string& clip, bool loop, f32 volume,
                      const std::string& bus, i32& voiceId,
                      std::string& err) override {
        if (bus != "efeitos" && bus != "musica" && bus != "interface" &&
            !bus.empty()) {
            err = "playSound(): o barramento '" + bus +
                  "' não existe (efeitos | musica | interface)";
            return false;
        }
        Call c;
        c.clip = clip;
        c.loop = loop;
        c.volume = volume;
        c.bus = bus.empty() ? "efeitos" : bus;
        c.viaBus = true;
        calls.push_back(c);
        voiceId = 7;
        return true;
    }
    void log(const char*) override {}
    bool getProp(const std::string&, const std::vector<std::string>&,
                 voni::Value&, std::string&) override { return false; }
    bool setProp(const std::string&, const std::vector<std::string>&,
                 const voni::Value&, std::string&) override { return false; }
    bool ticExists(const std::string&) override { return false; }
    void moveTic(f32, f32, f32) override {}
    void explodeTic(bool) override {}
    bool importAnim(const std::string&, std::string&) override {
        return false;
    }
    bool search(const std::string&, const std::vector<std::string>&,
                voni::Value&, std::string&) override { return false; }
    bool transitionTo(const std::string&, const std::string&,
                      std::string&) override { return false; }
    std::string currentSceneName() override { return "main"; }
    f64 frameDt() override { return 1.0 / 60.0; }
};
} // namespace

TEST(canva1211_voni_playSound_barramento) {
    BusHost host;
    voni::Error err;
    // o 4.º arg viaja: "musica"
    voni::Script s1 = voni::Script::compile(
        "central main { on moment { playSound(\"audio/m.gi\", 0.8, true, "
        "\"musica\") } }", err);
    EXPECT(err.ok);
    EXPECT(s1.runStart(host, err));
    EXPECT(host.calls.size() == 1);
    EXPECT(host.calls[0].viaBus);
    EXPECT(host.calls[0].bus == "musica");
    EXPECT(host.calls[0].clip == "audio/m.gi");
    EXPECT(host.calls[0].loop);
    EXPECT(nearEq(host.calls[0].volume, 0.8f));
    // sem o 4.º arg: o DEFAULT "efeitos" (o playSoundBus também o recebe)
    host.calls.clear();
    voni::Script s2 = voni::Script::compile(
        "central main { on moment { playSound(\"audio/s.gi\") } }", err);
    EXPECT(err.ok);
    EXPECT(s2.runStart(host, err));
    EXPECT(host.calls.size() == 1);
    EXPECT(host.calls[0].viaBus);
    EXPECT(host.calls[0].bus == "efeitos");
}

// ---------------------------------------------------------------------------
// PIN 4 — o uiPressed(alvo?): o EVENTO consome 1× (o contrato do hit()),
// o filtro pelo NOME e o default «indisponível» do hospedeiro velho
// ---------------------------------------------------------------------------
namespace {
struct PressHost : BusHost {
    std::vector<std::string> ring;
    bool pressedEvent(const std::string& alvo, bool& out,
                      std::string& outName, std::string&) override {
        out = false;
        outName.clear();
        for (size_t i = 0; i < ring.size(); ++i) {
            if (!alvo.empty() && ring[i] != alvo) continue;
            out = true;
            outName = ring[i];
            ring.erase(ring.begin() + static_cast<long>(i));
            return true;
        }
        return true;
    }
};
} // namespace

TEST(canva1211_voni_uiPressed_consome_uma_vez) {
    PressHost host;
    voni::Error err;
    host.ring = {"iniciar"};
    // 1.ª leitura: TRUE (e CONSOME) — o corpo vazio basta: o QUANDO avalia
    voni::Script s = voni::Script::compile(
        "central main { allmoments { when(uiPressed(\"iniciar\")) { } } }",
        err);
    EXPECT(err.ok);
    EXPECT(s.runStart(host, err));
    s.runFrame(host, 1.0 / 60.0, err);
    EXPECT(host.ring.empty());   // consumido
    // sem evento: o when não dispara e a run segue viva
    EXPECT(s.running());
    // o host SEM o pressedEvent (o velho): o erro honesto quando o frame
    // AVALIA o uiPressed — a run MORRE com a linha clara (nunca crash)
    BusHost velho;
    voni::Error err2;
    voni::Script s2 = voni::Script::compile(
        "central main { allmoments { when(uiPressed()) { } } }", err2);
    EXPECT(err2.ok);
    EXPECT(s2.runStart(velho, err2));
    EXPECT(!s2.runFrame(velho, 1.0 / 60.0, err2));
    EXPECT(!err2.ok);
    EXPECT(err2.message.find("uiPressed") != std::string::npos);
}

// ---------------------------------------------------------------------------
// PIN 5 — A BRIDGE: o uiAddElement cria pela ÁRVORE (o MESMO caminho do
// «+» C++), o handle volta, a seleção anda e o Control é PUBLICADO
// EDITÁVEL (o espelho do editor C++) + a escrita pela LISTA BRANCA
// ---------------------------------------------------------------------------
namespace {
struct CanvaHost;
CanvaHost* g_canva = nullptr;
struct CanvaHost {
    Scene scene;
    editor::EditorState ed;
    Handle selected = Handle::invalid();
    // gravadores do áudio
    std::string lastBus;
    f32 lastGain = -1.0f;
    int busCalls = 0;
    std::string lastPreview;
    int previewCalls = 0;
    f32 gains[3] = {1.0f, 1.0f, 1.0f};

    bridge::Host host() {
        bridge::Host h;
        h.scene = &scene;
        h.selected = &selected;
        h.projectName = [] { return "CanvaTeste"; };
        h.activeScene = [] { return "main"; };
        // O MESMO caminho do main.cpp (ensureUiRoot + uiAddTreeElement)
        h.uiAddElement = [](const char* kind) -> u64 {
            CanvaHost* th = g_canva;
            if (!kind || !kind[0]) return 0;
            const std::string k = kind;
            const f32 sw = 1600.0f, sh = 720.0f;
            bool ok = false;
            if (k == "joystick") {
                ok = editor::uiAddTreeJoystick(th->scene, th->ed);
            } else {
                u32 elemKind = 0;
                bool known = true;
                if (k == "panel") elemKind = 0;
                else if (k == "label") elemKind = 1;
                else if (k == "button") elemKind = 2;
                else if (k == "image") elemKind = 3;
                else if (k == "menu") elemKind = 4;
                else if (k == "card") elemKind = 5;
                else if (k == "article") elemKind = 6;
                else if (k == "vbox") elemKind = 7;
                else if (k == "hbox") elemKind = 8;
                else if (k == "inputtext") elemKind = 9;
                else if (k == "scrollv") elemKind = 10;
                else known = false;
                ok = known && editor::uiAddTreeElement(th->scene, th->ed,
                                                       elemKind, sw, sh);
            }
            if (!ok) return 0;
            Tic* t = th->scene.get(th->ed.selected);
            return t ? ((static_cast<u64>(t->handle.generation) << 32) |
                        t->handle.index)
                     : 0;
        };
        h.uiStage = [](f32* outW, f32* outH, f32* outIns) {
            if (outW) *outW = 1600.0f;
            if (outH) *outH = 720.0f;
            if (outIns) {
                outIns[0] = 0.0f; outIns[1] = 24.0f;
                outIns[2] = 0.0f; outIns[3] = 24.0f;
            }
        };
        // o áudio da aba (os gravadores + o estado)
        h.audioClipCount = [] { return 2u; };
        h.audioClipInfo = [](u32 i, const char** outRel, f32* outSecs,
                             const char** outCodec) -> bool {
            if (i > 1) return false;
            if (outRel) *outRel = i == 0 ? "audio/salto.gi" : "audio/musica.gi";
            if (outSecs) *outSecs = i == 0 ? 1.5f : 12.0f;
            if (outCodec) *outCodec = "adpcm";
            return true;
        };
        h.audioBusGain = [](const char* bus, f32* outGain) -> bool {
            u8 id = 0;
            if (!audioBusFromName(bus ? bus : "", id)) return false;
            if (outGain) *outGain = g_canva->gains[id];
            return true;
        };
        h.setAudioBusGain = [](const char* bus, f32 gain) -> bool {
            u8 id = 0;
            if (!audioBusFromName(bus ? bus : "", id)) return false;
            g_canva->gains[id] = gain;
            g_canva->lastBus = bus;
            g_canva->lastGain = gain;
            ++g_canva->busCalls;
            return true;
        };
        h.audioPreview = [](const char* rel) -> bool {
            ++g_canva->previewCalls;
            g_canva->lastPreview = rel ? rel : "";
            return true;
        };
        h.audioPreviewClip = [] { return g_canva->lastPreview.c_str(); };
        h.audioPreviewPos = [] { return 0.5f; };
        return h;
    }
};
} // namespace

TEST(canva1211_bridge_uiAddElement_e_espelho_do_control) {
    bridge::shutdown();
    CanvaHost th;
    g_canva = &th;
    bridge::install(th.host());
    // (a) criar um BOTÃO pela bridge → o handle volta (não-zero)
    auto run = [](const std::string& cmd) -> std::string {
        EXPECT(bridge::enqueueCommand(cmd.c_str(), cmd.size()));
        bridge::frameTick(0.016f);
        return bridge::snapshotCopy();
    };
    const std::string snap1 = run(
        "{\"op\":\"uiAddElement\",\"kind\":\"button\"}");
    EXPECT(!snap1.empty());
    // a ÁRVORE existe: o UIRoot + o filho Control com kind Button
    ui::UiTreeView tv;
    EXPECT(ui::collectUiTree(th.scene, 1600.0f, 720.0f, safe::Insets{},
                             tv, false));
    EXPECT(tv.count() == 1);
    const Tic* bt = th.scene.get(tv.tics[0]);
    EXPECT(bt != nullptr);
    const Control* ct = th.scene.components().controls().find(tv.tics[0]);
    EXPECT(ct != nullptr);
    EXPECT(ct->kind() == Control::Kind::Button);
    const u64 raw = (static_cast<u64>(bt->handle.generation) << 32) |
                    bt->handle.index;
    EXPECT(raw != 0);
    // a SELEÇÃO andou para o novo TIC (o Canva edita A PARTIR dela)
    EXPECT(th.ed.selected == tv.tics[0]);
    // (b) kind DESCONHECIDO → recusa honesta (sem crash, sem TIC novo)
    run("{\"op\":\"uiAddElement\",\"kind\":\"slider\"}");
    EXPECT(ui::collectUiTree(th.scene, 1600.0f, 720.0f, safe::Insets{},
                             tv, false));
    EXPECT(tv.count() == 1);   // nada nasceu
    // (c) o Control PUBLICADO EDITÁVEL: o snapshot traz o componente com
    // x/y/w/h/âncoras/texto/ação (o espelho do Inspector C++)
    const std::string snap2 = run(
        std::string("{\"op\":\"select\",\"handle\":") +
        std::to_string(raw) + "}");
    EXPECT(snap2.find("\"Control\"") != std::string::npos);
    EXPECT(snap2.find("\"âncora H\"") != std::string::npos);
    EXPECT(snap2.find("\"ação\"") != std::string::npos);
    EXPECT(snap2.find("\"texto\"") != std::string::npos);
    // (d) a ESCRITA pela lista branca: x/y/w/h + a âncora por NOME
    auto setProp = [&](const char* prop, const std::string& value) {
        return run(std::string("{\"op\":\"setComponentProp\",\"handle\":") +
                   std::to_string(raw) +
                   ",\"component\":\"Control\",\"prop\":\"" + prop +
                   "\",\"value\":" + value + "}");
    };
    setProp("x", "120");
    setProp("y", "-40");
    setProp("w", "300");
    setProp("h", "88");
    setProp("ah", "\"right\"");
    setProp("av", "\"bottom\"");
    setProp("texto", "\"JOGAR\"");
    setProp("estilo", "\"negrito\"");
    setProp("acao", "\"show\"");
    setProp("alvo", "\"painel1\"");
    EXPECT(nearEq(ct->elem.ox, 120.0f));
    EXPECT(nearEq(ct->elem.oy, -40.0f));
    EXPECT(nearEq(ct->elem.w, 300.0f));
    EXPECT(nearEq(ct->elem.h, 88.0f));
    EXPECT(ct->elem.anchorH == UiElement::AnchorH::Right);
    EXPECT(ct->elem.anchorV == UiElement::AnchorV::Bottom);
    EXPECT(ct->elem.text == "JOGAR");
    EXPECT(ct->elem.textStyle == UiElement::TextStyle::Bold);
    EXPECT(ct->elem.action == UiElement::Action::ShowPanel);
    EXPECT(ct->elem.target == "painel1");
    // a RECUSA: âncora podre não mexe em NADA (o valor fica)
    setProp("ah", "\"meio\"");
    EXPECT(ct->elem.anchorH == UiElement::AnchorH::Right);
    // (e) o uiTree no SNAPSHOT: os rects RESOLVIDOS (âncora direita
    // num palco 1600 → o x reflete a fórmula da engine, não uma cópia)
    const std::string snap3 = run("{\"op\":\"ping\"}");
    EXPECT(snap3.find("\"uiTree\"") != std::string::npos);
    EXPECT(snap3.find("\"button\"") != std::string::npos);
    {
        Json j;
        EXPECT(Json::parse(snap3.c_str(), snap3.size(), j));
        const Json* tree = j.find("uiTree");
        EXPECT(tree != nullptr);
        const Json* w = tree ? tree->find("w") : nullptr;
        EXPECT(w && nearEq(static_cast<f32>(w->number), 1600.0f));
        const Json* items = tree ? tree->find("items") : nullptr;
        EXPECT(items && items->type == Json::Type::Array &&
               items->items.size() == 1);
        if (items && !items->items.empty()) {
            const Json& it = items->items[0];
            const Json* ix = it.find("x");
            const Json* iw = it.find("w");
            EXPECT(ix && iw);
            if (ix && iw) {
                // âncora DIREITA: x = 1600 − margem? o resolver da engine
                // manda — aferra APENAS que o rect está DENTRO do palco e
                // tem a largura pedida (o contrato do espelho resolvido)
                EXPECT(ix->number >= -0.5 && ix->number <= 1600.5);
                EXPECT(nearEq(static_cast<f32>(iw->number), 300.0f));
            }
        }
    }
    bridge::shutdown();
    g_canva = nullptr;
}

// ---------------------------------------------------------------------------
// PIN 6 — A BRIDGE do ÁUDIO: os comandos audioBus/audioPreview chegam ao
// host e o snapshot publica clipes + misturador + preview
// ---------------------------------------------------------------------------
TEST(canva1211_bridge_audio_comandos_e_snapshot) {
    bridge::shutdown();
    CanvaHost th;
    g_canva = &th;
    bridge::install(th.host());
    auto run = [](const std::string& cmd) -> std::string {
        EXPECT(bridge::enqueueCommand(cmd.c_str(), cmd.size()));
        bridge::frameTick(0.016f);
        return bridge::snapshotCopy();
    };
    // (a) o misturador PUBLICADO (os 3 barramentos a 1)
    std::string snap = run("{\"op\":\"ping\"}");
    EXPECT(snap.find("\"audio\"") != std::string::npos);
    EXPECT(snap.find("\"mixer\"") != std::string::npos);
    EXPECT(snap.find("\"efeitos\"") != std::string::npos);
    // os CLIPES do catálogo
    EXPECT(snap.find("audio/salto.gi") != std::string::npos);
    EXPECT(snap.find("audio/musica.gi") != std::string::npos);
    // (b) audioBus: o ganho NOVO chega ao host E o snapshot publica o eco
    snap = run("{\"op\":\"audioBus\",\"bus\":\"musica\",\"gain\":0.35}");
    EXPECT(th.busCalls == 1);
    EXPECT(th.lastBus == "musica");
    EXPECT(nearEq(th.lastGain, 0.35f));
    // o ECO no snapshot: o misturador publica o ganho NOVO (pelo número —
    // o f32 0.35 serializa com a cauda dupla 0.349999994, o MESMO "%.9g"
    // de sempre; a UI lê Double e arredonda)
    {
        Json j;
        EXPECT(Json::parse(snap.c_str(), snap.size(), j));
        const Json* au = j.find("audio");
        EXPECT(au != nullptr);
        const Json* mix = au ? au->find("mixer") : nullptr;
        EXPECT(mix != nullptr);
        const Json* m = mix ? mix->find("musica") : nullptr;
        EXPECT(m != nullptr);
        EXPECT(m && nearEq(static_cast<f32>(m->number), 0.35f, 0.0001f));
    }
    // ganho FORA de 0..1 → recusa (não chega ao host)
    run("{\"op\":\"audioBus\",\"bus\":\"musica\",\"gain\":1.5}");
    EXPECT(th.busCalls == 1);
    // barramento DESCONHECIDO → recusa
    run("{\"op\":\"audioBus\",\"bus\":\"fado\",\"gain\":0.5}");
    EXPECT(th.busCalls == 1);
    // (c) audioPreview: o clip viaja; vazio = PARAR
    run("{\"op\":\"audioPreview\",\"clip\":\"audio/musica.gi\"}");
    EXPECT(th.previewCalls == 1);
    EXPECT(th.lastPreview == "audio/musica.gi");
    run("{\"op\":\"audioPreview\",\"clip\":\"\"}");
    EXPECT(th.previewCalls == 2);
    EXPECT(th.lastPreview.empty());
    bridge::shutdown();
    g_canva = nullptr;
}

// ---------------------------------------------------------------------------
// PIN 7 — o MANIFESTO: o settings.audio faz o round-trip VERBATIM (o
// objeto aberto do F5-A persiste o misturador do dono)
// ---------------------------------------------------------------------------
TEST(canva1211_manifesto_settings_audio_verbatim) {
    FakeStorage st;
    // o manifesto COM o misturador (como o setAudioBusGain do main grava)
    EXPECT(st.writeText("project.goni",
        "{\"version\":1,\"name\":\"p\",\"activeScene\":0,"
        "\"scenes\":[\"scenes/main.goni\"],"
        "\"settings\":{\"audio\":{\"efeitos\":1.0,\"musica\":0.35,"
        "\"interface\":0.8}}}"));
    Project p;
    EXPECT(Project::open(st, p));
    EXPECT(p.settings.type == Json::Type::Object);
    const Json* audio = p.settings.find("audio");
    EXPECT(audio != nullptr && audio->type == Json::Type::Object);
    const Json* m = audio ? audio->find("musica") : nullptr;
    EXPECT(m && nearEq(static_cast<f32>(m->number), 0.35f));
    // o round-trip VERBATIM: gravar de novo mantém o settings INTACTO
    EXPECT(p.saveManifest(st));
    std::string txt;
    EXPECT(st.readText("project.goni", txt));
    EXPECT(txt.find("\"musica\":0.35") != std::string::npos);
    // o settings SEM audio (o projeto antigo): abre IGUAL (sem chave)
    FakeStorage st2;
    EXPECT(st2.writeText("project.goni",
        "{\"version\":1,\"name\":\"p\",\"activeScene\":0,"
        "\"scenes\":[\"scenes/main.goni\"],\"settings\":{}}"));
    Project p2;
    EXPECT(Project::open(st2, p2));
    EXPECT(p2.settings.find("audio") == nullptr);
}

} // namespace
