// tests/test_animimport.cpp — F3 (ANIM-IMPORT): ANIMAÇÃO SEPARADA +
// RETARGETING BÁSICO.
//
// A spec da F3 (o plano do dono): o .glb/.gltf SEM malhas deixa de ser
// recusado — os clips entram sozinhos (assets/<stem>.gm) e aplicam-se POR
// NOME de joint ao esqueleto DO TIC SELECIONADO (o retargeting básico);
// joints sem correspondência AVISAM (nunca silêncio).
//
// Os pins:
//   1. f3_glb_sozinho_importa_clips_gm      — o caminho de PRODUÇÃO
//      (convert::importFile + FsStorage real) importa o GLB só-animações:
//      o .gm sai com os clips (tracks de JOINT por nome) + o esqueleto.
//   2. f3_glb_vazio_recusa_honesta          — sem malhas E sem animações:
//      a recusa continua (a mensagem NOMEIA o que falta).
//   3. f3_retarget_por_nome_ao_esqueleto    — o RETARGET: o .gm entra num
//      TIC com UM OUTRO esqueleto (outra ORDEM + joint extra) — os tracks
//      aplicam POR NOME (o "braco" do TIC move, o extra não); nada fica
//      sem alvo.
//   4. f3_retarget_joints_por_mapear_avisa  — o clip traz um joint que o
//      esqueleto do TIC NÃO tem: o attach CONTA e LOGA o aviso honesto
//      (o nome no log; a contagem no out-param).
//   5. f3_gm_sem_esqueleto_avisa            — o .gm aplicado a um TIC sem
//      esqueleto: os clips entram, o aviso diz o que fica dormente.
//
// Fixtures construídas em código (o padrão do test_gltfanim): buffer binário
// com times/values, JSON com offsets reais, container GLB com chunks
// JSON+BIN — aqui SEM malhas (só nós nomeados + skin + animação).
#include "TestFramework.h"

#include "assets/AssetConverter.h"
#include "assets/GltfAnim.h"
#include "assets/GltfImporter.h"
#include "components/AnimationPlayer.h"
#include "components/SkeletonComp.h"
#include "components/Transform3D.h"
#include "core/FsStorage.h"
#include "core/Scene.h"
#include "assets/GOwnFormats.h"
#include "platform/EngineLog.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace vv;
using test::nearEqF;

namespace {

bool mkDir(const std::string& p) {
    return ::mkdir(p.c_str(), 0755) == 0 || errno == EEXIST;
}

bool rmRf(const std::string& path) {
    std::string cmd = "rm -rf '";
    cmd += path;
    cmd += "'";
    return std::system(cmd.c_str()) == 0;
}

bool fileHas(const std::string& path, const char* needle) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        return false;
    }
    std::string data;
    char buf[4096];
    size_t r = 0;
    while ((r = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        data.append(buf, r);
    }
    std::fclose(f);
    return data.find(needle) != std::string::npos;
}

void pushF32(std::vector<u8>& b, f32 v) {
    u8 tmp[4];
    std::memcpy(tmp, &v, 4);
    b.insert(b.end(), tmp, tmp + 4);
}

void pushU32(std::vector<u8>& b, u32 v) {
    u8 tmp[4];
    std::memcpy(tmp, &v, 4);
    b.insert(b.end(), tmp, tmp + 4);
}

// o container GLB de sempre (chunkLength INCLUI o padding — a convenção da
// casa, ver test_gltfanim)
std::vector<u8> glbContainer(const std::string& json,
                              const std::vector<u8>& bin) {
    std::string jsonP = json;
    while (jsonP.size() % 4 != 0) {
        jsonP += ' ';
    }
    std::vector<u8> binP = bin;
    while (binP.size() % 4 != 0) {
        binP.push_back(0);
    }
    std::vector<u8> glb;
    pushU32(glb, 0x46546C67);   // 'glTF'
    pushU32(glb, 2);
    const u32 total = 12 + 8 + static_cast<u32>(jsonP.size()) + 8 +
                      static_cast<u32>(binP.size());
    pushU32(glb, total);
    pushU32(glb, static_cast<u32>(jsonP.size()));
    pushU32(glb, 0x4E4F534A);   // 'JSON'
    glb.insert(glb.end(), jsonP.begin(), jsonP.end());
    pushU32(glb, static_cast<u32>(binP.size()));
    pushU32(glb, 0x004E4942);   // 'BIN'
    glb.insert(glb.end(), binP.begin(), binP.end());
    return glb;
}

// o GLB SÓ-ANIMAÇÕES (a F3 inteira num ficheiro): a raiz (nó 0) + 3 nós
// nomeados em cadeia (braco → antebraco → dedo), UMA skin sobre os 3 (o
// esqueleto nasce sem malha nenhuma) e UM clip "andar" com canais de
// translação nos 3 joints (a RAIZ não é joint — os canais dela seriam
// tracks do TIC; aqui são TODOS de joints, o caso do retarget).
// SEM meshes — o import de sempre RECUSAVA este ficheiro («glTF sem
// meshes»); a F3 deixa-o ENTRAR.
//   times: 0 s → 2 s
//   braco:      (0,0,0) → (3,0,0)
//   antebraco:  (0,0,0) → (0,2,0)
//   dedo:       (0,0,0) → (0,0,1)
std::vector<u8> animOnlyGlb() {
    std::vector<u8> bin;
    const u32 timesOff = static_cast<u32>(bin.size());
    pushF32(bin, 0.0f);
    pushF32(bin, 2.0f);
    const u32 bracoOff = static_cast<u32>(bin.size());
    pushF32(bin, 0.0f); pushF32(bin, 0.0f); pushF32(bin, 0.0f);
    pushF32(bin, 3.0f); pushF32(bin, 0.0f); pushF32(bin, 0.0f);
    const u32 anteOff = static_cast<u32>(bin.size());
    pushF32(bin, 0.0f); pushF32(bin, 0.0f); pushF32(bin, 0.0f);
    pushF32(bin, 0.0f); pushF32(bin, 2.0f); pushF32(bin, 0.0f);
    const u32 dedoOff = static_cast<u32>(bin.size());
    pushF32(bin, 0.0f); pushF32(bin, 0.0f); pushF32(bin, 0.0f);
    pushF32(bin, 0.0f); pushF32(bin, 0.0f); pushF32(bin, 1.0f);
    const u32 binLen = static_cast<u32>(bin.size());

    char j[2048];
    std::snprintf(j, sizeof(j),
        "{\"asset\":{\"version\":\"2.0\"},"
        "\"scene\":0,"
        "\"scenes\":[{\"nodes\":[0]}],"
        "\"nodes\":["
          "{\"name\":\"raiz\",\"children\":[1]},"
          "{\"name\":\"braco\",\"translation\":[0,0,0],\"children\":[2]},"
          "{\"name\":\"antebraco\",\"translation\":[1,0,0],\"children\":[3]},"
          "{\"name\":\"dedo\",\"translation\":[0,1,0]}"
        "],"
        "\"skins\":[{\"joints\":[1,2,3],\"skeleton\":0}],"
        "\"accessors\":["
          "{\"bufferView\":0,\"componentType\":5126,\"count\":2,"
          "\"type\":\"SCALAR\"},"
          "{\"bufferView\":1,\"componentType\":5126,\"count\":2,"
          "\"type\":\"VEC3\"},"
          "{\"bufferView\":2,\"componentType\":5126,\"count\":2,"
          "\"type\":\"VEC3\"},"
          "{\"bufferView\":3,\"componentType\":5126,\"count\":2,"
          "\"type\":\"VEC3\"}"
        "],"
        "\"bufferViews\":["
          "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":8},"
          "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":24},"
          "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":24},"
          "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":24}"
        "],"
        "\"buffers\":[{\"byteLength\":%u}],"
        "\"animations\":[{\"name\":\"andar\","
          "\"channels\":["
            "{\"sampler\":0,\"target\":{\"node\":1,\"path\":\"translation\"}},"
            "{\"sampler\":1,\"target\":{\"node\":2,\"path\":\"translation\"}},"
            "{\"sampler\":2,\"target\":{\"node\":3,\"path\":\"translation\"}}"
          "],"
          "\"samplers\":["
            "{\"input\":0,\"output\":1},"
            "{\"input\":0,\"output\":2},"
            "{\"input\":0,\"output\":3}"
          "]}]}",
        timesOff, bracoOff, anteOff, dedoOff, binLen);
    return glbContainer(std::string(j), bin);
}

// o GLB VAZIO de vez: cena sem nós, sem malhas, sem animações — a recusa
// honesta da F3 fica para ESTE (o ficheiro que nada traz)
std::vector<u8> emptyGlb() {
    const std::string json =
        "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,"
        "\"scenes\":[{\"nodes\":[]}]}";
    return glbContainer(json, {});
}

// lê o .gm do storage de produção (o caminho do editor)
bool readGm(FsStorage& st, const std::string& rel, GAnimFile& out) {
    std::vector<u8> bytes;
    if (!st.readBytes(rel, bytes) || bytes.empty()) {
        return false;
    }
    std::string err;
    return readGAnim(bytes.data(), bytes.size(), out, err);
}

} // namespace

// ---- 1 · O GLB SÓ-ANIMAÇÕES IMPORTA (o caminho de produção) ------------------

TEST(f3_glb_sozinho_importa_clips_gm) {
    const std::string dir = "/tmp/goni_f3_sozinho_" + std::to_string(::getpid());
    rmRf(dir);
    ASSERT(mkDir(dir));
    elog::init((dir + "/logs").c_str());
    const std::string src = dir + "/andar.glb";
    {
        const std::vector<u8> glb = animOnlyGlb();
        FILE* f = std::fopen(src.c_str(), "wb");
        ASSERT(f != nullptr);
        std::fwrite(glb.data(), 1, glb.size(), f);
        std::fclose(f);
    }
    FsStorage st((dir + "/proj").c_str());
    convert::Output out;
    convert::Stats stats;
    std::string err;
    const bool ok = convert::importFile(src, "andar.glb", st, nullptr, out,
                                        stats, err, nullptr, nullptr);
    if (!ok) {
        std::printf("  [f3] err=%s\n", err.c_str());
        std::fflush(stdout);
    }
    EXPECT(ok);   // a recusa «glTF sem meshes» MORREU (a F3)
    // o produto é o .gm — SEM malhas, SEM texturas
    EXPECT(out.meshes.empty());
    EXPECT(out.textures.empty());
    EXPECT(out.anim == "assets/andar.gm");
    EXPECT(stats.clips == 1);
    EXPECT(stats.joints == 3);
    // o log honesto do caminho só-animações
    EXPECT(fileHas(dir + "/logs/engine.log", "SEM MALHAS"));
    // o .gm relê com os clips (tracks de JOINT POR NOME) + o esqueleto
    GAnimFile anim;
    ASSERT(readGm(st, out.anim, anim));
    ASSERT(anim.clips.size() == 1);
    EXPECT(anim.clips[0].name == "andar");
    ASSERT(anim.clips[0].tracks.size() == 3);
    EXPECT(anim.clips[0].tracks[0].target == AnimTarget::JointPos);
    EXPECT(anim.clips[0].tracks[0].element == "braco");
    EXPECT(anim.clips[0].tracks[1].element == "antebraco");
    EXPECT(anim.clips[0].tracks[2].element == "dedo");
    // o esqueleto da skin entrou no .gm (a ordem pais-primeiro)
    ASSERT(anim.joints.size() == 3);
    EXPECT(anim.joints[0].name == "braco");
    EXPECT(anim.joints[1].name == "antebraco");
    EXPECT(anim.joints[2].name == "dedo");
    elog::shutdown();
    rmRf(dir);
}

// ---- 2 · O GLB VAZIO CONTINUA RECUSADO (a mensagem NOMEIA o que falta) -------

TEST(f3_glb_vazio_recusa_honesta) {
    const std::string dir = "/tmp/goni_f3_vazio_" + std::to_string(::getpid());
    rmRf(dir);
    ASSERT(mkDir(dir));
    elog::init((dir + "/logs").c_str());
    const std::string src = dir + "/vazio.glb";
    {
        const std::vector<u8> glb = emptyGlb();
        FILE* f = std::fopen(src.c_str(), "wb");
        ASSERT(f != nullptr);
        std::fwrite(glb.data(), 1, glb.size(), f);
        std::fclose(f);
    }
    FsStorage st((dir + "/proj").c_str());
    convert::Output out;
    convert::Stats stats;
    std::string err;
    const bool ok = convert::importFile(src, "vazio.glb", st, nullptr, out,
                                        stats, err, nullptr, nullptr);
    EXPECT(!ok);
    EXPECT(err.find("sem meshes nem animações") != std::string::npos);
    EXPECT(out.anim.empty());   // nada escreveu
    elog::shutdown();
    rmRf(dir);
}

// ---- 3 · O RETARGET POR NOME (o pin da F3) ------------------------------------

TEST(f3_retarget_por_nome_ao_esqueleto) {
    const std::string dir = "/tmp/goni_f3_retgt_" + std::to_string(::getpid());
    rmRf(dir);
    ASSERT(mkDir(dir));
    elog::init((dir + "/logs").c_str());
    const std::string src = dir + "/andar.glb";
    {
        const std::vector<u8> glb = animOnlyGlb();
        FILE* f = std::fopen(src.c_str(), "wb");
        ASSERT(f != nullptr);
        std::fwrite(glb.data(), 1, glb.size(), f);
        std::fclose(f);
    }
    FsStorage st((dir + "/proj").c_str());
    convert::Output out;
    convert::Stats stats;
    std::string err;
    ASSERT(convert::importFile(src, "andar.glb", st, nullptr, out, stats,
                               err, nullptr, nullptr));
    GAnimFile anim;
    ASSERT(readGm(st, out.anim, anim));

    // o TIC ALVO tem UM OUTRO esqueleto: OUTRA ORDEM (o "dedo" primeiro —
    // o índice no .gm seria ERRADO se o retarget fosse por índice) + um
    // joint EXTRA ("cabeca") que o clip não conhece
    Scene s;
    const Handle h = s.create("Robo");
    Tic* tic = s.get(h);
    tic->addComponent<Transform3D>();
    SkeletonComp* alvo = tic->addComponent<SkeletonComp>();
    ASSERT(alvo != nullptr);
    {
        SkeletonComp::Joint j;
        j.name = "dedo";       // OUTRA ordem — o teste do POR NOME
        j.parent = -1;
        alvo->joints.push_back(j);
        j.name = "cabeca";    // o extra que o clip não mexe
        alvo->joints.push_back(j);
        j.name = "braco";
        j.parent = 0;
        alvo->joints.push_back(j);
        j.name = "antebraco";
        j.parent = 2;
        alvo->joints.push_back(j);
    }
    // o attach: o .gm NÃO substitui o esqueleto do TIC (a regra de sempre —
    // retarget, não overwrite) e os clips entram
    u32 unmapped = 99;
    const u32 nClips = attachGAnim(s, h, anim, &unmapped);
    EXPECT(nClips == 1);
    EXPECT(unmapped == 0);   // os 3 nomes todos mapeiam (outra ordem!)
    // o esqueleto do TIC continua o DELE (4 joints, o extra incluído)
    const SkeletonComp* sk = tic->getComponent<SkeletonComp>();
    ASSERT(sk != nullptr);
    EXPECT(sk->joints.size() == 4);
    EXPECT(sk->findJoint("cabeca") == 1);   // intacto — o extra é DELE

    // o APPLY: o clip anda e os joints mexem POR NOME (o "braco" do TIC
    // vai a (3,0,0) — o ÚLTIMO valor do canal; o "cabeca" NÃO mexe)
    AnimationPlayer* pl = tic->getComponent<AnimationPlayer>();
    ASSERT(pl != nullptr);
    ASSERT(pl->clips.size() == 1);
    pl->activeClip = 0;
    pl->time = 2.0f;   // o fim do clip (os últimos valores)
    pl->apply(s, h);
    const i32 iBraco = sk->findJoint("braco");
    ASSERT(iBraco == 2);
    EXPECT(nearEqF(sk->joints[static_cast<size_t>(iBraco)].pos.x, 3.0f));
    EXPECT(nearEqF(sk->joints[static_cast<size_t>(iBraco)].pos.y, 0.0f));
    const i32 iDedo = sk->findJoint("dedo");
    ASSERT(iDedo == 0);
    EXPECT(nearEqF(sk->joints[static_cast<size_t>(iDedo)].pos.z, 1.0f));
    // o "cabeca" fica no bind dele (o clip não o conhece — POR NOME)
    EXPECT(nearEqF(sk->joints[1].pos.x, 0.0f));
    // o log NÃO tem aviso de retarget (nada ficou sem alvo)
    EXPECT(!fileHas(dir + "/logs/engine.log", "RETARGET incompleto"));
    elog::shutdown();
    rmRf(dir);
}

// ---- 4 · O JOINT SEM CORRESPONDÊNCIA AVISA (nunca silêncio) -------------------

TEST(f3_retarget_joints_por_mapear_avisa) {
    const std::string dir = "/tmp/goni_f3_falta_" + std::to_string(::getpid());
    rmRf(dir);
    ASSERT(mkDir(dir));
    elog::init((dir + "/logs").c_str());
    // o .gm à mão (o roundtrip writeGAnim/readGAnim de sempre): um clip
    // com tracks de joint "braco" (EXISTE no alvo) e "ombro" (NÃO existe)
    GAnimFile anim;
    {
        AnimClip c;
        c.name = "mexe";
        AnimTrack tr;
        tr.target = AnimTarget::JointPos;
        tr.element = "braco";
        {
            AnimKey k;
            k.t = 0.0f;
            k.v[0] = 1.0f; k.v[1] = 0.0f; k.v[2] = 0.0f;
            tr.keys.push_back(k);
            k.t = 1.0f;
            k.v[0] = 2.0f;
            tr.keys.push_back(k);
        }
        c.tracks.push_back(tr);
        tr.element = "ombro";   // SEM correspondência no alvo
        tr.keys[0].v[0] = 5.0f;
        tr.keys[1].v[0] = 6.0f;
        c.tracks.push_back(tr);
        anim.clips.push_back(c);
        anim.joints.resize(2);   // o esqueleto do .gm (o attach não usa)
        anim.joints[0].name = "braco";
        anim.joints[1].name = "ombro";
    }
    std::vector<u8> bytes;
    std::string werr;
    ASSERT(writeGAnim(anim, bytes, werr));
    GAnimFile relido;
    std::string rerr;
    ASSERT(readGAnim(bytes.data(), bytes.size(), relido, rerr));

    Scene s;
    const Handle h = s.create("Robo");
    Tic* tic = s.get(h);
    tic->addComponent<Transform3D>();
    SkeletonComp* alvo = tic->addComponent<SkeletonComp>();
    ASSERT(alvo != nullptr);
    {
        SkeletonComp::Joint j;
        j.name = "braco";      // só ESTE existe no TIC
        alvo->joints.push_back(j);
    }
    u32 unmapped = 0;
    const u32 nClips = attachGAnim(s, h, relido, &unmapped);
    EXPECT(nClips == 1);        // o clip entra na mesma
    EXPECT(unmapped == 1);      // o "ombro" não mapeou — contado
    // o AVISO HONESTO no log: o nome do joint perdido vai lá
    EXPECT(fileHas(dir + "/logs/engine.log", "RETARGET incompleto"));
    EXPECT(fileHas(dir + "/logs/engine.log", "ombro"));
    EXPECT(fileHas(dir + "/logs/engine.log", "1 joint"));
    // o que MAPEOU continua vivo: o "braco" do TIC mexe
    AnimationPlayer* pl = tic->getComponent<AnimationPlayer>();
    ASSERT(pl != nullptr);
    pl->activeClip = 0;
    pl->time = 1.0f;
    pl->apply(s, h);
    const SkeletonComp* sk = tic->getComponent<SkeletonComp>();
    ASSERT(sk != nullptr);
    EXPECT(nearEqF(sk->joints[0].pos.x, 2.0f));   // o "braco" moveu
    elog::shutdown();
    rmRf(dir);
}

// ---- 5 · O .gm NUM TIC SEM ESQUELETO (o aviso do que fica dormente) -----------

TEST(f3_gm_sem_esqueleto_avisa) {
    const std::string dir = "/tmp/goni_f3_sem_" + std::to_string(::getpid());
    rmRf(dir);
    ASSERT(mkDir(dir));
    elog::init((dir + "/logs").c_str());
    GAnimFile anim;
    {
        AnimClip c;
        c.name = "so_joints";
        AnimTrack tr;
        tr.target = AnimTarget::JointPos;
        tr.element = "braco";
        AnimKey k;
        k.t = 0.0f;
        k.v[0] = 1.0f;
        tr.keys.push_back(k);
        c.tracks.push_back(tr);
        anim.clips.push_back(c);
    }
    Scene s;
    const Handle h = s.create("Bola");
    Tic* tic = s.get(h);
    tic->addComponent<Transform3D>();   // sem SkeletonComp
    u32 unmapped = 0;
    const u32 nClips = attachGAnim(s, h, anim, &unmapped);
    EXPECT(nClips == 1);        // os clips entram na mesma
    EXPECT(unmapped == 1);      // o joint fica SEM alvo — contado
    // o aviso honesto: o TIC SEM esqueleto está no log
    EXPECT(fileHas(dir + "/logs/engine.log", "SEM esqueleto"));
    EXPECT(fileHas(dir + "/logs/engine.log", "Bola"));
    elog::shutdown();
    rmRf(dir);
}
