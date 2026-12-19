// ui2/UIInspector.cpp — ILLUSION UI 2.0 (FASE 7 — o INSPECTOR: o complemento).
//
// O MODELO: a leitura vai às tabelas REAIS (F1 árvore, F2 layout, F3
// transform, F4 pintura, F5 componentes); a escrita segue os CAMINHOS
// SEGUROS de sempre — set_transform (que invalida o nó E a subárvore),
// style_of+invalidate do layout, set_paint do renderer, style_of do
// estado — nenhum sistema paralelo, nenhuma segunda matriz.
//
// A LISTA por elemento (a honestidade da ordem — «conforme os dados
// realmente suportados»):
//   identificação  : nome (Text) · tipo (Info) · uid (Info) · pai (Info)
//                    · filhos (Info)
//   geometria-base: rect.x/.y/.w/.h (Info — o rect é ARRANJADO, derivado;
//                    a EDIÇÃO de posição é a da TRANSFORMAÇÃO, a visual)
//   transformação  : pos.x/.y · rot · esc.x/.y · piv.x/.y (Float — o
//                    TransformStyle da F3, escrita por set_transform)
//   aparência      : alfa (0..1) · visivel (0/1) · raio · borda.px ·
//                    fill.r/g/b/a (Float — ComponentStyle.alpha + a
//                    PaintStyle da F4)
//   por tipo       : texto (Text — os portadores de texto) · imagem (Text
//                    — o Image) · valor/vmin/vmax (Float — os portadores
//                    de valor) · inset/esc.fonte/alinh (Float/Text — os
//                    portadores de texto) · espac (Float — os contentores
//                    Column/Row) · largura/altura (Float — SÓ quando o
//                    modo do eixo é Fixed, a dimensão explícita real)
//   estado         : knob.x/.y (Info — o estado do joystick em execução)
//
// A RECUSA determinística: NaN/infinito não escreve; chaves Info não
// escrevem; o que o tipo não suporta nem aparece; a selecção morta
// auto-limpa SEM apresentar nada.
#include "ui2/UIInspector.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "ui2/UIComponent.h"
#include "ui2/UIComponents.h"
#include "ui2/UIDocument.h"
#include "ui2/UILayoutEngine.h"
#include "ui2/UITransformEngine.h"
#include "ui2/UIRenderer.h"

namespace vv {
namespace ui2 {

namespace {

/// Cópia truncada honesta (o buffer FIXO da casa — o texto da F5 é
/// char[96], a referência de imagem char[64]).
inline void copy_text(char* dst, std::size_t cap, const char* src) noexcept {
    std::size_t i = 0;
    if (src != nullptr) {
        for (; src[i] != '\0' && i + 1 < cap; ++i) {
            dst[i] = src[i];
        }
    }
    dst[i] = '\0';
}

/// O texto portador de conteúdo? (os kinds da F5 com «text» REAL — a
/// derivada do RELATORIO-UI2-FASE5 §2: Button/Label/Card uma linha,
/// Article/Menu/TextInput/TouchControls o buffer multilinha)
inline bool kind_tem_texto(ComponentKind k) noexcept {
    switch (k) {
    case ComponentKind::Label:
    case ComponentKind::Button:
    case ComponentKind::Card:
    case ComponentKind::Article:
    case ComponentKind::Menu:
    case ComponentKind::TextInput:
    case ComponentKind::TouchControls:
        return true;
    default:
        return false;
    }
}

/// O kind portador de VALOR (value/vmin/vmax da ComponentStyle da F5).
inline bool kind_tem_valor(ComponentKind k) noexcept {
    switch (k) {
    case ComponentKind::Slider:
    case ComponentKind::Toggle:
    case ComponentKind::HealthBar:
    case ComponentKind::Scroll:
        return true;
    default:
        return false;
    }
}

/// Contentor com espaçamento entre filhos (a F2).
inline bool kind_eh_contentor(ComponentKind k) noexcept {
    return component_kind_is_container(k);
}

/// Os portadores de INSET da fonte (o gramado da casa na F5).
inline bool kind_tem_inset(ComponentKind k) noexcept {
    return kind_tem_texto(k) || k == ComponentKind::Image;
}

} // namespace

// ---------------------------------------------------------------------------
// a selecção (a sincronização)
// ---------------------------------------------------------------------------
bool UIInspector::select(UID id) {
    if (doc_ == nullptr) {
        ++stats_.select_refused;
        return false;
    }
    // só elementos ANEXADOS ao documento (find vê os vivos — F1)
    if (id.value() == 0 || doc_->find(id) == nullptr) {
        ++stats_.select_refused;
        return false;
    }
    selected_ = id;
    ++stats_.selects;
    return true;
}

void UIInspector::clear_selection() noexcept {
    if (selected_.value() != 0) {
        ++stats_.cleared;
    }
    selected_ = UID{};
}

bool UIInspector::selection_attached() const noexcept {
    if (doc_ == nullptr || selected_.value() == 0) {
        return false;
    }
    return doc_->find(selected_) != nullptr;
}

const UIComponent* UIInspector::selected_node_() noexcept {
    if (doc_ == nullptr || selected_.value() == 0) {
        return nullptr;
    }
    const UIComponent* no = doc_->find(selected_);
    if (no == nullptr) {
        // o auto-clear: o elemento SAIU do documento — a selecção nunca
        // fica podre (o painel do hospedeiro pergunta e esconde)
        selected_ = UID{};
        ++stats_.cleared;
        return nullptr;
    }
    return no;
}

// ---------------------------------------------------------------------------
// a leitura (collect — por OPERAÇÃO, nunca por frame)
// ---------------------------------------------------------------------------
int UIInspector::collect() {
    count_ = 0;
    const UIComponent* no = selected_node_();
    if (no == nullptr || comps_ == nullptr) {
        ++stats_.collects;
        return 0;
    }
    const ComponentStyle* cs = comps_->find_style(no->id());
    if (cs == nullptr) {
        // sem registo de componente a inspecção fica nas propriedades
        // estruturais (o honesto: nada inventado sobre o tipo)
        ++stats_.collects;
        return 0;
    }
    const ComponentKind kind = cs->kind;

    auto addInfo = [&](const char* key, const char* texto) {
        if (count_ >= kMaxProps) return;
        Prop& p = props_[count_++];
        p.key = key;
        p.type = PropType::Info;
        p.editable = false;
        p.value = 0.f;
        p.vmin = 0.f;
        p.vmax = 0.f;
        copy_text(p.text, sizeof(p.text), texto);
    };
    // o Info NUMÉRICO (o rect, os contadores): o valor lido também via
    // prop_float (a leitura segue À MÃO — nada de parse de texto)
    auto addInfoNum = [&](const char* key, float v) {
        if (count_ >= kMaxProps) return;
        Prop& p = props_[count_++];
        p.key = key;
        p.type = PropType::Info;
        p.editable = false;
        p.value = v;
        p.vmin = 0.f;
        p.vmax = 0.f;
        std::snprintf(p.text, sizeof(p.text), "%g", static_cast<double>(v));
    };
    auto addText = [&](const char* key, const char* texto) {
        if (count_ >= kMaxProps) return;
        Prop& p = props_[count_++];
        p.key = key;
        p.type = PropType::Text;
        p.editable = true;
        copy_text(p.text, sizeof(p.text), texto);
    };
    auto addFloat = [&](const char* key, float v, float lo, float hi) {
        if (count_ >= kMaxProps) return;
        Prop& p = props_[count_++];
        p.key = key;
        p.type = PropType::Float;
        p.editable = true;
        p.value = v;
        p.vmin = lo;
        p.vmax = hi;
        std::snprintf(p.text, sizeof(p.text), "%g", static_cast<double>(v));
    };

    // ---- identificação (a F1 — o nome/tipo/pais/filhos REAIS) ----------
    addText("nome", no->name().c_str());
    addInfo("tipo", component_kind_name(kind));
    {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%llu",
                      static_cast<unsigned long long>(no->id().value()));
        addInfo("uid", buf);
    }
    {
        const UIComponent* pai = no->parent();
        addInfo("pai", (pai != nullptr) ? pai->name().c_str() : "—");
    }
    {
        addInfoNum("filhos",
                   static_cast<float>(
                       static_cast<std::uint64_t>(no->child_count())));
    }

    // ---- a geometria-base (F2 — o rect ARRANJADO, derivado: Info) -------
    if (layout_ != nullptr) {
        const Rect* r = layout_->find_rect(no->id());
        if (r != nullptr) {
            addInfoNum("rect.x", r->pos.x);
            addInfoNum("rect.y", r->pos.y);
            addInfoNum("rect.w", r->size.w);
            addInfoNum("rect.h", r->size.h);
        } else {
            addInfo("rect.x", "(sem rect)");
        }
    }

    // ---- a transformação (F3 — o TransformStyle REAL; a escrita é por
    // set_transform: as matrizes/cache/invalidação do motor de sempre)
    {
        const TransformStyle* ts =
            (trans_ != nullptr) ? trans_->find_transform(no->id()) : nullptr;
        const TransformStyle st =
            (ts != nullptr) ? *ts : TransformStyle{};   // a identidade
        addFloat("pos.x", st.position.x, 0.f, 0.f);
        addFloat("pos.y", st.position.y, 0.f, 0.f);
        addFloat("rot", st.rotation_deg, 0.f, 0.f);
        addFloat("esc.x", st.scale.x, 0.f, 0.f);
        addFloat("esc.y", st.scale.y, 0.f, 0.f);
        addFloat("piv.x", st.pivot.x, 0.f, 1.f);
        addFloat("piv.y", st.pivot.y, 0.f, 1.f);
    }

    // ---- a aparência (F5 alfa + F4 pintura — as REAIS) -------------------
    addFloat("alfa", cs->alpha, 0.f, 1.f);
    if (rend_ != nullptr) {
        const PaintStyle* pint = rend_->find_paint(no->id());
        if (pint != nullptr) {
            addFloat("visivel", pint->visible ? 1.f : 0.f, 0.f, 1.f);
            addFloat("raio", pint->radius, 0.f, 0.f);
            addFloat("borda.px", pint->border_width, 0.f, 0.f);
            addFloat("fill.r", pint->fill[0], 0.f, 1.f);
            addFloat("fill.g", pint->fill[1], 0.f, 1.f);
            addFloat("fill.b", pint->fill[2], 0.f, 1.f);
            addFloat("fill.a", pint->fill[3], 0.f, 1.f);
        }
    }

    // ---- as propriedades POR TIPO (a F5 — nada que o tipo não suporte) ----
    if (kind_tem_texto(kind)) {
        addText("texto", cs->text);
    }
    if (kind == ComponentKind::Image) {
        addText("imagem", cs->image_ref);
    }
    if (kind_tem_valor(kind)) {
        addFloat("valor", cs->value, 0.f, 0.f);
        addFloat("vmin", cs->vmin, 0.f, 0.f);
        addFloat("vmax", cs->vmax, 0.f, 0.f);
    }
    if (kind_tem_inset(kind)) {
        addFloat("inset", cs->inset, 0.f, 0.f);
        addFloat("esc.fonte", cs->font_scale, 0.f, 0.f);
        {
            const float al = static_cast<float>(static_cast<int>(cs->text_align));
            addFloat("alinh", al, 0.f, 2.f);
        }
    }
    if (kind_eh_contentor(kind) && layout_ != nullptr) {
        const LayoutStyle* ls = layout_->find_style(no->id());
        if (ls != nullptr) {
            addFloat("espac", ls->spacing, 0.f, 0.f);
        }
    }
    // a dimensão EXPLÍCITA só quando o eixo é Fixed (o campo real; um
    // Stretch/Hug não tem número — a honestidade contra os campos falsos)
    if (layout_ != nullptr) {
        const LayoutStyle* ls = layout_->find_style(no->id());
        if (ls != nullptr) {
            if (ls->width_mode == SizeMode::Fixed) {
                addFloat("largura", ls->fixed.w, 0.f, 0.f);
            }
            if (ls->height_mode == SizeMode::Fixed) {
                addFloat("altura", ls->fixed.h, 0.f, 0.f);
            }
        }
    }

    // ---- o estado em execução (o knob do joystick — Info: a leitura
    // mostra o estado, a edição é do GESTO em execução, não do painel)
    if (kind == ComponentKind::Joystick ||
        kind == ComponentKind::TouchControls) {
        auto addEstado = [&](const char* key, float v) {
            if (count_ >= kMaxProps) return;
            Prop& p = props_[count_++];
            p.key = key;
            p.type = PropType::Info;
            p.editable = false;
            p.value = v;
            p.vmin = -1.f;
            p.vmax = 1.f;
            std::snprintf(p.text, sizeof(p.text), "%g",
                          static_cast<double>(v));
        };
        addEstado("knob.x", cs->knob_x);
        addEstado("knob.y", cs->knob_y);
    }

    ++stats_.collects;
    return count_;
}

const UIInspector::Prop* UIInspector::prop(int i) const noexcept {
    if (i < 0 || i >= count_) {
        return nullptr;
    }
    return &props_[i];
}

int UIInspector::find(const char* key) const noexcept {
    if (key == nullptr) {
        return -1;
    }
    for (int i = 0; i < count_; ++i) {
        if (std::strcmp(props_[i].key, key) == 0) {
            return i;
        }
    }
    return -1;
}

float UIInspector::prop_float(const char* key, float defeito) const noexcept {
    const int i = find(key);
    if (i < 0 || props_[i].type == PropType::Text) {
        return defeito;   // ausente ou propriedade de TEXTO (nada de inventar)
    }
    return props_[i].value;
}

const char* UIInspector::prop_text(const char* key) const noexcept {
    const int i = find(key);
    return (i >= 0) ? props_[i].text : "";
}

// ---------------------------------------------------------------------------
// a edição (a escrita pelas TABELAS REAIS — os caminhos SEGUROS)
// ---------------------------------------------------------------------------
bool UIInspector::set_text(const char* key, const char* valor) {
    const UIComponent* no = selected_node_();
    if (no == nullptr || key == nullptr || comps_ == nullptr) {
        ++stats_.write_refused;
        return false;
    }
    const ComponentStyle* cs = comps_->find_style(no->id());
    if (cs == nullptr) {
        ++stats_.write_refused;
        return false;
    }
    const ComponentKind kind = cs->kind;

    if (std::strcmp(key, "nome") == 0) {
        // a F1: o nome é do NÓ (não das tabelas laterais)
        UIComponent* mutavel = doc_->find(no->id());
        mutavel->set_name(valor != nullptr ? valor : "");
        ++stats_.writes;
        return true;
    }
    if (std::strcmp(key, "texto") == 0 && kind_tem_texto(kind)) {
        ComponentStyle& alvo = comps_->style_of(no->id());
        copy_text(alvo.text, sizeof(alvo.text), valor);
        ++stats_.writes;
        return true;
    }
    if (std::strcmp(key, "imagem") == 0 && kind == ComponentKind::Image) {
        ComponentStyle& alvo = comps_->style_of(no->id());
        copy_text(alvo.image_ref, sizeof(alvo.image_ref), valor);
        ++stats_.writes;
        return true;
    }
    ++stats_.write_refused;
    return false;   // chave desconhecida · não-Text · não suportada
}

bool UIInspector::set_float(const char* key, float valor) {
    const UIComponent* no = selected_node_();
    if (no == nullptr || key == nullptr || comps_ == nullptr) {
        ++stats_.write_refused;
        return false;
    }
    // o NaN/infinito NÃO escreve (o estado fica intacto — o contrato)
    if (!(valor == valor) || !std::isfinite(valor)) {
        ++stats_.write_refused;
        return false;
    }
    const ComponentStyle* cs = comps_->find_style(no->id());
    if (cs == nullptr) {
        ++stats_.write_refused;
        return false;
    }
    const ComponentKind kind = cs->kind;

    // ---- a transformação (F3 — por set_transform: invalida nó+subárvore,
    // o caminho seguro do editor; SEM segunda matriz)
    if (std::strcmp(key, "pos.x") == 0 || std::strcmp(key, "pos.y") == 0 ||
        std::strcmp(key, "rot") == 0 || std::strcmp(key, "esc.x") == 0 ||
        std::strcmp(key, "esc.y") == 0 || std::strcmp(key, "piv.x") == 0 ||
        std::strcmp(key, "piv.y") == 0) {
        if (trans_ == nullptr) {
            ++stats_.write_refused;
            return false;
        }
        TransformStyle st = (trans_->find_transform(no->id()) != nullptr)
                                ? *trans_->find_transform(no->id())
                                : TransformStyle{};
        if (std::strcmp(key, "pos.x") == 0) st.position.x = valor;
        else if (std::strcmp(key, "pos.y") == 0) st.position.y = valor;
        else if (std::strcmp(key, "rot") == 0) st.rotation_deg = valor;
        else if (std::strcmp(key, "esc.x") == 0) st.scale.x = valor;
        else if (std::strcmp(key, "esc.y") == 0) st.scale.y = valor;
        else if (std::strcmp(key, "piv.x") == 0) st.pivot.x = clamp01(valor);
        else st.pivot.y = clamp01(valor);
        trans_->set_transform(*doc_, no->id(), st);
        ++stats_.writes;
        return true;
    }

    // ---- o estado do componente (F5 — a tabela lateral)
    if (std::strcmp(key, "alfa") == 0) {
        comps_->style_of(no->id()).alpha = clamp01(valor);
        ++stats_.writes;
        return true;
    }
    if (kind_tem_valor(kind)) {
        if (std::strcmp(key, "valor") == 0) {
            comps_->style_of(no->id()).value = valor;
            ++stats_.writes;
            return true;
        }
        if (std::strcmp(key, "vmin") == 0) {
            comps_->style_of(no->id()).vmin = valor;
            ++stats_.writes;
            return true;
        }
        if (std::strcmp(key, "vmax") == 0) {
            comps_->style_of(no->id()).vmax = valor;
            ++stats_.writes;
            return true;
        }
    }
    if (kind_tem_inset(kind)) {
        if (std::strcmp(key, "inset") == 0) {
            comps_->style_of(no->id()).inset = sane0(valor);
            ++stats_.writes;
            return true;
        }
        if (std::strcmp(key, "esc.fonte") == 0) {
            comps_->style_of(no->id()).font_scale = sane0(valor);
            ++stats_.writes;
            return true;
        }
        if (std::strcmp(key, "alinh") == 0) {
            int al = static_cast<int>(valor + (valor >= 0.f ? 0.5f : -0.5f));
            if (al < 0) al = 0;
            if (al > 2) al = 2;
            comps_->style_of(no->id()).text_align =
                static_cast<HAlign>(al);
            ++stats_.writes;
            return true;
        }
    }

    // ---- a pintura (F4 — set_paint: o registo lateral de sempre)
    if (rend_ != nullptr &&
        (std::strcmp(key, "visivel") == 0 ||
         std::strcmp(key, "raio") == 0 ||
         std::strcmp(key, "borda.px") == 0 ||
         std::strcmp(key, "fill.r") == 0 ||
         std::strcmp(key, "fill.g") == 0 ||
         std::strcmp(key, "fill.b") == 0 ||
         std::strcmp(key, "fill.a") == 0)) {
        PaintStyle p = component_default_paint(kind);
        const PaintStyle* cur = rend_->find_paint(no->id());
        if (cur != nullptr) {
            p = *cur;
        }
        if (std::strcmp(key, "visivel") == 0) {
            p.visible = valor > 0.5f;
        } else if (std::strcmp(key, "raio") == 0) {
            p.radius = sane0(valor);
        } else if (std::strcmp(key, "borda.px") == 0) {
            p.border_width = sane0(valor);
        } else if (std::strcmp(key, "fill.r") == 0) {
            p.fill[0] = clamp01(valor);
        } else if (std::strcmp(key, "fill.g") == 0) {
            p.fill[1] = clamp01(valor);
        } else if (std::strcmp(key, "fill.b") == 0) {
            p.fill[2] = clamp01(valor);
        } else {
            p.fill[3] = clamp01(valor);
        }
        rend_->set_paint(no->id(), p);
        ++stats_.writes;
        return true;
    }

    // ---- o layout (F2 — style_of + invalidate, o poder do editor)
    if (layout_ != nullptr) {
        const LayoutStyle* ls = layout_->find_style(no->id());
        if (ls != nullptr) {
            if (std::strcmp(key, "espac") == 0 && kind_eh_contentor(kind)) {
                LayoutStyle st = *ls;
                st.spacing = sane0(valor);
                layout_->set_style(*doc_, no->id(), st);
                ++stats_.writes;
                return true;
            }
            if (std::strcmp(key, "largura") == 0 &&
                ls->width_mode == SizeMode::Fixed) {
                LayoutStyle st = *ls;
                st.fixed.w = sane0(valor);
                layout_->set_style(*doc_, no->id(), st);
                ++stats_.writes;
                return true;
            }
            if (std::strcmp(key, "altura") == 0 &&
                ls->height_mode == SizeMode::Fixed) {
                LayoutStyle st = *ls;
                st.fixed.h = sane0(valor);
                layout_->set_style(*doc_, no->id(), st);
                ++stats_.writes;
                return true;
            }
        }
    }

    ++stats_.write_refused;
    return false;   // chave Info/desconhecida · não suportada pelo tipo
}

} // namespace ui2
} // namespace vv
