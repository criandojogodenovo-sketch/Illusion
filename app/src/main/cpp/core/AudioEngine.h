#pragma once
// core/AudioEngine.h — MISTURADOR de clipes .gi (0.8.11).
//
// O áudio da engine é UM misturador de software puro: vozes ativas (clip
// + cursor + volume + pitch + loop) somadas por frame num buffer f32. O
// BACKEND (AAudio/AudioTrack no device; stub no CI) puxa mix() no seu
// callback — o motor nunca fala com o hardware diretamente.
//
// PITCH = resample LINEAR do cursor (1.0 = original; 0.5..2 na UI).
// POSICIONAL: cada voz tem uma posição no mundo; a atenuação pela
// DISTÂNCIA do ouvinte (1 dentro do raio interno, 0 no externo — o
// wireframe do editor desenha EXATAMENTE estes raios).
// MASTER VOLUME: um fator global (Settings) — o último ganho antes do
// clip de saída.
//
// 1.2.11 (ADR-005 · FASE 4 do dono) — OS BARRAMENTOS: cada voz anda num
// de 3 barramentos (Música/Efeitos/Interface) com ganho PRÓPRIO
// persistido no manifesto do projeto (settings.audio). O ganho final é
// volume × busGain × master × atenuação — o MISTURADOR continua sem
// locks (o ganho é lido por voz no mix; a coerência eventual entre
// frames de áudio é a mesma das flags de play/stop).
//
// GL-free / Android-free / thread-model: mix() corre no THREAD do
// callback de áUDIO (sem locks — as vozes mudam por flags atómicas
// simples; play/stop são chamados do thread da engine; a coerência
// eventual entre frames de áudio é aceitável para um misturador de jogo
// de telemóvel e EVITA deadlocks no callback real-time).
#include <string>
#include <vector>

#include "assets/GiFormat.h"
#include "core/Types.h"
#include "math/Math.h"

namespace vv {

class AudioEngine {
public:
    // 1.2.11 — os BARRAMENTOS (o mixer do dono: Música/Efeitos/Interface).
    // Os IDS são o vocabulário do .goni e da bridge (audioBusName).
    enum class Bus : u8 { Efeitos = 0, Musica = 1, Interface = 2 };
    static constexpr u32 kBusCount = 3;

    struct Voice {
        const GiClip* clip = nullptr;   // dono: o cache de clipes do main
        f64 cursor = 0.0;               // frame ATUAL dentro do clip
        bool loop = false;
        f32 volume = 1.0f;
        f32 pitch = 1.0f;
        bool playing = false;
        bool posicional = false;
        Vec3 pos{0.0f, 0.0f, 0.0f};
        f32 raioInterno = 1.0f;
        f32 raioExterno = 8.0f;
        u8 bus = 0;                     // 1.2.11: Bus (Efeitos default)
    };

    // uma voz por AudioPlayer ativo (o main pede id no play; guarda-o).
    // 1.2.11: o `bus` encaminha a voz para o barramento do mixer.
    i32 play(const GiClip* clip, bool loop, f32 volume, f32 pitch,
             u8 bus = 0);
    void stop(i32 voiceId);
    void stopAll();
    bool playing(i32 voiceId) const;

    // atualiza os parâmetros vivos de uma voz (o Inspector/Play mexem)
    void setParams(i32 voiceId, f32 volume, f32 pitch, bool loop);

    // posição do cursor da voz 0..1 (a linha da waveform do preview); -1
    // se a voz não existe/não toca
    f32 voiceProgress(i32 voiceId) const;

    // POSICIONAL: a voz deixa de ser global e passa a atenuar pela pos
    void setPosicional(i32 voiceId, bool on, const Vec3& pos,
                       f32 raioInterno, f32 raioExterno);
    void setListener(const Vec3& pos) { listener_ = pos; }

    // mistura `frames` frames em `out` (interleaved `outChannels`,
    // clamped [-1,1]); avança os cursores. Chamado no callback do backend.
    void mix(f32* out, u32 frames, u32 outChannels, u32 outRate);

    // master volume (Settings — persistido; 0 = mudo)
    f32 master = 1.0f;

    // 1.2.11 — o ganho por BARRAMENTO (0..1; default 1 = byte a byte com
    // a build antiga — o misturador antigo nunca dividiu por barramento)
    f32 busGain[kBusCount] = {1.0f, 1.0f, 1.0f};
    void setBusGain(u32 bus, f32 g) {
        if (bus < kBusCount) {
            busGain[bus] = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
        }
    }

    // telemetria p/ o status/diagnóstico
    u32 activeVoices() const { return countActive(); }
    u64 totalFramesMixed() const { return mixedFrames_; }

    // O RESAMPLE de saída: se o clip tem sampleRate != do device, o mix
    // re-amostra LINEARMENTE (a qualidade chega para jogo; documentado)
    void reset() {
        voices_.clear();
        mixedFrames_ = 0;
    }

private:
    std::vector<Voice> voices_;   // id = índice (slots reutilizados)
    Vec3 listener_{0.0f, 0.0f, 0.0f};
    u64 mixedFrames_ = 0;

    u32 countActive() const;
    f32 attenuationOf(const Voice& v) const;
};

// 1.2.11 — o NOME canónico do barramento (o vocabulário do .goni, da
// bridge e da V.ONI: "efeitos" | "musica" | "interface"; "" = desconhecido)
inline const char* audioBusName(u8 bus) {
    switch (bus) {
        case 1: return "musica";
        case 2: return "interface";
        case 0: break;
    }
    return "efeitos";
}
inline bool audioBusFromName(const std::string& n, u8& out) {
    if (n == "efeitos" || n.empty()) { out = 0; return true; }
    if (n == "musica")    { out = 1; return true; }
    if (n == "interface") { out = 2; return true; }
    return false;
}

// atenuação posicional PURA (afervel no CI sem engine): 1 dentro do raio
// interno, decai LINEAR até 0 no raio externo, 0 além; global = 1
inline f32 positionalAttenuation(const Vec3& listener, const Vec3& pos,
                                 f32 raioInterno, f32 raioExterno) {
    if (raioExterno <= raioInterno) {
        raioExterno = raioInterno + 0.001f;   // defesa: nunca div por 0
    }
    const Vec3 d{pos.x - listener.x, pos.y - listener.y, pos.z - listener.z};
    const f32 dist = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (dist <= raioInterno) {
        return 1.0f;
    }
    if (dist >= raioExterno) {
        return 0.0f;
    }
    return 1.0f - (dist - raioInterno) / (raioExterno - raioInterno);
}

} // namespace vv
