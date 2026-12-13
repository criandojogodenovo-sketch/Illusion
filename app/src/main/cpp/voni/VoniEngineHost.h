#pragma once
// voni/VoniEngineHost.h — A ENGINE VISTA PELA V.ONI (a bridge do Host).
//
// Implementa voni::Host sobre a Scene real:
//   • getProp/setProp — RTTI de TICs (registo de propriedades AQUI; a
//     0.9.3 estende-o com funções RTTI para o Search.alvo.função)
//   • moveTic/explodeTic/importAnim — agem no TIC ANFITRIÃO (o dono do
//     componente Script; a central define-o antes de cada tick)
//   • transitionTo — injetado pelo main (as cenas vivem lá); sem hook dá
//     erro legível "transições indisponíveis"
//   • log — elog::info (o prefixo "voni: " já vem do core)
//
// PROPRIEDADES REGISTADAS (v0 — spec só mostra `pos`; os restantes nomes
// seguem os canónicos da engine, ver AnimationPlayer::animTargetName):
//   pos:Vec3 · rot:Vec3 (GRAUS Euler XYZ, a convenção do Inspector) ·
//   escala:Vec3 (alias: scale) · name:Txt · visible:Bool · active:Bool
// Componíveis com .x/.y/.z depois da propriedade (jogador.pos.x).
#include "core/Handle.h"
#include "core/Types.h"
#include "voni/Voni.h"

#include <functional>
#include <string>
#include <vector>

namespace vv {

class Scene;
struct Tic;

namespace voni_engine {

using TransitionHook = std::function<bool(const std::string& from,
                                          const std::string& to,
                                          std::string& err)>;
using SceneNameFn = std::function<std::string()>;
// 0.12-X: o delta do arrasto de olhar (camdrag) — o main alimenta o
// acumulador por frame; o consumo DEVE zerar (o 2.º consumidor do mesmo
// frame recebe zeros — a auto-proteção do Host::lookDelta)
using LookDeltaFn = std::function<bool(f32& dx, f32& dy)>;

// 1.2.5 (ADR-003): o áudio por script — o main instala os reais (o cache
// de clipes .gi + o AudioEngine vivem lá, o padrão do transition); a voz
// criada fica AGARRADA à run que a pediu (o VoniSystem para-a quando a
// run morre — o vetor `voices` passado ao EngineHost é DA run).
using AudioPlayFn = std::function<bool(const std::string& clipPath,
                                       bool loop, f32 volume, i32& voiceId,
                                       std::string& err)>;
using AudioStopFn = std::function<bool(i32 voiceId)>;

// 1.2.11 (ADR-005 · FASE 4): o playSound COM BARRAMENTO — o mesmo gancho
// do main com o nome do bus ("efeitos"|"musica"|"interface") a mais; e o
// EVENTO DE PRESSIONAR botão de UI (o anel de presses do main; a leitura
// CONSOME — o MESMO contrato 1× do collisionEvent).
using AudioPlayBusFn = std::function<bool(const std::string& clipPath,
                                          bool loop, f32 volume,
                                          const std::string& bus,
                                          i32& voiceId, std::string& err)>;
using PressedFn = std::function<bool(const std::string& alvo, bool& out,
                                     std::string& outName, std::string& err)>;

// 1.2.12 (ADR-008 · FASE 5): os DIÁLOGOS — abrir/fechar pelo nome do TIC
// DialogComp + o estado (a função dialogoAtivo). O runtime do painel
// vive no main (a FONTE ÚNICA); a V.ONI pede por aqui.
using DialogOpenFn = std::function<bool(const std::string& ticName,
                                      std::string& err)>;
using DialogCloseFn = std::function<bool(std::string& err)>;
using DialogStateFn = std::function<bool(std::string& outName)>;

// 1.2.8 (ADR-011): o RELÓGIO do vento — o main instala o windTime da
// FÍSICA (o MESMO que os corpos e as partículas leem: um vento só).
using WindClockFn = std::function<f32()>;

// 1.2.25 (o adendo V.ONI · Bloco F): o acesso reflexivo às props dos
// COMPONENTES pela MESMA TABELA do Inspector (ComponentProps — a fonte
// única da 1.2.13). O main instala os adaptadores da bridge
// (VoniReflect.cpp) e o attach (attachComponentToTic) — o padrão do
// transition/áudio/diálogos; o caminho inteiro vive NA TABELA.
using CompPropGetFn =
    std::function<bool(const std::string& ticName, const std::string& comp,
                       const std::string& prop, voni::Value& out,
                       std::string& err)>;
using CompPropSetFn =
    std::function<bool(const std::string& ticName, const std::string& comp,
                       const std::string& prop, const voni::Value& v,
                       std::string& err)>;
using CompAttachFn =
    std::function<bool(const std::string& ticName, const std::string& comp,
                       std::string& err)>;

// 1.3.4 (a linha TPS — §10): o HUD de jogo — o crosshair()/acertou() da
// V.ONI; o main instala o par real (o what diz o pedido: "crosshair"
// liga/desliga a cruz, "hitmarker" acende o marcador de acerto).
using HudFn = std::function<bool(const char* what, bool on, std::string& err)>;

} // namespace voni_engine
} // namespace vv

namespace voni {

// (implementação em VoniEngineHost.cpp — vv::Scene por members)
class EngineHost : public Host {
public:
    EngineHost(vv::Scene& scene, vv::Handle hostTic,
               const vv::voni_engine::TransitionHook* transition,
               const vv::voni_engine::SceneNameFn* sceneName,
               const vv::voni_engine::LookDeltaFn* lookDelta = nullptr,
               const vv::voni_engine::AudioPlayFn* audioPlay = nullptr,
               const vv::voni_engine::AudioStopFn* audioStop = nullptr,
               std::vector<i32>* voices = nullptr,   // 1.2.5: as vozes DA run
               const vv::voni_engine::WindClockFn* windClock =
                   nullptr,   // 1.2.8 (ADR-011): o relógio do vento
               const vv::voni_engine::AudioPlayBusFn* audioPlayBus =
                   nullptr,   // 1.2.11: o playSound com barramento
               const vv::voni_engine::PressedFn* pressed =
                   nullptr,   // 1.2.11: o evento dos botões de UI
               const vv::voni_engine::DialogOpenFn* dialogOpen = nullptr,
               const vv::voni_engine::DialogCloseFn* dialogClose = nullptr,
               const vv::voni_engine::DialogStateFn* dialogState = nullptr,   // 1.2.12: os diálogos
               const vv::voni_engine::CompPropGetFn* compPropGet = nullptr,
               const vv::voni_engine::CompPropSetFn* compPropSet = nullptr,
               const vv::voni_engine::CompAttachFn* compAttach =
                   nullptr,   // 1.2.25: a reflexão (NO FIM — append-only)
               const vv::voni_engine::HudFn* hud =
                   nullptr);   // 1.3.4: o HUD (NO FIM — append-only)

    void log(const char* line) override;
    bool getProp(const std::string& ticName,
                 const std::vector<std::string>& chain, Value& out,
                 std::string& err) override;
    bool setProp(const std::string& ticName,
                 const std::vector<std::string>& chain, const Value& v,
                 std::string& err) override;
    bool ticExists(const std::string& ticName) override;
    void moveTic(f32 dx, f32 dy, f32 dz) override;
    void explodeTic(bool hide) override;
    bool importAnim(const std::string& name, std::string& err) override;
    bool stopAnim(std::string& err) override;                     // 0.11-S
    bool blendAnim(const std::string& clip, f32 seconds,
                   std::string& err) override;                    // 0.11-S
    bool spawnTic(const std::string& tipo, f32 x, f32 y, f32 z,
                  std::string& outName, std::string& err) override;  // 0.12-U
    bool lookDelta(f32& dx, f32& dy) override;                       // 0.12-X
    bool destroyTic(const std::string& ticName,
                    std::string& err) override;                      // 1.2.5
    bool playSound(const std::string& clipPath, bool loop, f32 volume,
                   i32& voiceId, std::string& err) override;          // 1.2.5
    bool playSoundBus(const std::string& clipPath, bool loop, f32 volume,
                      const std::string& bus, i32& voiceId,
                      std::string& err) override;   // 1.2.11: o bus do mixer
    bool pressedEvent(const std::string& alvo, bool& out,
                      std::string& outName,
                      std::string& err) override;   // 1.2.11: o clique de UI
    bool openDialog(const std::string& ticName,
                    std::string& err) override;     // 1.2.12 (ADR-008)
    bool closeDialog(std::string& err) override;    // 1.2.12 (ADR-008)
    bool dialogActive(std::string& outName) override;   // 1.2.12 (ADR-008)
    bool attachComponent(const std::string& ticName,
                         const std::string& comp,
                         std::string& err) override;   // 1.2.25 (adendo)
    bool stopSounds(std::string& err) override;                      // 1.2.5
    bool collisionEvent(u8 kind, const std::string& alvo, bool& out,
                        std::string& err) override;                   // 1.2.6
    std::string raycast(f32 ox, f32 oy, f32 oz, f32 dx, f32 dy, f32 dz,
                        f32 dist, u8 mask, std::string& err) override; // 1.2.6
    f32 windForce(f32 x, f32 y, f32 z, bool hasPoint,
                  std::string& err) override;   // 1.2.8 (ADR-011)
    f32 aguaAltura(f32 x, f32 z, bool hasPoint,
                  std::string& err) override;   // 1.2.9 (ADR-006)
    bool camSweep(f32 ox, f32 oy, f32 oz, f32 dx, f32 dy, f32 dz,
                  f32 dist, f32 raio, f32& outDist,
                  std::string& err) override;   // 1.3.3 (a linha TPS)
    bool inputAction(const std::string& name, bool& held) override;   // 1.3.3
    bool getCamFov(const std::string& ticName, f32& fov,
                   std::string& err) override;   // 1.3.3 (o mira)
    bool setCamFov(const std::string& ticName, f32 fov,
                   std::string& err) override;   // 1.3.3 (o mira)
    bool rayHit(f32 ox, f32 oy, f32 oz, f32 dx, f32 dy, f32 dz, f32 dist,
                u8 mask, f32& outPx, f32& outPy, f32& outPz, f32& outNx,
                f32& outNy, f32& outNz, f32& outDist, std::string& outName,
                std::string& err) override;   // 1.3.4 (o raycast melhorado)
    bool healthOf(const std::string& ticName, f32& hp, f32& hpMax,
                  std::string& err) override;   // 1.3.4: vida/vidaMax
    bool damageTic(const std::string& ticName, f32 qty,
                   std::string& err) override;   // 1.3.4: dano()
    bool deathEvent(const std::string& alvo, bool& out,
                    std::string& err) override;   // 1.3.4: morreu()
    bool setCrosshair(bool on, std::string& err) override;   // 1.3.4: HUD
    bool flashHitMarker(std::string& err) override;   // 1.3.4: HUD
    bool transitionTo(const std::string& fromName, const std::string& toName,
                      std::string& err) override;
    std::string currentSceneName() override;
    bool search(const std::string& target,
                const std::vector<std::string>& chain, Value& out,
                std::string& err) override;
    f64 frameDt() override;

    // ---- RTTI (o registo que a 0.9.3 estende com funções) -----------------
    // true se `prop` é uma propriedade registada de TIC
    static bool isTicProp(const std::string& prop);

private:
    vv::Scene& scene_;
    vv::Handle hostTic_;

    vv::Tic* hostTic();
    vv::Tic* ticByName(const std::string& name, std::string& err);

    // lê/escreve UMA propriedade (o 1º elemento da cadeia) num TIC
    bool propGet(vv::Tic& tic, const std::string& prop, Value& out,
                 std::string& err);
    bool propSet(vv::Tic& tic, const std::string& prop, const Value& v,
                 std::string& err);

    const vv::voni_engine::TransitionHook* transition_;
    const vv::voni_engine::SceneNameFn* sceneName_;
    const vv::voni_engine::LookDeltaFn* lookDelta_;
    const vv::voni_engine::WindClockFn* windClock_ = nullptr;   // 1.2.8
    const vv::voni_engine::AudioPlayFn* audioPlay_ = nullptr;   // 1.2.5
    const vv::voni_engine::AudioStopFn* audioStop_ = nullptr;    // 1.2.5
    const vv::voni_engine::AudioPlayBusFn* audioPlayBus_ = nullptr;  // 1.2.11
    const vv::voni_engine::PressedFn* pressed_ = nullptr;        // 1.2.11
    const vv::voni_engine::DialogOpenFn* dialogOpen_ = nullptr;   // 1.2.12
    const vv::voni_engine::DialogCloseFn* dialogClose_ = nullptr; // 1.2.12
    const vv::voni_engine::DialogStateFn* dialogState_ = nullptr; // 1.2.12
    const vv::voni_engine::CompPropGetFn* compPropGet_ = nullptr;  // 1.2.25
    const vv::voni_engine::CompPropSetFn* compPropSet_ = nullptr;  // 1.2.25
    const vv::voni_engine::CompAttachFn* compAttach_ = nullptr;    // 1.2.25
    const vv::voni_engine::HudFn* hud_ = nullptr;   // 1.3.4 (a linha TPS)
    std::vector<i32>* voices_ = nullptr;   // 1.2.5: as vozes desta run
    f64 dt_ = 1.0 / 60.0;   // o VoniSystem pode afinar por tick
public:
    void setDt(f64 dt) { dt_ = dt; }
};

} // namespace voni
