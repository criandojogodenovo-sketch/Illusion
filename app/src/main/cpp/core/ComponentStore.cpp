#include "core/ComponentStore.h"
#include "core/Scene.h"

namespace vv {

Tic* resolveTic(Scene* scene, Handle h) {
    return scene ? scene->get(h) : nullptr;
}

ComponentStore& storeOf(Scene* scene) {
    return scene->components();
}

const ComponentStore& storeOf(const Scene* scene) {
    return scene->components();
}

// Ordem de registo FIXA — o serializer e os testes assumem estes ids:
// 0=Transform3D, 1=MeshRenderer, 2=InputMap, 3=BodyComp, 4=TouchControls,
// 5=UiCanvas (0.7.0), 6=Camera (0.7.7 — sempre NO FIM: ids antigos intactos).
// 0.8.0: 7=AnimationPlayer (depois da câmara, mesma regra: sempre no fim).
// 0.8.2: 8=Skeleton (idem — ids antigos intactos).
// 0.12-B: 11=Control, 12=UIRoot (a UI como árvore de TICs — sempre no fim).
ComponentStore::ComponentStore(Scene* owner) : scene_(owner) {
    registry_.add("Transform3D", [](ComponentStore& s, Handle h) {
        return s.add<Transform3D>(h) != nullptr;
    });
    registry_.add("MeshRenderer", [](ComponentStore& s, Handle h) {
        return s.add<MeshRenderer>(h) != nullptr;
    });
    registry_.add("InputMap", [](ComponentStore& s, Handle h) {
        return s.add<InputMap>(h) != nullptr;
    });
    registry_.add("BodyComp", [](ComponentStore& s, Handle h) {
        return s.add<BodyComp>(h) != nullptr;
    });
    registry_.add("TouchControls", [](ComponentStore& s, Handle h) {
        return s.add<TouchControls>(h) != nullptr;
    });
    registry_.add("UiCanvas", [](ComponentStore& s, Handle h) {
        return s.add<UiCanvas>(h) != nullptr;
    });
    registry_.add("Camera", [](ComponentStore& s, Handle h) {   // 0.7.7
        return s.add<CameraComp>(h) != nullptr;
    });
    registry_.add("AnimationPlayer", [](ComponentStore& s, Handle h) {   // 0.8.0
        return s.add<AnimationPlayer>(h) != nullptr;
    });
    registry_.add("Skeleton", [](ComponentStore& s, Handle h) {   // 0.8.2
        return s.add<SkeletonComp>(h) != nullptr;
    });
    registry_.add("AudioPlayer", [](ComponentStore& s, Handle h) {   // 0.8.11
        return s.add<AudioPlayer>(h) != nullptr;
    });
    registry_.add("Script", [](ComponentStore& s, Handle h) {   // 0.9.2
        return s.add<ScriptComp>(h) != nullptr;
    });
    registry_.add("Environment", [](ComponentStore& s, Handle h) {   // 0.12-Y
        return s.add<Environment>(h) != nullptr;
    });
    registry_.add("Control", [](ComponentStore& s, Handle h) {   // 0.12-B
        return s.add<Control>(h) != nullptr;
    });
    registry_.add("UIRoot", [](ComponentStore& s, Handle h) {    // 0.12-B
        return s.add<UIRoot>(h) != nullptr;
    });
    registry_.add("ParticleEmitter", [](ComponentStore& s, Handle h) {   // 0.12-Y-F1
        return s.add<ParticleEmitter>(h) != nullptr;
    });
    registry_.add("WindTIC", [](ComponentStore& s, Handle h) {   // 0.12-Y-F2 (SEMPRE NO FIM — os ids intactos)
        return s.add<WindTIC>(h) != nullptr;
    });
    registry_.add("AmbientEnvironment", [](ComponentStore& s, Handle h) {   // 0.12-Y-F2 (SEMPRE NO FIM — os ids intactos)
        return s.add<AmbientEnvironment>(h) != nullptr;
    });
    registry_.add("TerrenoComp", [](ComponentStore& s, Handle h) {   // fase/terreno T1 (SEMPRE NO FIM — os ids intactos)
        TerrainComp* tc = s.add<TerrainComp>(h);
        if (tc) {
            tc->resize(tc->chunksX, tc->chunksZ);   // a grelha de fábrica
        }
        return tc != nullptr;
    });
    registry_.add("Light", [](ComponentStore& s, Handle h) {   // c33-rendering-mobile (a seguir ao TerrenoComp — os ids de sempre intactos)
        return resolveTic(s.scene_, h) && s.add<Light>(h) != nullptr;
    });
    registry_.add("Collider", [](ComponentStore& s, Handle h) {   // 1.2.6 (ADR-001) — SEMPRE NO FIM (ids intactos)
        // 1.2.31 (os colisores visíveis): o ATTACH PELA BRIDGE nasce
        // com a CAIXA default — «nunca um Collider SEM formas» no
        // caminho da UI (o PhysicsSystem ignorá-lo-ia, o Inspector
        // leria a shape 0 INEXISTENTE e o gizmo não teria o que
        // desenhar). Este lambda é o caminho por NOME (a UI Compose, o
        // editor C++, a V.ONI e o LOAD); o serializer repõe as shapes
        // do ficheiro DEPOIS (o fillColliderComp faz o clear antes de
        // preencher — o default nunca vaza para o .goni). O ciclo de
        // vida attach() fica DE FORA de propósito: o contrato R-078 da
        // 1.2.13 (um Collider nascido vazio publica SÓ «nshapes»)
        // continua o de sempre para quem cria direto (presets/pins).
        ColliderComp* col =
            resolveTic(s.scene_, h) ? s.add<ColliderComp>(h) : nullptr;
        if (col && col->shapes.empty()) {
            col->shapes.push_back(ColliderComp::Shape{});
        }
        return col != nullptr;
    });
    registry_.add("RopeComp", [](ComponentStore& s, Handle h) {   // 1.2.8 (ADR-011) — NO FIM (ids intactos: o Collider é o 19)
        return resolveTic(s.scene_, h) && s.add<RopeComp>(h) != nullptr;
    });
    registry_.add("AguaComp", [](ComponentStore& s, Handle h) {   // 1.2.9 (ADR-006) — NO FIM (a corda é o 20)
        return resolveTic(s.scene_, h) && s.add<WaterComp>(h) != nullptr;
    });
    registry_.add("VegetationComp", [](ComponentStore& s, Handle h) {   // 1.2.9 (ADR-006) — NO FIM (a água é o 21)
        return resolveTic(s.scene_, h) && s.add<VegetationComp>(h) != nullptr;
    });
    registry_.add("DialogComp", [](ComponentStore& s, Handle h) {   // 1.2.12 (ADR-008 P3) — NO FIM (a vegetação é o 22)
        return resolveTic(s.scene_, h) && s.add<DialogComp>(h) != nullptr;
    });
    registry_.add("NpcComp", [](ComponentStore& s, Handle h) {   // 1.2.12 (ADR-008 P1) — NO FIM (o diálogo é o 23)
        return resolveTic(s.scene_, h) && s.add<NpcComp>(h) != nullptr;
    });
    registry_.add("HealthComp", [](ComponentStore& s, Handle h) {   // 1.3.4 (a linha TPS — §10) — NO FIM (o NPC é o 24)
        return resolveTic(s.scene_, h) && s.add<HealthComp>(h) != nullptr;
    });
}

void ComponentStore::removeAll(Handle h) {
    transforms_.remove(h);
    meshRenderers_.remove(h);
    inputMaps_.remove(h);
    bodies_.remove(h);
    touchControls_.remove(h);
    uiCanvases_.remove(h);
    cameras_.remove(h);   // 0.7.7
    animators_.remove(h);
    audioPlayers_.remove(h);   // 0.8.11   // 0.8.0
    environments_.remove(h);   // 0.12-Y
    particleEmitters_.remove(h);   // 0.12-Y-F1
    winds_.remove(h);   // 0.12-Y-F2
    ambients_.remove(h);   // 0.12-Y-F2
    skeletons_.remove(h);   // 0.8.2
    scripts_.remove(h);     // 0.9.2
    controls_.remove(h);    // 0.12-B
    uiRoots_.remove(h);     // 0.12-B
    terrains_.remove(h);    // fase/terreno T1
    lights_.remove(h);      // c33-rendering-mobile
    colliders_.remove(h);   // 1.2.6 (ADR-001): os colisores do TIC
    ropes_.remove(h);       // 1.2.8 (ADR-011): a corda do TIC
    waters_.remove(h);     // 1.2.9 (ADR-006): a água do TIC
    vegetations_.remove(h);   // 1.2.9 (ADR-006): a vegetação do TIC
    dialogs_.remove(h);    // 1.2.12 (ADR-008 P3): o diálogo do TIC
    npcs_.remove(h);       // 1.2.12 (ADR-008 P1): o NPC do TIC
    healths_.remove(h);    // 1.3.4 (a linha TPS): a vida do TIC
}

bool ComponentStore::hasAny(Handle h) const {
    return transforms_.find(h) != nullptr ||
           meshRenderers_.find(h) != nullptr ||
           inputMaps_.find(h) != nullptr ||
           bodies_.find(h) != nullptr ||
           colliders_.find(h) != nullptr ||   // 1.2.6
           touchControls_.find(h) != nullptr ||
           uiCanvases_.find(h) != nullptr ||
           cameras_.find(h) != nullptr ||   // 0.7.7
           animators_.find(h) != nullptr ||   // 0.8.0
           skeletons_.find(h) != nullptr ||   // 0.8.2
           scripts_.find(h) != nullptr ||   // 0.9.2
           environments_.find(h) != nullptr ||   // 0.12-Y
           particleEmitters_.find(h) != nullptr ||   // 0.12-Y-F1
           winds_.find(h) != nullptr ||   // 0.12-Y-F2
           ambients().find(h) != nullptr ||   // 0.12-Y-F2
           terrains_.find(h) != nullptr ||   // fase/terreno T1
           lights_.find(h) != nullptr ||      // c33-rendering-mobile
           ropes_.find(h) != nullptr ||       // 1.2.8 (ADR-011): a corda
           waters_.find(h) != nullptr ||      // 1.2.9 (ADR-006): a água
           vegetations_.find(h) != nullptr ||   // 1.2.9 (ADR-006): a vegetação
           dialogs_.find(h) != nullptr ||       // 1.2.12 (ADR-008): o diálogo
           npcs_.find(h) != nullptr ||            // 1.2.12 (ADR-008): o NPC
           healths_.find(h) != nullptr;           // 1.3.4 (a linha TPS): a vida
}

} // namespace vv
