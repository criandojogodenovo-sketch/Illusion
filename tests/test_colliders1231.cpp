// tests/test_colliders1231.cpp — 1.2.31: OS COLISORES VISÍVEIS (B1) + A
// ANIMAÇÃO POR CANAIS (B2).
//
// B1 (o pedido do dono): «desenha no viewport do editor o contorno
// (wireframe) de cada componente Collider (todos os formatos),
// respeitando offset, tamanho, rotação e transformações do pai. Cores
// diferentes para sólido e trigger. O colisor do TIC selecionado
// destaca-se». Os pins do collect PURO (GL-free — o draw é a ligação):
//   · a CONTAGEM por formato (caixa 12 · OBB 12 · esfera 72 · cápsula 52);
//   · as CORES sólido≠trigger≠destaque (os tokens do Theme, gate R-030);
//   · o DESTAQUE do selecionado (a cor + o traço ×1.6);
//   · O PAI (o world compõe parentWorld ∘ TRS — a criança SEGUE o pai);
//   · o OFFSET/ROTAÇÃO/TAMANHO do shape (center/rot/halfExtents vivem
//     nos segmentos projetados);
//   · o INSPECTOR à hora (meio halfExtents → a caixa projetada ENCOLHE
//     no MESMO frame — o gizmo lê o componente VIVO);
//   · TIC invisível/inativo → ZERO segmentos (o contrato dos passes);
//   · o clipLine (a fonte única 1.2.31 — o mesmo recorte do LightGizmo).
//
// B2 (o pedido do dono): «o keyframe passa a ser POR CANAL (Posição,
// Rotação, Escala)… ao gravar, o dono escolhe quais canais gravar
// (P/R/E)… a interpolação é por canal. Animações antigas (3 canais
// juntos) continuam a funcionar e a tocar igual (migração com teste)».
// Os pins do MOTOR (o botão «Gravar» da UI usa ESTE contrato — os
// addKey são POR ALVO desde a F4):
//   · GRAVAR SÓ POSIÇÃO não mexe Rotação/Escala (o apply por track);
//   · O CAMINHO DA BRIDGE: addKey cria a pista POR ALVO e ATUALIZA a
//     chave no mesmo tempo (o «Gravar chave» ao cursor);
//   · A MIGRAÇÃO/COMPAT: um clip ANTIGO (os 3 canais com chaves nos
//     MESMOS tempos) toca IGUAL — as poses em 5 instantes são as
//     esperadas (a interpolação por canal desde a 0.8.0, intocada);
//   · O REQUISITO da ordem: AnimationPlayer/mistura/transições não
//     regrediram (o apply BLEND segue byte a byte num clip de 2 canais).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.31.md):
//   M-B1 — o colorOf devolve sempre o sólido → PIN das cores vermelho
//          (collider1231_cores_solido_trigger_destaque).
//   M-B2 — o collect ignora o `world` do TIC (usa o TRS local) → PIN do
//          pai vermelho (collider1231_o_pai_arrasta_o_colisor_do_filho
//          — a criança descola do pai).
//   M-B3 — o addKey volta a criar os 3 tracks (P+R+E) num só comando →
//          o pin 1.2.10 animation_bridge_addkey_so_no_canal_escolhido
//          (tracks.size()==1) e o edits_selected_tic («A faixa já
//          existe») VERMELHOS; a FASE 1.2.31 («SÓ UMA pista») idem.
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "components/AnimationPlayer.h"
#include "components/Collider.h"
#include "components/Transform3D.h"
#include "core/Scene.h"
#include "core/TransformSystem.h"
#include "math/Math.h"
#include "ui/ColliderGizmo.h"
#include "ui/Gizmo.h"

using namespace vv;

namespace {
bool nearEqF(f32 a, f32 b, f32 eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}
// a vp de editor (a câmara de sempre dos pins: 60°, olho em +Z)
Mat4 editorVp(f32 aspect = 1.0f) {
    return Mat4::mul(
        Mat4::perspective(60.0f * 3.14159265f / 180.0f, aspect, 0.1f,
                          100.0f),
        Mat4::lookAt(Vec3{0.0f, 0.0f, 8.0f}, Vec3{0.0f, 0.0f, 0.0f},
                     Vec3{0.0f, 1.0f, 0.0f}));
}
// a bounding box X dos segmentos (o «tamanho» projetado)
void boundsX(const std::vector<collidergizmo::Segment>& segs,
             f32& outMin, f32& outMax) {
    outMin = 1e9f; outMax = -1e9f;
    for (const auto& s : segs) {
        outMin = std::fmin(outMin, std::fmin(s.ax, s.bx));
        outMax = std::fmax(outMax, std::fmax(s.ax, s.bx));
    }
}

// 1.2.31: o ATTACH PELA BRIDGE nasce com a CAIXA default (o lambda do
// REGISTO no ComponentStore — o pin da FASE 1.2.31 do c33_virtual
// aferra ESSE caminho); quem cria DIRETO (os pins) traz as formas
// PRÓPRIAS pelo add-with-init — o contrato R-078 da 1.2.13 segue: um
// Collider nascido vazio publica SÓ «nshapes» (a condição de
// visibilidade da tabela, pinada no test_reflexao1213)
ColliderComp* addCollider(Tic* t, ColliderComp::Shape a) {
    ColliderComp cc;
    cc.shapes.push_back(a);
    return t->addComponent<ColliderComp>(cc);
}
ColliderComp* addCollider(Tic* t, ColliderComp::Shape a,
                           ColliderComp::Shape b) {
    ColliderComp cc;
    cc.shapes.push_back(a);
    cc.shapes.push_back(b);
    return t->addComponent<ColliderComp>(cc);
}
} // namespace

// ---------------------------------------------------------------------------
// B1 · PIN 1 — A CONTAGEM POR FORMATO (a caixa 12 · a esfera 72 · a
// cápsula 52 · o OBB 12 — os números do relatório nascem AQUI)
// ---------------------------------------------------------------------------
TEST(collider1231_contagem_por_formato) {
    Scene s;
    const char* nomes[4] = {"Caixa", "OBB", "Esfera", "Capsula"};
    const ColliderComp::Form formas[4] = {
        ColliderComp::Form::Box, ColliderComp::Form::OBB,
        ColliderComp::Form::Sphere, ColliderComp::Form::Capsule};
    const u32 esperado[4] = {collidergizmo::boxSegmentCount(),
                             collidergizmo::boxSegmentCount(),
                             collidergizmo::sphereSegmentCount(),
                             collidergizmo::capsuleSegmentCount()};
    for (int k = 0; k < 4; ++k) {
        const Handle h = s.create(nomes[k]);
        Tic* t = s.get(h);
        t->active = true;
        t->visible = true;
        Transform3D* tr = t->addComponent<Transform3D>();
        tr->updateWorld();
        ColliderComp::Shape sh;
        sh.form = formas[k];
        addCollider(t, sh);
    }
    const Mat4 vp = editorVp();
    const UiRect rect{0.0f, 0.0f, 512.0f, 512.0f};
    // os 4 NUMA cena: a SOMA dos 4 formatos (o colecta é a cena inteira)
    {
        std::vector<collidergizmo::Segment> segs;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, segs);
        const u32 soma = esperado[0] + esperado[1] + esperado[2] +
                         esperado[3];
        EXPECT(segs.size() == soma);
    }
    // a contagem POR TIC: cada um sozinho numa cena limpa
    for (int k = 0; k < 4; ++k) {
        Scene uma;
        const Handle h = uma.create(nomes[k]);
        Tic* t = uma.get(h);
        t->active = true;
        t->visible = true;
        Transform3D* tr = t->addComponent<Transform3D>();
        tr->updateWorld();
        ColliderComp::Shape sh;
        sh.form = formas[k];
        addCollider(t, sh);
        std::vector<collidergizmo::Segment> segs;
        collidergizmo::collect(uma, Handle::invalid(), vp, rect, segs);
        EXPECT_MSG(segs.size() == esperado[k],
                   "o TIC %s devia projetar %u segmentos — saíram %u",
                   nomes[k], static_cast<unsigned>(esperado[k]),
                   static_cast<unsigned>(segs.size()));
    }
    // MÚLTIPLOS shapes NUM componente (o «vários por TIC» do Collider.h):
    // caixa + esfera = 12 + 72
    {
        Scene uma;
        const Handle h = uma.create("Duo");
        Tic* t = uma.get(h);
        t->active = true;
        t->visible = true;
        t->addComponent<Transform3D>()->updateWorld();
        ColliderComp::Shape a;
        a.form = ColliderComp::Form::Box;
        ColliderComp::Shape b;
        b.form = ColliderComp::Form::Sphere;
        addCollider(t, a, b);
        std::vector<collidergizmo::Segment> segs;
        collidergizmo::collect(uma, Handle::invalid(), vp, rect, segs);
        EXPECT(segs.size() ==
               collidergizmo::boxSegmentCount() +
                   collidergizmo::sphereSegmentCount());
    }
}

// ---------------------------------------------------------------------------
// B1 · PIN 2 — AS CORES: sólido ≠ trigger ≠ destaque (os tokens Theme)
// ---------------------------------------------------------------------------
TEST(collider1231_cores_solido_trigger_destaque) {
    Scene s;
    const Handle hSol = s.create("Solida");
    const Handle hTrg = s.create("Trigger");
    for (const Handle h : {hSol, hTrg}) {
        Tic* t = s.get(h);
        t->active = true;
        t->visible = true;
        t->addComponent<Transform3D>()->updateWorld();
        ColliderComp::Shape sh;
        sh.form = ColliderComp::Form::Box;
        sh.trigger = (h.index == hTrg.index);
        addCollider(t, sh);
    }
    const Mat4 vp = editorVp();
    const UiRect rect{0.0f, 0.0f, 512.0f, 512.0f};
    // SEM seleção: o sólido na cor sólido, o trigger na cor trigger
    {
        std::vector<collidergizmo::Segment> segs;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, segs);
        EXPECT(segs.size() == 2u * collidergizmo::boxSegmentCount());
        int nSol = 0, nTrg = 0;
        for (const auto& g : segs) {
            const bool eSol =
                std::memcmp(g.color, theme::kTheme.colliderSolid,
                            sizeof(f32) * 4) == 0;
            const bool eTrg =
                std::memcmp(g.color, theme::kTheme.colliderTrigger,
                            sizeof(f32) * 4) == 0;
            EXPECT(eSol != eTrg);   // uma das duas, sempre
            if (eSol) ++nSol;
            if (eTrg) ++nTrg;
            EXPECT(!g.selected);
            EXPECT(g.trigger == eTrg);
        }
        EXPECT(nSol == static_cast<int>(collidergizmo::boxSegmentCount()));
        EXPECT(nTrg == static_cast<int>(collidergizmo::boxSegmentCount()));
    }
    // COM seleção: o TIC do trigger destaca-se (cor de destaque + traço
    // ×1.6; o sólido fica na cor de sempre)
    {
        std::vector<collidergizmo::Segment> segs;
        collidergizmo::collect(s, hTrg, vp, rect, segs);
        int nSel = 0, nTrg = 0, nSol = 0;
        const f32 strokeBase = collidergizmo::strokeOf(false);
        for (const auto& g : segs) {
            const bool eSel =
                std::memcmp(g.color, theme::kTheme.colliderSelected,
                            sizeof(f32) * 4) == 0;
            if (eSel) {
                ++nSel;
                EXPECT(g.selected);
                EXPECT(nearEqF(g.stroke, strokeBase * 1.6f));
            } else if (std::memcmp(g.color, theme::kTheme.colliderTrigger,
                                   sizeof(f32) * 4) == 0) {
                ++nTrg;
            } else {
                ++nSol;
            }
        }
        EXPECT(nSel == static_cast<int>(collidergizmo::boxSegmentCount()));
        EXPECT(nTrg == 0);   // o trigger SELECIONADO vira destaque
        EXPECT(nSol == static_cast<int>(collidergizmo::boxSegmentCount()));
    }
    // as TRÊS cores são DIFERENTES entre si (o dono distingue no ecrã)
    EXPECT(std::memcmp(theme::kTheme.colliderSolid,
                       theme::kTheme.colliderTrigger,
                       sizeof(f32) * 3) != 0);
    EXPECT(std::memcmp(theme::kTheme.colliderTrigger,
                       theme::kTheme.colliderSelected,
                       sizeof(f32) * 3) != 0);
}

// ---------------------------------------------------------------------------
// B1 · PIN 3 — O PAI: o world do filho compõe o parentWorld (a criança
// SEGUE o pai — world = parentWorld ∘ TRS, a fonte única 0.12-V)
// ---------------------------------------------------------------------------
TEST(collider1231_o_pai_arrasta_o_colisor_do_filho) {
    Scene s;
    const Handle hPai = s.create("Pai");
    Tic* pai = s.get(hPai);
    pai->active = true;
    pai->visible = true;
    Transform3D* trPai = pai->addComponent<Transform3D>();
    trPai->pos = Vec3{0.0f, 0.0f, 0.0f};
    trPai->updateWorld();
    const Handle hFilho = s.create("Filho");
    Tic* filho = s.get(hFilho);
    filho->active = true;
    filho->visible = true;
    filho->parent = static_cast<i32>(hPai.index);
    Transform3D* trF = filho->addComponent<Transform3D>();
    trF->pos = Vec3{0.0f, 0.0f, 0.0f};
    trF->updateWorld();
    TransformSystem::composeWorld(*trF, &trPai->world);
    ColliderComp::Shape sh;
    sh.form = ColliderComp::Form::Box;
    sh.halfExtents = Vec3{0.5f, 0.5f, 0.5f};
    addCollider(filho, sh);
    const Mat4 vp = editorVp();
    const UiRect rect{0.0f, 0.0f, 512.0f, 512.0f};
    f32 min1 = 0, max1 = 0, min2 = 0, max2 = 0;
    {
        std::vector<collidergizmo::Segment> segs;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, segs);
        EXPECT(segs.size() == collidergizmo::boxSegmentCount());
        boundsX(segs, min1, max1);
    }
    // o PAI desloca-se 3 unidades em X → o colisor do FILHO acompanha
    trPai->pos = Vec3{3.0f, 0.0f, 0.0f};
    trPai->updateWorld();
    TransformSystem::composeWorld(*trF, &trPai->world);
    {
        std::vector<collidergizmo::Segment> segs;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, segs);
        EXPECT(segs.size() == collidergizmo::boxSegmentCount());
        boundsX(segs, min2, max2);
    }
    EXPECT(min2 > min1 + 10.0f);
    EXPECT(max2 > max1 + 10.0f);
    // o tamanho PROJETADO: a caixa OFF-AXIS (o pai em +3, o olho no
    // centro) vê a FACE lateral — a largura cresce um pouco pela
    // perspectiva (medido: 59→77px); aferra-se a BANDA (não o valor —
    // o invariante é «continua uma caixa da mesma ordem», nunca um
    // ponto exato dependente do fov)
    const f32 largura1 = max1 - min1;
    const f32 largura2 = max2 - min2;
    EXPECT(largura2 > largura1 * 0.9f && largura2 < largura1 * 2.0f);
}

// ---------------------------------------------------------------------------
// B1 · PIN 4 — OFFSET/ROTAÇÃO/TAMANHO do shape + o INSPECTOR à hora
// ---------------------------------------------------------------------------
TEST(collider1231_offset_rotacao_tamanho_e_o_inspector_a_hora) {
    const Mat4 vp = editorVp();
    const UiRect rect{0.0f, 0.0f, 512.0f, 512.0f};
    // O TAMANHO: halfExtents dobrados → a caixa projetada DOBRA
    {
        Scene s;
        const Handle h = s.create("Cresce");
        Tic* t = s.get(h);
        t->active = true;
        t->visible = true;
        Transform3D* tr = t->addComponent<Transform3D>();
        tr->updateWorld();
        ColliderComp::Shape sh;
        sh.form = ColliderComp::Form::Box;
        sh.halfExtents = Vec3{0.5f, 0.5f, 0.1f};
        ColliderComp* cc = addCollider(t, sh);
        f32 min1 = 0, max1 = 0, min2 = 0, max2 = 0;
        std::vector<collidergizmo::Segment> a;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, a);
        boundsX(a, min1, max1);
        // o INSPECTOR edita (o MESMO caminho da tabela ComponentProps —
        // o gizmo lê o componente VIVO no frame seguinte)
        cc->shapes[0].halfExtents = Vec3{1.0f, 1.0f, 0.1f};
        std::vector<collidergizmo::Segment> b;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, b);
        boundsX(b, min2, max2);
        EXPECT(b.size() == a.size());   // as 12 arestas seguem
        // o Z fica FIXO (0.1): o DOBRAR é só em X/Y — o rácio projetado
        // é ~2.0 LIMPO (com o Z a dobrar junto, a face frontal APROXIMA
        // -se e o rácio seria 2.14 — a perspectiva é honesta)
        EXPECT(nearEqF((max2 - min2) / (max1 - min1), 2.0f, 0.05f));
    }
    // O OFFSET: o center do shape desloca a caixa (sem tocar o TIC)
    {
        Scene s;
        const Handle h = s.create("Deslocada");
        Tic* t = s.get(h);
        t->active = true;
        t->visible = true;
        Transform3D* tr = t->addComponent<Transform3D>();
        tr->updateWorld();
        ColliderComp::Shape sh;
        sh.form = ColliderComp::Form::Box;
        sh.center = Vec3{1.5f, 0.0f, 0.0f};
        addCollider(t, sh);
        std::vector<collidergizmo::Segment> segs;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, segs);
        f32 min = 0, max = 0;
        boundsX(segs, min, max);
        // o centro do ecrã (256 com o rect 512): a caixa centrada em +1.5
        // do mundo projeta À DIREITA do centro
        EXPECT((min + max) * 0.5f > 256.0f + 20.0f);
    }
    // A ROTAÇÃO do OBB: 45° em Y muda a PROJEÇÃO (a caixa deitada é mais
    // LARGA em X do que a de frente)
    {
        Scene s;
        const Handle h = s.create("OBB");
        Tic* t = s.get(h);
        t->active = true;
        t->visible = true;
        Transform3D* tr = t->addComponent<Transform3D>();
        tr->updateWorld();
        ColliderComp::Shape sh;
        sh.form = ColliderComp::Form::OBB;
        // FINA em X, LONGA em Z: a rotação 45° em Y DEITA-A ao ecrã (a
        // projeção X cresce — rodar uma caixa larga torná-la-ia mais
        // ESTREITA, o contrário do pin)
        sh.halfExtents = Vec3{0.25f, 0.25f, 1.0f};
        ColliderComp* cc = addCollider(t, sh);
        f32 min1 = 0, max1 = 0;
        std::vector<collidergizmo::Segment> a;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, a);
        boundsX(a, min1, max1);
        cc->shapes[0].rot =
            Quat::axisAngle(Vec3{0.0f, 1.0f, 0.0f}, 0.78539816f);
        f32 min2 = 0, max2 = 0;
        std::vector<collidergizmo::Segment> b;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, b);
        boundsX(b, min2, max2);
        EXPECT(b.size() == a.size());
        EXPECT(max2 - min2 > (max1 - min1) * 1.2f);
    }
}

// ---------------------------------------------------------------------------
// B1 · PIN 5 — o TIC invisível/inativo NÃO desenha + o clipLine fonte única
// ---------------------------------------------------------------------------
TEST(collider1231_visibilidade_e_o_clipline) {
    const Mat4 vp = editorVp();
    const UiRect rect{0.0f, 0.0f, 512.0f, 512.0f};
    for (int caso = 0; caso < 2; ++caso) {
        Scene s;
        const Handle h = s.create("Some");
        Tic* t = s.get(h);
        t->active = (caso == 0);
        t->visible = (caso != 0);   // um dos dois sempre FALSE
        t->addComponent<Transform3D>()->updateWorld();
        addCollider(t, ColliderComp::Shape{});
        std::vector<collidergizmo::Segment> segs;
        collidergizmo::collect(s, Handle::invalid(), vp, rect, segs);
        EXPECT_MSG(segs.empty(), "o TIC %s não desenha o colisor",
                   caso == 0 ? "inativo" : "invisível");
    }
    // o clipLine (a FONTE ÚNICA 1.2.31 — o MESMO recorte do LightGizmo):
    // o segmento FORA do rect é cortado; o DENTRO passa inteiro
    {
        UiRect r{100.0f, 100.0f, 200.0f, 200.0f};
        f32 ax = 0.0f, ay = 150.0f, bx = 500.0f, by = 150.0f;
        EXPECT(gizmo::clipLine(ax, ay, bx, by, r, 0.0f));
        EXPECT(nearEqF(ax, 100.0f) && nearEqF(bx, 300.0f));
        f32 cx = 0.0f, cy = 0.0f, dx = 50.0f, dy = 50.0f;
        EXPECT(!gizmo::clipLine(cx, cy, dx, dy, r, 0.0f));
    }
}

// ---------------------------------------------------------------------------
// B2 · PIN 6 — GRAVAR SÓ POSIÇÃO não mexe Rotação/Escala (o contrato do
// botão «Gravar chave» — os tracks são POR ALVO)
// ---------------------------------------------------------------------------
TEST(anim1231_gravar_so_posicao_nao_mexe_rot_escala) {
    Scene s;
    const Handle h = s.create("Actor");
    Tic* t = s.get(h);
    t->active = true;
    t->visible = true;
    Transform3D* tr = t->addComponent<Transform3D>();
    tr->pos = Vec3{0.0f, 0.0f, 0.0f};
    tr->rot = Quat::identity();
    tr->scale = Vec3{1.0f, 1.0f, 1.0f};
    tr->updateWorld();
    AnimationPlayer* p = t->addComponent<AnimationPlayer>();
    AnimClip* clip = p->editClip();
    // O GRAVAR «só Posição» (o que o botão faz: addKey POR ALVO — só a
    // pista de Posição nasce)
    AnimTrack* tPos = p->addTrack(AnimTarget::TicPos, "");
    {
        AnimKey k0;
        k0.t = 0.0f;  k0.v[0] = 0.0f; k0.v[1] = 0.0f; k0.v[2] = 0.0f;
        tPos->keys.push_back(k0);
        AnimKey k1;
        k1.t = 2.0f;  k1.v[0] = 10.0f; k1.v[1] = 0.0f; k1.v[2] = 0.0f;
        tPos->keys.push_back(k1);
    }
    EXPECT(clip->tracks.size() == 1u);   // SÓ a Posição gravada
    // a reprodução: em t=1 a Posição está a meio E A ROTAÇÃO/ESCALA
    // FICAM NAS DO DONO (sem pista = sem escrita)
    p->playing = true;
    p->time = 1.0f;
    p->apply(s, h);
    EXPECT(nearEqF(tr->pos.x, 5.0f));
    EXPECT(nearEqF(tr->scale.x, 1.0f) && nearEqF(tr->scale.y, 1.0f));
    EXPECT(nearEqF(tr->rot.x, 0.0f) && nearEqF(tr->rot.w, 1.0f));
    // o MESMO clip com a Rotação gravada DEPOIS (a sessão de gravação
    // continua): as DUAS pistas coexistem e cada uma anima o SEU canal
    AnimTrack* tRot = p->addTrack(AnimTarget::TicRot, "");
    {
        AnimKey k0;
        k0.t = 0.0f;  k0.v[0] = 0.0f; k0.v[1] = 0.0f; k0.v[2] = 0.0f;
        tRot->keys.push_back(k0);
        AnimKey k1;
        k1.t = 2.0f;  k1.v[0] = 90.0f; k1.v[1] = 0.0f; k1.v[2] = 0.0f;
        tRot->keys.push_back(k1);
    }
    EXPECT(clip->tracks.size() == 2u);
    p->apply(s, h);
    EXPECT(nearEqF(tr->pos.x, 5.0f));            // a Posição segue DELA
    // a Rotação: o Transform3D guarda um QUAT — o euler GRAUS volta pelo
    // toEuler (o contrato da tabela: as chaves são GRAUS XYZ)
    f32 exR = 0.0f, eyR = 0.0f, ezR = 0.0f;
    Quat::toEuler(tr->rot, exR, eyR, ezR);
    EXPECT(nearEqF(exR * 57.2957795131f, 45.0f, 0.1f));
    EXPECT(nearEqF(tr->scale.x, 1.0f));          // a Escala segue SEM dono
}

// ---------------------------------------------------------------------------
// B2 · PIN 7 — A MIGRAÇÃO/COMPAT: o clip ANTIGO (3 canais juntos) toca
// IGUAL (as poses em 5 instantes — a interpolação por canal da 0.8.0,
// intocada pela 1.2.31)
// ---------------------------------------------------------------------------
TEST(anim1231_o_clip_antigo_toca_igual) {
    Scene s;
    const Handle h = s.create("Velho");
    Tic* t = s.get(h);
    t->active = true;
    t->visible = true;
    Transform3D* tr = t->addComponent<Transform3D>();
    AnimationPlayer* p = t->addComponent<AnimationPlayer>();
    AnimClip* clip = p->editClip();
    // o clip «de sempre»: OS TRÊS canais com chaves nos MESMOS tempos
    auto tres = [&](AnimTarget alvo, f32 v0, f32 v1) {
        AnimTrack* tk = p->addTrack(alvo, "");
        AnimKey a;
        a.t = 0.0f; a.v[0] = v0; a.v[1] = v0; a.v[2] = v0;
        tk->keys.push_back(a);
        AnimKey b;
        b.t = 2.0f; b.v[0] = v1; b.v[1] = v1; b.v[2] = v1;
        tk->keys.push_back(b);
    };
    tres(AnimTarget::TicPos, 0.0f, 4.0f);
    tres(AnimTarget::TicRot, 0.0f, 90.0f);
    tres(AnimTarget::TicScale, 1.0f, 3.0f);
    EXPECT(clip->tracks.size() == 3u);
    p->playing = true;
    // as poses esperadas (lerp linear por canal — o contrato da casa)
    for (int i = 0; i <= 4; ++i) {
        const f32 tt = static_cast<f32>(i) * 0.5f;
        p->time = tt;
        p->apply(s, h);
        const f32 u = tt / 2.0f;
        f32 ex = 0.0f, ey = 0.0f, ez = 0.0f;
        Quat::toEuler(tr->rot, ex, ey, ez);
        EXPECT(nearEqF(tr->pos.x, 4.0f * u));
        EXPECT(nearEqF(ex * 57.2957795131f, 90.0f * u, 0.1f));
        EXPECT(nearEqF(tr->scale.y, 1.0f + 2.0f * u));
    }
    // a MISTURA não regrediu (o requisito da ordem): blend 50/50 entre
    // o clip A (3 canais) e um clip B com OUTRA pose → o apply mistura
    // POR TRACK correspondente
    AnimClip clipB;
    clipB.name = "B";
    {
        AnimTrack tk;
        tk.target = AnimTarget::TicPos;
        AnimKey k;
        k.t = 0.0f; k.v[0] = 8.0f; k.v[1] = 0.0f; k.v[2] = 0.0f;
        tk.keys.push_back(k);
        clipB.tracks.push_back(tk);
    }
    p->clips.push_back(std::move(clipB));
    p->time = 1.0f;   // o relógio do ATIVO volta ao meio (o blend afere
                      // em t=1: A=2.0 · B=8.0 → 0.5·(2+8)=5.0)
    p->setBlend(1, 0.5f);
    p->blendTime = 1.0f;
    p->apply(s, h);
    // pos = 0.5·A(2.0 em t=1) + 0.5·B(8.0) = 5.0 (o blendKeys por track)
    EXPECT(nearEqF(tr->pos.x, 5.0f));
    // os tracks de R/E do clip A ficam A 1−w (sem correspondente em B:
    // o valor do ATIVO passa — o contrato documentado do crossfade)
    {
        f32 ex = 0.0f, ey = 0.0f, ez = 0.0f;
        Quat::toEuler(tr->rot, ex, ey, ez);
        EXPECT(nearEqF(ex * 57.2957795131f, 45.0f, 0.1f));
    }
}
