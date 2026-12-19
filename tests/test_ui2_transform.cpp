// tests/test_ui2_transform.cpp — ILLUSION UI 2.0 (FASE 3 — Transform System): testes.
//
// O motor de transformações afervado SEM renderer: a matemática das
// matrizes 2D (primitivos, composição, inversa, determinante), a
// transformação por componente (identidade, translação, rotações 90°/180°,
// escalas uniforme/não uniforme, pivô central/personalizado, combinada),
// a hierarquia (pai/filho, três níveis, composição das globais, conversões
// local/global e entre componentes), a invalidação de DESCENDENTES (o
// inverso da FASE 2), o cache sem alterações (contadores de recomposição
// a ZERO), a coexistência com os layouts Hug/Stretch (a geometria-base
// NUNCA se altera), os valores NaN/infinitos (sanidade determinística), a
// matriz não invertível, os registos órfãos varridos, o limite de
// profundidade — e medições de desempenho com árvores de 101/501/1001
// componentes. Tudo independente de OpenGL/Android/JNI (a suíte do host
// compila o ui2/ directamente; as FASES 1 e 2 seguem intactas nas suas
// entradas — a regressão delas corre nos próprios ficheiros ao lado).
#include "TestFramework.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <string>

#include "ui2/UID.h"
#include "ui2/UIDocument.h"
#include "ui2/UILayoutEngine.h"
#include "ui2/UILayoutTypes.h"
#include "ui2/UITransformEngine.h"
#include "ui2/UITransformTypes.h"

using vv::ui2::LayoutStyle;
using vv::ui2::Mat2D;
using vv::ui2::Quad;
using vv::ui2::Rect;
using vv::ui2::SizeMode;
using vv::ui2::Size;
using vv::ui2::TransformStyle;
using vv::ui2::UIComponent;
using vv::ui2::UID;
using vv::ui2::UIDocument;
using vv::ui2::UILayoutEngine;
using vv::ui2::UITransformEngine;
using vv::ui2::Vec2;

// ---------------------------------------------------------------------------
// helpers de afinação numérica (tolerância de floating point — a rotação
// de 90° em float traz ~1e-5 de erro nos cantos de um rect de 100: o 1e-3
// cobre com folga; os produtos de matriz usam o 1e-4)
// ---------------------------------------------------------------------------
static bool peq(float a, float b, float eps = 1e-3f) {
    float d = a - b;
    if (d < 0.f) d = -d;
    return d <= eps;
}

static bool veq(const Vec2& a, const Vec2& b, float eps = 1e-3f) {
    return peq(a.x, b.x, eps) && peq(a.y, b.y, eps);
}

/// matriz esperada: os 6 coeficientes.
static bool mq(const Mat2D& m, float a, float b, float c, float d,
               float tx, float ty, float eps = 1e-4f) {
    return peq(m.a, a, eps) && peq(m.b, b, eps) && peq(m.c, c, eps) &&
           peq(m.d, d, eps) && peq(m.tx, tx, eps) && peq(m.ty, ty, eps);
}

/// quad esperado: os 4 cantos.
static bool qe(const Quad& q, const Vec2& p0, const Vec2& p1, const Vec2& p2,
               const Vec2& p3, float eps = 1e-3f) {
    return veq(q.p[0], p0, eps) && veq(q.p[1], p1, eps) &&
           veq(q.p[2], p2, eps) && veq(q.p[3], p3, eps);
}

/// O estilo Fixed de layout: w×h na posição (x, y) do conteúdo do pai.
static LayoutStyle st_em(float w, float h, float x, float y) {
    LayoutStyle st;
    st.width_mode  = SizeMode::Fixed;
    st.height_mode = SizeMode::Fixed;
    st.fixed = {w, h};
    st.offsets.left = x;
    st.offsets.top  = y;
    return st;
}

/// A transformação IDENTIDADE (o defeito da casa).
static TransformStyle tr_identidade() { return TransformStyle{}; }

// ---------------------------------------------------------------------------
// o cenário canónico da FASE 3: a árvore 1280×720 com A (100×50 @ 200,100)
// e B (40×20, filho de A, offset (10,10) — rect absoluto (210,110))
// ---------------------------------------------------------------------------
struct Cenario {
    UIDocument doc{"cenario"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* raiz = nullptr;
    UIComponent* a = nullptr;
    UIComponent* b = nullptr;

    Cenario() {
        raiz = doc.add_root("painel", "raiz");
        ASSERT(raiz != nullptr);
        layout.set_style(doc, raiz->id(), st_em(1280.f, 720.f, 0.f, 0.f));
        a = doc.add_child(raiz->id(), "folha", "A");
        ASSERT(a != nullptr);
        layout.set_style(doc, a->id(), st_em(100.f, 50.f, 200.f, 100.f));
        b = doc.add_child(a->id(), "folha", "B");
        ASSERT(b != nullptr);
        layout.set_style(doc, b->id(), st_em(40.f, 20.f, 10.f, 10.f));
        ASSERT(layout.layout(doc));
        ASSERT(layout.rect_of(a->id()).pos.x == 200.f);
    }
};

/// a fórmula local escrita com os PRIMITIVOS públicos (a cadeia de
/// confiança: os primitivos são afervados com números à mão nos casos de
/// translação/rotação/escala; esta função repete a fórmula do motor para
/// afervar que o motor compõe EXACTAMENTE o que a documentação promete).
static Mat2D formula_manual(const Rect& rect, const Rect* rect_pai,
                            const TransformStyle& st) {
    const float lx = rect_pai ? (rect.pos.x - rect_pai->pos.x) : rect.pos.x;
    const float ly = rect_pai ? (rect.pos.y - rect_pai->pos.y) : rect.pos.y;
    const float pvx = st.pivot.x * rect.size.w;
    const float pvy = st.pivot.y * rect.size.h;
    const Mat2D t_sitio = Mat2D::translation(lx + pvx + st.position.x,
                                             ly + pvy + st.position.y);
    const Mat2D rot = Mat2D::rotation_deg(st.rotation_deg);
    const Mat2D esc = Mat2D::scaling(st.scale.x, st.scale.y);
    const Mat2D t_pivo = Mat2D::translation(-pvx, -pvy);
    return t_sitio * (rot * (esc * t_pivo));
}

// ---------------------------------------------------------------------------
// 0. os primitivos da Mat2D (a matemática de matriz pura, com números
// exactos — a base de toda a cadeia de confiança que se segue)
// ---------------------------------------------------------------------------
TEST(ui2_transform_primitivos_matriz) {
    const Mat2D I = Mat2D::identity();
    EXPECT(I.is_identity());
    EXPECT(I.is_finite());
    EXPECT(peq(I.det(), 1.f));
    EXPECT(I.invertible());

    // a translação
    const Mat2D T = Mat2D::translation(3.f, 5.f);
    EXPECT(veq(T.transform_point(Vec2{1.f, 1.f}), Vec2{4.f, 6.f}, 0.f));
    EXPECT(!T.is_identity());

    // a composição de translações soma os offsets
    const Mat2D T2 = Mat2D::translation(-10.f, 2.f);
    const Mat2D TS = T * T2;
    EXPECT(mq(TS, 1.f, 0.f, 0.f, 1.f, -7.f, 7.f, 0.f));

    // a rotação de 90° (graus positivos = horários com Y para baixo)
    const Mat2D R = Mat2D::rotation_deg(90.f);
    EXPECT(veq(R.transform_point(Vec2{1.f, 0.f}), Vec2{0.f, 1.f}));
    EXPECT(veq(R.transform_point(Vec2{0.f, 1.f}), Vec2{-1.f, 0.f}));
    EXPECT(peq(R.det(), 1.f, 1e-5f));

    // a rotação de 180° inverte
    const Mat2D R180 = Mat2D::rotation_deg(180.f);
    EXPECT(veq(R180.transform_point(Vec2{7.f, -3.f}), Vec2{-7.f, 3.f}));
    EXPECT(peq(R180.det(), 1.f, 1e-5f));

    // a escala
    const Mat2D S = Mat2D::scaling(2.f, -3.f);
    EXPECT(veq(S.transform_point(Vec2{4.f, 5.f}), Vec2{8.f, -15.f}, 0.f));
    EXPECT(peq(S.det(), -6.f, 0.f));

    // a identidade é o elemento neutro da composição
    const Mat2D M = (T * R) * S;
    const Mat2D MI = (M * I);
    EXPECT(mq(MI, M.a, M.b, M.c, M.d, M.tx, M.ty, 0.f));
    EXPECT(mq((I * M), M.a, M.b, M.c, M.d, M.tx, M.ty, 0.f));

    // composição aplica a da DIREITA primeiro: T·R aplica R e depois T
    const Mat2D TR = T * R;   // rodar primeiro, trasladar depois
    EXPECT(veq(TR.transform_point(Vec2{1.f, 0.f}), Vec2{3.f, 6.f}, 1e-5f));
    // R·T traslada primeiro e roda o resultado: (3+1,5+0)=(4,5)→(−5,4)
    const Mat2D RT = R * T;
    EXPECT(veq(RT.transform_point(Vec2{1.f, 0.f}), Vec2{-5.f, 4.f}, 1e-5f));
}

// ---------------------------------------------------------------------------
// 1. transformação identidade (o defeito: o quad COINCIDE com a geometria)
// ---------------------------------------------------------------------------
TEST(ui2_transform_identidade) {
    Cenario c;
    c.trans.set_transform(c.doc, c.a->id(), tr_identidade());
    c.trans.set_transform(c.doc, c.b->id(), tr_identidade());
    EXPECT(c.trans.update(c.doc, c.layout));

    // a local do A é a translação da posição relativa ao pai
    const Mat2D* ml = c.trans.find_local_matrix(c.a->id());
    ASSERT(ml != nullptr);
    EXPECT(mq(*ml, 1.f, 0.f, 0.f, 1.f, 200.f, 100.f, 0.f));
    EXPECT(!ml->is_identity());   // posiciona, não é a matriz nula

    // a global do A: a do B: as posições absolutas do layout
    EXPECT(mq(c.trans.global_matrix_of(c.a->id()),
              1.f, 0.f, 0.f, 1.f, 200.f, 100.f, 0.f));
    EXPECT(mq(c.trans.global_matrix_of(c.b->id()),
              1.f, 0.f, 0.f, 1.f, 210.f, 110.f, 0.f));

    // o quad de A coincide com o rect-base (os quatro cantos)
    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    EXPECT(qe(q, Vec2{200.f, 100.f}, Vec2{300.f, 100.f},
              Vec2{300.f, 150.f}, Vec2{200.f, 150.f}));

    // o quad da RAIZ coincide com o palco 1280×720
    Quad qr;
    ASSERT(c.trans.try_transformed_quad(c.raiz->id(), &qr));
    EXPECT(qe(qr, Vec2{0.f, 0.f}, Vec2{1280.f, 0.f},
              Vec2{1280.f, 720.f}, Vec2{0.f, 720.f}));

    // o contrato com o layout: o rect-base NÃO mudou
    const Rect ra = c.layout.rect_of(c.a->id());
    EXPECT(ra.pos.x == 200.f && ra.pos.y == 100.f);
    EXPECT(ra.size.w == 100.f && ra.size.h == 50.f);
}

// ---------------------------------------------------------------------------
// 2. translação (a posição visual ADICIONAL X/Y)
// ---------------------------------------------------------------------------
TEST(ui2_transform_translacao) {
    Cenario c;
    TransformStyle st;
    st.position = Vec2{30.f, -20.f};
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    EXPECT(mq(c.trans.local_matrix_of(c.a->id()),
              1.f, 0.f, 0.f, 1.f, 230.f, 80.f));
    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    EXPECT(qe(q, Vec2{230.f, 80.f}, Vec2{330.f, 80.f},
              Vec2{330.f, 130.f}, Vec2{230.f, 130.f}));

    // a geometria-base segue INTACTA (o layout nunca é alterado)
    const Rect ra = c.layout.rect_of(c.a->id());
    EXPECT(ra.pos.x == 200.f && ra.pos.y == 100.f);
    EXPECT(ra.size.w == 100.f && ra.size.h == 50.f);
}

// ---------------------------------------------------------------------------
// 3. rotação de 90° (graus positivos = horários no ecrã de Y para baixo)
// ---------------------------------------------------------------------------
TEST(ui2_transform_rotacao_90) {
    Cenario c;
    TransformStyle st;                    // pivot central (0.5, 0.5)
    st.rotation_deg = 90.f;
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    // o rect 100×50 @(200,100) rodado 90° em torno do centro (250,125):
    // fica um rect vertical 50×100 centrado no MESMO ponto
    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    EXPECT(qe(q, Vec2{275.f, 75.f}, Vec2{275.f, 175.f},
              Vec2{225.f, 175.f}, Vec2{225.f, 75.f}));

    // o AABB do quad: 50×100 centrado em (250,125)
    const Rect bb = vv::ui2::quad_bounds(q);
    EXPECT(peq(bb.pos.x, 225.f) && peq(bb.pos.y, 75.f));
    EXPECT(peq(bb.size.w, 50.f) && peq(bb.size.h, 100.f));

    // a fórmula do motor == a fórmula da documentação (primitivos puros)
    const Mat2D esperada = formula_manual(c.layout.rect_of(c.a->id()),
                                           nullptr, st);
    EXPECT(mq(c.trans.local_matrix_of(c.a->id()), esperada.a, esperada.b,
              esperada.c, esperada.d, esperada.tx, esperada.ty));
}

// ---------------------------------------------------------------------------
// 4. rotação de 180° (o rect espelha ambos os eixos em torno do pivô)
// ---------------------------------------------------------------------------
TEST(ui2_transform_rotacao_180) {
    Cenario c;
    TransformStyle st;
    st.rotation_deg = 180.f;
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    EXPECT(qe(q, Vec2{300.f, 150.f}, Vec2{200.f, 150.f},
              Vec2{200.f, 100.f}, Vec2{300.f, 100.f}));

    // o centro do quad == o centro do rect-base (o pivô central fixo)
    const Vec2 centro{(q.p[0].x + q.p[2].x) * 0.5f,
                      (q.p[0].y + q.p[2].y) * 0.5f};
    EXPECT(veq(centro, Vec2{250.f, 125.f}));
}

// ---------------------------------------------------------------------------
// 5. escala uniforme (2× os dois eixos, pivô central: o centro fica)
// ---------------------------------------------------------------------------
TEST(ui2_transform_escala_uniforme) {
    Cenario c;
    TransformStyle st;
    st.scale = Vec2{2.f, 2.f};
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    EXPECT(qe(q, Vec2{150.f, 75.f}, Vec2{350.f, 75.f},
              Vec2{350.f, 175.f}, Vec2{150.f, 175.f}));

    // o AABB dobrou: 200×100
    const Rect bb = vv::ui2::quad_bounds(q);
    EXPECT(peq(bb.size.w, 200.f) && peq(bb.size.h, 100.f));
}

// ---------------------------------------------------------------------------
// 6. escala não uniforme (2×3 com pivô no canto; e 2×3 com pivô central)
// ---------------------------------------------------------------------------
TEST(ui2_transform_escala_nao_uniforme) {
    Cenario c;
    TransformStyle st;
    st.pivot = Vec2{0.f, 0.f};        // o canto sup. esq. fixo
    st.scale = Vec2{2.f, 3.f};
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    EXPECT(qe(q, Vec2{200.f, 100.f}, Vec2{400.f, 100.f},
              Vec2{400.f, 250.f}, Vec2{200.f, 250.f}));

    // pivô central: o crescimento reparte-se para os dois lados
    TransformStyle st2;
    st2.scale = Vec2{2.f, 3.f};
    c.trans.set_transform(c.doc, c.a->id(), st2);
    EXPECT(c.trans.update(c.doc, c.layout));
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    EXPECT(qe(q, Vec2{150.f, 50.f}, Vec2{350.f, 50.f},
              Vec2{350.f, 200.f}, Vec2{150.f, 200.f}));
}

// ---------------------------------------------------------------------------
// 7. pivô central (o ponto fixo da rotação/escala é o centro do rect-base)
// ---------------------------------------------------------------------------
TEST(ui2_transform_pivo_central) {
    Cenario c;
    TransformStyle st;
    st.rotation_deg = 45.f;            // ângulo «genérico» qualquer
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));

    // o CENTRO do quad coincide com o centro do rect-base
    const Vec2 centro{(q.p[0].x + q.p[2].x) * 0.5f,
                      (q.p[0].y + q.p[2].y) * 0.5f};
    EXPECT(veq(centro, Vec2{250.f, 125.f}));

    // os 4 cantos mantêm a DISTÂNCIA ao centro (a rotação preserva)
    const float d0x = q.p[0].x - centro.x, d0y = q.p[0].y - centro.y;
    for (int i = 1; i < 4; ++i) {
        const float dx = q.p[i].x - centro.x, dy = q.p[i].y - centro.y;
        EXPECT(peq(dx * dx + dy * dy, d0x * d0x + d0y * d0y, 1e-3f));
    }

    // a ESCALA em torno do centro também o fixa
    TransformStyle st2;
    st2.scale = Vec2{0.5f, 2.f};
    c.trans.set_transform(c.doc, c.a->id(), st2);
    EXPECT(c.trans.update(c.doc, c.layout));
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    const Vec2 centro2{(q.p[0].x + q.p[2].x) * 0.5f,
                       (q.p[0].y + q.p[2].y) * 0.5f};
    EXPECT(veq(centro2, Vec2{250.f, 125.f}));
}

// ---------------------------------------------------------------------------
// 8. pivô personalizado (o ponto pivot·size fica fixo sob QUALQUER rotação)
// ---------------------------------------------------------------------------
TEST(ui2_transform_pivo_personalizado) {
    Cenario c;
    TransformStyle st;
    st.pivot = Vec2{0.25f, 0.75f};     // (25, 37.5) no rect 100×50
    st.rotation_deg = 137.f;
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    // o ponto de conteúdo (25, 37.5) fica fixo no sítio do layout
    const Vec2 g = c.trans.local_to_global(c.a->id(), Vec2{25.f, 37.5f});
    EXPECT(veq(g, Vec2{225.f, 137.5f}));

    // com outra rotação (e com escala): o MESMO ponto continua fixo
    st.rotation_deg = -64.f;
    st.scale = Vec2{1.7f, 0.6f};
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));
    const Vec2 g2 = c.trans.local_to_global(c.a->id(), Vec2{25.f, 37.5f});
    EXPECT(veq(g2, Vec2{225.f, 137.5f}));
}

// ---------------------------------------------------------------------------
// 9. transformação combinada (posição + rotação + escala: a fórmula inteira)
// ---------------------------------------------------------------------------
TEST(ui2_transform_combinada) {
    Cenario c;
    TransformStyle st;
    st.position = Vec2{10.f, 20.f};
    st.rotation_deg = 90.f;
    st.scale = Vec2{2.f, 1.f};
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    // a esperada: a fórmula da documentação com os PRIMITIVOS puros
    const Mat2D esperada =
        formula_manual(c.layout.rect_of(c.a->id()), nullptr, st);
    const Mat2D obtida = c.trans.local_matrix_of(c.a->id());
    EXPECT(mq(obtida, esperada.a, esperada.b, esperada.c, esperada.d,
              esperada.tx, esperada.ty));

    // o ponto-chave à mão: o PIVÔ (50,25) do conteúdo desloca só por
    // «position» — T(l+pv+pos)·R·S·T(−pv)·pv = l+pv+pos = (260,145)
    const Vec2 g = c.trans.local_to_global(c.a->id(), Vec2{50.f, 25.f});
    EXPECT(veq(g, Vec2{260.f, 145.f}));

    // o canto (0,0): T(−pv)=(−50,−25); S=(−100,−25); R=(25,−100);
    // T(260,145) → (285,45)
    const Vec2 c00 = c.trans.local_to_global(c.a->id(), Vec2{0.f, 0.f});
    EXPECT(veq(c00, Vec2{285.f, 45.f}));
}

// ---------------------------------------------------------------------------
// 10. transformação pai/filho (a global do filho é composta da do pai)
// ---------------------------------------------------------------------------
TEST(ui2_transform_pai_filho) {
    Cenario c;
    TransformStyle st_pai;
    st_pai.rotation_deg = 90.f;                      // A roda
    TransformStyle st_filho;
    st_filho.position = Vec2{10.f, 0.f};              // B desloca
    c.trans.set_transform(c.doc, c.a->id(), st_pai);
    c.trans.set_transform(c.doc, c.b->id(), st_filho);
    EXPECT(c.trans.update(c.doc, c.layout));

    // as locais: a fórmula manual de cada um contra o rect do próprio e
    // do pai imediato
    const Rect ra = c.layout.rect_of(c.a->id());
    const Rect rb = c.layout.rect_of(c.b->id());
    const Mat2D la = formula_manual(ra, nullptr, st_pai);
    const Mat2D lb = formula_manual(rb, &ra, st_filho);
    EXPECT(mq(c.trans.local_matrix_of(c.a->id()), la.a, la.b, la.c, la.d,
              la.tx, la.ty));
    EXPECT(mq(c.trans.local_matrix_of(c.b->id()), lb.a, lb.b, lb.c, lb.d,
              lb.tx, lb.ty));

    // a global do B = global do A · local do B (a composição da casa)
    const Mat2D ga = c.trans.global_matrix_of(c.a->id());
    const Mat2D gb = c.trans.global_matrix_of(c.b->id());
    const Mat2D esperada_gb = ga * lb;
    EXPECT(mq(gb, esperada_gb.a, esperada_gb.b, esperada_gb.c,
              esperada_gb.d, esperada_gb.tx, esperada_gb.ty));

    // o quad do B segue a rotação do pai: os 4 cantos pela composição
    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.b->id(), &q));
    const Vec2 c0 = esperada_gb.transform_point(Vec2{0.f, 0.f});
    const Vec2 c1 = esperada_gb.transform_point(Vec2{40.f, 0.f});
    const Vec2 c2 = esperada_gb.transform_point(Vec2{40.f, 20.f});
    const Vec2 c3 = esperada_gb.transform_point(Vec2{0.f, 20.f});
    EXPECT(qe(q, c0, c1, c2, c3));
}

// ---------------------------------------------------------------------------
// 11. transformação de três níveis (avô → pai → neto em cascata)
// ---------------------------------------------------------------------------
TEST(ui2_transform_tres_niveis) {
    UIDocument doc{"tres"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* avo = doc.add_root("painel", "avo");
    ASSERT(avo != nullptr);
    layout.set_style(doc, avo->id(), st_em(400.f, 300.f, 100.f, 60.f));
    UIComponent* pai = doc.add_child(avo->id(), "painel", "pai");
    ASSERT(pai != nullptr);
    layout.set_style(doc, pai->id(), st_em(200.f, 100.f, 50.f, 40.f));
    UIComponent* neto = doc.add_child(pai->id(), "folha", "neto");
    ASSERT(neto != nullptr);
    layout.set_style(doc, neto->id(), st_em(80.f, 30.f, 20.f, 10.f));
    ASSERT(layout.layout(doc));
    // rects: avo (100,60,400,300); pai (150,100,200,100); neto (170,110,80,30)

    TransformStyle st_avo;
    st_avo.rotation_deg = 90.f;
    TransformStyle st_pai;
    st_pai.position = Vec2{30.f, 0.f};
    TransformStyle st_neto;
    st_neto.scale = Vec2{2.f, 2.f};
    trans.set_transform(doc, avo->id(), st_avo);
    trans.set_transform(doc, pai->id(), st_pai);
    trans.set_transform(doc, neto->id(), st_neto);
    EXPECT(trans.update(doc, layout));

    // a composição em cascata escrita com os primitivos
    const Rect ra = layout.rect_of(avo->id());
    const Rect rp = layout.rect_of(pai->id());
    const Rect rn = layout.rect_of(neto->id());
    const Mat2D la = formula_manual(ra, nullptr, st_avo);
    const Mat2D lp = formula_manual(rp, &ra, st_pai);
    const Mat2D ln = formula_manual(rn, &rp, st_neto);
    EXPECT(mq(trans.global_matrix_of(avo->id()), la.a, la.b, la.c, la.d,
              la.tx, la.ty));
    const Mat2D gp = la * lp;
    EXPECT(mq(trans.global_matrix_of(pai->id()), gp.a, gp.b, gp.c, gp.d,
              gp.tx, gp.ty));
    const Mat2D gn = gp * ln;
    EXPECT(mq(trans.global_matrix_of(neto->id()), gn.a, gn.b, gn.c, gn.d,
              gn.tx, gn.ty));

    // um ponto do neto pela global em cache == pela composição manual
    const Vec2 p = trans.local_to_global(neto->id(), Vec2{40.f, 15.f});
    EXPECT(veq(p, gn.transform_point(Vec2{40.f, 15.f})));
}

// ---------------------------------------------------------------------------
// 12. conversão local/global (e entre componentes — o caminho do picking)
// ---------------------------------------------------------------------------
TEST(ui2_transform_conversao_local_global) {
    Cenario c;
    TransformStyle st;
    st.rotation_deg = 45.f;
    st.position = Vec2{10.f, -5.f};
    st.scale = Vec2{1.2f, 0.8f};
    c.trans.set_transform(c.doc, c.a->id(), st);
    TransformStyle st_b;
    st_b.rotation_deg = -30.f;
    c.trans.set_transform(c.doc, c.b->id(), st_b);
    EXPECT(c.trans.update(c.doc, c.layout));

    // ida-e-volta no A: local → global → local devolve o original
    const Vec2 p0{37.5f, 12.5f};
    const Vec2 g = c.trans.local_to_global(c.a->id(), p0);
    const Vec2 v = c.trans.global_to_local(c.a->id(), g);
    EXPECT(veq(v, p0, 1e-3f));

    // ida-e-volta no B (a global composta em cascata)
    const Vec2 q0{20.f, 10.f};
    const Vec2 gb = c.trans.local_to_global(c.b->id(), q0);
    const Vec2 vb = c.trans.global_to_local(c.b->id(), gb);
    EXPECT(veq(vb, q0, 1e-3f));

    // entre componentes: B → A pela global, e o regresso A → B
    Vec2 em_a;
    ASSERT(c.trans.try_convert_point(c.b->id(), q0, c.a->id(), &em_a));
    const Vec2 g_indirecto = c.trans.local_to_global(c.b->id(), q0);
    Vec2 em_a2;
    ASSERT(c.trans.try_global_to_local(c.a->id(), g_indirecto, &em_a2));
    EXPECT(veq(em_a, em_a2, 1e-3f));

    Vec2 de_volta;
    ASSERT(c.trans.try_convert_point(c.a->id(), em_a, c.b->id(), &de_volta));
    EXPECT(veq(de_volta, q0, 1e-3f));

    // o ponto GLOBAL de B pela global directa == B→A→(global de A)
    const Vec2 gb2 = c.trans.local_to_global(c.b->id(), q0);
    const Vec2 ga_do_ponto = c.trans.local_to_global(c.a->id(), em_a);
    EXPECT(veq(gb2, ga_do_ponto, 1e-3f));
}

// ---------------------------------------------------------------------------
// 13. transformação inversa (a inversa composta desfaz a matriz)
// ---------------------------------------------------------------------------
TEST(ui2_transform_inversa) {
    Cenario c;
    TransformStyle st;
    st.rotation_deg = 30.f;
    st.position = Vec2{37.f, -11.f};
    st.scale = Vec2{1.5f, 0.8f};
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    const Mat2D m = c.trans.global_matrix_of(c.a->id());
    EXPECT(m.is_finite());
    EXPECT(m.invertible());
    EXPECT(peq(m.det(), 1.5f * 0.8f, 1e-3f));   // rotação não muda o det

    // M⁻¹ · M == identidade
    Mat2D inv;
    ASSERT(m.invert(&inv));
    const Mat2D volta = inv * m;
    EXPECT(mq(volta, 1.f, 0.f, 0.f, 1.f, 0.f, 0.f, 1e-3f));

    // a ida-e-volta de um ponto com a inversa EXPLÍCITA
    const Vec2 p{123.f, 45.f};
    const Vec2 g = m.transform_point(p);
    const Vec2 v = inv.transform_point(g);
    EXPECT(veq(v, p, 1e-3f));

    // propriedades: a inversa da translação é a translação simétrica; a
    // da rotação de θ é a de −θ
    Mat2D t_inv;
    ASSERT(Mat2D::translation(5.f, -7.f).invert(&t_inv));
    EXPECT(mq(t_inv, 1.f, 0.f, 0.f, 1.f, -5.f, 7.f, 0.f));
    Mat2D r_inv;
    ASSERT(Mat2D::rotation_deg(30.f).invert(&r_inv));
    const Mat2D r_menos = Mat2D::rotation_deg(-30.f);
    EXPECT(mq(r_inv, r_menos.a, r_menos.b, r_menos.c, r_menos.d,
              r_menos.tx, r_menos.ty, 1e-4f));
}

// ---------------------------------------------------------------------------
// 14. matriz não invertível (escala zero: o colapso determinístico)
// ---------------------------------------------------------------------------
TEST(ui2_transform_matriz_nao_invertivel) {
    Cenario c;
    TransformStyle st;
    st.scale = Vec2{0.f, 1.f};       // colapsa o eixo X
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    const Mat2D m = c.trans.global_matrix_of(c.a->id());
    EXPECT(m.is_finite());            // finita mas singular
    EXPECT(!m.invertible());
    EXPECT(peq(m.det(), 0.f, 0.f));

    // a inversa RECUSA e NÃO escreve no parâmetro de saída
    Mat2D centinela;
    centinela.a = 42.f;               // valor sentinela arbitrário
    Mat2D centinela_copia = centinela;
    EXPECT(!m.invert(&centinela));
    EXPECT(mq(centinela, centinela_copia.a, centinela_copia.b,
              centinela_copia.c, centinela_copia.d, centinela_copia.tx,
              centinela_copia.ty, 0.f));

    // o quad colapsa para uma LINHA (determinístico, sem crash)
    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    EXPECT(peq(q.p[0].x, q.p[1].x));   // os dois cantos superiores iguais
    EXPECT(peq(q.p[2].x, q.p[3].x));

    // a conversão global→local recusa (a protecção mora aqui)
    Vec2 fora;
    EXPECT(!c.trans.try_global_to_local(c.a->id(), Vec2{250.f, 125.f},
                                         &fora));
    // a versão simples devolve o ponto de ENTRADA (a política da casa)
    const Vec2 r = c.trans.global_to_local(c.a->id(), Vec2{250.f, 125.f});
    EXPECT(veq(r, Vec2{250.f, 125.f}, 0.f));
}

// ---------------------------------------------------------------------------
// 15. valores NaN e infinitos (a sanidade determinística da composição)
// ---------------------------------------------------------------------------
TEST(ui2_transform_nan_e_infinitos) {
    Cenario c;
    const float nan = std::nanf("");
    const float inf = std::numeric_limits<float>::infinity();
    TransformStyle st;
    st.position = Vec2{nan, inf};
    st.pivot = Vec2{-inf, nan};
    st.rotation_deg = nan;
    st.scale = Vec2{inf, -inf};
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    const Mat2D m = c.trans.local_matrix_of(c.a->id());
    EXPECT(m.is_finite());   // NUNCA sai um NaN/infinito da composição

    // DETERMINÍSTICO: a segunda composição dá EXACTAMENTE a mesma matriz
    c.trans.invalidate(c.doc, c.a->id());
    c.trans.invalidate(c.doc, c.b->id());   // suja a subárvore toda
    EXPECT(c.trans.update(c.doc, c.layout));
    const Mat2D m2 = c.trans.local_matrix_of(c.a->id());
    EXPECT(mq(m2, m.a, m.b, m.c, m.d, m.tx, m.ty, 0.f));

    // a leitura de volta da política: position NaN→0, pivot −inf→0 (o
    // clamp01), rot NaN→0, escala inf→0 (a matriz colapsa — singular)
    EXPECT(!m.invertible());   // escala (0,0): det 0

    // os valores ±infinitos FINITOS legítimos passam (a posição pode ser
    // qualquer número finito, mesmo gigante — é finita, não é lixo)
    TransformStyle st2;
    st2.position = Vec2{1e30f, -1e30f};
    c.trans.set_transform(c.doc, c.a->id(), st2);
    EXPECT(c.trans.update(c.doc, c.layout));
    EXPECT(c.trans.local_matrix_of(c.a->id()).is_finite());

    // o pivot fora do intervalo é CLAMPADO (o contrato clamp01 da FASE 2)
    TransformStyle st3;
    st3.pivot = Vec2{2.f, -0.5f};
    st3.rotation_deg = 90.f;
    c.trans.set_transform(c.doc, c.a->id(), st3);
    EXPECT(c.trans.update(c.doc, c.layout));
    // pivot (2,−0.5) clampa a (1,0) = canto SUP-DIR: sob rotação de 90°,
    // o ponto de conteúdo (100,0) fica fixo no sítio do layout
    const Vec2 g = c.trans.local_to_global(c.a->id(), Vec2{100.f, 0.f});
    EXPECT(veq(g, Vec2{300.f, 100.f}));
}

// ---------------------------------------------------------------------------
// 16. invalidação de descendentes (um antepassado muda: os descendentes
// recompõem as GLOBAIS; as LOCAIS deles ficam)
// ---------------------------------------------------------------------------
TEST(ui2_transform_invalidacao_descendentes) {
    // avô (rot) → pai (translação) → neto: 3 nós + 1 tio
    UIDocument doc{"cascata"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* avo = doc.add_root("painel", "avo");
    ASSERT(avo != nullptr);
    layout.set_style(doc, avo->id(), st_em(400.f, 300.f, 0.f, 0.f));
    UIComponent* pai = doc.add_child(avo->id(), "painel", "pai");
    ASSERT(pai != nullptr);
    layout.set_style(doc, pai->id(), st_em(200.f, 100.f, 50.f, 40.f));
    UIComponent* neto = doc.add_child(pai->id(), "folha", "neto");
    ASSERT(neto != nullptr);
    layout.set_style(doc, neto->id(), st_em(80.f, 30.f, 20.f, 10.f));
    UIComponent* tio = doc.add_child(avo->id(), "folha", "tio");
    ASSERT(tio != nullptr);
    layout.set_style(doc, tio->id(), st_em(50.f, 50.f, 260.f, 40.f));
    ASSERT(layout.layout(doc));

    EXPECT(trans.update(doc, layout));
    const Mat2D local_neto_antes = trans.local_matrix_of(neto->id());
    const Mat2D global_neto_antes = trans.global_matrix_of(neto->id());
    const Mat2D global_tio_antes = trans.global_matrix_of(tio->id());
    EXPECT(trans.global_matrix_of(tio->id()).tx == 260.f);

    // o AVÔ (que aqui é a raiz) muda: TODA a árvore é a sua subárvore —
    // os QUATRO nós recompõem as globais (pai, neto E tio)
    trans.reset_stats();
    TransformStyle st_avo;
    st_avo.rotation_deg = 90.f;
    trans.set_transform(doc, avo->id(), st_avo);
    EXPECT(trans.update_if_dirty(doc, layout));

    // contadores honestos: 1 local (só o avô) + 4 globais (a árvore toda)
    EXPECT(trans.stats().local_recomputes == 1u);
    EXPECT(trans.stats().global_recomputes == 4u);

    // a LOCAL do neto NÃO mudou (não depende do avô)
    const Mat2D local_neto_depois = trans.local_matrix_of(neto->id());
    EXPECT(mq(local_neto_depois, local_neto_antes.a, local_neto_antes.b,
              local_neto_antes.c, local_neto_antes.d, local_neto_antes.tx,
              local_neto_antes.ty, 0.f));

    // a GLOBAL do neto MUDOU (a composição da nova global do avô)
    const Mat2D gn = trans.global_matrix_of(neto->id());
    EXPECT(!mq(gn, global_neto_antes.a, global_neto_antes.b,
               global_neto_antes.c, global_neto_antes.d,
               global_neto_antes.tx, global_neto_antes.ty, 1e-3f));
    const Mat2D esperada_gn = trans.global_matrix_of(pai->id()) *
                              trans.local_matrix_of(neto->id());
    EXPECT(mq(gn, esperada_gn.a, esperada_gn.b, esperada_gn.c,
              esperada_gn.d, esperada_gn.tx, esperada_gn.ty));

    // a GLOBAL do tio TAMBÉM mudou (é descendente do avô) e segue a
    // composição da NOVA global do avô
    const Mat2D ga = trans.global_matrix_of(avo->id());
    const Mat2D gt = trans.global_matrix_of(tio->id());
    EXPECT(!mq(gt, global_tio_antes.a, global_tio_antes.b,
               global_tio_antes.c, global_tio_antes.d,
               global_tio_antes.tx, global_tio_antes.ty, 1e-3f));
    const Mat2D esperada_gt = ga * trans.local_matrix_of(tio->id());
    EXPECT(mq(gt, esperada_gt.a, esperada_gt.b, esperada_gt.c,
              esperada_gt.d, esperada_gt.tx, esperada_gt.ty));
}

// ---------------------------------------------------------------------------
// 17. cache sem alterações (a passagem limpa NÃO recompõe NADA — os
// contadores da stats afervam; e a invalidação selectiva de UMA folha
// recompõe SÓ ela, nunca os ascendentes: o inverso da FASE 2)
// ---------------------------------------------------------------------------
TEST(ui2_transform_cache_sem_alteracoes) {
    Cenario c;
    c.trans.set_transform(c.doc, c.a->id(), TransformStyle{});
    c.trans.set_transform(c.doc, c.b->id(), TransformStyle{});
    EXPECT(c.trans.update(c.doc, c.layout));       // tudo composto
    EXPECT(!c.trans.needs_update());

    // a passagem LIMPA: zero recomposições (a varredura de detecção corre,
    // as matrizes ficam em cache)
    c.trans.reset_stats();
    EXPECT(c.trans.update_if_dirty(c.doc, c.layout));
    EXPECT(c.trans.stats().local_recomputes == 0u);
    EXPECT(c.trans.stats().global_recomputes == 0u);
    EXPECT(mq(c.trans.global_matrix_of(c.a->id()),
              1.f, 0.f, 0.f, 1.f, 200.f, 100.f, 0.f));

    // a passagem COMPLETA (update) recompõe TUDO (o caminho forçado)
    c.trans.reset_stats();
    EXPECT(c.trans.update(c.doc, c.layout));
    EXPECT(c.trans.stats().local_recomputes >= 3u);
    EXPECT(c.trans.stats().global_recomputes >= 3u);

    // mudança de UMA FOLHA (o B): só o B recompõe — nem o pai, nem os
    // ascendentes (a global do pai NÃO depende dos filhos: o inverso
    // exacto da invalidação do layout da FASE 2)
    c.trans.reset_stats();
    TransformStyle st;
    st.position = Vec2{5.f, 5.f};
    c.trans.set_transform(c.doc, c.b->id(), st);
    EXPECT(c.trans.needs_update());
    EXPECT(c.trans.update_if_dirty(c.doc, c.layout));
    EXPECT(c.trans.stats().local_recomputes == 1u);
    EXPECT(c.trans.stats().global_recomputes == 1u);
    EXPECT(mq(c.trans.global_matrix_of(c.a->id()),
              1.f, 0.f, 0.f, 1.f, 200.f, 100.f, 0.f));   // o pai intocado
    EXPECT(mq(c.trans.global_matrix_of(c.b->id()),
              1.f, 0.f, 0.f, 1.f, 215.f, 115.f, 0.f));
}

// ---------------------------------------------------------------------------
// 18. transformações com layout HUG (o rect-base é o HUG; o transform
// aplica-se POR CIMA; o layout nunca é alterado)
// ---------------------------------------------------------------------------
TEST(ui2_transform_com_layout_hug) {
    UIDocument doc{"hug"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* raiz = doc.add_root("painel", "raiz");
    ASSERT(raiz != nullptr);
    layout.set_style(doc, raiz->id(), st_em(1280.f, 720.f, 0.f, 0.f));
    UIComponent* folha = doc.add_child(raiz->id(), "botao", "botao");
    ASSERT(folha != nullptr);
    LayoutStyle st_hug;
    st_hug.width_mode  = SizeMode::Hug;
    st_hug.height_mode = SizeMode::Hug;
    st_hug.offsets.left = 100.f;
    st_hug.offsets.top  = 60.f;
    st_hug.has_intrinsic = true;
    st_hug.intrinsic = {200.f, 80.f};      // o intrínseco manual
    layout.set_style(doc, folha->id(), st_hug);
    ASSERT(layout.layout(doc));
    const Rect rf = layout.rect_of(folha->id());
    EXPECT(rf.pos.x == 100.f && rf.pos.y == 60.f);
    EXPECT(rf.size.w == 200.f && rf.size.h == 80.f);

    // o transform por cima: rotação de 90° com pivô central
    TransformStyle tr;
    tr.rotation_deg = 90.f;
    trans.set_transform(doc, folha->id(), tr);
    EXPECT(trans.update(doc, layout));

    // 200×80 @(100,60) rodado 90° em torno do centro (200,100):
    // fica 80×200 centrado no MESMO ponto
    Quad q;
    ASSERT(trans.try_transformed_quad(folha->id(), &q));
    EXPECT(qe(q, Vec2{240.f, 0.f}, Vec2{240.f, 200.f},
              Vec2{160.f, 200.f}, Vec2{160.f, 0.f}));

    // o layout segue INTACTO depois do transform (o contrato central)
    const Rect rf2 = layout.rect_of(folha->id());
    EXPECT(rf2.pos.x == 100.f && rf2.pos.y == 60.f);
    EXPECT(rf2.size.w == 200.f && rf2.size.h == 80.f);
}

// ---------------------------------------------------------------------------
// 19. transformações com layout STRETCH (o rect esticado é a base; a
// escala visual multiplica-se POR CIMA sem tocar no layout)
// ---------------------------------------------------------------------------
TEST(ui2_transform_com_layout_stretch) {
    UIDocument doc{"stretch"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* raiz = doc.add_root("painel", "raiz");
    ASSERT(raiz != nullptr);
    layout.set_style(doc, raiz->id(), st_em(1280.f, 720.f, 0.f, 0.f));
    UIComponent* painel = doc.add_child(raiz->id(), "painel", "p");
    ASSERT(painel != nullptr);
    LayoutStyle st_st;
    st_st.width_mode  = SizeMode::Stretch;   // âncoras 0..1 (o defeito)
    st_st.height_mode = SizeMode::Stretch;
    st_st.offsets.left = 50.f;
    st_st.offsets.top  = 50.f;
    st_st.offsets.right  = 50.f;
    st_st.offsets.bottom = 50.f;
    layout.set_style(doc, painel->id(), st_st);
    ASSERT(layout.layout(doc));
    const Rect rp = layout.rect_of(painel->id());
    EXPECT(rp.pos.x == 50.f && rp.pos.y == 50.f);
    EXPECT(rp.size.w == 1180.f && rp.size.h == 620.f);

    // a escala visual de 0.5 com pivô central: o quad HALVA os tamanhos
    // em torno do centro (640,360) — o rect do layout segue esticado
    TransformStyle tr;
    tr.scale = Vec2{0.5f, 0.5f};
    trans.set_transform(doc, painel->id(), tr);
    EXPECT(trans.update(doc, layout));

    Quad q;
    ASSERT(trans.try_transformed_quad(painel->id(), &q));
    EXPECT(qe(q, Vec2{345.f, 205.f}, Vec2{935.f, 205.f},
              Vec2{935.f, 515.f}, Vec2{345.f, 515.f}));

    const Rect rp2 = layout.rect_of(painel->id());
    EXPECT(rp2.size.w == 1180.f && rp2.size.h == 620.f);
}

// ---------------------------------------------------------------------------
// 20. regressão das FASES 1 e 2 (a coexistência: com transformações
// montadas, o layout segue determinístico, a árvore segue viva e as
// operações da FASE 1 seguem a funcionar)
// ---------------------------------------------------------------------------
TEST(ui2_transform_regressao_fases_1_e_2) {
    Cenario c;
    TransformStyle st;
    st.rotation_deg = 45.f;
    c.trans.set_transform(c.doc, c.a->id(), st);
    c.trans.set_transform(c.doc, c.b->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    // o contrato da FASE 3: os rects do layout NÃO dependem das
    // transformações — os valores da FASE 2 seguem EXACTOS
    const Rect ra = c.layout.rect_of(c.a->id());
    EXPECT(ra.pos.x == 200.f && ra.pos.y == 100.f);
    EXPECT(ra.size.w == 100.f && ra.size.h == 50.f);
    const Rect rb = c.layout.rect_of(c.b->id());
    EXPECT(rb.pos.x == 210.f && rb.pos.y == 110.f);
    EXPECT(rb.size.w == 40.f && rb.size.h == 20.f);

    // a árvore da FASE 1 segue íntegra com o transform montado
    EXPECT(c.doc.validate());
    EXPECT(c.doc.size() == 3u);
    EXPECT(c.doc.is_ancestor(c.raiz->id(), c.b->id()));

    // uma PASSAGEM de layout COMPLETA de novo: os rects saem IGUAIS (a
    // geometria-base é estável; o transform detecta e segue)
    ASSERT(c.layout.layout(c.doc));
    const Rect ra2 = c.layout.rect_of(c.a->id());
    EXPECT(ra2.pos.x == 200.f && ra2.pos.y == 100.f);
    EXPECT(c.trans.update_if_dirty(c.doc, c.layout));
    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    const Vec2 centro{(q.p[0].x + q.p[2].x) * 0.5f,
                      (q.p[0].y + q.p[2].y) * 0.5f};
    EXPECT(veq(centro, Vec2{250.f, 125.f}));   // o pivô central segue

    // o MOVE da FASE 1 com transformações montadas: a hierarquia muda, o
    // layout re-invalida (o contrato da FASE 2) e o transform segue a
    // NOVA árvore sozinho (a detecção por rect + a varredura)
    ASSERT(c.doc.move(c.b->id(), c.raiz->id()));   // B passa à raiz
    c.layout.invalidate(c.doc, c.b->id());
    ASSERT(c.layout.layout(c.doc));
    EXPECT(c.trans.update_if_dirty(c.doc, c.layout));
    // o B agora é FILHO DA RAIZ: a local = rect.abs − rect.raiz
    const Rect rb2 = c.layout.rect_of(c.b->id());
    const Mat2D lb = c.trans.local_matrix_of(c.b->id());
    const Mat2D esperada = formula_manual(rb2, nullptr, st);
    EXPECT(mq(lb, esperada.a, esperada.b, esperada.c, esperada.d,
              esperada.tx, esperada.ty));
    EXPECT(c.doc.validate());
}

// ---------------------------------------------------------------------------
// 21. a RAIZ transformada (os filhos seguem a rotação da raiz)
// ---------------------------------------------------------------------------
TEST(ui2_transform_raiz_transformada) {
    UIDocument doc{"raiz"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* raiz = doc.add_root("painel", "raiz");
    ASSERT(raiz != nullptr);
    layout.set_style(doc, raiz->id(), st_em(1280.f, 720.f, 0.f, 0.f));
    UIComponent* filho = doc.add_child(raiz->id(), "folha", "f");
    ASSERT(filho != nullptr);
    layout.set_style(doc, filho->id(), st_em(100.f, 50.f, 200.f, 100.f));
    ASSERT(layout.layout(doc));

    TransformStyle tr;
    tr.rotation_deg = 90.f;             // a raiz toda roda
    trans.set_transform(doc, raiz->id(), tr);
    EXPECT(trans.update(doc, layout));

    // o palco 1280×720 rodado 90° em torno do centro (640,360):
    // 720×1280 centrado no mesmo ponto
    Quad q;
    ASSERT(trans.try_transformed_quad(raiz->id(), &q));
    EXPECT(qe(q, Vec2{1000.f, -280.f}, Vec2{1000.f, 1000.f},
              Vec2{280.f, 1000.f}, Vec2{280.f, -280.f}));

    // o filho segue: a global dele = global da raiz · local dele
    const Mat2D gr = trans.global_matrix_of(raiz->id());
    const Mat2D gf = trans.global_matrix_of(filho->id());
    const Mat2D esperada = gr * trans.local_matrix_of(filho->id());
    EXPECT(mq(gf, esperada.a, esperada.b, esperada.c, esperada.d,
              esperada.tx, esperada.ty));

    // um ponto do filho no espaço GLOBAL rodado da raiz
    const Vec2 g = trans.local_to_global(filho->id(), Vec2{0.f, 0.f});
    EXPECT(veq(g, esperada.transform_point(Vec2{0.f, 0.f})));
}

// ---------------------------------------------------------------------------
// 22. sem rect-base (nunca arranjado): determinístico, sem crash, sem
// valor inventado — e quando o layout chega, a base entra sozinha
// ---------------------------------------------------------------------------
TEST(ui2_transform_sem_rect_base) {
    UIDocument doc{"sembase"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* raiz = doc.add_root("painel", "raiz");
    ASSERT(raiz != nullptr);
    layout.set_style(doc, raiz->id(), st_em(1280.f, 720.f, 0.f, 0.f));
    UIComponent* filho = doc.add_child(raiz->id(), "folha", "f");
    ASSERT(filho != nullptr);
    layout.set_style(doc, filho->id(), st_em(100.f, 50.f, 200.f, 100.f));

    // o transform ANTES de qualquer layout: nada crasha
    TransformStyle tr;
    tr.rotation_deg = 30.f;
    trans.set_transform(doc, filho->id(), tr);
    EXPECT(trans.update_if_dirty(doc, layout));   // sem rects: identidade

    const Mat2D* ml = trans.find_local_matrix(filho->id());
    ASSERT(ml != nullptr);
    EXPECT(ml->is_identity());       // sem base: nada a compor
    Quad q;
    EXPECT(!trans.try_transformed_quad(filho->id(), &q));   // sem valor

    // o layout chega DEPOIS: a base entra sozinha (a detecção da
    // passagem) e a transformação compõe-se correctamente
    ASSERT(layout.layout(doc));
    EXPECT(trans.update_if_dirty(doc, layout));
    const Rect rect_filho = layout.rect_of(filho->id());
    const Rect rect_raiz = layout.rect_of(raiz->id());
    const Mat2D esperada = formula_manual(rect_filho, &rect_raiz, tr);
    const Mat2D obtida = trans.local_matrix_of(filho->id());
    EXPECT(mq(obtida, esperada.a, esperada.b, esperada.c, esperada.d,
              esperada.tx, esperada.ty));
    ASSERT(trans.try_transformed_quad(filho->id(), &q));
    EXPECT(qe(q, esperada.transform_point(Vec2{0.f, 0.f}),
              esperada.transform_point(Vec2{100.f, 0.f}),
              esperada.transform_point(Vec2{100.f, 50.f}),
              esperada.transform_point(Vec2{0.f, 50.f})));
}

// ---------------------------------------------------------------------------
// 23. escala negativa (o espelho legítimo: det negativo, invertível)
// ---------------------------------------------------------------------------
TEST(ui2_transform_escala_negativa_espelho) {
    Cenario c;
    TransformStyle st;
    st.scale = Vec2{-1.f, 1.f};      // espelho horizontal
    c.trans.set_transform(c.doc, c.a->id(), st);
    EXPECT(c.trans.update(c.doc, c.layout));

    Quad q;
    ASSERT(c.trans.try_transformed_quad(c.a->id(), &q));
    // os cantos horizontais TROCAM em torno do pivô central
    EXPECT(qe(q, Vec2{300.f, 100.f}, Vec2{200.f, 100.f},
              Vec2{200.f, 150.f}, Vec2{300.f, 150.f}));

    const Mat2D m = c.trans.global_matrix_of(c.a->id());
    EXPECT(peq(m.det(), -1.f, 1e-4f));   // o sinal do espelho
    EXPECT(m.invertible());              // o espelho É invertível
    Vec2 v;
    EXPECT(c.trans.try_global_to_local(c.a->id(), Vec2{250.f, 125.f}, &v));
    EXPECT(veq(v, Vec2{50.f, 25.f}, 1e-3f));
}

// ---------------------------------------------------------------------------
// 24. mudança de LAYOUT apanhada sozinha (o vigia: os rects mudam sem
// aviso e as matrizes seguem — a auto-detecção da passagem)
// ---------------------------------------------------------------------------
TEST(ui2_transform_deteccao_mudanca_layout) {
    Cenario c;
    EXPECT(c.trans.update(c.doc, c.layout));
    EXPECT(mq(c.trans.global_matrix_of(c.a->id()),
              1.f, 0.f, 0.f, 1.f, 200.f, 100.f, 0.f));

    // o layout MUDA (o estilo do A é alterado e o layout re-corre) —
    // nenhuma chamada de invalidação do transform: a passagem detecta
    LayoutStyle novo = st_em(100.f, 50.f, 400.f, 300.f);
    c.layout.set_style(c.doc, c.a->id(), novo);
    ASSERT(c.layout.layout(c.doc));
    EXPECT(c.trans.update_if_dirty(c.doc, c.layout));

    // as matrizes seguiram o novo rect-base (a local e a global do A E
    // do B — o «l» do B herda o rect do pai)
    EXPECT(mq(c.trans.global_matrix_of(c.a->id()),
              1.f, 0.f, 0.f, 1.f, 400.f, 300.f, 0.f));
    EXPECT(mq(c.trans.global_matrix_of(c.b->id()),
              1.f, 0.f, 0.f, 1.f, 410.f, 310.f, 0.f));
    const Mat2D lb = c.trans.local_matrix_of(c.b->id());
    EXPECT(mq(lb, 1.f, 0.f, 0.f, 1.f, 10.f, 10.f, 0.f));  // l novo
}

// ---------------------------------------------------------------------------
// 25. registos órfãos varridos (a tabela lateral segue a árvore anexada)
// ---------------------------------------------------------------------------
TEST(ui2_transform_orfaos_varridos) {
    UIDocument doc{"orfaos"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* raiz = doc.add_root("painel", "raiz");
    ASSERT(raiz != nullptr);
    layout.set_style(doc, raiz->id(), st_em(1280.f, 720.f, 0.f, 0.f));
    UIComponent* sub = doc.add_child(raiz->id(), "painel", "sub");
    ASSERT(sub != nullptr);
    layout.set_style(doc, sub->id(), st_em(200.f, 200.f, 0.f, 0.f));
    UIComponent* folha = doc.add_child(sub->id(), "folha", "f");
    ASSERT(folha != nullptr);
    layout.set_style(doc, folha->id(), st_em(50.f, 50.f, 10.f, 10.f));
    ASSERT(layout.layout(doc));

    TransformStyle tr;
    tr.rotation_deg = 15.f;
    trans.set_transform(doc, sub->id(), tr);
    trans.set_transform(doc, folha->id(), tr);
    EXPECT(trans.update(doc, layout));
    EXPECT(trans.record_count() == 3u);

    // os UIDs LIDOS ANTES da remoção (o remove destrói a subárvore — os
    // APONTADORES morrem com ela; os UIDs são a identidade estável)
    const UID id_sub = sub->id();
    const UID id_folha = folha->id();

    // a subárvore é REMOVIDA: a varredura retira os registos órfãos
    EXPECT(doc.remove(id_sub));
    EXPECT(trans.update_if_dirty(doc, layout));
    EXPECT(trans.record_count() == 1u);   // só a raiz ficou
    EXPECT(trans.find_transform(id_sub) == nullptr);
    EXPECT(trans.find_global_matrix(id_folha) == nullptr);

    // um nó NOVO: a passagem cria o registo sozinha
    UIComponent* nova = doc.add_child(raiz->id(), "folha", "nova");
    ASSERT(nova != nullptr);
    layout.set_style(doc, nova->id(), st_em(60.f, 60.f, 30.f, 30.f));
    ASSERT(layout.layout(doc));
    EXPECT(trans.update_if_dirty(doc, layout));
    EXPECT(trans.record_count() == 2u);
    EXPECT(mq(trans.global_matrix_of(nova->id()),
              1.f, 0.f, 0.f, 1.f, 30.f, 30.f, 0.f));
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 26. limite de profundidade (70 níveis: o layout recusa; o transform
// assenta os nós além do corte sem crash e sem flag pendurada)
// ---------------------------------------------------------------------------
TEST(ui2_transform_limite_profundidade) {
    UIDocument doc{"fundo"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* no = doc.add_root("painel", "raiz");
    ASSERT(no != nullptr);
    layout.set_style(doc, no->id(), st_em(400.f, 400.f, 0.f, 0.f));
    UIComponent* ultimo = no;
    for (int i = 0; i < 69; ++i) {              // 70 níveis no total
        ultimo = doc.add_child(ultimo->id(), "painel", "n");
        ASSERT(ultimo != nullptr);
        layout.set_style(doc, ultimo->id(), st_em(50.f, 50.f, 1.f, 1.f));
    }
    EXPECT(!layout.layout(doc));   // a FASE 2 recusa (DepthExceeded)
    EXPECT(layout.last_error() == vv::ui2::LayoutError::DepthExceeded);

    TransformStyle tr;
    tr.rotation_deg = 30.f;
    trans.set_transform(doc, no->id(), tr);
    EXPECT(trans.update_if_dirty(doc, layout));   // nada crasha

    // os nós além do corte ficam SEM cache (nunca inventam identidade)
    EXPECT(trans.find_global_matrix(ultimo->id()) == nullptr);
    EXPECT(trans.record_count() == 70u);           // todos assentados
    EXPECT(!trans.needs_update());                // sem flag pendurada

    // os nós DENTRO do limite seguem transformados normalmente
    const Mat2D* m = trans.find_global_matrix(no->id());
    ASSERT(m != nullptr);
    EXPECT(!m->is_identity());   // a rotação de 30° do topo vive
    EXPECT(doc.validate());
}

// ---------------------------------------------------------------------------
// 27. o contrato da API (UIDs desconhecidos: nullptr/defeito/falso —
// nunca um valor inventado; forget/clear; needs_update)
// ---------------------------------------------------------------------------
TEST(ui2_transform_contrato_api) {
    Cenario c;
    const UID desconhecido{999999u};

    EXPECT(c.trans.find_transform(desconhecido) == nullptr);
    EXPECT(c.trans.find_local_matrix(desconhecido) == nullptr);
    EXPECT(c.trans.find_global_matrix(desconhecido) == nullptr);
    EXPECT(c.trans.local_matrix_of(desconhecido).is_identity());  // defeito
    Mat2D defeito = Mat2D::translation(7.f, 7.f);
    EXPECT(mq(c.trans.local_matrix_of(desconhecido, defeito),
              defeito.a, defeito.b, defeito.c, defeito.d, defeito.tx,
              defeito.ty, 0.f));
    Quad q;
    EXPECT(!c.trans.try_transformed_quad(desconhecido, &q));
    Vec2 fora;
    EXPECT(!c.trans.try_local_to_global(desconhecido, Vec2{}, &fora));
    EXPECT(!c.trans.try_global_to_local(desconhecido, Vec2{}, &fora));
    EXPECT(!c.trans.try_convert_point(desconhecido, Vec2{},
                                      desconhecido, &fora));

    // o transform_of bruto cria o registo (o contrato do editor)
    TransformStyle& st = c.trans.transform_of(c.a->id());
    st.position = Vec2{1.f, 2.f};
    EXPECT(c.trans.record_count() == 1u);
    c.trans.invalidate(c.doc, c.a->id());   // o caminho pedido ao editor
    EXPECT(c.trans.update_if_dirty(c.doc, c.layout));
    EXPECT(mq(c.trans.global_matrix_of(c.a->id()),
              1.f, 0.f, 0.f, 1.f, 201.f, 102.f, 0.f));

    // o forget apaga UM registo (os outros dois ficam)
    c.trans.forget(c.a->id());
    EXPECT(c.trans.find_transform(c.a->id()) == nullptr);
    EXPECT(c.trans.record_count() == 2u);

    // o clear apaga TUDO e a próxima passagem recompõe (a raiz e os
    // filhos criam registos sozinhos na varredura)
    c.trans.clear();
    EXPECT(c.trans.record_count() == 0u);
    EXPECT(c.trans.needs_update());
    EXPECT(c.trans.update(c.doc, c.layout));
    EXPECT(c.trans.record_count() == 3u);
}

// ---------------------------------------------------------------------------
// 28. desempenho — árvores de 101/501/1001 (tempos REGISTADOS, não
// afirmados: a regra da casa é medir e mostrar)
// ---------------------------------------------------------------------------
static double microsEntre2(std::chrono::steady_clock::time_point a,
                            std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double, std::micro>(b - a).count();
}

static void caso_transform_perf(int colunas, int folhas_por,
                               const char* rotulo) {
    UIDocument doc{"perf"};
    UILayoutEngine layout;
    UITransformEngine trans;
    UIComponent* raiz = doc.add_root("painel", "raiz");
    ASSERT(raiz != nullptr);
    LayoutStyle st_raiz = st_em(1280.f, 720.f, 0.f, 0.f);
    layout.set_style(doc, raiz->id(), st_raiz);
    const int total = 1 + colunas + colunas * folhas_por;
    for (int c = 0; c < colunas; ++c) {
        UIComponent* col = doc.add_child(raiz->id(), "coluna");
        ASSERT(col != nullptr);
        layout.set_style(doc, col->id(), st_em(200.f, 40.f,
                                               10.f, (float)(c * 45)));
        for (int f = 0; f < folhas_por; ++f) {
            UIComponent* folha = doc.add_child(col->id(), "folha");
            ASSERT(folha != nullptr);
            layout.set_style(doc, folha->id(),
                             st_em(120.f, 40.f, 5.f, (float)(f * 44)));
        }
    }
    ASSERT(layout.layout(doc));
    EXPECT(doc.size() == (std::size_t)total);

    // completa ×20
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) trans.update(doc, layout);
    auto t1 = std::chrono::steady_clock::now();
    const double completa = microsEntre2(t0, t1) / 20.0;

    // incremental ×100: muda UMA folha e re-passa (só ela recompõe)
    UIComponent* alvo = raiz->child_at(0)->child_at(0);
    TransformStyle st;
    auto t2 = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) {
        st.position = Vec2{(float)(i % 3), 0.f};
        trans.set_transform(doc, alvo->id(), st);
        trans.update_if_dirty(doc, layout);
    }
    auto t3 = std::chrono::steady_clock::now();
    const double incremental = microsEntre2(t2, t3) / 100.0;

    // passagem LIMPA ×100: nada sujo ⇒ ZERO recomposições (a varredura
    // de detecção corre — as matrizes ficam em cache)
    trans.reset_stats();
    auto t4 = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) trans.update_if_dirty(doc, layout);
    auto t5 = std::chrono::steady_clock::now();
    const double limpa = microsEntre2(t4, t5) / 100.0;
    EXPECT(trans.stats().local_recomputes == 0u);
    EXPECT(trans.stats().global_recomputes == 0u);

    // consultas O(1) do renderer ×100000 (ler a global em cache)
    const UID id_alvo = alvo->id();
    auto t6 = std::chrono::steady_clock::now();
    float acumula = 0.f;
    for (int i = 0; i < 100000; ++i) {
        const Mat2D& m = trans.global_matrix_of(id_alvo);
        acumula += m.tx;
    }
    auto t7 = std::chrono::steady_clock::now();
    const double consulta = microsEntre2(t6, t7) / 100000.0;
    EXPECT(acumula >= 0.f);   // o consumo vivo da leitura

    // sanidade: a folha alvo existe mesmo no fim com matriz válida
    const Mat2D m = trans.global_matrix_of(alvo->id());
    EXPECT(m.is_finite());

    std::printf("  [desempenho ui2-transform] %-6s nos=%4d  "
                "completa=%8.1f us  incremental=%7.1f us  limpa=%6.2f us  "
                "consulta_O1=%7.1f ns\n",
                rotulo, total, completa, incremental, limpa, consulta * 1000.0);
}

TEST(ui2_transform_desempenho_100) {
    caso_transform_perf(10, 9, "100");
}
TEST(ui2_transform_desempenho_500) {
    caso_transform_perf(50, 9, "500");
}
TEST(ui2_transform_desempenho_1000) {
    caso_transform_perf(100, 9, "1000");
}
