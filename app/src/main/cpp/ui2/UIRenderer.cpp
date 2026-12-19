// ui2/UIRenderer.cpp — ILLUSION UI 2.0 (FASE 4 — Renderer): o emissor visual.
//
// O núcleo da FASE 4: o emit_to (culling contra o visível + clip com UV
// interpolado + a aplicação da Mat2D global aos 4 cantos do quad clipado —
// a convenção quadCorners da casa), as primitivas (superfície, moldura de
// 4 bandas, a escadaria económica dos cantos, o line de sempre), os estados
// determinísticos, o texto UTF-8 do atlas, as imagens com o placeholder
// neutro e o contain, a pilha de clips por interseção, a tabela lateral de
// pinturas, a passagem de documento (layout PRIMEIRO, transform DEPOIS) e a
// submissão dos runs ao Renderer EXISTENTE — o GL continua TODO do lado de
// lá; aqui NÃO há uma única chamada GL (o teste puro prova-o).
#include "ui2/UIRenderer.h"

#include <cstring>

#include "render/Renderer.h"       // a infra-estrutura de SEMPRE (o GL lá)
#include "ui/FontAtlas.h"         // o utf8Decode inline de sempre (GL-free)
#include "ui2/UIAsset.h"
#include "ui2/UIComponent.h"
#include "ui2/UIComponents.h"    // a FASE 5: a pele por tipo (draw_component)
#include "ui2/UIDocument.h"
#include "ui2/UILayoutEngine.h"
#include "ui2/UITransformEngine.h"
#include "ui2/UIViewport.h"

namespace vv {
namespace ui2 {

namespace {
constexpr float kTint4[4] = {1.f, 1.f, 1.f, 1.f};   // branco (tint default)

// A escadaria dos cantos (a MESMA matemática do panelRounded da casa — o
// helper vive em namespace anónimo do UiContext.cpp e não se importa; a
// MESMA fórmula aqui, comentada igual: o degrau à profundidade dy começa
// na largura do FUNDO da faixa, logo o degrau cobre a faixa inteira SEM
// SAIR do círculo). Custo: 4 passos por canto — cantos económicos.
inline float corner_inset(float r, float dy) {
    const float s = r * r - (r - dy) * (r - dy);
    return r - ((s > 0.0f) ? std::sqrt(s) : 0.0f);
}

/// A interseção de dois rects expressa em «vazio ou não» (o teste de
/// culling: 4 comparações — a forma barata da casa).
inline bool rects_disjuntos(float ax, float ay, float aw, float ah,
                            const UiRect& b) {
    return (ax >= b.x + b.w) || (ax + aw <= b.x) ||
           (ay >= b.y + b.h) || (ay + ah <= b.y);
}
} // namespace

// ---------------------------------------------------------------------------
// state_color — a modulação determinística dos estados (afervável)
// ---------------------------------------------------------------------------
void state_color(const float base[4], VisualState estado,
                 float out[4]) noexcept {
    switch (estado) {
    case VisualState::Active:
        // o realce: 12% para o BRANCO por canal (a casa nunca inventa hex)
        for (int i = 0; i < 3; ++i) {
            out[i] = base[i] + (1.f - base[i]) * 0.12f;
        }
        out[3] = base[3];
        break;
    case VisualState::Pressed:
        // o «afundou»: escurece 22%
        out[0] = base[0] * 0.78f;
        out[1] = base[1] * 0.78f;
        out[2] = base[2] * 0.78f;
        out[3] = base[3];
        break;
    case VisualState::Disabled: {
        // a desistência: dessatura 55% para a luma média, alfa × 0.38
        const float luma = (base[0] + base[1] + base[2]) * (1.f / 3.f);
        out[0] = base[0] * 0.45f + luma * 0.55f;
        out[1] = base[1] * 0.45f + luma * 0.55f;
        out[2] = base[2] * 0.45f + luma * 0.55f;
        out[3] = base[3] * 0.38f;
        break;
    }
    case VisualState::Normal:
    default:
        out[0] = base[0];
        out[1] = base[1];
        out[2] = base[2];
        out[3] = base[3];
        break;
    }
}

// ---------------------------------------------------------------------------
// init / begin_frame — os buffers e o recomeço por frame
// ---------------------------------------------------------------------------
void UIRenderer::init() {
    solids_.reserve(kMaxQuadsUi);
    glyphs_.reserve(kMaxQuadsUi);
    for (std::uint32_t i = 0; i < kMaxImageBatches; ++i) {
        images_[i].reserve(64);   // poucas imagens por frame (o palmo da casa)
    }
    runs_.reserve(kMaxRuns);      // zero realloc de runs em estado estável
}

void UIRenderer::begin_frame(float largura_visivel, float altura_visivel) {
    visible_ = UiRect{0.f, 0.f, largura_visivel, altura_visivel};
    reset_frame_();
}

void UIRenderer::begin_frame(const ViewportResolver& resolvedor) {
    // o palco lógico da FASE 2: a área visível em coordenadas LÓGICAS do
    // documento (o Expand revela área extra — o culling segue a MESMA área)
    const Rect vis = resolvedor.logical_visible();
    visible_ = UiRect{vis.pos.x, vis.pos.y, vis.size.w, vis.size.h};
    reset_frame_();
}

void UIRenderer::reset_frame_() {
    solids_.clear();
    glyphs_.clear();
    for (std::uint32_t i = 0; i < kMaxImageBatches; ++i) {
        images_[i].clear();
        imageTex_[i] = 0;
    }
    imageCount_ = 0;
    runs_.clear();        // a capacidade reservada SOBREVIVE (zero realloc)
    clipDepth_ = 0;       // a pilha MORRE no fim do frame (nada vaza)
    clip_ = visible_;     // o clip começa na área visível toda
    xform_ = nullptr;     // nunca arrastar uma transformação de frame a frame
    frame_ = nullptr;     // FASE 6: idem a matriz do espaço da submissão
    ++stats_.frames;
}

// ---------------------------------------------------------------------------
// o núcleo da emissão: culling + clip + transformação
// ---------------------------------------------------------------------------
bool UIRenderer::emit_to(vv::QuadBatch& b, float x, float y, float w,
                         float h, float u0, float v0, float u1, float v1,
                         const float color[4]) {
    if (!(w > 0.f) || !(h > 0.f)) {
        return false;   // degenerada — nada a emitir (determinístico)
    }
    // CULLING BÁSICO: a geometria inteira FORA da área visível não emite.
    // Com transformação: a caixa que envolve os 4 cantos PASSADOS PELA
    // MATRIZ DO NÓ (o AABB do quad transformado — o quad_bounds da FASE 3).
    // A MATRIZ DO FRAME (a FASE 6) NÃO ENTRA AQUI: o culling corre no
    // espaço LÓGICO do documento (a área visível é lógica; compor o frame
    // aqui cullava cantos FÍSICOS contra a área LÓGICA e matava o painel
    // inteiro ao re-escalar o viewport — o achado do teste do resize).
    if (xform_ != nullptr) {
        const Vec2 c0 = xform_->transform_point(Vec2{x, y});
        const Vec2 c1 = xform_->transform_point(Vec2{x + w, y});
        const Vec2 c2 = xform_->transform_point(Vec2{x + w, y + h});
        const Vec2 c3 = xform_->transform_point(Vec2{x, y + h});
        float mnX = c0.x, mxX = c0.x, mnY = c0.y, mxY = c0.y;
        if (c1.x < mnX) mnX = c1.x;  if (c1.x > mxX) mxX = c1.x;
        if (c1.y < mnY) mnY = c1.y;  if (c1.y > mxY) mxY = c1.y;
        if (c2.x < mnX) mnX = c2.x;  if (c2.x > mxX) mxX = c2.x;
        if (c2.y < mnY) mnY = c2.y;  if (c2.y > mxY) mxY = c2.y;
        if (c3.x < mnX) mnX = c3.x;  if (c3.x > mxX) mxX = c3.x;
        if (c3.y < mnY) mnY = c3.y;  if (c3.y > mxY) mxY = c3.y;
        if (rects_disjuntos(mnX, mnY, mxX - mnX, mxY - mnY, visible_)) {
            ++stats_.culled;
            return false;
        }
    } else if (rects_disjuntos(x, y, w, h, visible_)) {
        ++stats_.culled;
        return false;
    }
    // CLIP rectangular reutilizável (o clipQuad da casa — UV interpolado; o
    // clip corre no espaço LÓGICO PRE-transformação — a política 0.8.6)
    scroll::Clipped cl;
    if (!scroll::clipQuad(x, y, w, h, u0, v0, u1, v1, clip_, cl)) {
        ++stats_.clip_rejected;
        return false;
    }
    if (xform_ != nullptr || frame_ != nullptr) {
        // os 4 cantos do quad CLIPADO passam PELA MATRIZ DO NÓ (se houver) e
        // DEPOIS pela MATRIZ DO FRAME (a FASE 6 — o espaço da submissão,
        // lógico→físico; a composição afim é exacta: frame(no(canto)) ==
        // (frame∘no)(canto)) — a convenção do QuadBatch::quadCorners
        // (p0/p3=TL, p1=BL, p2/p4=BR, p5=TR); sem matriz alguma, o quad
        // axis-aligned de sempre.
        const float bx[4] = {cl.x, cl.x, cl.x + cl.w, cl.x + cl.w};
        const float by[4] = {cl.y, cl.y + cl.h, cl.y + cl.h, cl.y};
        Vec2 c[4];
        for (int i = 0; i < 4; ++i) {
            c[i] = Vec2{bx[i], by[i]};
            if (xform_ != nullptr) {
                c[i] = xform_->transform_point(c[i]);
            }
            if (frame_ != nullptr) {
                c[i] = frame_->transform_point(c[i]);
            }
        }
        const float px[6] = {c[0].x, c[1].x, c[2].x, c[0].x, c[2].x, c[3].x};
        const float py[6] = {c[0].y, c[1].y, c[2].y, c[0].y, c[2].y, c[3].y};
        b.quadCorners(px, py, cl.u0, cl.v0, cl.u1, cl.v1,
                      color[0], color[1], color[2], color[3]);
    } else {
        b.quad(cl.x, cl.y, cl.w, cl.h, cl.u0, cl.v0, cl.u1, cl.v1,
               color[0], color[1], color[2], color[3]);
    }
    return true;
}

void UIRenderer::record_run(vv::QuadBatch& b, std::uint32_t tex,
                            std::uint32_t firstVertex,
                            std::uint32_t vertexCount) {
    // o padrão recordRun da casa: extende o corrente quando é o MESMO
    // batch+textura (a capacidade reserve(kMaxRuns) segura o steady state)
    if (!runs_.empty() && runs_.back().batch == &b && runs_.back().tex == tex) {
        runs_.back().vertexCount += vertexCount;
        return;
    }
    runs_.push_back(Run{&b, tex, firstVertex, vertexCount});
}

// ---------------------------------------------------------------------------
// as primitivas
// ---------------------------------------------------------------------------
bool UIRenderer::fill_rect(float x, float y, float w, float h,
                           const float color[4]) {
    const std::uint32_t fv = solids_.vertexCount();
    if (emit_to(solids_, x, y, w, h, 0.f, 0.f, 1.f, 1.f, color)) {
        record_run(solids_, 0u, fv, 6u);
        ++stats_.solid_quads;
        return true;
    }
    return false;
}

bool UIRenderer::frame_rect(float x, float y, float w, float h, float t,
                            const float color[4]) {
    if (!(w > 0.f) || !(h > 0.f)) {
        return false;
    }
    if (!(t > 0.f)) {
        return false;   // espessura degenerada — sem moldura
    }
    // o clamp da casa: a espessura nunca passa meia-dimensão mínima
    const float meia = (w < h ? w : h) * 0.5f;
    if (t > meia) {
        t = meia;
    }
    // 4 bandas SEM sobreposição: topo/fundo à largura toda, laterais
    // inset da espessura (os cantos ficam cobertos pelas bandas horizontais)
    fill_rect(x, y, w, t, color);
    fill_rect(x, y + h - t, w, t, color);
    if (h - 2.f * t > 0.f) {
        fill_rect(x, y + t, t, h - 2.f * t, color);
        fill_rect(x + w - t, y + t, t, h - 2.f * t, color);
    }
    return true;
}

bool UIRenderer::rounded_rect(float x, float y, float w, float h,
                              float radius, const float color[4]) {
    if (!(w > 0.f) || !(h > 0.f)) {
        return false;
    }
    float r = radius;
    if (!(r >= 0.f)) {
        r = 0.f;   // NaN → 0 (o piso determinístico da casa)
    }
    const float meia = (w < h ? w : h) * 0.5f;
    if (r > meia) {
        r = meia;
    }
    if (r < 1.f) {
        return fill_rect(x, y, w, h, color);   // raio degenerado = rect cru
    }
    // o corpo em CRUZ (3 quads — a casa): coluna central + 2 faixas
    fill_rect(x + r, y, w - 2.f * r, h, color);
    fill_rect(x, y + r, r, h - 2.f * r, color);
    fill_rect(x + w - r, y + r, r, h - 2.f * r, color);
    // os 4 cantos: a escadaria de kCornerSteps degraus CADA (a cobertura é
    // POR DENTRO do círculo — nunca sangra; cada degrau é um fill_rect com
    // clip/culling próprios: um degrau fora do clip morre sozinho)
    const float stepH = r / static_cast<float>(kCornerSteps);
    for (int i = 0; i < kCornerSteps; ++i) {
        const float dy0 = static_cast<float>(i) * stepH;
        const float dy1 = static_cast<float>(i + 1) * stepH;
        const float in1 = corner_inset(r, dy1);   // a largura no FUNDO da faixa
        const float sx = in1;
        const float sw = r - in1;
        if (sw > 0.05f) {
            fill_rect(x + sx, y + dy0, sw, stepH, color);          // TL
            fill_rect(x + w - r, y + dy0, r - sx, stepH, color);   // TR
            fill_rect(x + sx, y + h - dy1, sw, stepH, color);      // BL
            fill_rect(x + w - r, y + h - dy1, r - sx, stepH, color); // BR
        }
    }
    return true;
}

bool UIRenderer::line(float x0, float y0, float x1, float y1,
                      float espessura, const float color[4]) {
    if (!(espessura > 0.f)) {
        return false;
    }
    // culling pelo AABB do segmento (± meia espessura) contra o visível —
    // o clipRect de rects não serve a DIAGONAIS (a diagonal entra no AABB
    // mas atravessa o clip); documentado como na casa: o line vive fora
    // das regiões de scroll (o gizmo do viewport central).
    const float meia = espessura * 0.5f;
    const float mnX = (x0 < x1 ? x0 : x1) - meia;
    const float mnY = (y0 < y1 ? y0 : y1) - meia;
    const float mxX = (x0 > x1 ? x0 : x1) + meia;
    const float mxY = (y0 > y1 ? y0 : y1) + meia;
    if (rects_disjuntos(mnX, mnY, mxX - mnX, mxY - mnY, visible_)) {
        ++stats_.culled;
        return false;
    }
    const std::uint32_t fv = solids_.vertexCount();
    // o LINE do QuadBatch de sempre (o segmento rodado por 6 vértices — o
    // primitivo dos gizmos 0.6.9; degenerado < ε não emite)
    solids_.line(x0, y0, x1, y1, espessura,
                 color[0], color[1], color[2], color[3]);
    const std::uint32_t n = solids_.vertexCount() - fv;
    if (n == 0u) {
        return false;
    }
    record_run(solids_, 0u, fv, n);
    ++stats_.solid_quads;
    return true;
}

bool UIRenderer::state_rect(float x, float y, float w, float h,
                            const PaintStyle& p) {
    if (!(w > 0.f) || !(h > 0.f)) {
        return false;
    }
    // a modulação do estado NAS DUAS cores (o contrato state_color)
    float fill[4];
    float borda[4];
    state_color(p.fill, p.state, fill);
    state_color(p.border, p.state, borda);
    if (p.radius >= 1.f) {
        rounded_rect(x, y, w, h, p.radius, fill);
    } else {
        fill_rect(x, y, w, h, fill);
    }
    if (p.border_width > 0.f) {
        frame_rect(x, y, w, h, p.border_width, borda);
    }
    return true;
}

// ---------------------------------------------------------------------------
// texto (o atlas pela UIAsset — os glifos NÃO entram nos runs: submetem-se
// NO FIM com a textura do atlas, a regra «texto sempre legível» da casa)
// ---------------------------------------------------------------------------
float UIRenderer::text(float xBaseline, float yBaseline, const char* texto,
                       const float color[4], float escala) {
    if (assets_ == nullptr || assets_->font() == nullptr) {
        return 0.f;   // sem fonte: o no-op honesto (nunca inventa largura)
    }
    const FontSource* fonte = assets_->font();
    if (fonte->texture() == 0u || texto == nullptr || texto[0] == '\0') {
        return 0.f;
    }
    const float altura = fonte->height();
    if (!(altura > 0.f)) {
        return 0.f;
    }
    const float k = (escala > 0.f && escala == escala) ? escala : 1.f;
    float pena = xBaseline;
    const char* s = texto;
    while (*s != '\0') {
        std::uint32_t bytes = 1;
        const std::uint32_t cp = vv::utf8Decode(s, &bytes);
        GlyphMetrics g;
        if (assets_->glyph(cp, &g) && g.w > 0.f && g.h > 0.f) {
            // o glifo: origem à caneta + offset da BASELINE (a convenção da
            // casa — yoff positivo desce); o clip (com UV interpolado) e a
            // transformação corrente aplicam-se por GLIFO
            const float gx = pena + g.xoff * k;
            const float gy = yBaseline + g.yoff * k;
            if (emit_to(glyphs_, gx, gy, g.w * k, g.h * k,
                        g.u0, g.v0, g.u1, g.v1, color)) {
                ++stats_.glyph_quads;   // o run é o SUBMIT do fim (a regra)
            }
            pena += g.xadv * k;
        } else {
            pena += 0.30f * altura * k;   // ausente: avança (a regra da casa)
        }
        s += bytes;
    }
    return pena;
}

// ---------------------------------------------------------------------------
// imagens (o caminho com cache/neutral/contain da UIAsset)
// ---------------------------------------------------------------------------
std::uint32_t UIRenderer::image_slot_for(std::uint32_t tex) {
    for (std::uint32_t i = 0; i < imageCount_; ++i) {
        if (imageTex_[i] == tex) {
            return i;
        }
    }
    if (imageCount_ >= kMaxImageBatches) {
        return kMaxImageBatches;   // o cap cheio — a recusa honesta da casa
    }
    imageTex_[imageCount_] = tex;
    return imageCount_++;
}

bool UIRenderer::image_quad(float x, float y, float w, float h,
                            const ImageInfo& info, const float tint[4]) {
    if (!(info.tex != 0u) || !(w > 0.f) || !(h > 0.f)) {
        return false;
    }
    const std::uint32_t slot = image_slot_for(info.tex);
    if (slot >= kMaxImageBatches) {
        return false;
    }
    const float* tinta = (tint != nullptr) ? tint : kTint4;
    const std::uint32_t fv = images_[slot].vertexCount();
    if (emit_to(images_[slot], x, y, w, h, 0.f, 0.f, 1.f, 1.f, tinta)) {
        // o run NA ORDEM REAL (a regra 0.7.4: sólidos↔imagens intercalados)
        record_run(images_[slot], info.tex, fv, 6u);
        ++stats_.image_quads;
        return true;
    }
    return false;
}

bool UIRenderer::image(float x, float y, float w, float h, const char* ref,
                       const float tint[4]) {
    if (assets_ == nullptr || ref == nullptr || ref[0] == '\0') {
        return false;
    }
    if (!(w > 0.f) || !(h > 0.f)) {
        return false;
    }
    // A RESOLUÇÃO COM CACHE (a ref inexistente repetida NÃO volta ao
    // provedor — a camada UIAsset garante-o; o contador prova-o)
    const ImageInfo inf = assets_->image(ref);
    if (inf.ok) {
        return image_quad(x, y, w, h, inf, tint);
    }
    // A TEXTURA NEUTRA DE SUBSTITUIÇÃO (o placeholder honesto: o quad
    // sai, com a tinta neutra — nunca um quad branco esticado da imagem)
    const ImageInfo neutra = assets_->neutral();
    if (!neutra.ok) {
        return false;   // sem neutra ligada: NADA (o honesto da casa)
    }
    ++stats_.missing_images;
    return image_quad(x, y, w, h, neutra, kNeutralTint);
}

bool UIRenderer::image_contain(float x, float y, float w, float h,
                               const char* ref, const float tint[4]) {
    if (assets_ == nullptr || ref == nullptr || ref[0] == '\0') {
        return false;
    }
    if (!(w > 0.f) || !(h > 0.f)) {
        return false;
    }
    const ImageInfo inf = assets_->image(ref);
    if (inf.ok) {
        // O CONTAIN: o quad CONTIDO por dentro do destino, centrado, com o
        // ASPECTO da imagem (contain_fit — nunca deforma)
        float fx = 0.f, fy = 0.f, fw = 0.f, fh = 0.f;
        if (!UIAsset::contain_fit(w, h, static_cast<float>(inf.w),
                                 static_cast<float>(inf.h), &fx, &fy, &fw,
                                 &fh)) {
            return false;   // dims da imagem degeneradas — o honesto
        }
        return image_quad(x + fx, y + fy, fw, fh, inf, tint);
    }
    // inválida: o NEUTRO na área TODA (o placeholder marca a área pedida)
    const ImageInfo neutra = assets_->neutral();
    if (!neutra.ok) {
        return false;
    }
    ++stats_.missing_images;
    return image_quad(x, y, w, h, neutra, kNeutralTint);
}

// ---------------------------------------------------------------------------
// clip reutilizável (a pilha fixa sobre o intersectRects da casa)
// ---------------------------------------------------------------------------
bool UIRenderer::push_clip(float x, float y, float w, float h) {
    if (clipDepth_ >= kMaxClipDepth) {
        return false;   // pilha cheia — a recusa honesta (16 níveis)
    }
    clipStack_[clipDepth_++] = clip_;
    // a INTERSEÇÃO (o intersectRects de sempre: vazio = recusa TUDO até ao
    // pop — nenhum quad passa)
    clip_ = scroll::intersectRects(clip_, UiRect{x, y, w, h});
    return true;
}

void UIRenderer::pop_clip() {
    if (clipDepth_ > 0) {
        clip_ = clipStack_[--clipDepth_];
    }
}

// ---------------------------------------------------------------------------
// a pintura por UID (a tabela lateral — o padrão F2/F3 da casa)
// ---------------------------------------------------------------------------
void UIRenderer::set_paint(UID id, PaintStyle pintura) {
    paints_[id.value()] = pintura;   // por OPERAÇÃO (nunca por frame)
}

const PaintStyle* UIRenderer::find_paint(UID id) const {
    const auto it = paints_.find(id.value());
    return (it != paints_.end()) ? &it->second : nullptr;
}

void UIRenderer::forget_paint(UID id) {
    paints_.erase(id.value());
}

void UIRenderer::clear_paints() {
    paints_.clear();
}

// ---------------------------------------------------------------------------
// a passagem de documento (o contrato: layout PRIMEIRO, transform DEPOIS)
// ---------------------------------------------------------------------------
void UIRenderer::draw_document(UIDocument& doc, UILayoutEngine& layout,
                               UITransformEngine& trans) {
    // a ordem contratada das FASES 2 e 3 — e SÓ consultas depois disto
    layout.layout_if_dirty(doc);
    trans.update_if_dirty(doc, layout);

    walkLayout_ = &layout;
    walkTrans_ = &trans;
    const UIComponent* raiz = doc.root();
    if (raiz != nullptr) {
        walk(*raiz, 0);
    }
    walkLayout_ = nullptr;
    walkTrans_ = nullptr;
    xform_ = nullptr;   // a passagem nunca arrasta a matriz para fora
}

void UIRenderer::walk(const UIComponent& no, std::size_t profundidade) {
    if (profundidade > kMaxDepth) {
        return;   // o piso de segurança (o MESMO do layout/transform)
    }
    const Rect* rect = (walkLayout_ != nullptr)
                           ? walkLayout_->find_rect(no.id())
                           : nullptr;
    bool clip_do_no = false;   // o Scroll empurra clip para OS FILHOS (F5)
    if (rect != nullptr) {
        const PaintStyle* p = find_paint(no.id());
        // FASE 5: o ComponentStyle da tabela lateral (SEM tabela ligada o
        // comportamento é o da FASE 4 EXACTAMENTE — cs == nullptr sempre)
        const ComponentStyle* cs = (components_ != nullptr)
                                       ? components_->find_style(no.id())
                                       : nullptr;
        const bool visivel = (p == nullptr) || p->visible;
        if (visivel && (cs != nullptr || p != nullptr)) {
            // a GEOMETRIA-BASE (find_rect) com a MATRIZ GLOBAL em cache — a
            // leitura O(1) que a FASE 3 contratou para o renderer. A
            // MATRIZ da FASE 3 mapeia o CONTEÚDO (0..w × 0..h) ao espaço do
            // DOCUMENTO; as primitivas recebem o rect JÁ no espaço do
            // documento — a composição M·T(−rect.pos) faz a primitiva
            // emitir EXACTAMENTE M·(cantos do conteúdo) == o
            // try_transformed_quad da F3. (A FASE 4 aplicava a M ao rect
            // absoluto — a DUPLA translação de um nó posicionado; os
            // testes da F4 tinham os nós à origem (0,0) e não a viam; os
            // componentes aninhados da FASE 5 expuseram-na — a
            // inconsistência documentada no RELATORIO-UI2-FASE5 §3.)
            const Mat2D* m = (walkTrans_ != nullptr)
                                 ? walkTrans_->find_global_matrix(no.id())
                                 : nullptr;
            // FASE 6 — A MATRIZ DO FRAME FICA SEPARADA (o emit_to compõe-a
            // SÓ nos cantos finais: o culling e o clip continuam no espaço
            // LÓGICO do documento EXACTAMENTE como nas FASES 4/5 — a matriz
            // do nó é a de sempre, o mapa lógico→físico da app entra no fim;
            // sem frame o caminho é o das FASES 4/5 EXACTO, linha a linha).
            Mat2D composta;
            const Mat2D* efectiva = nullptr;
            if (m != nullptr) {
                composta = (*m) * Mat2D::translation(-rect->pos.x,
                                                    -rect->pos.y);
                efectiva = &composta;
            }
            set_transform(efectiva);
            if (cs != nullptr) {
                // FASE 5 — A PELE DO TIPO: o estilo do componente + a
                // pintura registada (ou o default do tipo) no SEU rect
                const PaintStyle& pintura =
                    (p != nullptr) ? *p : component_default_paint(cs->kind);
                draw_component(*this, *cs, pintura, *rect);
                // o Scroll RECORTA os filhos ao SEU rect (o empurra aqui,
                // o fecha no fim da descida — a pilha da casa)
                if (component_kind_clips_children(cs->kind)) {
                    clip_do_no = push_clip(rect->pos.x, rect->pos.y,
                                           rect->size.w, rect->size.h);
                }
            } else {
                state_rect(rect->pos.x, rect->pos.y, rect->size.w,
                           rect->size.h, *p);
            }
            set_transform(nullptr);
        }
    }
    // a descida PRÉ-ORDEM pela árvore VIVA (a ordem dos filhos = z-order)
    for (const std::unique_ptr<UIComponent>& filho : no.children()) {
        walk(*filho, profundidade + 1);
    }
    if (clip_do_no) {
        pop_clip();   // o clip do contentor MORRE com a descida dele
    }
}

// ---------------------------------------------------------------------------
// a submissão (o GL fica TODO no Renderer — o batch existente de sempre)
// ---------------------------------------------------------------------------
void UIRenderer::submit(vv::Renderer& renderer) {
    // os runs na ORDEM REAL de emissão (0.7.4: sólidos↔imagens intercalam
    // conforme foram desenhados; a textura branca cobre os sólidos)
    for (const Run& r : runs_) {
        renderer.submit(*r.batch,
                         r.tex == 0u ? renderer.whiteTexture() : r.tex,
                         r.firstVertex, r.vertexCount);
    }
    // os GLIFOS por ÚLTIMO com a textura do atlas (a regra «texto sempre
    // legível» da casa — o mesmo fim do endFrame do UiContext)
    if (assets_ != nullptr && assets_->font() != nullptr &&
        assets_->font()->texture() != 0u && !glyphs_.empty()) {
        renderer.submit(glyphs_, assets_->font()->texture());
    }
}

} // namespace ui2
} // namespace vv
