// ui2/UITransformEngine.cpp — ILLUSION UI 2.0 (FASE 3 — Transform System).
//
// A implementação do motor de transformações descrito no UITransformEngine.h,
// com TODA a matemática visível e afervável:
//
//  PASSAGEM — a descida pré-ordem pela ÚNICA árvore do documento (nunca uma
//   cópia): compara o rect-base usado com o actual do layout (o vigia que
//   apanha MUDANÇAS DE LAYOUT sozinho), recompõe a LOCAL dos sujos pela
//   fórmula T(l+pv+pos)·R·S·T(−pv), compõe a GLOBAL em cascata do pai e
//   desce com a global e o rect do nó corrente.
//
// O CORAÇÃO da invalidação da FASE 3 (o inverso da FASE 2): lá, mudar um
// nó suja os ASCENDENTES (o layout precisa dos pais); aqui, mudar um nó
// suja os DESCENDENTES (a global de um filho é composta da do pai). A
// LOCAL de um nó só depende de TRÊS coisas — o próprio estilo, o rect-base
// do nó e o rect-base do PAI imediato — e a passagem vigia as TRÊS (as
// duas primeiras no próprio; a terceira herda do pai na descida).
#include "ui2/UITransformEngine.h"

namespace vv {
namespace ui2 {

namespace {

inline bool rect_eq(const Rect& a, const Rect& b) noexcept {
    return a.pos.x == b.pos.x && a.pos.y == b.pos.y &&
           a.size.w == b.size.w && a.size.h == b.size.h;
}

} // namespace

// ---------------------------------------------------------------------------
// construção / registos (a tabela lateral por UID — nunca uma segunda árvore)
// ---------------------------------------------------------------------------
UITransformEngine::UITransformEngine() {
    records_.reserve(64);
}

UITransformEngine::~UITransformEngine() = default;

UITransformEngine::TRecord& UITransformEngine::ensure_record(UID id) {
    return records_[id.value()];
}

UITransformEngine::TRecord* UITransformEngine::find_record(UID id) {
    auto it = records_.find(id.value());
    return it == records_.end() ? nullptr : &it->second;
}

const UITransformEngine::TRecord* UITransformEngine::find_record(UID id) const {
    auto it = records_.find(id.value());
    return it == records_.end() ? nullptr : &it->second;
}

std::size_t UITransformEngine::record_count() const noexcept {
    return records_.size();
}

// ---------------------------------------------------------------------------
// estilos
// ---------------------------------------------------------------------------
void UITransformEngine::set_transform(UIDocument& doc, UID id,
                                      TransformStyle estilo) {
    ensure_record(id).style = estilo;
    invalidate(doc, id);   // o caminho seguro: o nó E a subárvore
}

TransformStyle& UITransformEngine::transform_of(UID id) {
    // BRUTO por contrato: o chamador é o editor — invalidate() depois.
    return ensure_record(id).style;
}

const TransformStyle* UITransformEngine::find_transform(UID id) const {
    const TRecord* r = find_record(id);
    return r == nullptr ? nullptr : &r->style;
}

void UITransformEngine::forget(UID id) {
    records_.erase(id.value());
}

void UITransformEngine::clear() {
    records_.clear();
    any_dirty_ = true;
}

// ---------------------------------------------------------------------------
// invalidação (o nó E os DESCENDENTES — a transformação desce)
// ---------------------------------------------------------------------------
void UITransformEngine::invalidate(UIDocument& doc, UID id) {
    TRecord* r = find_record(id);
    if (r != nullptr) {
        r->dirty_local = true;    // o estilo pode ter mudado à bruta
        r->dirty_global = true;
    } else {
        ensure_record(id);        // o registo nasce já sujo
        r = find_record(id);
        r->dirty_local = true;
        r->dirty_global = true;
    }
    any_dirty_ = true;

    // a subárvore TODA: as GLOBAIS dos descendentes são compostas da do
    // pai — o nó muda ⇒ TODAS mudam. As LOCAIS dos descendentes NÃO são
    // sujadas (só dependem do próprio estilo e dos rects do nó e do pai
    // imediato — a passagem vigia-os sozinha). O(subárvore) por OPERAÇÃO,
    // nunca por frame (o MESMO padrão O(subárvore) do register_subtree
    // da FASE 1).
    UIComponent* no = doc.find(id);
    if (no != nullptr) {
        no->for_each_in_subtree([this](UIComponent* n) {
            ensure_record(n->id()).dirty_global = true;
            return true;
        });
    }
}

void UITransformEngine::invalidate_all() {
    for (auto& par : records_) {
        par.second.dirty_local = true;
        par.second.dirty_global = true;
    }
    any_dirty_ = true;
}

bool UITransformEngine::needs_update() const noexcept {
    return any_dirty_;
}

// ---------------------------------------------------------------------------
// a fórmula local (a matemática TODA aqui — afervável contra os primitivos)
// ---------------------------------------------------------------------------
Mat2D UITransformEngine::compose_local(const TRecord& rec,
                                       const Rect* rect_pai) const {
    if (!rec.has_base) {
        return Mat2D::identity();   // sem geometria-base: nada a compor
    }

    // a geometria-base (o layout da FASE 2 JÁ saneia os rects — a defesa
    // em profundidade é o contrato da casa, custa 6 comparações)
    const float w = finito(sane0(rec.base_rect.size.w));
    const float h = finito(sane0(rec.base_rect.size.h));
    const float x = finito(rec.base_rect.pos.x);
    const float y = finito(rec.base_rect.pos.y);

    // l — a posição relativa ao PAI (a raiz: a absoluta do documento)
    float lx = x;
    float ly = y;
    if (rect_pai != nullptr) {
        lx = x - finito(rect_pai->pos.x);
        ly = y - finito(rect_pai->pos.y);
    }

    // pv — o pivô em coordenadas locais do CONTEÚDO (clamp01: NaN→0,
    // fora de [0..1]→1 — o contrato da FASE 2 reutilizado)
    const float pvx = clamp01(rec.style.pivot.x) * w;
    const float pvy = clamp01(rec.style.pivot.y) * h;

    // a sanidade do estilo (determinística — nenhum NaN/infinito passa)
    const float posx = finito(rec.style.position.x);
    const float posy = finito(rec.style.position.y);
    const float sx   = finito(rec.style.scale.x);   // negativo = espelho
    const float sy   = finito(rec.style.scale.y);   // legítimo
    float graus = finito(rec.style.rotation_deg);
    graus = std::fmod(graus, 360.f);   // exacto para finitos: ângulos
                                       // acumulados não perdem precisão

    // M_local = T(l + pv + position) · R(θ) · S(s) · T(−pv)
    // (aplicar da DIREITA para a esquerda: o pivô à origem, escala nos
    // eixos do componente, rotação por cima, reposição no sítio do layout
    // deslocado por «position»; a ordem de agrupamento é FIXA — os
    // arredondamentos são determinísticos)
    const Mat2D t_pivo = Mat2D::translation(-pvx, -pvy);
    const Mat2D esc    = Mat2D::scaling(sx, sy);
    const Mat2D rot    = Mat2D::rotation_deg(graus);
    const Mat2D t_sitio =
        Mat2D::translation(lx + pvx + posx, ly + pvy + posy);
    return t_sitio * (rot * (esc * t_pivo));
}

// ---------------------------------------------------------------------------
// a passagem (a descida pré-ordem — o coração do cache da FASE 3)
// ---------------------------------------------------------------------------
void UITransformEngine::walk(UIComponent& no, const Mat2D* m_pai,
                             const Rect* rect_pai, bool pai_global_mudou,
                             bool pai_rect_mudou, UILayoutEngine& layout,
                             std::size_t prof) {
    if (prof > kMaxDepth) {
        // além do corte (o MESMO piso do layout): a subárvore fica SEM
        // transform — registos assentes coerentes (sem cache, sem
        // sujidade pendurada para sempre), o layout segue recusando lá
        settle_beyond_depth(no);
        return;
    }

    TRecord& rec = ensure_record(no.id());

    // 1) o rect-base vigiado (o motor de LAYOUT é consultado em LEITURA —
    //    a geometria-base NUNCA é alterada por aqui)
    const Rect* rect = layout.find_rect(no.id());
    bool rect_mudou;
    if (rect == nullptr) {
        rect_mudou = rec.has_base;   // perdeu a base ⇒ mudou (para nada)
        rec.has_base = false;
    } else {
        rect_mudou = !rec.has_base || !rect_eq(*rect, rec.base_rect);
        rec.base_rect = *rect;
        rec.has_base = true;
    }

    // 2) a LOCAL: suja se o estilo mudou (set_transform/invalidate), se o
    //    rect-base do nó mudou OU se o rect-base do PAI mudou (o «l»
    //    herda-se — a dependência que a descida transporta)
    const bool local_suja =
        rec.dirty_local || rect_mudou || pai_rect_mudou;
    if (local_suja) {
        rec.local = compose_local(rec, rect_pai);
        rec.has_local = true;
        rec.dirty_local = false;
        ++stats_.local_recomputes;
    }

    // 3) a GLOBAL: em cascata — a do pai mudou, a local mudou, ou a
    //    invalidação explícita (set_transform/invalidate sujou a subárvore)
    const bool global_suja =
        local_suja || pai_global_mudou || rec.dirty_global;
    if (global_suja) {
        rec.global = (m_pai != nullptr) ? (*m_pai * rec.local) : rec.local;
        rec.has_global = true;
        rec.dirty_global = false;
        ++stats_.global_recomputes;
    }

    // 4) desce: a global passa POR VALOR (imune ao rehash da tabela quando
    //    os filhos criam registos) e o rect DESTE nó passa como a base do
    //    «l» dos filhos
    const Mat2D m_no = rec.global;
    const Rect* rect_para_filhos = rect;
    const bool global_mudou_para_filhos = global_suja;
    const bool rect_mudou_para_filhos = rect_mudou;

    for (const auto& filho_ptr : no.children()) {
        walk(*filho_ptr, &m_no, rect_para_filhos,
             global_mudou_para_filhos, rect_mudou_para_filhos, layout,
             prof + 1);
    }
}

void UITransformEngine::settle_beyond_depth(UIComponent& no) {
    // os nós além do corte ficam COERENTES: sem base, sem cache, limpos —
    // as consultas devolvem o defeito (nunca inventam identidade numa
    // subárvore não processada) e nenhuma flag fica pendurada
    no.for_each_in_subtree([this](UIComponent* n) {
        TRecord& rec = ensure_record(n->id());
        rec.has_base = false;
        rec.has_local = false;
        rec.has_global = false;
        rec.dirty_local = false;
        rec.dirty_global = false;
        return true;
    });
}

void UITransformEngine::sweep_orphans(UIDocument& doc) {
    // a tabela lateral segue a ÁRVORE ANEXADA: UIDs que já não estão no
    // documento (remoção/destruição/destaque) são varridos — a memória do
    // C33 não acumula detritos de ciclos criar/destruir (o layout da FASE 2
    // aceita registos podres e manda forget() manual; aqui a varredura é
    // automática — a diferença é documentada no relatório)
    ++stats_.orphan_sweeps;
    for (auto it = records_.begin(); it != records_.end();) {
        if (!doc.contains(UID(it->first))) {
            it = records_.erase(it);
        } else {
            ++it;
        }
    }
}

// ---------------------------------------------------------------------------
// execução (o layout PRIMEIRO; o transform depois — o contrato da ordem)
// ---------------------------------------------------------------------------
bool UITransformEngine::update(UIDocument& doc, UILayoutEngine& layout) {
    invalidate_all();   // completa: recompõe tudo
    return update_if_dirty(doc, layout);
}

bool UITransformEngine::update_if_dirty(UIDocument& doc,
                                        UILayoutEngine& layout) {
    ++stats_.updates;

    // a varredura de órfãos corre SEMPRE (O(registros) consultas O(1) —
    // barata e robusta contra qualquer criar/remover entre passagens)
    sweep_orphans(doc);

    UIComponent* raiz = doc.root();
    if (raiz == nullptr) {
        any_dirty_ = false;   // sem árvore não há transformação viva
        return false;
    }

    walk(*raiz, nullptr, nullptr, false, false, layout, 0);
    any_dirty_ = false;
    return true;
}

// ---------------------------------------------------------------------------
// resultados (as matrizes em cache do último update — O(1) por consulta)
// ---------------------------------------------------------------------------
const Mat2D* UITransformEngine::find_local_matrix(UID id) const {
    const TRecord* r = find_record(id);
    return (r != nullptr && r->has_local) ? &r->local : nullptr;
}

const Mat2D* UITransformEngine::find_global_matrix(UID id) const {
    const TRecord* r = find_record(id);
    return (r != nullptr && r->has_global) ? &r->global : nullptr;
}

Mat2D UITransformEngine::local_matrix_of(UID id, Mat2D defeito) const {
    const Mat2D* m = find_local_matrix(id);
    return (m != nullptr) ? *m : defeito;
}

Mat2D UITransformEngine::global_matrix_of(UID id, Mat2D defeito) const {
    const Mat2D* m = find_global_matrix(id);
    return (m != nullptr) ? *m : defeito;
}

// ---------------------------------------------------------------------------
// o rectângulo transformado (os quatro cantos pela global em cache)
// ---------------------------------------------------------------------------
bool UITransformEngine::try_transformed_quad(UID id, Quad* out) const {
    const TRecord* r = find_record(id);
    if (r == nullptr || out == nullptr || !r->has_global || !r->has_base) {
        return false;   // sem base/sem cache: não inventa valor
    }
    const float w = sane0(r->base_rect.size.w);
    const float h = sane0(r->base_rect.size.h);
    const Mat2D& m = r->global;
    out->p[0] = m.transform_point(Vec2{0.f, 0.f});
    out->p[1] = m.transform_point(Vec2{w, 0.f});
    out->p[2] = m.transform_point(Vec2{w, h});
    out->p[3] = m.transform_point(Vec2{0.f, h});
    return true;
}

Quad UITransformEngine::transformed_quad_of(UID id, Quad defeito) const {
    Quad q;
    if (try_transformed_quad(id, &q)) {
        return q;
    }
    return defeito;
}

// ---------------------------------------------------------------------------
// conversões de pontos (local ⇄ global; entre componentes)
// ---------------------------------------------------------------------------
Vec2 UITransformEngine::local_to_global(UID id, Vec2 ponto) const {
    Vec2 out;
    if (try_local_to_global(id, ponto, &out)) {
        return out;
    }
    return ponto;   // a política documentada: sem transform, o espaço é
                    // o próprio — nunca um valor inventado
}

bool UITransformEngine::try_local_to_global(UID id, Vec2 ponto,
                                            Vec2* out) const {
    const TRecord* r = find_record(id);
    if (r == nullptr || !r->has_global || out == nullptr) {
        return false;
    }
    *out = r->global.transform_point(ponto);
    return true;
}

Vec2 UITransformEngine::global_to_local(UID id, Vec2 ponto) const {
    Vec2 out;
    if (try_global_to_local(id, ponto, &out)) {
        return out;
    }
    return ponto;   // a mesma política (sem matriz OU não invertível)
}

bool UITransformEngine::try_global_to_local(UID id, Vec2 ponto,
                                            Vec2* out) const {
    const TRecord* r = find_record(id);
    if (r == nullptr || !r->has_global || out == nullptr) {
        return false;
    }
    Mat2D inversa;
    if (!r->global.invert(&inversa)) {
        return false;   // singular (escala zero/inválida): recusa
    }
    *out = inversa.transform_point(ponto);
    return true;
}

bool UITransformEngine::try_convert_point(UID de, Vec2 ponto, UID para,
                                          Vec2* out) const {
    const TRecord* r_de = find_record(de);
    const TRecord* r_para = find_record(para);
    if (r_de == nullptr || r_para == nullptr || !r_de->has_global ||
        !r_para->has_global || out == nullptr) {
        return false;
    }
    Mat2D inversa_para;
    if (!r_para->global.invert(&inversa_para)) {
        return false;
    }
    // conteúdo-de → global → conteúdo-para: (M_para⁻¹ · M_de) · ponto
    const Mat2D total = inversa_para * r_de->global;
    *out = total.transform_point(ponto);
    return true;
}

} // namespace ui2
} // namespace vv
