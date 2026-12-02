// core/UndoStack.cpp — implementação do undo/redo por snapshot (0.9.0).
#include "core/UndoStack.h"
#include "core/Scene.h"
#include "components/MeshRenderer.h"
#include "components/Transform3D.h"

#include <cstdio>

namespace vv {
namespace editor {

namespace {

void restoreLight(Tic& t, const std::optional<Light>& saved) {
    if (!saved) {
        t.removeComponent<Light>();
    } else if (Light* light = t.getComponent<Light>()) {
        *light = *saved;
        light->owner = &t;
    } else {
        t.addComponent<Light>(*saved);
    }
}

bool sameLight(const std::optional<Light>& a, const std::optional<Light>& b) {
    if (!a || !b) {
        return a.has_value() == b.has_value();
    }
    return a->kind == b->kind && a->enabled == b->enabled &&
           a->color[0] == b->color[0] && a->color[1] == b->color[1] &&
           a->color[2] == b->color[2] && a->intensity == b->intensity &&
           a->range == b->range && a->innerAngleDeg == b->innerAngleDeg &&
           a->outerAngleDeg == b->outerAngleDeg;
}

} // namespace

TicSnap snapTic(const Scene& scene, Handle h) {
    TicSnap s;
    const Tic* t = scene.get(h);
    if (!t) {
        return s;   // TIC morto: snapshot vazio (o op de DELETE usa-o como after)
    }
    std::snprintf(s.name, sizeof(s.name), "%s", t->name.c_str());
    s.parent = t->parent;
    s.visible = t->visible;
    if (const Light* light = t->getComponent<Light>()) {
        s.light = *light;
        s.light->owner = nullptr;
    }
    if (const Transform3D* tr = t->getComponent<Transform3D>()) {
        s.hasTr = true;
        s.pos = tr->pos;
        s.rot = tr->rot;
        s.scale = tr->scale;
    }
    if (const MeshRenderer* mr = t->getComponent<MeshRenderer>()) {
        s.hasMr = true;
        std::snprintf(s.meshPath, sizeof(s.meshPath), "%s", mr->meshPath.c_str());
        std::snprintf(s.texPath, sizeof(s.texPath), "%s", mr->texPath.c_str());
        std::snprintf(s.texNormal, sizeof(s.texNormal), "%s", mr->texNormal.c_str());
        std::snprintf(s.texMetalRough, sizeof(s.texMetalRough), "%s", mr->texMetalRough.c_str());
        std::snprintf(s.texEmissive, sizeof(s.texEmissive), "%s", mr->texEmissive.c_str());
        std::snprintf(s.texOcclusion, sizeof(s.texOcclusion), "%s", mr->texOcclusion.c_str());
        s.matExtraTex = mr->matExtraTex;   // MULTIMAT: a grade inteira
        s.tint[0] = mr->tint[0];
        s.tint[1] = mr->tint[1];
        s.tint[2] = mr->tint[2];
        s.lodDistance = mr->lodDistance;   // 0.11-T (3.5a)
        s.instancing = mr->instancing;     // 0.11-W (3.5b)
        s.streaming = mr->streaming;       // 0.11-W (3.75a)
        s.impostorDistance = mr->impostorDistance;  // 0.11-W (3.75b)
        s.primOn = mr->primOn;
        s.primKind = mr->prim.kind;
        s.primRadius = mr->prim.radius;
        s.primSize = mr->prim.size;
        s.primSegments = mr->prim.segments;
        s.primRings = mr->prim.rings;
    }
    // fase/terreno T1 — o terreno no snapshot (delete undoável com as
    // alturas; a grelha copia SÓ quando esculpida — flat fica vazio)
    if (const TerrainComp* tc = t->getComponent<TerrainComp>()) {
        s.hasTer = true;
        s.terCx = tc->chunksX;
        s.terCz = tc->chunksZ;
        s.terCw = tc->chunkWorld;
        s.terLod1 = tc->lod1;
        s.terLod2 = tc->lod2;
        s.terActive = tc->active;
        for (int i = 0; i < 3; ++i) {
            s.terTint[i] = tc->tint[i];
        }
        std::snprintf(s.terTex, sizeof(s.terTex), "%s",
                      tc->texPath.c_str());
        if (tc->anyHeightNonZero()) {
            s.terH = tc->heights;
        }
        // fase/terreno T3 — os pesos das camadas 1..3 (SÓ quando há pintura)
        for (u32 k = 1; k < TerrainComp::kTexLayers; ++k) {
            if (tc->anyWeightNonZero(k)) {
                s.terW[k - 1] = tc->w[k - 1];
            }
        }
    }
    return s;
}

Handle restoreTic(Scene& scene, const TicSnap& s, Handle current) {
    // 1º o HANDLE corrente (o normal: o TIC está vivo — o rename/undo de
    // edição funciona sem procurar por nome)
    Tic* t = scene.get(current);
    if (!t) {
        // 2º por nome (re-criação após DELETE)
        t = scene.get(scene.find(s.name));
    }
    if (!t) {
        // procura por nome é frágil (nomes repetidos): o chamador do undo
        // passa normalmente handles VIVOS; para re-criação, cria raiz nova
        const Handle h = scene.create(s.name, s.parent);
        t = scene.get(h);
        if (!t) {
            return Handle::invalid();
        }
    }
    t->parent = s.parent;
    t->visible = s.visible;
    restoreLight(*t, s.light);
    Transform3D* tr = t->getComponent<Transform3D>();
    if (s.hasTr) {
        if (!tr) {
            tr = t->addComponent<Transform3D>();
        }
        if (tr) {
            tr->pos = s.pos;
            tr->rot = s.rot;
            tr->scale = s.scale;
            tr->updateWorld();
        }
    }
    MeshRenderer* mr = t->getComponent<MeshRenderer>();
    if (s.hasMr) {
        if (!mr) {
            mr = t->addComponent<MeshRenderer>();
        }
        if (mr) {
            mr->meshPath = s.meshPath;
            mr->texPath = s.texPath;
            mr->texNormal = s.texNormal;
            mr->texMetalRough = s.texMetalRough;
            mr->texEmissive = s.texEmissive;
            mr->texOcclusion = s.texOcclusion;
            mr->matExtraTex = s.matExtraTex;   // MULTIMAT: a grade inteira
            mr->tint[0] = s.tint[0];
            mr->tint[1] = s.tint[1];
            mr->tint[2] = s.tint[2];
            mr->lodDistance = s.lodDistance;   // 0.11-T (3.5a)
            mr->instancing = s.instancing;     // 0.11-W (3.5b)
            mr->streaming = s.streaming;       // 0.11-W (3.75a)
            mr->impostorDistance = s.impostorDistance;  // 0.11-W (3.75b)
            if (mr->primOn != s.primOn || !s.primOn) {
                // ligar/desligar prim ARMA o pedido (o main sobe no ponto
                // seguro — o mesmo caminho do picker)
                mr->primOn = s.primOn;
                mr->primPending = true;
            }
            mr->prim.kind = s.primKind;
            mr->prim.radius = s.primRadius;
            mr->prim.size = s.primSize;
            mr->prim.segments = s.primSegments;
            mr->prim.rings = s.primRings;
            if (s.primOn) {
                mr->primPending = true;   // re-sobe a geometria se preciso
            }
        }
    }
    // fase/terreno T1 — o terreno volta (re-cria o componente se o delete o
    // levou; as alturas só quando o snapshot as trouxe — flat de fábrica)
    if (s.hasTer) {
        TerrainComp* tc = t->getComponent<TerrainComp>();
        if (!tc) {
            tc = t->addComponent<TerrainComp>();
        }
        if (tc) {
            tc->resize(s.terCx, s.terCz);
            tc->chunkWorld = s.terCw;
            tc->lod1 = s.terLod1;
            tc->lod2 = s.terLod2;
            tc->active = s.terActive;
            for (int i = 0; i < 3; ++i) {
                tc->tint[i] = s.terTint[i];
            }
            tc->texPath = s.terTex;
            if (s.terH.size() == tc->heights.size()) {
                tc->heights = s.terH;
            }
            // fase/terreno T3 — os pesos voltam COM as alturas
            for (u32 k = 1; k < TerrainComp::kTexLayers; ++k) {
                if (s.terW[k - 1].size() == tc->w[k - 1].size()) {
                    tc->w[k - 1] = s.terW[k - 1];
                }
            }
            tc->clampFields();
            tc->markAllDirty();   // o espelho GPU sobe fresco
        }
    }
    return t->handle;
}

Handle pasteAsNew(Scene& scene, const TicSnap& s) {
    // nome único (Godot-style .001/.002…)
    char name[48];
    std::snprintf(name, sizeof(name), "%.28s", s.name);
    u32 suffix = 1;
    while (scene.find(name).valid() && suffix < 1000u) {
        std::snprintf(name, sizeof(name), "%.28s.%03u", s.name, suffix);
        ++suffix;
    }
    const Handle h = scene.create(name, s.parent);
    Tic* t = scene.get(h);
    if (!t) {
        return Handle::invalid();
    }
    t->visible = s.visible;
    restoreLight(*t, s.light);
    if (s.hasTr) {
        if (Transform3D* tr = t->addComponent<Transform3D>()) {
            tr->pos = s.pos;
            tr->rot = s.rot;
            tr->scale = s.scale;
            tr->updateWorld();
        }
    }
    if (s.hasMr) {
        if (MeshRenderer* mr = t->addComponent<MeshRenderer>()) {
            mr->meshPath = s.meshPath;
            mr->texPath = s.texPath;
            mr->texNormal = s.texNormal;
            mr->texMetalRough = s.texMetalRough;
            mr->texEmissive = s.texEmissive;
            mr->texOcclusion = s.texOcclusion;
            mr->matExtraTex = s.matExtraTex;   // MULTIMAT: a grade inteira
            mr->tint[0] = s.tint[0];
            mr->tint[1] = s.tint[1];
            mr->tint[2] = s.tint[2];
            mr->lodDistance = s.lodDistance;   // 0.11-T (3.5a)
            mr->instancing = s.instancing;     // 0.11-W (3.5b)
            mr->streaming = s.streaming;       // 0.11-W (3.75a)
            mr->impostorDistance = s.impostorDistance;  // 0.11-W (3.75b)
            mr->primOn = s.primOn;
            mr->prim.kind = s.primKind;
            mr->prim.radius = s.primRadius;
            mr->prim.size = s.primSize;
            mr->prim.segments = s.primSegments;
            mr->prim.rings = s.primRings;
            mr->primPending = s.primOn;   // sobe a geometria no ponto seguro
        }
    }
    // fase/terreno T1 — o terreno colado (a MESMA honra do restore)
    if (s.hasTer) {
        if (TerrainComp* tc = t->addComponent<TerrainComp>()) {
            tc->resize(s.terCx, s.terCz);
            tc->chunkWorld = s.terCw;
            tc->lod1 = s.terLod1;
            tc->lod2 = s.terLod2;
            tc->active = s.terActive;
            for (int i = 0; i < 3; ++i) {
                tc->tint[i] = s.terTint[i];
            }
            tc->texPath = s.terTex;
            if (s.terH.size() == tc->heights.size()) {
                tc->heights = s.terH;
            }
            tc->clampFields();
            tc->markAllDirty();
        }
    }
    return h;
}

bool snapEq(const TicSnap& a, const TicSnap& b) {
    return std::strcmp(a.name, b.name) == 0 && a.parent == b.parent &&
           a.visible == b.visible && a.hasTr == b.hasTr && a.hasMr == b.hasMr &&
           sameLight(a.light, b.light) &&
           a.pos.x == b.pos.x && a.pos.y == b.pos.y && a.pos.z == b.pos.z &&
           a.scale.x == b.scale.x && a.scale.y == b.scale.y &&
           a.scale.z == b.scale.z &&
           a.rot.x == b.rot.x && a.rot.y == b.rot.y && a.rot.z == b.rot.z &&
           a.rot.w == b.rot.w &&
           std::strcmp(a.meshPath, b.meshPath) == 0 &&
           std::strcmp(a.texPath, b.texPath) == 0 &&
           std::strcmp(a.texNormal, b.texNormal) == 0 &&
           std::strcmp(a.texMetalRough, b.texMetalRough) == 0 &&
           std::strcmp(a.texEmissive, b.texEmissive) == 0 &&
           std::strcmp(a.texOcclusion, b.texOcclusion) == 0 &&
           a.matExtraTex == b.matExtraTex &&   // MULTIMAT: a grade conta
           a.primOn == b.primOn && a.primKind == b.primKind &&
           a.primRadius == b.primRadius && a.primSize == b.primSize &&
           a.primSegments == b.primSegments && a.primRings == b.primRings &&
           a.hasTer == b.hasTer && a.terH == b.terH;   // terreno: a grelha conta
}

bool UndoStack::push(const TicSnap& before, const TicSnap& after,
                     Handle tic) {
    if (snapEq(before, after)) {
        return false;   // no-op (gizmo sem movimento) — não polui a stack
    }
    // a cauda do redo morre (padrão universal: editar após undo corta o redo)
    if (cursor < count) {
        count = cursor;
    }
    if (count >= kCap) {
        // cheia: desloca UMA para a esquerda (a mais antiga sai)
        for (u32 i = 1; i < kCap; ++i) {
            ops[i - 1] = ops[i];
        }
        --count;
    }
    ops[count].before = before;
    ops[count].after = after;
    ops[count].tic = tic;
    ops[count].valid = true;
    ops[count].seq = nextUndoSeq();   // fase/terreno T2: o relógio partilhado
    ++count;
    cursor = count;
    return true;
}

// fase/terreno T2 — o RELÓGIO PARTILHADO (o UndoStack dos TICs e o
// SculptUndoStack do terreno stampe por AQUI — o dispatcher do main
// desfecha o MAIS RECENTE dos dois topos)
static u64 g_undoSeqClock = 0;
u64 nextUndoSeq() {
    ++g_undoSeqClock;
    return g_undoSeqClock;
}

Handle UndoStack::undo(Scene& scene) {
    if (!canUndo()) {
        return Handle::invalid();
    }
    --cursor;
    // 1.2.4.4 — o undo de um CREATE (before = LÁPIDE) APAGA o criado: o
    // restore do vazio deixava o TIC vivo com os campos intactos (o zumbi
    // do mesmo bug que o redo do apagar — a família inteira se corrige)
    if (snapIsTombstone(ops[cursor].before)) {
        const Handle dead = ops[cursor].tic;
        if (scene.get(dead)) {
            scene.destroy(dead);
            return dead;
        }
        return Handle::invalid();
    }
    const Handle h = restoreTic(scene, ops[cursor].before, ops[cursor].tic);
    if (h.valid() && h != ops[cursor].tic) {
        // a re-criação (delete→undo) nasce com handle NOVO: a op guarda-o
        // para o REDO achar o TIC vivo (o redo apagava às cegas pelo
        // handle morto — é aqui que o refazer=0×200 nascia)
        ops[cursor].tic = h;
    }
    return h;
}

Handle UndoStack::redo(Scene& scene) {
    if (!canRedo()) {
        return Handle::invalid();
    }
    // 1.2.4.4 — o redo de um DELETE (after = LÁPIDE) APAGA de verdade o
    // TIC que o undo re-criou (o handle ATUALIZADO pelo undo aponta-o).
    // Era AQUI o bug do dono: o restore do vazio caía na «re-criação» e
    // nascia um TIC "" por ciclo — a cena enchia de zumbis (refazer=0×200
    // no stress; «colar» no device até sair e voltar, que os limpava).
    if (snapIsTombstone(ops[cursor].after)) {
        const Handle dead = ops[cursor].tic;
        if (scene.get(dead)) {
            scene.destroy(dead);
            ++cursor;
            return dead;
        }
        return Handle::invalid();
    }
    const Handle h = restoreTic(scene, ops[cursor].after, ops[cursor].tic);
    if (h.valid() && h != ops[cursor].tic) {
        ops[cursor].tic = h;   // o mesmo guard do undo (a re-criação)
    }
    ++cursor;
    return h;
}

} // namespace editor
} // namespace vv
