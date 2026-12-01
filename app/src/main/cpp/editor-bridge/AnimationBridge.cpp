#include "editor-bridge/AnimationBridge.h"

#include "components/AnimationPlayer.h"
#include "components/SkeletonComp.h"
#include "core/ComponentStore.h"
#include "core/Scene.h"
#include "core/TransformSystem.h"
#include "editor-bridge/EditorBridge.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace vv::bridge::animation {
namespace {
constexpr f32 kMaxTime = 86400.0f;
constexpr f32 kSameTime = 0.0001f;
constexpr size_t kPublishedKeys = 2048;
constexpr size_t kPublishedJoints = 256;   // F4: o esqueleto na snapshot

// F4: os limites honestos da UI de playback (o mesmo intervalo da UI C++ —
// o serializer defende 0.05; aqui recusa-se com MENSAGEM, nunca silêncio)
constexpr f32 kMinSpeed = 0.05f;
constexpr f32 kMaxSpeed = 3.0f;
constexpr f32 kMaxBlendDuration = 600.0f;

const std::string& str(const Json& obj, const char* key) {
    static const std::string empty;
    const auto* node = obj.find(key);
    return node && node->type == Json::Type::String ? node->string : empty;
}

double num(const Json& obj, const char* key) {
    const auto* node = obj.find(key);
    return node && node->type == Json::Type::Number && std::isfinite(node->number)
        ? node->number : std::numeric_limits<double>::quiet_NaN();
}

i32 index(const Json& obj, const char* key) {
    const double v = num(obj, key);
    return v >= 0 && v <= std::numeric_limits<i32>::max() && v == std::floor(v)
        ? static_cast<i32>(v) : -1;
}

bool isTrs(AnimTarget target) {
    return target == AnimTarget::TicPos || target == AnimTarget::TicRot ||
           target == AnimTarget::TicScale;
}

// F4: os TRS LOCAIS de um joint do esqueleto (por nome em `element`)
bool isJoint(AnimTarget target) {
    return target == AnimTarget::JointPos || target == AnimTarget::JointRot ||
           target == AnimTarget::JointScale;
}

bool isUi(AnimTarget target) {
    return target == AnimTarget::UiPos || target == AnimTarget::UiColor ||
           target == AnimTarget::UiAlpha;
}

// mensagens com NOME (o joint que não existe): o consumidor copia ANTES
// da próxima chamada (o EditorBridge faz jstr imediato) — o buffer vive por
// thread e é reescrito a cada uso
const char* cached(const std::string& s) {
    static thread_local std::string buffer;
    buffer = s;
    return buffer.c_str();
}

// F4: vetor de 3 canais para a snapshot (pos/rot/escala dos joints)
Json jsonVec(f32 x, f32 y, f32 z) {
    Json v = Json::makeArray();
    v.addItem(Json::makeNumber(x));
    v.addItem(Json::makeNumber(y));
    v.addItem(Json::makeNumber(z));
    return v;
}

inline f32 rad2degf(f32 r) { return r * 57.2957795131f; }

AnimationPlayer* player(const Host& host, Handle owner) {
    const Tic* tic = host.scene && host.selected && *host.selected == owner
        ? host.scene->get(owner) : nullptr;
    return tic && tic->active ? host.scene->components().animators().find(owner) : nullptr;
}

bool inPlay(const Host& host) { return host.playMode && *host.playMode; }

bool matches(const State& state, Handle owner, const AnimationPlayer& p) {
    return state.owner == owner && state.clip == p.activeClip && p.activeClipPtr();
}

void position(State& state, Handle owner, const AnimationPlayer& p, f32 time) {
    state = {owner, p.activeClip, time, 1, false};
}

bool previewable(const AnimClip& clip) {
    return std::any_of(clip.tracks.begin(), clip.tracks.end(), [](const AnimTrack& t) {
        return !t.keys.empty() && (isTrs(t.target) || t.target == AnimTarget::JointPos ||
            t.target == AnimTarget::JointRot || t.target == AnimTarget::JointScale);
    });
}
} // namespace

Result command(const Host& host, State& state, Handle owner, const Json& cmd, bool overlay) {
    const std::string& action = str(cmd, "action");
    if (action == "stop") {
        if (state.owner == owner) state = {};
        return {};
    }
    if (!overlay || inPlay(host)) return {false, "A timeline só edita no modo editor."};
    AnimationPlayer* p = player(host, owner);
    if (!p) return {false, "Selecione um TIC ativo com AnimationPlayer."};
    const i32 clipIndex = index(cmd, "clip");
    if (action == "newClip") {
        // Keep imported clips untouched; create and select a distinct scene clip.
        std::string name = "edit";
        for (size_t n = 2; std::any_of(p->clips.begin(), p->clips.end(), [&](const AnimClip& c) {
                 return c.name == name;
             }); ++n) {
            name = "edit " + std::to_string(n);
        }
        p->clips.push_back(AnimClip{std::move(name), {}});
        p->activeClip = static_cast<i32>(p->clips.size() - 1);
        state = {};
        return {true};
    }
    // ---- F4: playback/mistura/máquina de estados (SEM «clip» no pedido) ----
    if (action == "setMode") {
        const std::string& mode = str(cmd, "mode");
        if (mode == "once") {
            p->mode = AnimationPlayer::Mode::Once;
        } else if (mode == "loop") {
            p->mode = AnimationPlayer::Mode::Loop;
        } else if (mode == "pingpong") {
            p->mode = AnimationPlayer::Mode::PingPong;
        } else {
            return {false, "Modo desconhecido (once, loop ou pingpong)."};
        }
        return {true};
    }
    if (action == "setSpeed") {
        const double raw = num(cmd, "speed");
        if (!std::isfinite(raw) || raw < kMinSpeed || raw > kMaxSpeed) {
            return {false, "Indique uma velocidade entre 0.05 e 3."};
        }
        p->speed = static_cast<f32>(raw);
        return {true};
    }
    if (action == "stopBlend") {
        p->stopBlend();
        return {};   // runtime: não suja a cena (nunca serializado)
    }
    if (action == "addTransition") {
        const i32 from = index(cmd, "from");
        const i32 to = index(cmd, "to");
        const double rawDur = num(cmd, "dur");
        if (from < 0 || static_cast<size_t>(from) >= p->clips.size() ||
            to < 0 || static_cast<size_t>(to) >= p->clips.size()) {
            return {false, "O clip de origem ou destino não existe."};
        }
        if (from == to) {
            return {false, "A transição precisa de clips DIFERENTES."};
        }
        if (!std::isfinite(rawDur) || rawDur <= 0. || rawDur > kMaxBlendDuration) {
            return {false, "Indique uma duração de transição válida."};
        }
        p->transitions.push_back(AnimTransition{from, to, static_cast<f32>(rawDur)});
        return {true};
    }
    if (action == "removeTransition") {
        const i32 at = index(cmd, "index");
        if (at < 0 || static_cast<size_t>(at) >= p->transitions.size()) {
            return {false, "A transição já não existe."};
        }
        p->transitions.erase(p->transitions.begin() + at);
        return {true};
    }
    if (clipIndex < 0 || static_cast<size_t>(clipIndex) >= p->clips.size()) {
        return {false, "O clip já não existe."};
    }
    if (action == "selectClip") {
        const bool changed = p->activeClip != clipIndex;
        p->activeClip = clipIndex;
        state = {};
        return {changed};
    }
    // ---- F4: a MISTURA (o «clip» do pedido é o clip de BLEND — outro clip
    // que não o ativo; a validação ANTES do setBlend/crossfade do runtime é
    // a mensagem honesta: o runtime só guardaria em silêncio) ----
    if (action == "setBlend") {
        const double rawWeight = num(cmd, "weight");
        if (clipIndex == p->activeClip) {
            return {false, "Escolha um clip DIFERENTE do ativo para a mistura."};
        }
        if (!std::isfinite(rawWeight) || rawWeight < 0. || rawWeight > 1.) {
            return {false, "Indique um peso entre 0 e 1."};
        }
        p->setBlend(clipIndex, static_cast<f32>(rawWeight));
        // na antevisão o clip de blend amostra no MESMO cursor do scrub
        // (o applyPreviewPose é quem decide; aqui só sincroniza o relógio
        // de blend para o cursor corrente quando a pré-visualização vive)
        if (matches(state, owner, *p)) {
            p->blendTime = state.time;
        }
        return {};   // runtime: o blend NUNCA suja a cena (não serializa)
    }
    if (action == "crossfade") {
        const double rawDur = num(cmd, "dur");
        if (clipIndex == p->activeClip) {
            return {false, "Escolha um clip DIFERENTE do ativo para o crossfade."};
        }
        if (!std::isfinite(rawDur) || rawDur <= 0. || rawDur > kMaxBlendDuration) {
            return {false, "Indique uma duração de crossfade válida."};
        }
        p->crossfade(clipIndex, static_cast<f32>(rawDur));
        return {};   // runtime: o crossfade corre no Play (o peso anima lá)
    }
    if (p->activeClip != clipIndex) return {false, "O clip ativo foi alterado."};
    AnimClip& clip = p->clips[static_cast<size_t>(clipIndex)];
    if (action == "pause") {
        if (matches(state, owner, *p)) state.playing = false;
        return {};
    }
    if (action == "play") {
        if (!previewable(clip) || !std::isfinite(clip.duration()) || !(clip.duration() > 1e-6f)) {
            return {false, "O clip não tem duração ou chaves de animação 3D."};
        }
        if (!std::isfinite(p->speed) || std::abs(p->speed) > 100.0f || p->speed == 0.0f) {
            return {false, "O clip tem uma velocidade inválida para a antevisão."};
        }
        if (!matches(state, owner, *p) || state.time >= clip.duration()) {
            position(state, owner, *p, 0.0f);
        }
        state.playing = true;
        return {};
    }
    const double rawTime = num(cmd, "time");
    if (!(rawTime >= 0.) || rawTime > kMaxTime) return {false, "Tempo de chave inválido."};
    const f32 time = static_cast<f32>(rawTime);
    if (action == "seek") {
        if (matches(state, owner, *p) && state.time == time && !state.playing) return {};
        position(state, owner, *p, time);
        return {};
    }
    if (action != "addKey" && action != "moveKey") return {false, "Ação de animação desconhecida."};

    // F4: os alvos estendem-se aos TRS LOCAIS dos JOINTS do esqueleto (o
    // nome do joint viaja em «element»; os alvos de UI continuam fora —
    // «em breve» na UI Compose, nunca silêncio)
    const std::string& target = str(cmd, "target");
    const std::string& element = str(cmd, "element");
    const auto selectedTarget = target == "pos" ? AnimTarget::TicPos
        : target == "rot" ? AnimTarget::TicRot
        : target == "escala" ? AnimTarget::TicScale
        : target == "jpos" ? AnimTarget::JointPos
        : target == "jrot" ? AnimTarget::JointRot
        : target == "jescala" ? AnimTarget::JointScale : AnimTarget::UiPos;
    if (!isTrs(selectedTarget) && !isJoint(selectedTarget)) {
        return {false, "Faixa de Transform3D ou de joint inválida."};
    }
    if (isJoint(selectedTarget)) {
        const auto* sk = host.scene->components().skeletons().find(owner);
        if (!sk) return {false, "Este TIC não tem esqueleto para faixas de joint."};
        if (element.empty()) return {false, "Indique o nome do joint da faixa."};
        if (sk->findJoint(element) < 0) {
            return {false, cached("O joint «" + element + "» não existe no esqueleto.")};
        }
    } else if (!host.scene->components().transforms().find(owner)) {
        return {false, "Este TIC não tem Transform3D."};
    }
    const i32 trackIndex = index(cmd, "track");
    AnimTrack* track = nullptr;
    if (trackIndex >= 0) {
        if (static_cast<size_t>(trackIndex) >= clip.tracks.size() ||
            clip.tracks[static_cast<size_t>(trackIndex)].target != selectedTarget ||
            clip.tracks[static_cast<size_t>(trackIndex)].element != element) {
            return {false, "A faixa foi alterada."};
        }
        track = &clip.tracks[static_cast<size_t>(trackIndex)];
    }

    if (action == "addKey") {
        const auto* v = cmd.find("value");
        if (!v || v->type != Json::Type::Array || v->items.size() != 3) {
            return {false, "Indique X, Y e Z da chave."};
        }
        AnimKey key;
        key.t = time;
        for (int axis = 0; axis < 3; ++axis) {
            const Json& x = v->items[axis];
            if (x.type != Json::Type::Number || !std::isfinite(x.number) ||
                std::abs(x.number) > 1e6) return {false, "Valor de chave inválido (limite ±1 000 000)."};
            key.v[axis] = static_cast<f32>(x.number);
        }
        if (!track) {
            if (std::any_of(clip.tracks.begin(), clip.tracks.end(), [&](const AnimTrack& t) {
                    return t.target == selectedTarget && t.element == element;
                })) return {false, "A faixa já existe. Atualize a timeline."};
            track = p->addTrack(selectedTarget, element.c_str());
        }
        const auto existing = std::find_if(track->keys.begin(), track->keys.end(), [&](const AnimKey& k) {
            return std::abs(k.t - time) <= kSameTime;
        });
        if (existing != track->keys.end()) {
            std::copy_n(key.v, 3, existing->v);  // keep curve, tangents, 4th channel and exact time
            position(state, owner, *p, existing->t);
        } else {
            track->keys.push_back(key);
            track->sortKeys();
            position(state, owner, *p, time);
        }
        return {true};
    }

    const i32 keyIndex = index(cmd, "key");
    const double expected = num(cmd, "from");
    if (!track || keyIndex < 0 || static_cast<size_t>(keyIndex) >= track->keys.size() ||
        !std::isfinite(expected) || track->keys[static_cast<size_t>(keyIndex)].t != static_cast<f32>(expected)) {
        return {false, "A chave foi alterada. Selecione-a de novo."};
    }
    if (track->keys[static_cast<size_t>(keyIndex)].t == time) return {};
    for (size_t i = 0; i < track->keys.size(); ++i) {
        if (i != static_cast<size_t>(keyIndex) && std::abs(track->keys[i].t - time) <= kSameTime) {
            return {false, "Já existe uma chave nesse tempo."};
        }
    }
    track->keys[static_cast<size_t>(keyIndex)].t = time;
    track->sortKeys();
    position(state, owner, *p, time);
    return {true};
}

void tick(const Host& host, State& state, f32 dt, bool overlay) {
    if (!state.owner.valid()) return;
    AnimationPlayer* p = player(host, state.owner);
    if (!overlay || inPlay(host) || !p || !matches(state, state.owner, *p)) {
        state = {};
    } else if (state.playing && std::isfinite(dt)) {
        p->advancePreview(std::clamp(dt, 0.0f, 0.1f), state.time, state.direction, state.playing);
    }
}

Json snapshot(const Host& host, const State& state) {
    const Handle owner = host.selected ? *host.selected : Handle::invalid();
    const AnimationPlayer* p = player(host, owner);
    if (!p) return {};
    Json root = Json::makeObject();
    const bool activePreview = !inPlay(host) && matches(state, owner, *p);
    root.addMember("active", Json::makeNumber(p->activeClip));
    root.addMember("playing", Json::makeBool(activePreview ? state.playing : inPlay(host) && p->playing));
    root.addMember("time", Json::makeNumber(activePreview ? state.time : inPlay(host) ? p->time : 0.0f));
    root.addMember("preview", Json::makeBool(activePreview));
    // F4: o playback e a MISTURA saem na snapshot (o mode/speed são dados
    // da cena; o blend é runtime — a UI mostra o estado e é honesta disso)
    root.addMember("mode", Json::makeString(AnimationPlayer::modeName(p->mode)));
    root.addMember("speed", Json::makeNumber(p->speed));
    root.addMember("blending", Json::makeBool(p->blending()));
    root.addMember("blendClip", Json::makeNumber(p->blendClip));
    root.addMember("blendWeight", Json::makeNumber(p->blendWeight));
    root.addMember("blendDuration", Json::makeNumber(p->blendDuration));
    root.addMember("blendElapsed", Json::makeNumber(p->blendElapsed));
    // F4: a MÁQUINA DE ESTADOS — a lista das transições (from → to, dur)
    {
        Json trans = Json::makeArray();
        for (const AnimTransition& tr : p->transitions) {
            Json jt = Json::makeObject();
            jt.addMember("from", Json::makeNumber(tr.from));
            jt.addMember("to", Json::makeNumber(tr.to));
            jt.addMember("dur", Json::makeNumber(tr.dur));
            trans.addItem(std::move(jt));
        }
        root.addMember("transitions", std::move(trans));
    }
    Json clips = Json::makeArray();
    for (const AnimClip& clip : p->clips) {
        Json data = Json::makeObject();
        data.addMember("name", Json::makeString(clip.name));
        const f32 duration = clip.duration();
        data.addMember("duration", Json::makeNumber(std::isfinite(duration) ? duration : 0.0f));
        data.addMember("previewable", Json::makeBool(previewable(clip)));
        clips.addItem(std::move(data));
    }
    root.addMember("clips", std::move(clips));
    // F4: o ESQUELETO do TIC (nomes + TRS LOCAIS correntes — o prefill do
    // «+ Chave» das faixas de joint; teto de 256 publicados, a conta exata
    // em jointCount — nunca silêncio quando corta)
    {
        const auto* sk = host.scene->components().skeletons().find(owner);
        const size_t total = sk ? sk->joints.size() : 0;
        root.addMember("jointCount", Json::makeNumber(static_cast<f64>(total)));
        if (sk && total > 0) {
            Json joints = Json::makeArray();
            const size_t cap = total < kPublishedJoints ? total : kPublishedJoints;
            for (size_t i = 0; i < cap; ++i) {
                const SkeletonComp::Joint& j = sk->joints[i];
                Json data = Json::makeObject();
                data.addMember("index", Json::makeNumber(static_cast<f64>(i)));
                data.addMember("name", Json::makeString(j.name));
                f32 ex = 0.0f, ey = 0.0f, ez = 0.0f;
                Quat::toEuler(j.rot, ex, ey, ez);
                data.addMember("pos", jsonVec(j.pos.x, j.pos.y, j.pos.z));
                data.addMember("rot", jsonVec(rad2degf(ex), rad2degf(ey), rad2degf(ez)));
                data.addMember("escala", jsonVec(j.scale.x, j.scale.y, j.scale.z));
                joints.addItem(std::move(data));
            }
            root.addMember("joints", std::move(joints));
        }
    }
    Json tracks = Json::makeArray();
    size_t other = 0;
    if (const AnimClip* clip = p->activeClipPtr()) {
        for (size_t i = 0; i < clip->tracks.size(); ++i) {
            const AnimTrack& track = clip->tracks[i];
            // F4: as faixas de JOINT publicam-se (com o nome do joint); só
            // as de UI ficam de fora (sem edição na timeline Compose)
            if (isUi(track.target)) { ++other; continue; }
            Json data = Json::makeObject();
            data.addMember("index", Json::makeNumber(i));
            data.addMember("target", Json::makeString(animTargetName(track.target)));
            if (!track.element.empty()) data.addMember("element", Json::makeString(track.element));
            data.addMember("curve", Json::makeString(animCurveName(track.curve)));
            data.addMember("keyCount", Json::makeNumber(track.keys.size()));
            Json keys = Json::makeArray();
            for (size_t key = 0; key < std::min(track.keys.size(), kPublishedKeys); ++key) {
                const AnimKey& k = track.keys[key];
                // Preserve storage index even if malformed legacy keys are omitted.
                if (!std::isfinite(k.t) || !std::isfinite(k.v[0]) || !std::isfinite(k.v[1]) ||
                    !std::isfinite(k.v[2])) continue;
                Json point = Json::makeArray();
                point.addItem(Json::makeNumber(key));
                point.addItem(Json::makeNumber(k.t));
                for (int axis = 0; axis < 3; ++axis) point.addItem(Json::makeNumber(k.v[axis]));
                keys.addItem(std::move(point));
            }
            data.addMember("keys", std::move(keys));
            tracks.addItem(std::move(data));
        }
    }
    root.addMember("tracks", std::move(tracks));
    root.addMember("otherTracks", Json::makeNumber(other));
    return root;
}

DrawPose::DrawPose(const Host& host, const State& state) {
    if (!state.owner.valid() || inPlay(host)) return;
    const AnimationPlayer* p = player(host, state.owner);
    if (!p || !matches(state, state.owner, *p)) return;
    scene_ = host.scene;
    owner_ = state.owner;
    auto& cs = scene_->components();
    const auto& tracks = p->activeClipPtr()->tracks;
    if (const auto* transform = cs.transforms().find(owner_);
        transform && std::any_of(tracks.begin(), tracks.end(), [](const AnimTrack& t) {
            return isTrs(t.target) && !t.keys.empty();
        })) {
        transform_ = *transform;
        // Save caches only for Transform previews (joint-only clips stay O(joints)).
        auto& transforms = cs.transforms();
        worlds_.reserve(transforms.size());
        for (u32 i = 0; i < transforms.size(); ++i) {
            const auto& t = transforms.at(i);
            worlds_.push_back({transforms.owner(i), t.world, t.worldDirty});
        }
    }
    if (const auto* sk = cs.skeletons().find(owner_);
        sk && std::any_of(tracks.begin(), tracks.end(), [](const AnimTrack& t) {
            return t.target == AnimTarget::JointPos || t.target == AnimTarget::JointRot ||
                   t.target == AnimTarget::JointScale;
        })) {
        joints_.reserve(sk->joints.size());
        for (u32 i = 0; i < sk->joints.size(); ++i) {
            const auto& j = sk->joints[i];
            joints_.push_back({i, j.pos, j.rot, j.scale});
        }
    }
    // All allocation above occurs before changing the scene.
    p->applyPreviewPose(*scene_, *scene_->get(owner_), state.time);
    if (transform_) TransformSystem{}.tick(*scene_, 0.0f);
}

DrawPose::~DrawPose() {
    if (!scene_) return;
    auto& cs = scene_->components();
    if (transform_) {
        if (auto* t = cs.transforms().find(owner_)) *t = *transform_;
        for (const auto& world : worlds_) {
            if (auto* t = cs.transforms().find(world.owner)) {
                t->world = world.matrix;
                t->worldDirty = world.dirty;
            }
        }
    }
    if (auto* sk = cs.skeletons().find(owner_)) {
        for (const auto& pose : joints_) {
            if (pose.index >= sk->joints.size()) continue;
            auto& j = sk->joints[pose.index];
            j.pos = pose.pos;
            j.rot = pose.rot;
            j.scale = pose.scale;
        }
    }
}

} // namespace vv::bridge::animation
