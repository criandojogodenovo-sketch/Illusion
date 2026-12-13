#pragma once
// core/VoniSystem.h — A "CENTRAL" DA V.ONI (0.9.2 §3 ✅).
//
// O dispatcher C++ que a spec descreve: "A 'central' (dispatcher C++)
// agenda: top-level 1× → on moment 1× → allmoments cada frame".
//
// COMO FUNCIONA:
//   • System no TickGroup::Update (como TransformSystem/AnimationSystem).
//   • tick() percorre os TICs ATIVOS com ScriptComp e garante a ordem:
//       Play (playEnabled): runStart 1× no 1º frame + allmoments/frame.
//       Editor (Run do editor de script): o editorStart marca a run; o tick
//       mantém allmoments a cada frame até stop (independente do Play).
//   • ERROS: NUNCA crasham (o voni::Script devolve Error com linha); o
//     sistema guarda o 1º erro por run e o main drena com popError →
//     engine.log + toast + barra de erro do editor.
//   • SANDBOX: o orçamento por tick vive no voni::Script (200k); a
//     profundidade 256 idem — aqui só se orquestra.
//
// HOST: o VoniEngineHost (voni/) é a ponte TIC/cena/RTTI; o transition.for
// precisa de mexer nas cenas (que vivem no main) → injeta-se um callback
// (setTransitionHook) — nos testes entra um fake, no main entra o real.
//
// GL-free / Android-free — host-testável (test_voni.cpp + test_wiring092).
#include "core/Handle.h"
#include "core/Tick.h"
#include "voni/Voni.h"

#include <functional>
#include <unordered_map>
#include <vector>

namespace vv {

class Scene;
struct Tic;

class VoniSystem : public System {
public:
    // main: true em modo Play (as runs automáticas correm só em Play)
    bool playEnabled = false;

    // ---- ciclo (chamado pelo main/editor) ---------------------------------
    // Play: o tick garante o start das runs automáticas (idempotente).
    // Editor: Run do editor de script — devolve false + err (compile/start).
    bool editorStart(Scene& scene, Handle tic, voni::Error& err);
    void editorStop(Handle tic);
    bool editorRunning(Handle tic) const;
    bool running(Handle tic) const;
    void invalidateSource(Handle tic);
    voni::Error diagnostic(Handle tic) const;

    // o fonte mudou no editor → (re)compila e recomeça a run do editor
    bool editorRestart(Scene& scene, Handle tic, const char* source,
                       voni::Error& err);

    // ---- Inspector (variáveis @+ da spec §4) -------------------------------
    std::vector<voni::ExportedVar> exported(Scene& scene, Handle tic) const;
    bool setExportedVar(Scene& scene, Handle tic, const std::string& name,
                        const voni::Value& v, voni::Error& err);

    // ---- erros (main drena → engine.log/toast/editor) ----------------------
    // devolve true se havia erro novo; tic = TIC dono do script que falhou
    bool popError(Handle& tic, voni::Error& out);

    // hook da transição de cena (cena.transition.for da spec §9): o main
    // instala o real; sem hook → "transições indisponíveis aqui"
    void setTransitionHook(
        std::function<bool(const std::string& from, const std::string& to,
                           std::string& err)>
            hook) {
        transitionHook_ = std::move(hook);
    }
    void setSceneNameFn(std::function<std::string()> fn) {
        sceneNameFn_ = std::move(fn);
    }
    // 0.12-X: o delta do arrasto de olhar (camdrag) — o main instala o
    // real (o acumulador que o frame alimenta e o consumo zera); sem hook
    // o Host::lookDelta responde false e o camdrag ignora (nunca morre)
    void setLookDeltaFn(std::function<bool(f32&, f32&)> fn) {
        lookDeltaFn_ = std::move(fn);
    }
    // 1.2.8 (ADR-011): o RELÓGIO do vento (o windTime da física — o host
    // lê-o no windForce; um vento só: o MESMO dos corpos e partículas)
    void setWindClockFn(std::function<f32()> fn) {
        windClockFn_ = std::move(fn);
    }
    // 1.2.5 (ADR-003): o áudio por script — o main instala os reais (o
    // cache de clipes .gi + o AudioEngine vivem lá); sem hooks o som
    // responde "indisponível" (o padrão do transition). As vozes ficam
    // AGARRADAS à run: morrem com ela (TIC destruído, stop do editor,
    // sair do Play) — nunca ficam órfãs a tocar.
    void setAudioFns(
        std::function<bool(const std::string& clipPath, bool loop, f32 volume,
                           i32& voiceId, std::string& err)> play,
        std::function<bool(i32 voiceId)> stop) {
        audioPlayFn_ = std::move(play);
        audioStopFn_ = std::move(stop);
    }
    // 1.2.11 (ADR-005 · FASE 4): o playSound COM BARRAMENTO — o MESMO
    // gancho com o nome do bus ("efeitos"|"musica"|"interface") a mais;
    // sem ele o playSoundBus DELEGA no playSound (o default Efeitos).
    void setAudioBusFn(
        std::function<bool(const std::string& clipPath, bool loop, f32 volume,
                           const std::string& bus, i32& voiceId,
                           std::string& err)> play) {
        audioPlayBusFn_ = std::move(play);
    }
    // 1.2.11: o EVENTO dos botões de UI (o anel de presses do main; a
    // leitura CONSOME — o MESMO contrato do collisionEvent)
    void setPressedFn(
        std::function<bool(const std::string& alvo, bool& out,
                           std::string& outName, std::string& err)> fn) {
        pressedFn_ = std::move(fn);
    }
    // 1.2.12 (ADR-008 · FASE 5): os DIÁLOGOS — o runtime do painel vive no
    // main; a V.ONI pede abrir/fechar/estado por aqui (o padrão do pressed)
    void setDialogFns(
        std::function<bool(const std::string& ticName, std::string& err)>
            open,
        std::function<bool(std::string& err)> close,
        std::function<bool(std::string& outName)> state) {
        dialogOpenFn_ = std::move(open);
        dialogCloseFn_ = std::move(close);
        dialogStateFn_ = std::move(state);
    }
    // 1.2.25 (o adendo V.ONI · Bloco F): o acesso reflexivo às props dos
    // COMPONENTES pela MESMA TABELA do Inspector (ComponentProps) — o main
    // instala os adaptadores da bridge (VoniReflect) e o attach; sem eles
    // o tic.COMPONENTE.campo diz o caminho (o erro honesto de sempre)
    void setCompPropFns(
        std::function<bool(const std::string& ticName, const std::string& comp,
                           const std::string& prop, voni::Value& out,
                           std::string& err)>
            get,
        std::function<bool(const std::string& ticName, const std::string& comp,
                           const std::string& prop, const voni::Value& v,
                           std::string& err)>
            set) {
        compPropGetFn_ = std::move(get);
        compPropSetFn_ = std::move(set);
    }
    void setCompAttachFn(
        std::function<bool(const std::string& ticName,
                           const std::string& comp, std::string& err)>
            fn) {
        compAttachFn_ = std::move(fn);
    }
    // 1.3.4 (a linha TPS — §10): o HUD de jogo — o crosshair()/acertou()
    // da V.ONI; o main instala o par real (as flags que o draw de Play
    // lê); sem hook o host responde com o erro honesto que ensina
    void setHudFn(std::function<bool(const char* what, bool on,
                                     std::string& err)> fn) {
        hudFn_ = std::move(fn);
    }

    // 1.2.12 (ADR-008 · FASE 5): a V.ONI AO SERVIÇO DO DIÁLOGO — avaliar
    // UMA EXPRESSÃO e correr COMANDOS no contexto de um TIC (as CONDIÇÕES
    // e os COMANDOS das opções da DialogComp são TEXTO; o runtime pede
    // AQUI). A expressão compila como `v++vvCond = (expr)` (o export de
    // sempre) e lê-se o valor exportado; os comandos correm como
    // top-level 1× (o MESMO host do TIC — hit()/entered()/playSound
    // funcionam lá dentro). As vozes dos comandos ficam AGARRADAS ao
    // vetor do chamador (o main mata-as ao fechar o diálogo).
    bool evalExpr(Scene& scene, Handle tic, const std::string& expr,
                  bool& out, voni::Error& err);
    bool runCmds(Scene& scene, Handle tic, const std::string& cmds,
                 voni::Error& err, std::vector<i32>* voicesOut);

    void tick(Scene& scene, f32 dt) override;

    // (telemetria/testes) nº de runs ativas
    u32 activeRuns() const { return static_cast<u32>(runs_.size()); }

    // (testes/main: parar TUDO — sair do Play fecha as runs de editor)
    void stopAll();
    // sair do Play: as runs DE PLAY morrem; as do editor Run continuam
    void stopPlayRuns();

    ~VoniSystem() override = default;

private:
    struct Run {
        voni::Script script;
        Handle tic{};            // TIC dono (handle vivo)
        bool editorDriven = false;   // veio do Run do editor
        bool deadLogged = false;     // erro fatal já reportado
        voni::Error diagnostic;
        std::vector<i32> voices;     // 1.2.5: vozes do AudioEngine desta run
    };

    Run* findRun(Handle tic);
    bool ensureStarted(Scene& scene, Run& r, voni::Error& err);
    // 1.2.5: para as vozes da run antes de a matar (nunca órfãs)
    void killVoices(Run& r);
    // 1.2.12: para as vozes de um MINISCRIPT descartável (o mesmo contrato)
    void killVoiceList(std::vector<i32>& voices);

    std::unordered_map<u64, Run> runs_;   // chave = index<<32|generation
    std::function<bool(const std::string&, const std::string&, std::string&)>
        transitionHook_;
    std::function<std::string()> sceneNameFn_;
    std::function<bool(f32&, f32&)> lookDeltaFn_;   // 0.12-X (camdrag)
    std::function<f32()> windClockFn_;   // 1.2.8 (ADR-011): o vento
    std::function<bool(const std::string&, bool, f32, i32&, std::string&)>
        audioPlayFn_;   // 1.2.5 (ADR-003): o som por script
    std::function<bool(i32)> audioStopFn_;   // 1.2.5: parar a voz da run
    std::function<bool(const std::string&, bool, f32, const std::string&,
                       i32&, std::string&)>
        audioPlayBusFn_;   // 1.2.11: o playSound com barramento
    std::function<bool(const std::string&, bool&, std::string&,
                       std::string&)>
        pressedFn_;   // 1.2.11: o evento dos botões de UI
    std::function<bool(const std::string&, std::string&)>
        dialogOpenFn_;   // 1.2.12: dialog(nome)
    std::function<bool(std::string&)> dialogCloseFn_;   // 1.2.12: dialogClose
    std::function<bool(std::string&)> dialogStateFn_;   // 1.2.12: dialogoAtivo
    std::function<bool(const std::string&, const std::string&,
                       const std::string&, voni::Value&, std::string&)>
        compPropGetFn_;   // 1.2.25: tic.COMP.campo (leitura)
    std::function<bool(const std::string&, const std::string&,
                       const std::string&, const voni::Value&, std::string&)>
        compPropSetFn_;   // 1.2.25: tic.COMP.campo=valor
    std::function<bool(const std::string&, const std::string&, std::string&)>
        compAttachFn_;    // 1.2.25: attach("tic", "Componente")
    std::function<bool(const char*, bool, std::string&)>
        hudFn_;   // 1.3.4 (a linha TPS): crosshair()/acertou()

    // erro fatal pendente (popError drena → main: engine.log/toast/editor)
    voni::Error lastFatal_;
    Handle      lastFatalTic_{};
    bool        pendingError_ = false;
};

} // namespace vv
