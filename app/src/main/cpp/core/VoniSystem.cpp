// core/VoniSystem.cpp — a "central" V.ONI (ver header). O Host da engine
// (VoniEngineHost) vive em voni/ mas é da família da cena — aqui só se
// orquestra; a ponte RTTI/props fica no voni/VoniEngineHost.cpp.
#include "core/VoniSystem.h"
#include "core/Scene.h"
#include "core/Tic.h"
#include "components/ScriptComp.h"
#include "voni/VoniEngineHost.h"

namespace vv {

namespace {

u64 keyOf(Handle h) {
    return (static_cast<u64>(h.index) << 32) | h.generation;
}

} // namespace

VoniSystem::Run* VoniSystem::findRun(Handle tic) {
    auto it = runs_.find(keyOf(tic));
    return it == runs_.end() ? nullptr : &it->second;
}

bool VoniSystem::ensureStarted(Scene& scene, Run& r, voni::Error& err) {
    // compila do fonte atual (a 1ª vez) e faz o runStart 1×
    Tic* tic = scene.get(r.tic);
    if (!tic) {
        err = voni::Error::fail(0, "TIC do script já não existe");
        return false;
    }
    ScriptComp* sc = tic->getComponent<ScriptComp>();
    if (!sc) {
        err = voni::Error::fail(0, "o TIC já não tem componente Script");
        return false;
    }
    if (!r.script.started()) {
        // (re)compila — o fonte pode ter mudado desde a última run
        r.script = voni::Script::compile(sc->source.c_str(), err);
        if (!err.ok) {
            return false;
        }
        // 1.2.5: o SOM também vive no arranque — o on moment pode tocar
        // (jingle de início) e a voz tem de ficar AGARRADA à run como
        // qualquer outra (o MESMO EngineHost do allmoments, abaixo)
        voni::EngineHost host(scene, r.tic, &transitionHook_, &sceneNameFn_,
                              &lookDeltaFn_, &audioPlayFn_, &audioStopFn_,
                              &r.voices, &windClockFn_,   // 1.2.8: o vento
                              &audioPlayBusFn_, &pressedFn_,   // 1.2.11
                              &dialogOpenFn_, &dialogCloseFn_,
                              &dialogStateFn_,   // 1.2.12: os diálogos
                              &compPropGetFn_, &compPropSetFn_,
                              &compAttachFn_,   // 1.2.25: a reflexão
                              &hudFn_);   // 1.3.4: o HUD de jogo
        if (!r.script.runStart(host, err)) {
            return false;
        }
    }
    return true;
}

bool VoniSystem::editorStart(Scene& scene, Handle tic, voni::Error& err) {
    Tic* t = scene.get(tic);
    if (!t) {
        err = voni::Error::fail(0, "TIC inválido");
        return false;
    }
    ScriptComp* sc = t->getComponent<ScriptComp>();
    if (!sc) {
        err = voni::Error::fail(0, "o TIC não tem componente Script");
        return false;
    }
    Run& r = runs_[keyOf(tic)];
    r.tic = tic;
    r.editorDriven = true;
    r.deadLogged = false;
    r.script.stop();   // runStart idempotente exige stop prévio
    const bool started = ensureStarted(scene, r, err);
    r.diagnostic = err;
    if (!started) {
        r.deadLogged = true;   // o erro já vai no return — não duplicar
        return false;
    }
    return true;
}

void VoniSystem::editorStop(Handle tic) {
    auto it = runs_.find(keyOf(tic));
    if (it != runs_.end()) {
        if (it->second.editorDriven && !playEnabled) {
            killVoices(it->second);   // 1.2.5: as vozes morrem com a run
            runs_.erase(it);   // sem Play a morrer = run era só do editor
        } else {
            it->second.editorDriven = false;   // o Play mantém-na viva
        }
    }
}

bool VoniSystem::editorRunning(Handle tic) const {
    auto it = runs_.find(keyOf(tic));
    return it != runs_.end() && it->second.editorDriven &&
           it->second.script.running();
}

bool VoniSystem::running(Handle tic) const {
    auto it = runs_.find(keyOf(tic));
    return it != runs_.end() && it->second.script.running();
}

void VoniSystem::invalidateSource(Handle tic) {
    auto it = runs_.find(keyOf(tic));
    if (it != runs_.end()) {
        killVoices(it->second);   // 1.2.5: as vozes morrem com a run
    }
    runs_.erase(keyOf(tic));  // changed code may not expose the old VM's globals
}

voni::Error VoniSystem::diagnostic(Handle tic) const {
    auto it = runs_.find(keyOf(tic));
    return it == runs_.end() ? voni::Error::fine() : it->second.diagnostic;
}

bool VoniSystem::editorRestart(Scene& scene, Handle tic, const char* source,
                               voni::Error& err) {
    Tic* t = scene.get(tic);
    if (!t) {
        err = voni::Error::fail(0, "TIC inválido");
        return false;
    }
    // 0.9.6 (G2-7c · R-010): o editor ARRANCA scripts NOVOS — um TIC sem
    // ScriptComp (script nunca fechado/guardado) recebe o componente AQUI,
    // o MESMO precedente do closeScriptEditor ("o fonte não se perde por
    // um ciclo"). Antes: escrever + Run sem fechar = "o TIC não tem
    // componente Script" — o beco sem saída que a spec proíbe (Run no
    // modelo fresco = 0 erros).
    ScriptComp* sc = t->getComponent<ScriptComp>();
    if (!sc) {
        sc = t->addComponent<ScriptComp>();
    }
    if (!sc) {
        err = voni::Error::fail(0, "o TIC não aceita componente Script");
        return false;
    }
    sc->source = source ? source : "";
    sc->sourceSaved = true;
    Run& r = runs_[keyOf(tic)];
    r.tic = tic;
    r.editorDriven = true;
    r.deadLogged = false;
    r.script.stop();
    const bool started = ensureStarted(scene, r, err);
    r.diagnostic = err;
    return started;
}

std::vector<voni::ExportedVar> VoniSystem::exported(Scene& scene,
                                                    Handle tic) const {
    auto it = runs_.find(keyOf(tic));
    if (it == runs_.end()) {
        // sem run não há valores (as vars @+ nascem da execução — §3/§4)
        (void)scene;
        return {};
    }
    return it->second.script.exported();
}

bool VoniSystem::setExportedVar(Scene& scene, Handle tic,
                                const std::string& name, const voni::Value& v,
                                voni::Error& err) {
    auto it = runs_.find(keyOf(tic));
    if (it == runs_.end()) {
        (void)scene;
        err = voni::Error::fail(0, "script não está a correr");
        return false;
    }
    return it->second.script.setVar(name, v, err);
}

bool VoniSystem::popError(Handle& tic, voni::Error& out) {
    if (!pendingError_) {
        return false;
    }
    pendingError_ = false;
    tic = lastFatalTic_;
    out = lastFatal_;
    return true;
}

void VoniSystem::tick(Scene& scene, f32 dt) {
    // 1) runs automáticas em Play (spec §3: "start do TIC" — runStart 1×)
    if (playEnabled) {
        scene.forEachActive([&](Tic& tic) {
            ScriptComp* sc = tic.getComponent<ScriptComp>();
            if (!sc || !sc->autoPlay || sc->source.empty()) {
                return;
            }
            Run& r = runs_[keyOf(tic.handle)];
            r.tic = tic.handle;
            voni::Error err;
            if (!ensureStarted(scene, r, err)) {
                r.diagnostic = err;
                if (!r.deadLogged) {
                    r.deadLogged = true;
                    lastFatal_ = err;
                    lastFatalTic_ = r.tic;
                    pendingError_ = true;
                }
            }
        });
    }

    // 2) um frame de allmoments por run (a ordem §3)
    for (auto it = runs_.begin(); it != runs_.end();) {
        Run& r = it->second;
        Tic* tic = scene.get(r.tic);
        if (!tic || !tic->getComponent<ScriptComp>()) {
            killVoices(r);   // 1.2.5: as vozes morrem com a run
            it = runs_.erase(it);   // TIC destruído — a run morre
            continue;
        }
        if (r.script.started() && r.script.running()) {
            voni::EngineHost host(scene, r.tic, &transitionHook_,
                                  &sceneNameFn_, &lookDeltaFn_, &audioPlayFn_,
                                  &audioStopFn_, &r.voices,
                                  &windClockFn_,   // 1.2.5: som + 1.2.8: vento
                                  &audioPlayBusFn_, &pressedFn_,   // 1.2.11
                                  &dialogOpenFn_, &dialogCloseFn_,
                                  &dialogStateFn_,   // 1.2.12: os diálogos
                                  &compPropGetFn_, &compPropSetFn_,
                                  &compAttachFn_,   // 1.2.25: a reflexão
                                  &hudFn_);   // 1.3.4: o HUD de jogo
            voni::Error err;
            if (!r.script.runFrame(host, (f64)dt, err)) {
                r.diagnostic = err;
                if (!r.deadLogged) {
                    r.deadLogged = true;
                    lastFatal_ = err;
                    lastFatalTic_ = r.tic;
                    pendingError_ = true;
                }
            }
        }
        ++it;
    }
}

void VoniSystem::killVoices(Run& r) {
    // 1.2.5 (ADR-003): a run morre → as vozes DELA param (nunca órfãs a
    // tocar depois do TIC/stop/sair do Play); sem hook (testes) é no-op.
    if (audioStopFn_) {
        for (const i32 id : r.voices) {
            audioStopFn_(id);
        }
    }
    r.voices.clear();
}

void VoniSystem::stopAll() {
    for (auto& kv : runs_) {
        killVoices(kv.second);   // 1.2.5: as vozes morrem com as runs
    }
    runs_.clear();
}

void VoniSystem::stopPlayRuns() {
    for (auto it = runs_.begin(); it != runs_.end();) {
        if (!it->second.editorDriven) {
            killVoices(it->second);   // 1.2.5: as vozes morrem com a run
            it = runs_.erase(it);   // run de Play morre (auto-restart na
        } else {                    // próxima entrada em Play)
            ++it;
        }
    }
}

// ---------------------------------------------------------------------------
// 1.2.12 (ADR-008 · FASE 5) — a V.ONI ao serviço do DIÁLOGO: avaliar uma
// EXPRESSÃO e correr COMANDOS no contexto de um TIC (as condições e os
// comandos das opções são TEXTO da DialogComp). Os MINISCRIPTS são
// DESCARTÁVEIS (compilam, correm 1× e morrem — nada de estado pendurado
// nas runs_; o re-entrant é seguro: o registo/gramática são só-leitura).
// ---------------------------------------------------------------------------
bool VoniSystem::evalExpr(Scene& scene, Handle tic, const std::string& expr,
                          bool& out, voni::Error& err) {
    out = false;
    err = voni::Error::fine();
    if (expr.empty()) {
        out = true;   // a condição vazia é SEMPRE verdadeira (o default)
        return true;
    }
    if (!scene.get(tic)) {
        err = voni::Error::fail(0, "o TIC dono do diálogo não existe");
        return false;
    }
    // o mini-script do export: `v++@+vvCond = (expr)` (o @+ exporta — o
    // MESMO caminho do Inspector; o valor lê-se nos exported())
    const std::string src = "v++@+vvCond = (" + expr + ")\n";
    voni::Script sc = voni::Script::compile(src.c_str(), err);
    if (!err.ok) {
        err = voni::Error::fail(0, "a condição '" + expr +
                                     "' não compila: " + err.message);
        return false;
    }
    std::vector<i32> voices;
    voni::EngineHost host(scene, tic, &transitionHook_, &sceneNameFn_,
                          &lookDeltaFn_, &audioPlayFn_, &audioStopFn_,
                          &voices, &windClockFn_, &audioPlayBusFn_,
                          &pressedFn_, &dialogOpenFn_, &dialogCloseFn_,
                          &dialogStateFn_, &compPropGetFn_, &compPropSetFn_,
                          &compAttachFn_,   // 1.2.25: a reflexão
                          &hudFn_);   // 1.3.4: o HUD de jogo
    if (!sc.runStart(host, err)) {
        killVoiceList(voices);
        return false;
    }
    for (const voni::ExportedVar& v : sc.exported()) {
        if (v.name != "vvCond") {
            continue;
        }
        if (v.value.t == voni::Type::Bool) {
            out = v.value.b;
        } else if (v.value.t == voni::Type::Int) {
            out = v.value.i != 0;
        } else if (v.value.t == voni::Type::Num) {
            out = v.value.n != 0.0;
        } else {
            sc.stop();
            killVoiceList(voices);
            err = voni::Error::fail(0, "a condição '" + expr +
                                         "' tem de dar Bool ou número (veio " +
                                         voni::typeName(v.value.t) + ")");
            return false;
        }
        sc.stop();
        killVoiceList(voices);
        return true;
    }
    sc.stop();
    killVoiceList(voices);
    err = voni::Error::fail(0, "a condição '" + expr +
                                 "' não produziu valor (escreve p.ex. " +
                                 "'moedas > 5' ou 'true')");
    return false;
}

bool VoniSystem::runCmds(Scene& scene, Handle tic, const std::string& cmds,
                         voni::Error& err, std::vector<i32>* voicesOut) {
    err = voni::Error::fine();
    if (cmds.empty()) {
        return true;   // nada a correr (a escolha sem comandos é válida)
    }
    if (!scene.get(tic)) {
        err = voni::Error::fail(0, "o TIC dono do diálogo não existe");
        return false;
    }
    // os comandos correm como TOP-LEVEL 1× (o runStart executa-o; o MESMO
    // host do TIC — hit()/entered()/playSound/dialog funcionam dentro)
    voni::Script sc = voni::Script::compile(cmds.c_str(), err);
    if (!err.ok) {
        err = voni::Error::fail(0, "os comandos '" + cmds +
                                     "' não compilam: " + err.message);
        return false;
    }
    std::vector<i32> voices;
    voni::EngineHost host(scene, tic, &transitionHook_, &sceneNameFn_,
                          &lookDeltaFn_, &audioPlayFn_, &audioStopFn_,
                          &voices, &windClockFn_, &audioPlayBusFn_,
                          &pressedFn_, &dialogOpenFn_, &dialogCloseFn_,
                          &dialogStateFn_, &compPropGetFn_, &compPropSetFn_,
                          &compAttachFn_,   // 1.2.25: a reflexão
                          &hudFn_);   // 1.3.4: o HUD de jogo
    const bool ok = sc.runStart(host, err);
    sc.stop();
    if (voicesOut) {
        // as vozes dos comandos ficam AGARRADAS ao chamador (o main
        // mata-as ao fechar o diálogo — nunca órfãs)
        for (const i32 id : voices) {
            voicesOut->push_back(id);
        }
    } else {
        killVoiceList(voices);
    }
    return ok;
}

// para as vozes de um MINISCRIPT descartável (o mesmo killVoices das runs)
void VoniSystem::killVoiceList(std::vector<i32>& voices) {
    if (audioStopFn_) {
        for (const i32 id : voices) {
            audioStopFn_(id);
        }
    }
    voices.clear();
}

} // namespace vv
