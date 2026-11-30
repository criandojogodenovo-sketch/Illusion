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
    if (clipIndex < 0 || static_cast<size_t>(clipIndex) >= p->clips.size()) {
        return {false, "O clip já não existe."};
    }
    if (action == "selectClip") {
        const bool changed = p->activeClip != clipIndex;
        p->activeClip = clipIndex;
        state = {};
        return {changed};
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
    if (!host.scene->components().transforms().find(owner)) return {false, "Este TIC não tem Transform3D."};

    const std::string& target = str(cmd, "target");
    const auto selectedTarget = target == "pos" ? AnimTarget::TicPos
        : target == "rot" ? AnimTarget::TicRot
        : target == "escala" ? AnimTarget::TicScale : AnimTarget::UiPos;
    if (!isTrs(selectedTarget)) return {false, "Faixa de Transform3D inválida."};
    const i32 trackIndex = index(cmd, "track");
    AnimTrack* track = nullptr;
    if (trackIndex >= 0) {
        if (static_cast<size_t>(trackIndex) >= clip.tracks.size() ||
            clip.tracks[static_cast<size_t>(trackIndex)].target != selectedTarget) {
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
                    return t.target == selectedTarget;
                })) return {false, "A faixa já existe. Atualize a timeline."};
            track = p->addTrack(selectedTarget);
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
    Json tracks = Json::makeArray();
    size_t other = 0;
    if (const AnimClip* clip = p->activeClipPtr()) {
        for (size_t i = 0; i < clip->tracks.size(); ++i) {
            const AnimTrack& track = clip->tracks[i];
            if (!isTrs(track.target)) { ++other; continue; }
            Json data = Json::makeObject();
            data.addMember("index", Json::makeNumber(i));
            data.addMember("target", Json::makeString(animTargetName(track.target)));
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
