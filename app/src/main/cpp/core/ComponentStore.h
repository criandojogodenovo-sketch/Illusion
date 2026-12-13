#pragma once
// core/ComponentStore.h — bolsa de componentes de uma Scene (F3).
//
// Um storage SoA por tipo conhecido + o ComponentRegistry. É a ponte entre
// TIC (dono) e componentes:
//   store.add<Transform3D>(h)     → cria, atribui owner, chama attach()
//   store.get<Transform3D>(h)     → nullptr se o TIC não tem o componente
//   store.remove<Transform3D>(h)  → detach() + swap-remove
//   store.removeAll(h)            → usado por Scene::destroy
//   registry().create("X", ...)   → caminho da factory (serializer)
//
// A store não é dona da Scene — guarda Scene* para resolver Handle→Tic*
// (o campo Component::owner é Tic*, não Handle, conforme a spec).
//
// ⚠ Inclua core/Scene.h ANTES de instanciar add/get/remove<T>: os templates
// resolvem Scene::get(handle) e precisam do tipo completo.
#include "core/Component.h"
#include "core/ComponentRegistry.h"
#include "core/ComponentStorage.h"
#include "components/BodyComp.h"
#include "components/Collider.h"   // 1.2.6 (ADR-001): os colisores do TIC
#include "components/RopeComp.h"    // 1.2.8 (ADR-011): a corda do TIC
#include "components/WaterComp.h"     // 1.2.9 (ADR-006): a água do TIC
#include "components/VegetationComp.h" // 1.2.9 (ADR-006): a vegetação do TIC
#include "components/DialogComp.h"   // 1.2.12 (ADR-008 P3): o diálogo
#include "components/NpcComp.h"      // 1.2.12 (ADR-008 P1): o NPC
#include "components/HealthComp.h"   // 1.3.4 (a linha TPS): a vida
#include "components/InputMap.h"
#include "components/Light.h"
#include "components/TouchControls.h"
#include "components/MeshRenderer.h"
#include "components/Transform3D.h"
#include "components/UiCanvas.h"   // 0.7.0: UI criável (COMPAT — deprecated 0.12-B)
#include "components/Control.h"     // 0.12-B: a base dos elementos de UI (TICs)
#include "components/UIRoot.h"      // 0.12-B: o marcador da raiz de UI
#include "components/CameraComp.h"  // 0.7.7: câmara de cena
#include "components/AnimationPlayer.h"  // 0.8.0: animação (F7)
#include "components/AudioPlayer.h"     // 0.8.11: áudio
#include "components/Environment.h"     // 0.12-Y: WorldEnvironment
#include "components/ParticleEmitter.h" // 0.12-Y-F1: partículas GPU
#include "components/WindTIC.h"          // 0.12-Y-F2: vento global
#include "components/AmbientEnvironment.h" // 0.12-Y-F2: clima (chuva/neve/trovoada)
#include "components/ScriptComp.h"    // 0.9.2: V.ONI (script .voni)
#include "components/SkeletonComp.h"  // 0.8.2: skinning (F7)
#include "components/TerrainComp.h"    // fase/terreno T1: o heightmap

namespace vv {

class Scene;
struct Tic;

// Resolve Handle→Tic* — definido no .cpp (onde Scene é completa). Os templates
// abaixo chamam isto em vez de scene_->get() direto: o header fica compilável
// com Scene apenas declarada (sem warnings de tipo incompleto).
Tic* resolveTic(Scene* scene, Handle h);

// Bolsa de componentes de uma Scene — mesmo padrão (defs no .cpp).
ComponentStore&       storeOf(Scene* scene);
const ComponentStore& storeOf(const Scene* scene);

class ComponentStore {
public:
    explicit ComponentStore(Scene* owner);

    // ---- API template (um T = um tipo registrado) --------------------------
    // add-with-init: cria default, copia os dados, atribui owner e SÓ DEPOIS
    // chama attach() (attach nunca vê dados incompletos).
    template <typename T>
    T* add(Handle h, const T& init) {
        if (!scene_) {
            return nullptr;
        }
        T* c = storageOf<T>().add(h, resolveTic(scene_, h), false);
        if (!c) {
            return nullptr;
        }
        Tic* savedOwner = c->owner;
        *c = init;
        c->owner = savedOwner;   // owner vem do storage, não do init
        c->attach();
        return c;
    }

    template <typename T>
    T* add(Handle h) {
        if (!scene_) {
            return nullptr;
        }
        return storageOf<T>().add(h, resolveTic(scene_, h));
    }

    template <typename T>
    T* get(Handle h) {
        return storageOf<T>().find(h);
    }
    template <typename T>
    const T* get(Handle h) const {
        return storageOf<T>().find(h);
    }

    template <typename T>
    bool remove(Handle h) {
        return storageOf<T>().remove(h);
    }

    // Detacha/remove TODOS os componentes de um TIC (Scene::destroy).
    void removeAll(Handle h);
    bool hasAny(Handle h) const;

    // ---- acesso direto aos storages (serializer, pass 3D, systems) ---------
    ComponentStorage<Transform3D>&  transforms()      { return transforms_; }
    ComponentStorage<MeshRenderer>& meshRenderers()   { return meshRenderers_; }
    ComponentStorage<InputMap>&     inputMaps()       { return inputMaps_; }
    ComponentStorage<BodyComp>&     bodies()          { return bodies_; }
    ComponentStorage<ColliderComp>& colliders()       { return colliders_; }   // 1.2.6
    ComponentStorage<TouchControls>& touchControls()  { return touchControls_; }
    ComponentStorage<UiCanvas>&     uiCanvases()      { return uiCanvases_; }
    ComponentStorage<CameraComp>&   cameras()         { return cameras_; }   // 0.7.7
    ComponentStorage<AnimationPlayer>& animators()     { return animators_; }  // 0.8.0
    ComponentStorage<AudioPlayer>& audioPlayers()      { return audioPlayers_; }  // 0.8.11
    ComponentStorage<Environment>& environments()      { return environments_; }  // 0.12-Y
    ComponentStorage<ParticleEmitter>& particleEmitters() { return particleEmitters_; }  // 0.12-Y-F1
    ComponentStorage<WindTIC>& winds()                  { return winds_; }  // 0.12-Y-F2
    ComponentStorage<AmbientEnvironment>& ambients()    { return ambients_; }  // 0.12-Y-F2
    ComponentStorage<SkeletonComp>&  skeletons()       { return skeletons_; }   // 0.8.2
    ComponentStorage<ScriptComp>&    scripts()         { return scripts_; }     // 0.9.2
    ComponentStorage<Control>&      controls()        { return controls_; }    // 0.12-B
    ComponentStorage<UIRoot>&       uiRoots()         { return uiRoots_; }     // 0.12-B
    ComponentStorage<TerrainComp>&  terrains()        { return terrains_; }    // fase/terreno T1
    ComponentStorage<Light>&        lights()          { return lights_; }      // c33-rendering-mobile
    ComponentStorage<RopeComp>&     ropes()          { return ropes_; }       // 1.2.8
    ComponentStorage<WaterComp>&    waters()         { return waters_; }      // 1.2.9
    ComponentStorage<VegetationComp>& vegetations()  { return vegetations_; } // 1.2.9
    ComponentStorage<DialogComp>&   dialogs()        { return dialogs_; }      // 1.2.12
    ComponentStorage<NpcComp>&      npcs()           { return npcs_; }         // 1.2.12
    ComponentStorage<HealthComp>&   healths()        { return healths_; }      // 1.3.4
    const ComponentStorage<Transform3D>&  transforms() const      { return transforms_; }
    const ComponentStorage<MeshRenderer>& meshRenderers() const   { return meshRenderers_; }
    const ComponentStorage<InputMap>&     inputMaps() const       { return inputMaps_; }
    const ComponentStorage<BodyComp>&     bodies() const          { return bodies_; }
    const ComponentStorage<ColliderComp>& colliders() const       { return colliders_; }   // 1.2.6
    const ComponentStorage<TouchControls>& touchControls() const  { return touchControls_; }
    const ComponentStorage<UiCanvas>&     uiCanvases() const      { return uiCanvases_; }
    const ComponentStorage<CameraComp>&   cameras() const         { return cameras_; }   // 0.7.7
    const ComponentStorage<AnimationPlayer>& animators() const     { return animators_; }  // 0.8.0
    const ComponentStorage<AudioPlayer>& audioPlayers() const      { return audioPlayers_; }  // 0.8.11
    const ComponentStorage<Environment>& environments() const      { return environments_; }  // 0.12-Y
    const ComponentStorage<ParticleEmitter>& particleEmitters() const { return particleEmitters_; }  // 0.12-Y-F1
    const ComponentStorage<WindTIC>& winds() const                 { return winds_; }  // 0.12-Y-F2
    const ComponentStorage<AmbientEnvironment>& ambients() const   { return ambients_; }  // 0.12-Y-F2
    const ComponentStorage<SkeletonComp>& skeletons() const        { return skeletons_; }   // 0.8.2
    const ComponentStorage<ScriptComp>&   scripts() const          { return scripts_; }     // 0.9.2
    const ComponentStorage<Control>&     controls() const         { return controls_; }    // 0.12-B
    const ComponentStorage<UIRoot>&      uiRoots() const          { return uiRoots_; }     // 0.12-B
    const ComponentStorage<TerrainComp>& terrains() const        { return terrains_; }    // fase/terreno T1
    const ComponentStorage<Light>&       lights() const           { return lights_; }     // c33-rendering-mobile
    const ComponentStorage<RopeComp>&    ropes() const           { return ropes_; }      // 1.2.8
    const ComponentStorage<WaterComp>&    waters() const          { return waters_; }     // 1.2.9
    const ComponentStorage<VegetationComp>& vegetations() const    { return vegetations_; } // 1.2.9
    const ComponentStorage<DialogComp>&   dialogs() const   { return dialogs_; }      // 1.2.12
    const ComponentStorage<NpcComp>&      npcs() const      { return npcs_; }         // 1.2.12
    const ComponentStorage<HealthComp>&   healths() const   { return healths_; }      // 1.3.4

    const ComponentRegistry& registry() const { return registry_; }

private:
    template <typename T>
    ComponentStorage<T>& storageOf();
    template <typename T>
    const ComponentStorage<T>& storageOf() const;

    Scene*                          scene_ = nullptr;
    ComponentStorage<Transform3D>   transforms_;
    ComponentStorage<MeshRenderer>  meshRenderers_;
    ComponentStorage<InputMap>      inputMaps_;
    ComponentStorage<BodyComp>      bodies_;
    ComponentStorage<ColliderComp>   colliders_;   // 1.2.6 (ADR-001): colisores
    ComponentStorage<TouchControls> touchControls_;
    ComponentStorage<UiCanvas>      uiCanvases_;   // 0.7.0: UI criável
    ComponentStorage<CameraComp>     cameras_;     // 0.7.7: câmara de cena
    ComponentStorage<AnimationPlayer> animators_;  // 0.8.0: animação (F7)
    ComponentStorage<AudioPlayer> audioPlayers_;  // 0.8.11: áudio
    ComponentStorage<Environment> environments_;  // 0.12-Y: WorldEnvironment
    ComponentStorage<ParticleEmitter> particleEmitters_;  // 0.12-Y-F1: partículas
    ComponentStorage<WindTIC> winds_;                     // 0.12-Y-F2: vento
    ComponentStorage<AmbientEnvironment> ambients_;       // 0.12-Y-F2: clima
    ComponentStorage<SkeletonComp>  skeletons_;   // 0.8.2: skinning (F7)
    ComponentStorage<ScriptComp>    scripts_;     // 0.9.2: V.ONI (.voni)
    ComponentStorage<Control>       controls_;    // 0.12-B: elementos de UI (TICs)
    ComponentStorage<UIRoot>        uiRoots_;     // 0.12-B: raiz de UI
    ComponentStorage<TerrainComp>  terrains_;    // fase/terreno T1: heightmap
    ComponentStorage<Light>         lights_;     // c33-rendering-mobile
    ComponentStorage<RopeComp>      ropes_;      // 1.2.8 (ADR-011): cordas
    ComponentStorage<WaterComp>    waters_;     // 1.2.9 (ADR-006): a água
    ComponentStorage<VegetationComp> vegetations_;  // 1.2.9 (ADR-006): a vegetação
    ComponentStorage<DialogComp>   dialogs_;    // 1.2.12 (ADR-008 P3): o diálogo
    ComponentStorage<NpcComp>      npcs_;       // 1.2.12 (ADR-008 P1): o NPC
    ComponentStorage<HealthComp>   healths_;    // 1.3.4 (a linha TPS): a vida
    ComponentRegistry               registry_;
};

// ---- especializações do dispatch por tipo (sem RTTI, sem typeid) ----------
template <>
inline ComponentStorage<Transform3D>& ComponentStore::storageOf<Transform3D>() {
    return transforms_;
}
template <>
inline ComponentStorage<MeshRenderer>& ComponentStore::storageOf<MeshRenderer>() {
    return meshRenderers_;
}
template <>
inline ComponentStorage<InputMap>& ComponentStore::storageOf<InputMap>() {
    return inputMaps_;
}
template <>
inline const ComponentStorage<Transform3D>& ComponentStore::storageOf<Transform3D>() const {
    return transforms_;
}
template <>
inline const ComponentStorage<MeshRenderer>& ComponentStore::storageOf<MeshRenderer>() const {
    return meshRenderers_;
}
template <>
inline const ComponentStorage<InputMap>& ComponentStore::storageOf<InputMap>() const {
    return inputMaps_;
}
template <>
inline ComponentStorage<BodyComp>& ComponentStore::storageOf<BodyComp>() {
    return bodies_;
}
template <>
inline const ComponentStorage<BodyComp>& ComponentStore::storageOf<BodyComp>() const {
    return bodies_;
}
// 1.2.6 (ADR-001): os colisores do TIC
template <>
inline ComponentStorage<ColliderComp>& ComponentStore::storageOf<ColliderComp>() {
    return colliders_;
}
template <>
inline const ComponentStorage<ColliderComp>& ComponentStore::storageOf<ColliderComp>() const {
    return colliders_;
}
// 1.2.8 (ADR-011): a corda do TIC
template <>
inline ComponentStorage<RopeComp>& ComponentStore::storageOf<RopeComp>() {
    return ropes_;
}
template <>
inline const ComponentStorage<RopeComp>& ComponentStore::storageOf<RopeComp>() const {
    return ropes_;
}
// 1.2.9 (ADR-006): a água do TIC
template <>
inline ComponentStorage<WaterComp>& ComponentStore::storageOf<WaterComp>() {
    return waters_;
}
template <>
inline const ComponentStorage<WaterComp>& ComponentStore::storageOf<WaterComp>() const {
    return waters_;
}
// 1.2.9 (ADR-006): a vegetação do TIC
template <>
inline ComponentStorage<VegetationComp>& ComponentStore::storageOf<VegetationComp>() {
    return vegetations_;
}
template <>
inline const ComponentStorage<VegetationComp>& ComponentStore::storageOf<VegetationComp>() const {
    return vegetations_;
}
// 1.2.12 (ADR-008 P3): o diálogo do TIC
template <>
inline ComponentStorage<DialogComp>& ComponentStore::storageOf<DialogComp>() {
    return dialogs_;
}
template <>
inline const ComponentStorage<DialogComp>& ComponentStore::storageOf<DialogComp>() const {
    return dialogs_;
}
// 1.2.12 (ADR-008 P1): o NPC do TIC
template <>
inline ComponentStorage<NpcComp>& ComponentStore::storageOf<NpcComp>() {
    return npcs_;
}
template <>
inline const ComponentStorage<NpcComp>& ComponentStore::storageOf<NpcComp>() const {
    return npcs_;
}
template <>
inline ComponentStorage<TouchControls>& ComponentStore::storageOf<TouchControls>() {
    return touchControls_;
}
template <>
inline const ComponentStorage<TouchControls>& ComponentStore::storageOf<TouchControls>() const {
    return touchControls_;
}
template <>
inline ComponentStorage<UiCanvas>& ComponentStore::storageOf<UiCanvas>() {
    return uiCanvases_;
}
template <>
inline const ComponentStorage<UiCanvas>& ComponentStore::storageOf<UiCanvas>() const {
    return uiCanvases_;
}
template <>
inline ComponentStorage<CameraComp>& ComponentStore::storageOf<CameraComp>() {
    return cameras_;
}
template <>
inline ComponentStorage<AnimationPlayer>& ComponentStore::storageOf<AnimationPlayer>() {
    return animators_;
}
template <>
inline ComponentStorage<AudioPlayer>& ComponentStore::storageOf<AudioPlayer>() {
    return audioPlayers_;   // 0.8.11
}
template <>
inline ComponentStorage<Environment>& ComponentStore::storageOf<Environment>() {
    return environments_;   // 0.12-Y
}
template <>
inline ComponentStorage<ParticleEmitter>& ComponentStore::storageOf<ParticleEmitter>() {
    return particleEmitters_;   // 0.12-Y-F1
}
template <>
inline ComponentStorage<WindTIC>& ComponentStore::storageOf<WindTIC>() {
    return winds_;   // 0.12-Y-F2
}
template <>
inline ComponentStorage<AmbientEnvironment>& ComponentStore::storageOf<AmbientEnvironment>() {
    return ambients_;   // 0.12-Y-F2
}
template <>
inline ComponentStorage<SkeletonComp>& ComponentStore::storageOf<SkeletonComp>() {
    return skeletons_;
}
template <>
inline const ComponentStorage<CameraComp>& ComponentStore::storageOf<CameraComp>() const {
    return cameras_;
}
template <>
inline const ComponentStorage<AnimationPlayer>& ComponentStore::storageOf<AnimationPlayer>() const {
    return animators_;
}
template <>
inline const ComponentStorage<AudioPlayer>& ComponentStore::storageOf<AudioPlayer>() const {
    return audioPlayers_;   // 0.8.11
}
template <>
inline const ComponentStorage<Environment>& ComponentStore::storageOf<Environment>() const {
    return environments_;   // 0.12-Y
}
template <>
inline const ComponentStorage<ParticleEmitter>& ComponentStore::storageOf<ParticleEmitter>() const {
    return particleEmitters_;   // 0.12-Y-F1
}
template <>
inline const ComponentStorage<WindTIC>& ComponentStore::storageOf<WindTIC>() const {
    return winds_;   // 0.12-Y-F2
}
template <>
inline const ComponentStorage<AmbientEnvironment>& ComponentStore::storageOf<AmbientEnvironment>() const {
    return ambients_;   // 0.12-Y-F2
}
template <>
inline const ComponentStorage<SkeletonComp>& ComponentStore::storageOf<SkeletonComp>() const {
    return skeletons_;
}
template <>
inline ComponentStorage<ScriptComp>& ComponentStore::storageOf<ScriptComp>() {
    return scripts_;
}
template <>
inline const ComponentStorage<ScriptComp>& ComponentStore::storageOf<ScriptComp>() const {
    return scripts_;
}
template <>
inline ComponentStorage<Control>& ComponentStore::storageOf<Control>() {
    return controls_;   // 0.12-B
}
template <>
inline ComponentStorage<UIRoot>& ComponentStore::storageOf<UIRoot>() {
    return uiRoots_;   // 0.12-B
}
template <>
inline const ComponentStorage<Control>& ComponentStore::storageOf<Control>() const {
    return controls_;   // 0.12-B
}
template <>
inline const ComponentStorage<UIRoot>& ComponentStore::storageOf<UIRoot>() const {
    return uiRoots_;   // 0.12-B
}
template <>
inline ComponentStorage<TerrainComp>& ComponentStore::storageOf<TerrainComp>() {
    return terrains_;   // fase/terreno T1
}
template <>
inline const ComponentStorage<TerrainComp>&
ComponentStore::storageOf<TerrainComp>() const {
    return terrains_;   // fase/terreno T1
}
template <>
inline ComponentStorage<Light>& ComponentStore::storageOf<Light>() {
    return lights_;     // c33-rendering-mobile
}
template <>
inline const ComponentStorage<Light>& ComponentStore::storageOf<Light>() const {
    return lights_;     // c33-rendering-mobile
}
// 1.3.4 (a linha TPS — AUDITORIA-TPS §10): a vida do TIC

template <>
inline ComponentStorage<HealthComp>& ComponentStore::storageOf<HealthComp>() {
    return healths_;
}
template <>
inline const ComponentStorage<HealthComp>&
ComponentStore::storageOf<HealthComp>() const {
    return healths_;
}

} // namespace vv
