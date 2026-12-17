// ui2/UILayoutEngine.cpp — ILLUSION UI 2.0 (FASE 2 — Layout Engine): o motor.
//
// A implementação das duas etapas determinísticas (Measure/Arrange) descritas
// no UILayoutEngine.h, com TODA a matemática visível e afervável:
//
//  MEASURE — «quanto precisas?»: disp desce, a necessidade sobe no MESMO
//   passe (sem dependência de resultados de ARRANGE ⇒ sem ciclos). Os
//   contentores medem os filhos com o EIXO DE EMPILHAMENTO infinito.
//  ARRANGE — «ficas aqui, com este tamanho»: âncoras/offsets/modos/
//   limites/aspecto resolvem-se contra o rectângulo de conteúdo REAL do
//   pai; os contentores empilham, distribuem o sobrado e alinham.
//
// Tudo em coordenadas LÓGICAS (palco 1280×720, Y para baixo); o renderer
// futuro converte com o ViewportResolver. Zero GL, zero Android, zero JNI.
#include "ui2/UILayoutEngine.h"

namespace vv {
namespace ui2 {

namespace {

inline bool rect_eq(const Rect& a, const Rect& b) noexcept {
    return a.pos.x == b.pos.x && a.pos.y == b.pos.y &&
           a.size.w == b.size.w && a.size.h == b.size.h;
}

/// Um eixo resolvido (posição + dimensão).
struct Ext {
    float pos  = 0.f;
    float size = 0.f;
};

/// O vão entre as duas âncoras de um eixo (negativo tratado como pontual).
inline float anchor_span(float a_min, float a_max) noexcept {
    const float s = a_max - a_min;
    return (s > 0.f) ? s : 0.f;
}

/// Sanitização final de uma medida (NaN/infinito → 0).
inline float finite_or_zero(float v) noexcept {
    return (v == v && v < kInf) ? v : 0.f;
}

/// Os OFFSETS aceitam negativos legítimos (estrangular a âncora) mas
/// nunca NaN/±infinito — a posição tem de ser sempre um número.
inline float fin(float v) noexcept {
    return (v == v && v < kInf && v > -kInf) ? v : 0.f;
}

/// Compõe o rectângulo final a partir dos dois eixos: aspecto (a largura
/// manda, h = w/rácio) e os limites de novo no eixo afectado (os limites
/// vencem o rácio — documentado e afervado).
inline Rect compose_rect(const Ext& x, const Ext& y,
                          const LayoutStyle& st) {
    Rect r;
    r.pos = {x.pos, y.pos};
    r.size = {x.size, y.size};
    if (st.keep_aspect && st.aspect > 0.f && st.aspect == st.aspect) {
        r.size.h = clamp_extent(r.size.w / st.aspect, st.limits.min_h,
                               st.limits.max_h);
    }
    return r;
}

} // namespace

// ---------------------------------------------------------------------------
// construção
// ---------------------------------------------------------------------------
UILayoutEngine::UILayoutEngine() : UILayoutEngine(LogicalResolution{}) {}

UILayoutEngine::UILayoutEngine(LogicalResolution ref) : viewport_(ref) {
    records_.reserve(64);
}

UILayoutEngine::~UILayoutEngine() = default;

// ---------------------------------------------------------------------------
// registos (a tabela lateral por UID — nunca uma segunda árvore)
// ---------------------------------------------------------------------------
UILayoutEngine::Record& UILayoutEngine::ensure_record(UID id) {
    return records_[id.value()];
}

UILayoutEngine::Record* UILayoutEngine::find_record(UID id) {
    auto it = records_.find(id.value());
    return it == records_.end() ? nullptr : &it->second;
}

LayoutStyle& UILayoutEngine::style_of(UID id) {
    // BRUTO por contrato: o chamador é o editor — invalidate() depois.
    return ensure_record(id).style;
}

const LayoutStyle* UILayoutEngine::find_style(UID id) const {
    auto it = records_.find(id.value());
    return it == records_.end() ? nullptr : &it->second.style;
}

void UILayoutEngine::set_style(UIDocument& doc, UID id, LayoutStyle estilo) {
    ensure_record(id).style = std::move(estilo);
    invalidate(doc, id);   // o caminho seguro: suja o nó e os ascendentes
}

void UILayoutEngine::forget(UID id) {
    records_.erase(id.value());
}

void UILayoutEngine::clear() {
    records_.clear();
    any_dirty_ = true;
}

void UILayoutEngine::set_intrinsic_provider(IntrinsicFn provedor) {
    intrinsic_provider_ = std::move(provedor);
    invalidate_all();   // um provedor novo pode mudar qualquer intrínseco
}

void UILayoutEngine::set_intrinsic_size(UIDocument& doc, UID id,
                                        Size tamanho) {
    Record& r = ensure_record(id);
    r.style.has_intrinsic = true;
    r.style.intrinsic = tamanho;
    invalidate(doc, id);
}

// ---------------------------------------------------------------------------
// invalidação
// ---------------------------------------------------------------------------
void UILayoutEngine::mark_dirty_chain(UIComponent* no) {
    while (no != nullptr) {
        ensure_record(no->id()).dirty = true;
        no = no->parent();
    }
    any_dirty_ = true;
}

void UILayoutEngine::invalidate(UIDocument& doc, UID id) {
    UIComponent* no = doc.find(id);
    if (no != nullptr) {
        mark_dirty_chain(no);   // o nó E o caminho até à raiz
        return;
    }
    Record* r = find_record(id);   // destacado: suja o registo, não a árvore
    if (r != nullptr) {
        r->dirty = true;
        any_dirty_ = true;
    }
}

void UILayoutEngine::invalidate_all() {
    for (auto& par : records_) {
        par.second.dirty = true;
    }
    any_dirty_ = true;
}

bool UILayoutEngine::needs_layout() const noexcept {
    return any_dirty_ || viewport_.revision() != viewport_epoch_;
}

// ---------------------------------------------------------------------------
// intrínsecos
// ---------------------------------------------------------------------------
Size UILayoutEngine::intrinsic_of(const UIComponent& no,
                                   const LayoutStyle& st) const {
    Size s;
    if (st.has_intrinsic) {
        s = st.intrinsic;   // o manual vence
    } else if (intrinsic_provider_) {
        s = intrinsic_provider_(no);
    }
    s.w = finite_or_zero(sane0(s.w));   // nunca confiamos no provedor cego
    s.h = finite_or_zero(sane0(s.h));
    return s;
}

// ---------------------------------------------------------------------------
// execução
// ---------------------------------------------------------------------------
bool UILayoutEngine::layout(UIDocument& doc) {
    invalidate_all();   // completa: recalcula tudo
    return full_pass(doc);
}

bool UILayoutEngine::layout_if_dirty(UIDocument& doc) {
    if (viewport_.revision() != viewport_epoch_ ||
        doc.size() != last_doc_size_) {
        invalidate_all();
    } else if (!any_dirty_) {
        return true;   // nada sujo, mundo igual: ZERO trabalho
    }
    return full_pass(doc);
}

bool UILayoutEngine::full_pass(UIDocument& doc) {
    last_error_ = LayoutError::None;
    UIComponent* raiz = doc.root();
    if (raiz == nullptr) {
        last_error_ = LayoutError::NoRoot;
        last_doc_size_   = doc.size();
        viewport_epoch_  = viewport_.revision();
        any_dirty_ = false;
        return false;
    }

    // a área de ancoragem da raiz vem do estilo da própria raiz
    Record& rec_raiz = ensure_record(raiz->id());
    const Rect area = root_area(rec_raiz.style);

    // MEASURE (a disponibilidade desce; as necessidades sobem no mesmo passo)
    measure(*raiz, area.size.w, area.size.h, 0);

    // ARRANGE (a raiz resolve-se contra a sua área)
    Ext x, y;
    resolve_extent_x(rec_raiz, area, &x.pos, &x.size);
    resolve_extent_y(rec_raiz, area, &y.pos, &y.size);
    const Rect r = compose_rect(x, y, rec_raiz.style);
    place_child(*raiz, r, 0);

    last_doc_size_  = doc.size();
    viewport_epoch_ = viewport_.revision();
    any_dirty_ = false;
    return last_error_ == LayoutError::None;
}

Rect UILayoutEngine::root_area(const LayoutStyle& st) const {
    switch (st.area) {
        case AreaRef::FullViewport: return viewport_.logical_visible();
        case AreaRef::SafeArea:     return viewport_.safe_area_logical();
        case AreaRef::Reference:
        default:                    return viewport_.reference();
    }
}

// ---------------------------------------------------------------------------
// MEASURE — «quanto precisas?» (disp desce, necessidade sobe)
// ---------------------------------------------------------------------------
Size UILayoutEngine::measure(UIComponent& no, float disp_w, float disp_h,
                             std::size_t prof) {
    Record& rc = ensure_record(no.id());

    // atalho incremental: ramo limpo com a MESMA disponibilidade ⇒ cache
    if (!rc.dirty && rc.has_measured &&
        rc.avail.w == disp_w && rc.avail.h == disp_h) {
        return rc.measured;
    }

    if (prof > kMaxDepth) {
        last_error_ = LayoutError::DepthExceeded;
        rc.avail = {disp_w, disp_h};
        rc.measured = {0.f, 0.f};
        rc.has_measured = true;
        return rc.measured;
    }
    rc.avail = {disp_w, disp_h};

    const LayoutStyle& st = rc.style;
    const float pad_l = sane0(st.padding.left);
    const float pad_r = sane0(st.padding.right);
    const float pad_t = sane0(st.padding.top);
    const float pad_b = sane0(st.padding.bottom);
    const float gap  = sane0(st.spacing);

    // o conteúdo medido dos contentores (o Hug de um contentor É isto)
    Size conteudo {0.f, 0.f};

    if (st.container != ContainerKind::None) {
        // filhos de um contentor: eixo CRUZADO com o interior, eixo de
        // EMPILHAMENTO INFINITO — «quanto precisas?» sem o contentor impor
        const float inner_w = (disp_w > pad_l + pad_r)
                                  ? (disp_w - pad_l - pad_r) : 0.f;
        const float inner_h = (disp_h > pad_t + pad_b)
                                  ? (disp_h - pad_t - pad_b) : 0.f;
        bool primeiro = true;
        for (const auto& filho_ptr : no.children()) {
            UIComponent& filho = *filho_ptr;
            const Size m = (st.container == ContainerKind::Column)
                               ? measure(filho, inner_w, kInf, prof + 1)
                               : measure(filho, kInf, inner_h, prof + 1);
            if (st.container == ContainerKind::Column) {
                conteudo.h += m.h + (primeiro ? 0.f : gap);
                if (m.w > conteudo.w) conteudo.w = m.w;
            } else {
                conteudo.w += m.w + (primeiro ? 0.f : gap);
                if (m.h > conteudo.h) conteudo.h = m.h;
            }
            primeiro = false;
        }
    } else {
        // pais simples: os filhos são medidos com a ESTIMATIVA (disp −
        // padding) — só as folhas Hug a usam de facto (o intrínseco não
        // depende da disponibilidade; o arranjo final resolve o resto)
        for (const auto& filho_ptr : no.children()) {
            UIComponent& filho = *filho_ptr;
            const float fw = (disp_w > pad_l + pad_r)
                                 ? (disp_w - pad_l - pad_r) : 0.f;
            const float fh = (disp_h > pad_t + pad_b)
                                 ? (disp_h - pad_t - pad_b) : 0.f;
            measure(filho, fw, fh, prof + 1);
        }
    }

    // a MEDIÇÃO por eixo (estimativas honestas; o arranjo é que finaliza)
    float w = 0.f;
    float h = 0.f;
    const Size intr = (st.container == ContainerKind::None)
                          ? intrinsic_of(no, st) : Size{};

    switch (st.width_mode) {
        case SizeMode::Fixed:
            w = clamp_extent(st.fixed.w, st.limits.min_w, st.limits.max_w);
            break;
        case SizeMode::Stretch: {
            const float spanv = anchor_span(clamp01(st.anchors.min_x),
                                            clamp01(st.anchors.max_x));
            if (disp_w == kInf) {
                // sem estimativa: o vão infinito declara os limites
                w = (spanv > 0.f)
                        ? finite_or_zero(tame_inf(clamp_extent(
                              kInf, st.limits.min_w, st.limits.max_w),
                              st.limits.min_w, st.limits.max_w))
                        : clamp_extent(-(fin(st.offsets.left) + fin(st.offsets.right)),
                                        st.limits.min_w, st.limits.max_w);
            } else {
                w = clamp_extent(spanv * disp_w -
                                     (fin(st.offsets.left) + fin(st.offsets.right)),
                                 st.limits.min_w, st.limits.max_w);
            }
            break;
        }
        case SizeMode::Hug:
            if (st.container != ContainerKind::None) {
                w = clamp_extent(conteudo.w + pad_l + pad_r, st.limits.min_w,
                                 st.limits.max_w);
            } else {
                w = clamp_extent(intr.w, st.limits.min_w, st.limits.max_w);
            }
            break;
        case SizeMode::Fill:
            if (disp_w == kInf) {
                // disponibilidade infinita: declara o máximo (ou o mínimo)
                w = finite_or_zero(tame_inf(
                      clamp_extent(kInf, st.limits.min_w, st.limits.max_w),
                      st.limits.min_w, st.limits.max_w));
            } else {
                w = clamp_extent(disp_w, st.limits.min_w, st.limits.max_w);
            }
            break;
    }

    switch (st.height_mode) {
        case SizeMode::Fixed:
            h = clamp_extent(st.fixed.h, st.limits.min_h, st.limits.max_h);
            break;
        case SizeMode::Stretch: {
            const float spanv = anchor_span(clamp01(st.anchors.min_y),
                                            clamp01(st.anchors.max_y));
            if (disp_h == kInf) {
                h = (spanv > 0.f)
                        ? finite_or_zero(tame_inf(clamp_extent(
                              kInf, st.limits.min_h, st.limits.max_h),
                              st.limits.min_h, st.limits.max_h))
                        : clamp_extent(-(fin(st.offsets.top) + fin(st.offsets.bottom)),
                                        st.limits.min_h, st.limits.max_h);
            } else {
                h = clamp_extent(spanv * disp_h -
                                     (fin(st.offsets.top) + fin(st.offsets.bottom)),
                                 st.limits.min_h, st.limits.max_h);
            }
            break;
        }
        case SizeMode::Hug:
            if (st.container != ContainerKind::None) {
                h = clamp_extent(conteudo.h + pad_t + pad_b, st.limits.min_h,
                                 st.limits.max_h);
            } else {
                h = clamp_extent(intr.h, st.limits.min_h, st.limits.max_h);
            }
            break;
        case SizeMode::Fill:
            if (disp_h == kInf) {
                h = finite_or_zero(tame_inf(
                      clamp_extent(kInf, st.limits.min_h, st.limits.max_h),
                      st.limits.min_h, st.limits.max_h));
            } else {
                h = clamp_extent(disp_h, st.limits.min_h, st.limits.max_h);
            }
            break;
    }

    Size med{w, h};
    finalize_size(&med, st);
    rc.measured = med;
    rc.has_measured = true;
    return rc.measured;
}

void UILayoutEngine::finalize_size(Size* s, const LayoutStyle& st) const {
    s->w = finite_or_zero(s->w);
    s->h = finite_or_zero(s->h);
    if (st.keep_aspect && st.aspect > 0.f && st.aspect == st.aspect) {
        s->h = clamp_extent(s->w / st.aspect, st.limits.min_h,
                            st.limits.max_h);
        s->h = finite_or_zero(s->h);
    }
}
/// A medida finaliza com o RÁCIO (a largura manda: h = w/rácio, clampeado
/// aos limites de altura) e a sanidade (NaN/infinito → 0). Idempotente com
/// o compose_rect do arranjo — os contentores Hug medem os filhos já com o
/// rácio aplicado.

// ---------------------------------------------------------------------------
// ARRANGE — «ficas aqui, com este tamanho»
// ---------------------------------------------------------------------------
void UILayoutEngine::resolve_extent_x(const Record& rec, const Rect& area,
                                       float* pos_x, float* tam_x) const {
    const LayoutStyle& st = rec.style;
    const float lo = st.limits.min_w;
    const float hi = st.limits.max_w;
    const float a_min = clamp01(st.anchors.min_x);
    const float a_max = clamp01(st.anchors.max_x);
    const float off_l = fin(st.offsets.left);
    const float off_r = fin(st.offsets.right);
    const float base = area.pos.x + a_min * area.size.w;   // aresta mín

    switch (st.width_mode) {
        case SizeMode::Fixed:
            *tam_x = clamp_extent(st.fixed.w, lo, hi);
            *pos_x = base + off_l;
            break;
        case SizeMode::Stretch: {
            // as DUAS arestas ancoradas (âncora pontual: os offsets
            // estrangulam o ponto — offsets negativos esticam à volta)
            const float esq = base + off_l;
            const float dir = area.pos.x + a_max * area.size.w - off_r;
            *pos_x = esq;
            *tam_x = clamp_extent(dir - esq, lo, hi);
            break;
        }
        case SizeMode::Hug:
            *tam_x = clamp_extent(rec.has_measured ? rec.measured.w : 0.f,
                                  lo, hi);
            *pos_x = base + off_l;
            break;
        case SizeMode::Fill:
            // ocupa o disponível do pai; os offsets são MARGENS
            *pos_x = area.pos.x + off_l;
            *tam_x = clamp_extent(area.size.w - (off_l + off_r), lo, hi);
            break;
    }
}

void UILayoutEngine::resolve_extent_y(const Record& rec, const Rect& area,
                                       float* pos_y, float* tam_y) const {
    const LayoutStyle& st = rec.style;
    const float lo = st.limits.min_h;
    const float hi = st.limits.max_h;
    const float a_min = clamp01(st.anchors.min_y);
    const float a_max = clamp01(st.anchors.max_y);
    const float off_t = fin(st.offsets.top);
    const float off_b = fin(st.offsets.bottom);
    const float base = area.pos.y + a_min * area.size.h;

    switch (st.height_mode) {
        case SizeMode::Fixed:
            *tam_y = clamp_extent(st.fixed.h, lo, hi);
            *pos_y = base + off_t;
            break;
        case SizeMode::Stretch: {
            const float sup = base + off_t;
            const float inf = area.pos.y + a_max * area.size.h - off_b;
            *pos_y = sup;
            *tam_y = clamp_extent(inf - sup, lo, hi);
            break;
        }
        case SizeMode::Hug:
            *tam_y = clamp_extent(rec.has_measured ? rec.measured.h : 0.f,
                                  lo, hi);
            *pos_y = base + off_t;
            break;
        case SizeMode::Fill:
            *pos_y = area.pos.y + off_t;
            *tam_y = clamp_extent(
                area.size.h - (off_t + off_b), lo, hi);
            break;
    }
}

/// Coloca um filho no rectângulo decidido pelo pai e desce SE o ramo
/// precisar (sujo, inédito ou com o rectângulo alterado) — os ramos
/// limpos e iguais ficam INTOCADOS (a invalidação da FASE 2).
void UILayoutEngine::place_child(UIComponent& filho, const Rect& novo_rect,
                                 std::size_t prof) {
    Record& rc = ensure_record(filho.id());
    const bool trabalho =
        rc.dirty || !rc.has_rect || !rect_eq(rc.rect, novo_rect);
    if (!trabalho) {
        return;   // limpo e igual: o ramo já está correcto
    }
    rc.rect = novo_rect;
    rc.has_rect = true;

    if (prof > kMaxDepth) {
        // além do limite: o rectângulo fica colado, a descida PARA
        last_error_ = LayoutError::DepthExceeded;
        return;
    }

    // o conteúdo do filho = o seu rectângulo menos o seu padding
    const LayoutStyle& st = rc.style;
    const Insets pad{sane0(st.padding.left), sane0(st.padding.right),
                     sane0(st.padding.top), sane0(st.padding.bottom)};
    arrange_children(filho, novo_rect.inset(pad), prof + 1);
    rc.dirty = false;   // o ramo inteiro ficou tratado
}

/// O arranjo dos FILHOS de um nó (o nó já tem rectângulo final).
void UILayoutEngine::arrange_children(UIComponent& pai, const Rect& conteudo,
                                       std::size_t prof) {
    Record& rec = ensure_record(pai.id());
    if (rec.style.container == ContainerKind::None) {
        // pai simples: cada filho resolve-se pelas SUAS âncoras/modos
        for (const auto& filho_ptr : pai.children()) {
            UIComponent& filho = *filho_ptr;
            Record& fr = ensure_record(filho.id());
            Ext x, y;
            resolve_extent_x(fr, conteudo, &x.pos, &x.size);
            resolve_extent_y(fr, conteudo, &y.pos, &y.size);
            const Rect r = compose_rect(x, y, fr.style);
            place_child(filho, r, prof);
        }
        return;
    }
    arrange_container(pai, rec, conteudo, prof);
}

/// COLUMN/ROW: empilha os filhos, distribui o sobrado pelos Fill e alinha
/// os Fixed/Hug no eixo cruzado (a posição é DO MOTOR, nunca do editor).
void UILayoutEngine::arrange_container(UIComponent& pai, Record& rec,
                                        const Rect& conteudo,
                                        std::size_t prof) {
    const LayoutStyle& st = rec.style;
    const bool coluna = (st.container == ContainerKind::Column);
    const float gap = sane0(st.spacing);
    const auto& filhos = pai.children();
    const std::size_t n = filhos.size();
    if (n == 0) {
        return;   // contentor vazio: nada para organizar
    }

    // 1) tamanho de cada filho no EIXO DE EMPILHAMENTO (+ Fill à espera)
    scratch_size_.assign(n, 0.f);
    float base = 0.f;
    std::size_t n_fill = 0;
    bool primeiro = true;
    for (std::size_t i = 0; i < n; ++i) {
        Record& fr = ensure_record(filhos[i]->id());
        float tam = 0.f;
        const SizeMode modo =
            coluna ? fr.style.height_mode : fr.style.width_mode;
        if (modo == SizeMode::Fixed) {
            tam = coluna
                     ? clamp_extent(fr.style.fixed.h, fr.style.limits.min_h,
                                    fr.style.limits.max_h)
                     : clamp_extent(fr.style.fixed.w, fr.style.limits.min_w,
                                    fr.style.limits.max_w);
        } else if (modo == SizeMode::Hug) {
            tam = coluna
                     ? clamp_extent(
                           fr.has_measured ? fr.measured.h : 0.f,
                           fr.style.limits.min_h, fr.style.limits.max_h)
                     : clamp_extent(
                           fr.has_measured ? fr.measured.w : 0.f,
                           fr.style.limits.min_w, fr.style.limits.max_w);
        } else if (modo == SizeMode::Fill) {
            ++n_fill;   // a quota do sobrado resolve-o adiante
        } else {       // Stretch: as âncoras contra o CONTEÚDO
            Ext e;
            if (coluna) {
                resolve_extent_y(fr, conteudo, &e.pos, &e.size);
            } else {
                resolve_extent_x(fr, conteudo, &e.pos, &e.size);
            }
            tam = e.size;
        }
        scratch_size_[i] = tam;
        base += tam + (primeiro ? 0.f : gap);
        primeiro = false;
    }

    // 2) o sobrado e a QUOTA igual de cada Fill (uma só volta, sem
    //    redistribuição iterativa — determinístico e documentado)
    const float disp_eixo = coluna ? conteudo.size.h : conteudo.size.w;
    const float extra = (disp_eixo > base) ? (disp_eixo - base) : 0.f;
    if (n_fill > 0) {
        const float quota = extra / static_cast<float>(n_fill);
        for (std::size_t i = 0; i < n; ++i) {
            Record& fr = ensure_record(filhos[i]->id());
            const SizeMode modo =
                coluna ? fr.style.height_mode : fr.style.width_mode;
            if (modo == SizeMode::Fill) {
                scratch_size_[i] = coluna
                    ? clamp_extent(quota, fr.style.limits.min_h,
                                   fr.style.limits.max_h)
                    : clamp_extent(quota, fr.style.limits.min_w,
                                   fr.style.limits.max_w);
            }
        }
    }

    // 3) empacotamento (só quando NÃO há Fill a comer o sobrado)
    const float extra_pack = (n_fill > 0) ? 0.f : extra;
    float pack = 0.f;
    if (coluna) {
        pack = (st.child_align_v == VAlign::Center)
                   ? extra_pack * 0.5f
                   : (st.child_align_v == VAlign::End) ? extra_pack : 0.f;
    } else {
        pack = (st.child_align_h == HAlign::Center)
                   ? extra_pack * 0.5f
                   : (st.child_align_h == HAlign::End) ? extra_pack : 0.f;
    }

    // 4) colocação: o cursor avança no eixo de empilhamento; o eixo
    //    cruzado resolve-se por filho (âncoras OU alinhamento)
    float cursor = (coluna ? conteudo.pos.y : conteudo.pos.x) + pack;
    for (std::size_t i = 0; i < n; ++i) {
        UIComponent& filho = *filhos[i];
        Record& fr = ensure_record(filho.id());
        const SizeMode modo_cruz =
            coluna ? fr.style.width_mode : fr.style.height_mode;

        Ext cruz;
        if (coluna) {
            resolve_extent_x(fr, conteudo, &cruz.pos, &cruz.size);
        } else {
            resolve_extent_y(fr, conteudo, &cruz.pos, &cruz.size);
        }

        // Fixed/Hug no cruzado: o ALINHAMENTO posiciona (a âncora desse
        // eixo cede — o contentor é quem organiza)
        if (modo_cruz == SizeMode::Fixed || modo_cruz == SizeMode::Hug) {
            const float largura_cruz = coluna ? conteudo.size.w
                                             : conteudo.size.h;
            const float desvio =
                (coluna ? (st.child_align_h == HAlign::Center)
                        : (st.child_align_v == VAlign::Center))
                    ? (largura_cruz - cruz.size) * 0.5f
                    : (coluna ? (st.child_align_h == HAlign::End)
                              : (st.child_align_v == VAlign::End))
                          ? (largura_cruz - cruz.size)
                          : 0.f;
            cruz.pos = (coluna ? conteudo.pos.x : conteudo.pos.y) + desvio;
        }

        Ext pilha;
        if (coluna) {
            pilha.pos  = cursor;
            pilha.size = scratch_size_[i];
            const Rect r = compose_rect(cruz, pilha, fr.style);
            place_child(filho, r, prof);
            cursor += r.size.h + gap;
        } else {
            pilha.pos  = cursor;
            pilha.size = scratch_size_[i];
            const Rect r = compose_rect(pilha, cruz, fr.style);
            place_child(filho, r, prof);
            cursor += r.size.w + gap;
        }
    }
}

// ---------------------------------------------------------------------------
// resultados
// ---------------------------------------------------------------------------
const Rect* UILayoutEngine::find_rect(UID id) const {
    auto it = records_.find(id.value());
    return (it == records_.end() || !it->second.has_rect) ? nullptr
                                                          : &it->second.rect;
}

Rect UILayoutEngine::rect_of(UID id, Rect defeito) const {
    const Rect* r = find_rect(id);
    return (r != nullptr) ? *r : defeito;
}

const Size* UILayoutEngine::find_measured(UID id) const {
    auto it = records_.find(id.value());
    return (it == records_.end() || !it->second.has_measured)
               ? nullptr
               : &it->second.measured;
}

} // namespace ui2
} // namespace vv
