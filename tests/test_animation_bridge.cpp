#include "TestFramework.h"
#include "components/AnimationPlayer.h"
#include "components/SkeletonComp.h"
#include "components/Transform3D.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "core/TransformSystem.h"
#include "editor-bridge/AnimationBridge.h"
#include "editor-bridge/EditorBridge.h"

using namespace vv;
namespace {
struct Fixture {
    Scene scene;
    Handle owner = scene.create("TIC animado");
    Handle child = scene.create("TIC filho");
    Handle selected = owner;
    bool playMode = false;
    AnimationPlayer* player = scene.components().add<AnimationPlayer>(owner);
    Transform3D* transform;
    int request = 0;

    Fixture() {
        scene.components().add<Transform3D>(child);
        transform = scene.components().add<Transform3D>(owner);
        transform->pos = {5.0f, 0.0f, 0.0f};
        scene.get(child)->parent = static_cast<i32>(owner.index);
        scene.components().transforms().find(child)->pos.x = 2.0f;
        TransformSystem{}.tick(scene, 0.0f);
        bridge::Host host;
        host.scene = &scene;
        host.selected = &selected;
        host.playMode = &playMode;
        bridge::install(host);
        queue("{\"op\":\"setOverlay\",\"on\":true}");
    }

    ~Fixture() { bridge::shutdown(); }

    std::string wireHandle(Handle h) const {
        return std::to_string((static_cast<u64>(h.generation) << 32) | h.index);
    }

    void queue(const std::string& cmd) {
        EXPECT(bridge::enqueueCommand(cmd.c_str(), cmd.size()));
    }

    Json snap(f32 dt = .12f) {
        bridge::frameTick(dt);
        Json o;
        const std::string raw = bridge::snapshotCopy();
        EXPECT(Json::parse(raw.c_str(), raw.size(), o));
        return o;
    }

    Json action(const char* name, const char* args, bool expectOK = true, Handle target = {}) {
        const std::string req = std::to_string(++request);
        queue("{\"op\":\"animation\",\"animationReqId\":\"" + req + "\",\"handle\":\"" +
              wireHandle(target.valid() ? target : owner) + "\",\"action\":\"" + name + "\"" + args + "}");
        Json o = snap();
        const auto* list = o.find("animationResults");
        EXPECT(list != nullptr && !list->items.empty());
        if (list && !list->items.empty()) {
            const Json& ack = list->items.back();
            EXPECT(ack.find("reqId") && ack.find("reqId")->string == req);
            EXPECT(ack.find("ok") && ack.find("ok")->boolean == expectOK);
            EXPECT(expectOK || (ack.find("error") && !ack.find("error")->string.empty()));
        }
        return o;
    }
};
}

TEST(animation_bridge_edits_selected_tic_and_persists_real_clip) {
    Fixture f;
    Json empty = f.snap();
    EXPECT(empty.find("animation") && empty.find("animation")->find("clips")->items.empty());
    f.action("newClip", "");
    f.action("addKey", R"(,"clip":0,"target":"pos","time":0,"value":[5,0,0])");
    f.action("addKey", R"(,"clip":0,"target":"pos","track":0,"time":2,"value":[9,0,0])");
    f.action("addKey", R"(,"clip":0,"target":"rot","time":1,"value":[20,30,40])");
    Json snap = f.action("addKey", R"(,"clip":0,"target":"escala","time":1,"value":[1,2,3])");
    const AnimClip& clip = f.player->clips[0];
    EXPECT(clip.tracks.size() == 3 && clip.duration() == 2.0f);
    EXPECT(snap.find("dirty") && snap.find("dirty")->boolean);
    const Json* data = snap.find("animation");
    EXPECT(data && data->find("tracks") && data->find("tracks")->items.size() == 3);
    EXPECT(data && data->find("clips") && data->find("clips")->items[0].find("duration")->number == 2.0);

    f.player->clips[0].tracks[0].keys[1].tanIn[0] = 0.875f;
    f.action("moveKey", R"(,"clip":0,"target":"pos","track":0,"key":1,"from":2,"time":3)");
    EXPECT(clip.duration() == 3.0f && clip.tracks[0].keys[1].v[0] == 9.0f);
    EXPECT(clip.tracks[0].keys[1].tanIn[0] == 0.875f);
    f.action("moveKey", R"(,"clip":0,"target":"pos","track":0,"key":1,"from":2,"time":4)", false);
    f.action("moveKey", R"(,"clip":0,"target":"pos","track":0,"key":1,"from":3,"time":0)", false);
    f.action("addKey", R"(,"clip":0,"target":"pos","track":0,"time":-1,"value":[9,0,0])", false);
    f.action("newClip", "", false, f.child);
    EXPECT(clip.duration() == 3.0f);
    f.action("newClip", "");
    EXPECT(f.player->clips.size() == 2 && f.player->activeClip == 1);
    f.action("selectClip", R"(,"clip":0)");
    Scene reopened;
    EXPECT(SceneSerializer::loadText(reopened, SceneSerializer::dump(f.scene), {}));
    const auto& players = reopened.components().animators();
    EXPECT(players.size() == 1);
    if (players.size() == 1) {
        EXPECT(players.at(0).activeClip == 0);
        EXPECT(players.at(0).clips[0].tracks[0].keys[1].t == 3.0f);
        EXPECT(players.at(0).clips[0].tracks[0].keys[1].tanIn[0] == 0.875f);
    }
}

TEST(animation_bridge_preview_samples_real_pose_without_persisting_runtime) {
    Fixture f;
    f.player->editClip();
    auto* keys = f.player->addTrack(AnimTarget::TicPos);
    AnimKey a; a.v[0] = 1.0f;
    AnimKey b; b.v[0] = 9.0f; b.t = 2.0f;
    keys->keys = {a, b};
    auto* sk = f.scene.components().add<SkeletonComp>(f.owner);
    sk->joints.emplace_back();
    sk->joints.back().name = "j";
    sk->joints.back().pos.x = 18.0f;
    f.player->addTrack(AnimTarget::JointPos, "j")->keys = {a, b};
    const auto originalFile = SceneSerializer::dump(f.scene);
    const auto* child = f.scene.components().transforms().find(f.child);
    auto snap = f.action("seek", R"(,"clip":0,"time":0.5)");
    EXPECT(snap.find("animation")->find("time")->number == 0.5);
    EXPECT(snap.find("dirty") && !snap.find("dirty")->boolean);
    {
        const auto pose = bridge::animationPreviewDraw();
        EXPECT(test::nearEqF(f.transform->pos.x, 3.0f));
        EXPECT(test::nearEqF(child->world.m[12], 5.0f));
        EXPECT(test::nearEqF(sk->joints[0].pos.x, 3.0f));
    }
    EXPECT(test::nearEqF(f.transform->pos.x, 5.0f));
    EXPECT(test::nearEqF(child->world.m[12], 7.0f));
    EXPECT(test::nearEqF(sk->joints[0].pos.x, 18.0f));
    EXPECT(SceneSerializer::dump(f.scene) == originalFile && !f.player->playing && f.player->time == 0.0f);
    snap = f.action("play", R"(,"clip":0)");
    EXPECT(snap.find("animation")->find("playing")->boolean);
    EXPECT(snap.find("animation")->find("time")->number > 0.5);
    snap = f.action("pause", R"(,"clip":0)");
    auto paused = snap.find("animation")->find("time")->number;
    EXPECT(!snap.find("animation")->find("playing")->boolean);
    snap = f.snap(0.2f);
    EXPECT(snap.find("animation")->find("time")->number == paused);
    snap = f.action("stop", "");
    EXPECT(!snap.find("animation")->find("preview")->boolean);
    f.playMode = true;
    f.action("moveKey", R"(,"clip":0,"target":"pos","track":0,"key":1,"from":2,"time":4)", false);
    EXPECT(SceneSerializer::dump(f.scene) == originalFile);
}
