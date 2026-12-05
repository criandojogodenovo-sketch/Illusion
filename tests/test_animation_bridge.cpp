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

// 1.2.10 (FASE 3.3 · o dono): «keyframes só no canal escolhido» — a chave
// cai EXCLUSIVAMENTE na faixa pedida (pos/rot/escala): as outras faixas
// não nascem nem ganham chaves fantasma; re-gravar no MESMO tempo é UPDATE
// da faixa dele (nunca duplica).
TEST(animation_bridge_addkey_so_no_canal_escolhido) {
    Fixture f;
    f.action("newClip", "");
    f.action("addKey", R"(,"clip":0,"target":"pos","time":1,"value":[3,4,5])");
    const AnimClip& clip = f.player->clips[0];
    EXPECT(clip.tracks.size() == 1);   // SÓ a faixa pos nasceu
    EXPECT(clip.tracks[0].target == AnimTarget::TicPos);
    EXPECT(clip.tracks[0].keys.size() == 1);
    EXPECT(clip.tracks[0].keys[0].v[0] == 3.0f);
    // uma chave na ROT: a POS fica EXATAMENTE como estava
    f.action("addKey", R"(,"clip":0,"target":"rot","time":1,"value":[0,90,0])");
    EXPECT(clip.tracks.size() == 2);
    EXPECT(clip.tracks[0].target == AnimTarget::TicPos &&
           clip.tracks[0].keys.size() == 1);
    EXPECT(clip.tracks[1].target == AnimTarget::TicRot &&
           clip.tracks[1].keys.size() == 1);
    // re-gravar no MESMO tempo da pos = UPDATE (a faixa não duplica chaves)
    f.action("addKey", R"(,"clip":0,"target":"pos","track":0,"time":1,"value":[7,8,9])");
    EXPECT(clip.tracks[0].keys.size() == 1);
    EXPECT(clip.tracks[0].keys[0].v[0] == 7.0f);
    EXPECT(clip.tracks.size() == 2);   // a escala NÃO nasceu por reflexo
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

// F4 (1.2.2) — o PLAYBACK e a MISTURA pela bridge: setMode/setSpeed são
// DADOS da cena (gravam no .goni); setBlend/crossfade/stopBlend são RUNTIME
// (nunca serializam); a snapshot publica o estado inteiro (a UI Compose é
// honesta por ela).
TEST(animation_bridge_f4_playback_blend_and_transition_commands) {
    Fixture f;
    f.action("newClip", "");
    f.action("newClip", "");
    EXPECT(f.player->clips.size() == 2);
    f.action("selectClip", R"(,"clip":0)");   // o 0 fica ATIVO (o blend quer OUTRO)

    Json snap = f.action("setMode", R"(,"mode":"pingpong")");
    EXPECT(std::string(snap.find("animation")->find("mode")->string) == "pingpong");
    f.action("setMode", R"(,"mode":"nope")", false);
    f.action("setSpeed", R"(,"speed":2.5)");
    snap = f.action("setSpeed", R"(,"speed":1.0)");
    EXPECT(snap.find("animation")->find("speed")->number == 1.0);
    f.action("setSpeed", R"(,"speed":0)", false);
    f.action("setSpeed", R"(,"speed":4)", false);
    f.action("setSpeed", R"(,"speed":-1)", false);
    // persistência: o .goni grava mode/speed (não-default)
    f.action("setMode", R"(,"mode":"once")");
    f.action("setSpeed", R"(,"speed":1.75)");
    Scene reopened;
    EXPECT(SceneSerializer::loadText(reopened, SceneSerializer::dump(f.scene), {}));
    const auto& players = reopened.components().animators();
    ASSERT(players.size() == 1);
    EXPECT(players.at(0).mode == AnimationPlayer::Mode::Once);
    EXPECT(test::nearEqF(players.at(0).speed, 1.75f));
    EXPECT(players.at(0).transitions.empty());   // blend/transições ainda não há

    // a MISTURA: manual com peso, crossfade com dura, stop — e os recusos
    // honestos (o runtime só guardaria em SILÊNCIO; a bridge NOMEIA)
    snap = f.action("setBlend", R"(,"clip":1,"weight":0.5)");
    const Json* anim = snap.find("animation");
    EXPECT(anim->find("blending")->boolean);
    EXPECT(anim->find("blendClip")->number == 1);
    EXPECT(anim->find("blendWeight")->number == 0.5);
    EXPECT(anim->find("blendDuration")->number == 0.0);
    f.action("setBlend", R"(,"clip":0,"weight":0.5)", false);   // o ATIVO recusa
    f.action("setBlend", R"(,"clip":1,"weight":1.5)", false);
    f.action("setBlend", R"(,"clip":9,"weight":0.5)", false);
    f.action("crossfade", R"(,"clip":1,"dur":0.3)");
    snap = f.snap();
    anim = snap.find("animation");
    EXPECT(test::nearEqF(static_cast<f32>(anim->find("blendDuration")->number), 0.3f));
    EXPECT(anim->find("blendWeight")->number == 0.0);   // anima no Play
    f.action("crossfade", R"(,"clip":0,"dur":0.3)", false);
    f.action("crossfade", R"(,"clip":1,"dur":0)", false);
    f.action("stopBlend", "");
    snap = f.snap();
    EXPECT(!snap.find("animation")->find("blending")->boolean);
    EXPECT(snap.find("animation")->find("blendClip")->number == -1);
    // o blend NUNCA suja o ficheiro (runtime de sempre)
    const auto beforeBlend = SceneSerializer::dump(f.scene);

    // a MÁQUINA DE ESTADOS: add/remove pela bridge; a snapshot publica a
    // lista; o .goni grava (dados da cena, ao contrário do blend)
    snap = f.action("addTransition", R"(,"from":0,"to":1,"dur":0.4)");
    anim = snap.find("animation");
    ASSERT(!anim->find("transitions")->items.empty());
    EXPECT(anim->find("transitions")->items[0].find("from")->number == 0);
    EXPECT(anim->find("transitions")->items[0].find("to")->number == 1);
    EXPECT(test::nearEqF(static_cast<f32>(anim->find("transitions")->items[0].find("dur")->number), 0.4f));
    f.action("addTransition", R"(,"from":0,"to":0,"dur":0.4)", false);   // iguais recusam
    f.action("addTransition", R"(,"from":0,"to":7,"dur":0.4)", false);
    f.action("addTransition", R"(,"from":-1,"to":1,"dur":0.4)", false);
    f.action("addTransition", R"(,"from":0,"to":1,"dur":0)", false);
    f.action("removeTransition", R"(,"index":9)", false);
    {
        Scene reopened2;
        EXPECT(SceneSerializer::loadText(reopened2, SceneSerializer::dump(f.scene), {}));
        const auto& p2 = reopened2.components().animators();
        ASSERT(p2.size() == 1);
        ASSERT(p2.at(0).transitions.size() == 1);
        EXPECT(p2.at(0).transitions[0].from == 0 && p2.at(0).transitions[0].to == 1);
        EXPECT(test::nearEqF(p2.at(0).transitions[0].dur, 0.4f));
        EXPECT(std::strstr(SceneSerializer::dump(f.scene).c_str(), "\"transitions\"") != nullptr);
    }
    f.action("removeTransition", R"(,"index":0)");
    EXPECT(f.player->transitions.empty());
    EXPECT(std::strstr(SceneSerializer::dump(f.scene).c_str(), "\"transitions\"") == nullptr);

    // a mistura não apareceu no ficheiro NENHUMA vez (o pin do blend_nao_serializa)
    const auto fileNow = SceneSerializer::dump(f.scene);
    EXPECT(std::strstr(fileNow.c_str(), "blend") == nullptr);
    (void)beforeBlend;
}

// F4 (1.2.2) — o ESQUELETO na timeline Compose: as faixas de JOINT criam-se
// e movem-se PELA bridge (por NOME de joint); a snapshot publica as faixas
// com o nome e a LISTA dos joints; o joint que não existe RECUSA com o nome.
TEST(animation_bridge_f4_joint_tracks_edit_and_publish) {
    Fixture f;
    auto* sk = f.scene.components().add<SkeletonComp>(f.owner);
    sk->joints.emplace_back();
    sk->joints.back().name = "braco";
    sk->joints.back().pos = Vec3{1.0f, 2.0f, 3.0f};
    sk->joints.emplace_back();
    sk->joints.back().name = "perna";
    f.action("newClip", "");
    Json snap = f.action("addKey", R"(,"clip":0,"target":"jpos","element":"braco","time":0,"value":[7,8,9])");
    const Json* anim = snap.find("animation");
    // a faixa publica com o NOME do joint (a UI Compose mostra-a)
    ASSERT(!anim->find("tracks")->items.empty());
    EXPECT(std::string(anim->find("tracks")->items[0].find("target")->string) == "jpos");
    EXPECT(std::string(anim->find("tracks")->items[0].find("element")->string) == "braco");
    EXPECT(anim->find("tracks")->items[0].find("keys")->items.size() == 1);
    // o esqueleto publica (nomes + TRS correntes — o prefill do «+ Chave»)
    EXPECT(anim->find("jointCount")->number == 2);
    EXPECT(anim->find("joints")->items.size() == 2);
    EXPECT(std::string(anim->find("joints")->items[0].find("name")->string) == "braco");
    EXPECT(anim->find("joints")->items[0].find("pos")->items[0].number == 1.0);
    EXPECT(snap.find("dirty")->boolean);   // chave de joint é DADO da cena

    f.action("addKey", R"(,"clip":0,"target":"jrot","element":"perna","time":1,"value":[10,0,0])");
    f.action("addKey", R"(,"clip":0,"target":"jpos","element":"nao_existe","time":1,"value":[0,0,0])", false);
    f.action("addKey", R"(,"clip":0,"target":"jpos","element":"","time":1,"value":[0,0,0])", false);
    f.action("addKey", R"(,"clip":0,"target":"uipos","element":"x","time":1,"value":[0,0,0])", false);
    // TIC SEM esqueleto: recusa honesta (o joint não existe NOUTRO TIC)
    f.action("addKey", R"(,"clip":0,"target":"jpos","element":"braco","time":2,"value":[0,0,0])", false, f.child);

    const AnimClip& clip = f.player->clips[0];
    ASSERT(clip.tracks.size() == 2);
    EXPECT(clip.tracks[0].target == AnimTarget::JointPos && clip.tracks[0].element == "braco");
    EXPECT(clip.tracks[0].keys.size() == 1 && test::nearEqF(clip.tracks[0].keys[0].v[0], 7.0f));
    EXPECT(clip.tracks[1].target == AnimTarget::JointRot && clip.tracks[1].element == "perna");

    // moveKey na faixa de joint (o mesmo protocolo de sempre + element)
    f.action("moveKey", R"(,"clip":0,"target":"jpos","element":"braco","track":0,"key":0,"from":0,"time":2)");
    EXPECT(test::nearEqF(clip.tracks[0].keys[0].t, 2.0f));
    f.action("moveKey", R"(,"clip":0,"target":"jpos","element":"perna","track":0,"key":0,"from":0,"time":4)", false);

    // a antevisão mexe o joint e RESTAURA (a regra de sempre)
    const auto originalFile = SceneSerializer::dump(f.scene);
    f.action("seek", R"(,"clip":0,"time":1)");
    {
        const auto pose = bridge::animationPreviewDraw();
        EXPECT(test::nearEqF(sk->joints[0].pos.x, 7.0f));   // a chave manda na pose
    }
    EXPECT(test::nearEqF(sk->joints[0].pos.x, 1.0f));      // ...e volta ao TRS
    EXPECT(SceneSerializer::dump(f.scene) == originalFile);

    // roundtrip: a faixa de joint com o NOME persiste no .goni
    Scene reopened;
    EXPECT(SceneSerializer::loadText(reopened, SceneSerializer::dump(f.scene), {}));
    const auto& p2 = reopened.components().animators();
    ASSERT(p2.size() == 1);
    ASSERT(p2.at(0).clips[0].tracks.size() == 2);
    EXPECT(p2.at(0).clips[0].tracks[0].element == "braco");
    EXPECT(p2.at(0).clips[0].tracks[1].element == "perna");
}

// F4 (1.2.2) — a MÁQUINA DE ESTADOS no RUNTIME: o fim de um clip «once»
// com transição arranca o crossfade e SEGUE a tocar; a troca completa fica
// no clip de destino com o tempo CONTÍNUO; «loop» nunca dispara; a
// antevisão NÃO persiste nada do que a transição toca.
TEST(animation_player_f4_transition_fires_on_clip_end) {
    Scene s;
    Handle owner = s.create("Boneco");
    AnimationPlayer* pl = s.components().add<AnimationPlayer>(owner);
    for (const char* name : {"andar", "correr"}) {
        AnimClip c;
        c.name = name;
        AnimTrack t;
        t.target = AnimTarget::TicPos;
        AnimKey a; a.v[0] = 0.0f;
        AnimKey b; b.v[0] = 10.0f; b.t = 1.0f;
        t.keys = {a, b};
        c.tracks.push_back(t);
        pl->clips.push_back(std::move(c));
    }
    Transform3D* tr = s.components().add<Transform3D>(owner);
    (void)tr;   // o apply escreveria nele; aqui aferimos só o advance
    pl->activeClip = 0;
    pl->mode = AnimationPlayer::Mode::Once;
    pl->transitions.push_back(AnimTransition{0, 1, 0.2f});

    // 1s de andar → o fim: a transição DISPARA (crossfade ao «correr»)
    pl->playing = true;
    pl->advance(1.0f);
    EXPECT(pl->playing);                            // SEGUE a tocar
    EXPECT(pl->blendClip == 1 && pl->blendDuration == 0.2f);
    EXPECT(test::nearEqF(pl->blendWeight, 0.0f));
    EXPECT(test::nearEqF(pl->time, 1.0f));        // o ativo fica no fim
    // o crossfade completa em 0.2s: a TROCA fica no destino, tempo contínuo
    pl->advance(0.1f);
    EXPECT(test::nearEqF(pl->blendWeight, 0.5f));
    pl->advance(0.1f);
    EXPECT(pl->activeClip == 1 && pl->blendClip == -1);
    EXPECT(pl->playing);                           // o «correr» segue a tocar
    EXPECT(test::nearEqF(pl->time, 0.2f));        // blendTime contínuo
    // o «correr» NÃO tem transição: o fim de sempre (para no fim)
    pl->advance(1.5f);
    EXPECT(!pl->playing && test::nearEqF(pl->time, 1.0f));

    // «loop» NUNCA chega ao fim — a transição não dispara (contrato honesto)
    pl->mode = AnimationPlayer::Mode::Loop;
    pl->activeClip = 0;
    pl->playing = true;
    pl->time = 0.0f;
    pl->stopBlend();
    pl->advance(2.5f);
    EXPECT(pl->blendClip == -1 && pl->playing);
    EXPECT(test::nearEqF(pl->time, 0.5f));        // deu a volta (2.5 = 2×1 + 0.5)

    // destino INVÁLIDO (apagaram o clip): o fim de sempre, nunca crasha
    pl->mode = AnimationPlayer::Mode::Once;
    pl->transitions.clear();
    pl->transitions.push_back(AnimTransition{0, 5, 0.2f});   // to=5 fora da lista
    pl->time = 0.0f;
    pl->playing = true;
    pl->advance(1.0f);
    EXPECT(!pl->playing);

    // a ANTEVISÃO isola TUDO: o mesmo once com transição, previewado — os
    // campos do blend e o activeClip ficam INTACTOS no player real
    pl->mode = AnimationPlayer::Mode::Once;
    pl->transitions.clear();
    pl->transitions.push_back(AnimTransition{0, 1, 0.2f});
    pl->time = 0.0f;
    pl->stopBlend();
    f32 cursor = 0.0f;
    i32 direction = 1;
    bool running = true;   // a antevisão a TOCAR (o play da timeline)
    const i32 activeBefore = pl->activeClip;
    const f32 weightBefore = pl->blendWeight;
    pl->advancePreview(3.0f, cursor, direction, running);
    EXPECT(pl->activeClip == activeBefore);
    EXPECT(test::nearEqF(pl->blendWeight, weightBefore));
    EXPECT(pl->blendClip == -1);
    EXPECT(test::nearEqF(cursor, 1.0f));          // o cursor chega ao fim do clip

    // serialização: as transições gravam e VOLTA (a máquina é dado da cena)
    const std::string text = SceneSerializer::dump(s);
    EXPECT(std::strstr(text.c_str(), "\"transitions\"") != nullptr);
    Scene s2;
    SceneSerializer::LoadCtx ctx;
    ASSERT(SceneSerializer::loadText(s2, text, ctx));
    const auto* p2 = s2.get(owner)->getComponent<AnimationPlayer>();
    ASSERT(p2 != nullptr);
    ASSERT(p2->transitions.size() == 1);
    EXPECT(p2->transitions[0].from == 0 && p2->transitions[0].to == 1);
    EXPECT(test::nearEqF(p2->transitions[0].dur, 0.2f));
    // índices fora da lista NÃO carregam (forward-compat de sempre)
    const char* stale = R"({"version":1,"tics":[
      {"id":0,"name":"X","active":true,"parent":-1,"components":[
        {"type":"AnimationPlayer","clips":[{"name":"a"}],
         "transitions":[{"from":0,"to":3,"dur":0.2}]}]}]})";
    Scene s3;
    SceneSerializer::LoadCtx ctx3;
    ASSERT(SceneSerializer::loadText(s3, stale, ctx3));
    const auto* p3 = s3.get(s3.find("X"))->getComponent<AnimationPlayer>();
    ASSERT(p3 != nullptr);
    EXPECT(p3->transitions.empty());
}
