// tests/test_animimport1216.cpp — 1.2.16 (a fase de paridade do dono ·
// Bloco D): O IMPORT EXPLÍCITO DA ANIMAÇÃO PELA PONTE.
//
// O print do dono (C33 1.2.9): a timeline Compose NÃO TINHA porta de
// importar animação — os .gm dos glb/fbx importados existiam no disco (o
// fsImport escreve o irmão .gm desde a F3) mas NADA os anexava ao TIC
// escolhido. Os pins da fase:
//   · O BOTÃO «IMPORTAR…» (o op animAttachGm da bridge): o .gm entra no
//     TIC SELECIONADO pelo MESMO attachGAnim do apply do C++ (o
//     retargeting POR NOME de joint); o AnimationPlayer NASCE se faltar;
//     o eco volta pela fila fsResults COM a contagem (clips/unmapped) —
//     o requestFs da UI espera por ELE (o toast da timeline diz o que
//     entrou); a cena fica SUJA (o autosave vê o attach como edição).
//   · O RETARGET CONTA os joints SEM mapa (o aviso honesto da F3 agora
//     viaja à UI: o eco diz QUANTOS; o engine.log diz os NOMES).
//   · AS RECUSAS HONESTAS: o handle torto, o ficheiro ausente, os bytes
//     que não são .gm, o ficheiro sem clips utilizáveis e o RE-IMPORT
//     (a guarda de duplicados da F3 diz O QUE aconteceu — nunca um
//     «sem clips» mentiroso ao dono que importa duas vezes).
//   · O CLIP APARECE NA PORTA DA TIMELINE: o snapshot "animation"
//     publica os clips importados com nome/duração (a lista
//     «Clips (N) ▾» da UI lê EXATAMENTE ele — o «lista de clips» do
//     pedido do dono).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.16.md):
//   M-Ia — o animAttachGm perde o eco (fsOk SEM payload de contagem) →
//          o pin 1 vermelho (a UI ficaria sem saber o que entrou).
//   M-Ib — o attach ignora o handle pedido (anexa ao 1.º TIC da cena) →
//          os pins 1 e 4 vermelhos (a animação entraria noutro TIC).
#include "TestFramework.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "assets/GOwnFormats.h"   // writeGAnim/readGAnim (o .gm da casa)
#include "components/AnimationPlayer.h"
#include "components/SkeletonComp.h"
#include "components/Transform3D.h"
#include "core/Json.h"
#include "core/Scene.h"
#include "editor-bridge/EditorBridge.h"
#include "platform/EngineLog.h"
#include "FakeStorage.h"

using namespace vv;

namespace {

FakeStorage* g_storage1216 = nullptr;

u64 rawOf(Handle h) {
    return (static_cast<u64>(h.generation) << 32) | h.index;
}

// o rmrf local (o molde do test_drawdiag1214)
void rmrfLocal(const char* dir) {
    std::string cmd = "rm -rf '";
    cmd += dir;
    cmd += "'";
    if (std::system(cmd.c_str()) != 0) {
        // best-effort (o dir pode não existir — é o pretendido)
    }
}

// uma key XYZ em t (o atalho de construção dos tracks)
AnimKey keyAt(f32 t, f32 x, f32 y, f32 z) {
    AnimKey k;
    k.t = t;
    k.v[0] = x;
    k.v[1] = y;
    k.v[2] = z;
    return k;
}

// um track TRS do TIC com 2 keys (0 → duração)
AnimTrack trsTrack(AnimTarget target, f32 dur) {
    AnimTrack t;
    t.target = target;
    t.curve = AnimCurve::Linear;
    t.keys.push_back(keyAt(0.0f, 0.0f, 0.0f, 0.0f));
    t.keys.push_back(keyAt(dur, 1.0f, 2.0f, 3.0f));
    return t;
}

// um track de JOINT (por nome — o retargeting da F3)
AnimTrack jointTrack(const char* joint, f32 dur) {
    AnimTrack t;
    t.target = AnimTarget::JointPos;
    t.element = joint;
    t.curve = AnimCurve::Linear;
    t.keys.push_back(keyAt(0.0f, 0.0f, 0.0f, 0.0f));
    t.keys.push_back(keyAt(dur, 0.5f, 0.0f, 0.0f));
    return t;
}

// escreve um GAnimFile no storage fake (o irmão .gm do fsImport)
bool writeGm(FakeStorage& st, const char* rel, const GAnimFile& anim) {
    std::vector<u8> bytes;
    std::string err;
    if (!writeGAnim(anim, bytes, err)) return false;
    return st.writeBytes(rel, bytes.data(), bytes.size());
}

// o fsResult do reqId (o molde do fsReply do test_editor_bridge — a UI
// correlaciona PELO reqId; aqui lê-se o mesmo sítio)
Json fsReplyOf(u64 reqId) {
    const std::string snap = bridge::snapshotCopy();
    Json root;
    if (Json::parse(snap.c_str(), snap.size(), root)) {
        if (const auto* results = root.find("fsResults")) {
            for (const Json& r : results->items) {
                const auto* req = r.find("reqId");
                if (req && req->type == Json::Type::Number &&
                    req->number == static_cast<double>(reqId)) {
                    return r;
                }
            }
        }
    }
    return {};
}

bool replyOk(const Json& r, const char** errOut = nullptr) {
    const auto* ok = r.find("ok");
    if (ok && ok->type == Json::Type::Bool && ok->boolean) return true;
    if (errOut != nullptr) {
        const auto* e = r.find("err");
        *errOut = e && e->type == Json::Type::String ? e->string.c_str()
                                                     : "<sem eco>";
    }
    return false;
}

double replyNum(const Json& r, const char* key) {
    if (const auto* d = r.find("data")) {
        if (const auto* n = d->find(key)) {
            return n->type == Json::Type::Number ? n->number : -1.0;
        }
    }
    return -1.0;
}

bool logHas1216(const char* needle) {
    std::vector<std::string> tail;
    elog::readTail(tail, 300, nullptr);
    for (const std::string& l : tail) {
        if (l.find(needle) != std::string::npos) return true;
    }
    return false;
}

} // namespace

// ---------------------------------------------------------------------------
// PIN 1 — O BOTÃO «IMPORTAR…» PELA PONTE: o .gm anexa AO TIC SELECIONADO,
// o AnimationPlayer NASCE se faltar, o eco traz a contagem e a cena fica
// SUJA (o autosave vê a edição)
// ---------------------------------------------------------------------------
TEST(animimport1216_o_botao_importar_anexa_pela_ponte) {
    bridge::shutdown();
    rmrfLocal("test-animimport1216-logs");
    EXPECT(vv::elog::init("test-animimport1216-logs"));
    EXPECT(vv::elog::active());

    Scene scene;
    FakeStorage storage;
    g_storage1216 = &storage;
    // o .gm do import: 2 clips TRS (o perfil do glb convertido pelo fsImport)
    GAnimFile anim;
    {
        AnimClip correr;
        correr.name = "correr";
        correr.tracks.push_back(trsTrack(AnimTarget::TicPos, 1.5f));
        AnimClip pular;
        pular.name = "pular";
        pular.tracks.push_back(trsTrack(AnimTarget::TicRot, 0.8f));
        anim.clips.push_back(std::move(correr));
        anim.clips.push_back(std::move(pular));
    }
    EXPECT(writeGm(storage, "assets/anim.gm", anim));

    // um DECOY criado ANTES do alvo (a mutação M-Ib — o attach ao 1.º TIC
    // da cena em vez do handle pedido — tem de VERMELHEAR neste pin)
    const Handle hOutro = scene.create("Outro");
    // o TIC alvo SEM AnimationPlayer (o attach CRIA — o «nasce se faltar»)
    const Handle hBoneco = scene.create("Boneco");
    scene.get(hBoneco)->addComponent<Transform3D>();
    EXPECT(scene.get(hBoneco)->getComponent<AnimationPlayer>() == nullptr);

    Handle selected = hBoneco;
    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    host.storage = []() -> ProjectStorage* { return g_storage1216; };
    bridge::install(host);

    const std::string cmd1 =
        "{\"op\":\"animAttachGm\",\"handle\":" +
        std::to_string(rawOf(hBoneco)) +
        ",\"gm\":\"assets/anim.gm\",\"reqId\":4216}";
    EXPECT(bridge::enqueueCommand(cmd1.data(), cmd1.size()));
    bridge::frameTick(0.1f);

    // o ECO pela fila fsResults (o requestFs da UI espera por ELE)
    const Json eco = fsReplyOf(4216);
    const char* err = nullptr;
    EXPECT_MSG(replyOk(eco, &err), "o eco não veio ok (%s)", err);
    EXPECT(replyNum(eco, "clips") == 2.0);
    EXPECT(replyNum(eco, "unmapped") == 0.0);

    // o TIC SELECIONADO ganhou o player COM os clips (o outro NÃO)
    AnimationPlayer* pl = scene.get(hBoneco)->getComponent<AnimationPlayer>();
    EXPECT(pl != nullptr);
    if (pl != nullptr) {
        EXPECT(pl->clips.size() == 2);
        EXPECT(pl->clips[0].name == "correr");
        EXPECT(pl->clips[1].name == "pular");
        EXPECT(pl->clips[1].duration() > 0.79f &&
               pl->clips[1].duration() < 0.81f);
    }
    EXPECT(scene.get(hOutro)->getComponent<AnimationPlayer>() == nullptr);

    // a cena ficou SUJA (o autosave vê o attach como edição)
    const std::string snap = bridge::snapshotCopy();
    EXPECT(snap.find("\"dirty\":true") != std::string::npos);

    // a linha do log (a Consola do editor lê o tail — o caminho de sempre)
    EXPECT(logHas1216("animAttachGm"));
    EXPECT(logHas1216("2 clip(s)"));

    bridge::shutdown();
    vv::elog::shutdown();
}

// ---------------------------------------------------------------------------
// PIN 2 — O RETARGET CONTA OS JOINTS SEM MAPA (o aviso honesto da F3
// viaja à UI: o eco diz QUANTOS; o engine.log diz os NOMES)
// ---------------------------------------------------------------------------
TEST(animimport1216_o_retarget_conta_os_joints_sem_mapa) {
    bridge::shutdown();
    rmrfLocal("test-animimport1216-logs");
    EXPECT(vv::elog::init("test-animimport1216-logs"));

    Scene scene;
    FakeStorage storage;
    g_storage1216 = &storage;
    // o .gm com tracks de joint «braco» (MAPEIA) e «perna» (NÃO mapeia)
    GAnimFile anim;
    {
        AnimClip danca;
        danca.name = "danca";
        danca.tracks.push_back(jointTrack("braco", 1.0f));
        danca.tracks.push_back(jointTrack("perna", 1.0f));
        anim.clips.push_back(std::move(danca));
    }
    EXPECT(writeGm(storage, "assets/danca.gm", anim));

    // o TIC com o esqueleto DELE (só «braco» — o retarget é POR NOME)
    const Handle hHeroi = scene.create("Heroi");
    Tic* t = scene.get(hHeroi);
    t->addComponent<Transform3D>();
    SkeletonComp* sk = t->addComponent<SkeletonComp>();
    {
        SkeletonComp::Joint braco;
        braco.name = "braco";
        sk->joints.push_back(braco);
    }
    EXPECT(sk->findJoint("perna") < 0);

    Handle selected = hHeroi;
    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    host.storage = []() -> ProjectStorage* { return g_storage1216; };
    bridge::install(host);

    const std::string cmd2 =
        "{\"op\":\"animAttachGm\",\"handle\":" +
        std::to_string(rawOf(hHeroi)) +
        ",\"gm\":\"assets/danca.gm\",\"reqId\":4217}";
    EXPECT(bridge::enqueueCommand(cmd2.data(), cmd2.size()));
    bridge::frameTick(0.1f);

    // o eco: 1 clip, 1 joint SEM correspondência (o toast da UI)
    const Json eco = fsReplyOf(4217);
    EXPECT(replyOk(eco));
    EXPECT(replyNum(eco, "clips") == 1.0);
    EXPECT(replyNum(eco, "unmapped") == 1.0);
    // o log diz o NOME (o aviso da F3 — nunca silêncio)
    EXPECT(logHas1216("perna"));
    EXPECT(logHas1216("sem mapa"));
    // o esqueleto do TIC NÃO foi substituído (o retarget é por nome, o
    // .gm não impõe o dele — o contrato da F3)
    SkeletonComp* skDepois = scene.get(hHeroi)->getComponent<SkeletonComp>();
    EXPECT(skDepois == sk);
    EXPECT(skDepois->joints.size() == 1);

    bridge::shutdown();
    vv::elog::shutdown();
}

// ---------------------------------------------------------------------------
// PIN 3 — AS RECUSAS HONESTAS (o handle torto, o ficheiro ausente, os
// bytes que não são .gm, o sem-clips e o RE-IMPORT duplicado — cada uma
// com a SUA mensagem, nunca silêncio nem mentira)
// ---------------------------------------------------------------------------
TEST(animimport1216_as_recusas_honestas) {
    bridge::shutdown();
    rmrfLocal("test-animimport1216-logs");
    EXPECT(vv::elog::init("test-animimport1216-logs"));

    Scene scene;
    FakeStorage storage;
    g_storage1216 = &storage;
    // o .gm BOM (para o re-import) + o LIXO + o SEM CLIPS (só esqueleto)
    GAnimFile anim;
    {
        AnimClip idle;
        idle.name = "idle";
        idle.tracks.push_back(trsTrack(AnimTarget::TicPos, 2.0f));
        anim.clips.push_back(std::move(idle));
    }
    EXPECT(writeGm(storage, "assets/bom.gm", anim));
    EXPECT(storage.writeBytes("assets/lixo.gm", "NAO_SOUM_GM", 12));
    {
        GAnimFile soEsqueleto;
        SkeletonComp::Joint j;
        j.name = "raiz";
        soEsqueleto.joints.push_back(j);
        EXPECT(writeGm(storage, "assets/semclips.gm", soEsqueleto));
    }

    const Handle h = scene.create("Alvo");
    scene.get(h)->addComponent<Transform3D>();
    Handle selected = h;
    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    host.storage = []() -> ProjectStorage* { return g_storage1216; };
    bridge::install(host);

    const auto cmd = [&](const std::string& c) {
        EXPECT(bridge::enqueueCommand(c.data(), c.size()));
        bridge::frameTick(0.1f);
    };
    const std::string hs = std::to_string(rawOf(h));

    // 1 — o handle TORTO
    cmd("{\"op\":\"animAttachGm\",\"handle\":0,\"gm\":\"assets/bom.gm\","
        "\"reqId\":501}");
    {
        const Json r = fsReplyOf(501);
        EXPECT(!replyOk(r));
        const auto* e = r.find("err");
        EXPECT(e != nullptr && e->string.find("inválido") != std::string::npos);
    }
    // 2 — o ficheiro AUSENTE
    cmd("{\"op\":\"animAttachGm\",\"handle\":" + hs +
        ",\"gm\":\"assets/nao-existe.gm\",\"reqId\":502}");
    {
        const Json r = fsReplyOf(502);
        EXPECT(!replyOk(r));
        const auto* e = r.find("err");
        EXPECT(e != nullptr &&
               e->string.find("não existe no projeto") != std::string::npos);
    }
    // 3 — os bytes que NÃO são .gm
    cmd("{\"op\":\"animAttachGm\",\"handle\":" + hs +
        ",\"gm\":\"assets/lixo.gm\",\"reqId\":503}");
    {
        const Json r = fsReplyOf(503);
        EXPECT(!replyOk(r));
        const auto* e = r.find("err");
        EXPECT(e != nullptr &&
               e->string.find("não é uma animação válida") != std::string::npos);
    }
    // 4 — o .gm SEM clips utilizáveis (só esqueleto)
    cmd("{\"op\":\"animAttachGm\",\"handle\":" + hs +
        ",\"gm\":\"assets/semclips.gm\",\"reqId\":504}");
    {
        const Json r = fsReplyOf(504);
        EXPECT(!replyOk(r));
        const auto* e = r.find("err");
        EXPECT(e != nullptr &&
               e->string.find("clips utilizáveis") != std::string::npos);
    }
    // 5 — o IMPORT que FUNCIONA…
    cmd("{\"op\":\"animAttachGm\",\"handle\":" + hs +
        ",\"gm\":\"assets/bom.gm\",\"reqId\":505}");
    {
        const Json r = fsReplyOf(505);
        EXPECT(replyOk(r));
        EXPECT(replyNum(r, "clips") == 1.0);
    }
    // …e o RE-IMPORT: a guarda de duplicados da F3 diz O QUE aconteceu
    // (nunca um «sem clips» mentiroso ao dono que importa duas vezes)
    cmd("{\"op\":\"animAttachGm\",\"handle\":" + hs +
        ",\"gm\":\"assets/bom.gm\",\"reqId\":506}");
    {
        const Json r = fsReplyOf(506);
        EXPECT(!replyOk(r));
        const auto* e = r.find("err");
        EXPECT(e != nullptr &&
               e->string.find("duplicados") != std::string::npos);
    }
    // e o TIC ficou com UM clip (a guarda FUNCIONOU de verdade)
    const AnimationPlayer* pl = scene.get(h)->getComponent<AnimationPlayer>();
    EXPECT(pl != nullptr && pl->clips.size() == 1);

    bridge::shutdown();
    vv::elog::shutdown();
}

// ---------------------------------------------------------------------------
// PIN 4 — O CLIP APARECE NA PORTA DA TIMELINE: o snapshot "animation"
// publica os clips importados (a lista «Clips (N) ▾» da UI lê EXATAMENTE
// este sítio — nome + duração)
// ---------------------------------------------------------------------------
TEST(animimport1216_o_clip_aparece_na_porta_da_timeline) {
    bridge::shutdown();
    rmrfLocal("test-animimport1216-logs");
    EXPECT(vv::elog::init("test-animimport1216-logs"));

    Scene scene;
    FakeStorage storage;
    g_storage1216 = &storage;
    GAnimFile anim;
    {
        AnimClip correr;
        correr.name = "correr";
        correr.tracks.push_back(trsTrack(AnimTarget::TicPos, 1.5f));
        anim.clips.push_back(std::move(correr));
    }
    EXPECT(writeGm(storage, "assets/anim.gm", anim));

    const Handle h = scene.create("Atleta");
    scene.get(h)->addComponent<Transform3D>();
    Handle selected = h;
    bridge::Host host;
    host.scene = &scene;
    host.selected = &selected;
    host.storage = []() -> ProjectStorage* { return g_storage1216; };
    bridge::install(host);

    // ANTES: o snapshot de animação não tem o clip
    bridge::frameTick(0.1f);
    EXPECT(bridge::snapshotCopy().find("\"correr\"") == std::string::npos);

    const std::string cmd4 =
        "{\"op\":\"animAttachGm\",\"handle\":" +
        std::to_string(rawOf(h)) +
        ",\"gm\":\"assets/anim.gm\",\"reqId\":4218}";
    EXPECT(bridge::enqueueCommand(cmd4.data(), cmd4.size()));
    bridge::frameTick(0.1f);

    // DEPOIS: o clip publicado COM o nome e a duração (a porta da UI)
    const std::string snap = bridge::snapshotCopy();
    EXPECT(snap.find("\"correr\"") != std::string::npos);
    EXPECT(snap.find("\"animation\"") != std::string::npos);
    // a duração também viaja (o «1.5 s» da lista de clips)
    EXPECT(snap.find("1.5") != std::string::npos);

    bridge::shutdown();
    vv::elog::shutdown();
}
