#pragma once
// ui2/UIRenderer.h — ILLUSION UI 2.0 (FASE 4 — Renderer): o emissor visual.
//
// POSIÇÃO NA ARQUITECTURA (a ordem da FASE 4): o consumidor FINAL das
// geometrias das FASES 2 e 3 — lê os rects do UILayoutEngine e as matrizes
// globais do UITransformEngine (SÓ LÊ: nenhum destes ficheiros é alterado)
// e EMITE os elementos visuais na infraestrutura de renderização que a
// Illusion JÁ TEM: o QuadBatch de render/QuadBatch.h (o MESMO acumulador
// de vértices CPU que o UiContext enche — nenhum segundo sistema de
// batches), o clip por interseção de ui/ScrollMath.h (o MESMO clipQuad
// com interpolação de UV da casa — recorte reutilizável sem glScissor) e
// a submissão por runs ao Renderer (render/Renderer.h, o de sempre — os
// quads chegam ao GL pela API de range da 0.7.4; o GL continua TODO do
// lado do Renderer: aqui NÃO há uma chamada GL).
//
// O FLUXO (o mesmo do UiContext, sem o input — a interacção chega depois):
//   begin_frame(área visível) → primitivas (fill/frame/rounded/text/image)
//   → draw_document(doc, layout, transform) → submit(renderer) — o fim.
//
// O QUE EMITE (a lista da ordem):
//  - rectângulos e superfícies (quads sólidos no batch de sólidos);
//  - molduras e contornos (frame_rect: 4 bandas sem sobreposição; line);
//  - cantos ARREDONDADOS ECONÓMICOS (a escadaria da casa: 4 passos por
//    canto cobrindo o quarto de círculo por DENTRO — 19 quads por panel,
//    sem geometria excessiva);
//  - estados normal/activo/premido/desactivado (state_color: a modulação
//    DETERMINÍSTICA documentada aqui, afervada em teste);
//  - as TRANSFORMAÇÕES GLOBAIS da FASE 3 (set_transform: os 4 cantos do
//    quad clipado passam pela Mat2D e saem como quadCorners — a emissão
//    de um elemento rodado/escalado é EXACTA contra a matriz);
//  - clipping rectangular REUTILIZÁVEL (push_clip/pop_clip: interseção em
//    pilha fixa sobre o clipQuad de sempre com interpolação de UV);
//  - quads sólidos, TEXTURADOS (imagens pela UIAsset com cache) e TEXTO
//    (glifos do atlas de fontes pela FontSource — UTF-8 de sempre);
//  - CULLING básico (o AABB da geometria — transformada ou não — fora da
//    área visível NÃO emite: o contador aferva).
//
// A PASSAGEM DE DOCUMENTO (o contrato com as FASES 2 e 3): layout
// PRIMEIRO (layout_if_dirty), transform DEPOIS (update_if_dirty), depois
// a descida pré-ordem pela ordem dos filhos (a ordem z da FASE 1) — cada
// nó COM PINTURA (a tabela lateral PaintStyle por UID, o padrão da casa
// de F2/F3) é emitido na SUA geometria-base com a SUA matriz global. Os
// 17 componentes completos ficam para a FASE 5: a FASE 4 fornece a
// infra-estrutura e a pintura genérica (superfície + moldura + cantos +
// estado).
//
// DESEMPENHO (Realme C33 — as exigências da ordem): TODOS os buffers são
// membros com capacidade RESERVADA em init() (o palmo da casa: 4096
// quads de sólidos/glifos, 64 por imagem, runs 66) e «clear()» entre
// frames (a capacidade NÃO se perde); a pilha de clips e os slots de
// texturas são arrays FIXOS; nenhuma cópia da árvore (a descida é sobre
// a árvore VIVA); zero alocação dinâmica por frame em estado estável —
// afervado em teste com contador de operator new. Nenhuma dependência
// de GPU no teste puro: o teste emite e INICIALIZA os vértices, chama os
// contadores — o GL nunca entra.
//
// LIMITES DE SEGURANÇA: kMaxDepth (64, o MESMO piso do layout/transform)
// corta a descida; kMaxImageBatches (8, o MESMO cap do UiContext) recusa
// imagens quando as 8 texturas do frame estão cheias; NaN/infinito nas
// cores não passam (as cores vêm clampeadas pela origem: Theme/estados).
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "render/QuadBatch.h"   // o batch EXISTENTE (CPU; o GL vive no render/)
#include "ui/ScrollMath.h"      // o clip de SEMPRE (clipQuad/intersectRects/UiRect)
#include "ui2/UID.h"
#include "ui2/UIAsset.h"       // a camada de assets (ImageInfo/GlyphMetrics)
#include "ui2/UITransformTypes.h"   // Mat2D (apontador nas primitivas)

namespace vv {
class Renderer;   // render/Renderer.h — a infra-estrutura de SEMPRE
}

namespace vv {
namespace ui2 {

class UIDocument;
class UILayoutEngine;
class UITransformEngine;
class UIAsset;
class UIComponentStyles;   // ui2/UIComponents.h — a tabela lateral da FASE 5

/// O estado visual de um elemento (a lista da ordem; a FASE 5 passa-os
/// por componente — a modulação das cores é a state_color abaixo).
enum class VisualState : unsigned char {
    Normal = 0,
    Active,     // realcado (o widget sob o dedo/ao vivo)
    Pressed,    // premido (o dedo em cima)
    Disabled,   // desactivado (a forma existe, a cor desiste)
};

/// A MODULAÇÃO DETERMINÍSTICA das cores por estado (afervável — o teste
/// pina os valores EXACTOS):
///   Normal:   a base, tal-e-qual;
///   Active:   mistura 12% para o BRANCO por canal (o realce da casa);
///   Pressed:  RGB × 0.78 (escurece — o «afundou» do premido);
///   Disabled: dessatura 55% para a LUMA média e alfa × 0.38.
/// «out» escreve-se sempre (a base como piso — nunca inventa valor).
void state_color(const float base[4], VisualState estado, float out[4]) noexcept;

/// A pintura de um componente (a TABELA LATERAL por UID — o MESMO padrão
/// estrutural das FASES 2 e 3: valores por identidade, NÃO uma segunda
/// árvore). A FASE 5 preenche isto por tipo de componente; sem registo
/// (ou invisível) o nó NÃO emite NADA na passagem do documento.
struct PaintStyle {
    /// O preenchimento por defeito: o CARD da casa (#1B1B20 em floats
    /// normalizados — sem hex no fonte, a regra R-030 por disciplina).
    float fill[4] = {27.f / 255.f, 27.f / 255.f, 32.f / 255.f, 1.f};
    /// A moldura por defeito: o BORDER da casa (#26262C em floats).
    float border[4] = {38.f / 255.f, 38.f / 255.f, 44.f / 255.f, 1.f};
    float border_width = 1.f;   ///< px lógicos; 0 = sem moldura
    float radius = 0.f;         ///< px lógicos; <1 = rect cru; clamp a min(w,h)/2
    VisualState state = VisualState::Normal;
    bool visible = true;        ///< false = a passagem salta a emissão
};

// ---------------------------------------------------------------------------
// UIRenderer — o emissor (immediate mode, como o UiContext de sempre)
// ---------------------------------------------------------------------------
class UIRenderer {
public:
    /// Piso de profundidade da descida (o MESMO do layout/transform).
    static constexpr std::size_t kMaxDepth = 64;
    /// Capacidades reservadas em init() (o palmo do UiContext da casa).
    static constexpr std::uint32_t kMaxQuadsUi = 4096;
    static constexpr std::uint32_t kMaxImageBatches = 8;
    static constexpr std::uint32_t kMaxRuns = 66;
    /// Profundidade da pilha de clips (fixa — zero alocação).
    static constexpr std::uint32_t kMaxClipDepth = 16;
    /// Passos da escadaria por canto (a escada económica da casa).
    static constexpr int kCornerSteps = 4;
    /// A tinta NEUTRA do placeholder (o quad das imagens inválidas).
    static constexpr float kNeutralTint[4] = {0.37f, 0.37f, 0.39f, 0.55f};

    /// Os contadores honestos (a emissão é AFERVADA, não afirmada).
    struct Stats {
        std::uint64_t frames = 0;          // begin_frame's
        std::uint64_t solid_quads = 0;     // quads sólidos emitidos
        std::uint64_t glyph_quads = 0;     // glifos emitidos
        std::uint64_t image_quads = 0;     // quads texturados emitidos
        std::uint64_t culled = 0;          // primitivas FORA da área visível
        std::uint64_t clip_rejected = 0;   // primitivas recusadas pelo clip
        std::uint64_t missing_images = 0;  // refs caídas na textura neutra
    };

    UIRenderer() = default;
    ~UIRenderer() = default;
    UIRenderer(const UIRenderer&) = delete;
    UIRenderer& operator=(const UIRenderer&) = delete;

    // ---- ligação dos assets (a fonte de glifos e as imagens) --------------
    /// A camada de assets da FASE 4 (a vida é do chamador). Sem ela o
    /// texto/imagens são no-ops honestos (0/false — nada inventado).
    void set_assets(UIAsset* assets) noexcept { assets_ = assets; }
    UIAsset* assets() const noexcept { return assets_; }

    // ---- ligação dos componentes (a FASE 5 — a tabela lateral) ----------
    /// A tabela lateral de ComponentStyle por UID (a vida é do chamador).
    /// Com ela, a passagem de documento emite a PELE de cada nó com
    /// registo (o draw_component por tipo); SEM ela o comportamento é o
    /// da FASE 4 exactamente (a pintura genérica — regressão zero).
    void set_component_styles(const UIComponentStyles* componentes) noexcept {
        components_ = componentes;
    }
    const UIComponentStyles* component_styles() const noexcept {
        return components_;
    }

    /// Reserva TODOS os buffers (UMA vez, na montagem — a capacidade
    /// sobrevive aos frames; zero realloc em estado estável).
    void init();

    /// Abre o frame com a área visível (px, origem topo-esq.): limpa os
    /// batches, zera a pilha de clips, clip = a área toda, sem transform.
    void begin_frame(float largura_visivel, float altura_visivel);

    /// Abre o frame pela ÁREA LÓGICA VISÍVEL do resolvedor da FASE 2 (o
    /// palco 1280×720 + o que o Expand revela — a primitiva fica no
    /// espaço lógico do documento; as conversões físicas são do chamador).
    void begin_frame(const class ViewportResolver& resolvedor);

    // ---- primitivas (clip + transformação aplicados na emissão) ----------
    /// Superfície sólida (o quad base da casa). false sse degenerada,
    /// culled (fora do visível) ou recusada pelo clip.
    bool fill_rect(float x, float y, float w, float h, const float color[4]);

    /// MOLDIRA: 4 bandas SEM sobreposição (topo/fundo à largura toda;
    /// laterais inset da espessura) — t clampado a (0, min(w,h)/2].
    bool frame_rect(float x, float y, float w, float h, float t,
                    const float color[4]);

    /// Cantos ARREDONDADOS ECONÓMICOS (a escadaria da casa: 3 quads de
    /// corpo em cruz + 4 passos por canto cobrindo o quarto de círculo
    /// POR DENTRO — nunca sai do círculo; 19 quads a r=8). raios <1 =
    /// rect cru; raio clampado a min(w,h)/2.
    bool rounded_rect(float x, float y, float w, float h, float radius,
                      const float color[4]);

    /// Segmento com espessura (o contorno diagonal — o line() do
    /// QuadBatch de sempre; clip só por culling — documentado: os gizmos
    /// vivem fora do scroll, como na casa).
    bool line(float x0, float y0, float x1, float y1, float espessura,
              const float color[4]);

    /// A superfície COMPLETA de um elemento: cor do estado + cantos +
    /// moldura (a composição que a FASE 5 chama por componente).
    bool state_rect(float x, float y, float w, float h, const PaintStyle& p);

    // ---- texto (glifos do atlas pela UIAsset; UTF-8 de sempre) ------------
    /// Escreve na BASELINE (a convenção da casa), devolve o fim da pena.
    /// Sem fonte ligada: 0 (o no-op honesto — NUNCA inventa largura).
    /// Glifo ausente: avança 0.30·altura (a regra da casa). Cada glifo
    /// passa pelo clip (com interpolação de UV) e pela transformação
    /// corrente (os cantos do glifo RODAM — a itálico/rotação da casa).
    float text(float xBaseline, float yBaseline, const char* texto,
               const float color[4], float escala = 1.f);

    // ---- imagens (pela UIAsset com cache; quads texturados) ---------------
    /// Quad texturado ESTICADO (uv 0..1, tint por vértice). Ref inválida:
    /// emite o QUAD NEUTRO (a textura de substituição + kNeutralTint — o
    /// placeholder honesto, contado em missing_images). false sse sem
    /// provedor/neutra OU culled/clipado (o NEUTRO também obedece ao clip).
    bool image(float x, float y, float w, float h, const char* ref,
               const float tint[4] = nullptr);

    /// MODO CONTAIN: o quad CONTIDO por dentro do destino PRESERVANDO o
    /// aspecto da imagem (contain_fit — NUNCA deforma; centrado). Ref
    /// inválida: o quad NEUTRO na área TODA (o placeholder marca a área).
    bool image_contain(float x, float y, float w, float h, const char* ref,
                       const float tint[4] = nullptr);

    // ---- clip reutilizável (pilha fixa sobre o clipQuad da casa) -----------
    /// Empurra (por INTERSEÇÃO — o intersectRects de sempre; vazio =
    /// recusa tudo até ao pop). false sse a pilha está cheia (kMaxClipDepth).
    bool push_clip(float x, float y, float w, float h);
    /// Repõe o clip anterior (a pilha MATA no fim do frame — nada vaza).
    void pop_clip();

    // ---- transformação corrente (a Mat2D GLOBAL do UITransformEngine) -----
    /// A matriz aplicada a TODA a emissão até mudar (nullptr = identidade).
    /// Os 4 cantos do quad clipado passam pela matriz e saem por
    /// quadCorners (a convenção da casa) — a emissão é EXACTA contra a
    /// matriz (afervado com a própria transform_point da FASE 3).
    void set_transform(const Mat2D* m) noexcept { xform_ = m; }
    const Mat2D* transform() const noexcept { return xform_; }

    // ---- a matriz do frame (a FASE 6 — o espaço da SUBMISSÃO) -------------
    /// A matriz de ESPAÇO do frame: composta À FRENTE da matriz global de
    /// cada nó no walk (emissão = frame ∘ nó). As primitivas continuam a
    /// receber os rects no espaço LÓGICO do documento — o clip e o culling
    /// operam NESSE espaço, EXACTAMENTE como nas FASES 4/5; só os cantos
    /// FINAIS dos quads saem no espaço da matriz (a submissão).
    /// A integração na APP (FASE 6) liga-a com o mapa lógico→físico do
    /// resolvedor da FASE 2 (físico = origem + lógico·escala — o Renderer
    /// de sempre submete com a ortográfica FÍSICA 0..w×0..h, a MESMA que a
    /// UI antiga consome); nullptr = identidade — o comportamento das
    /// FASES 4/5 EXACTO (o gancho é aditivo: nenhum teste da F4/F5 liga-o
    /// e o walk sem matriz composta em NOTHING muda).
    void set_frame_matrix(const Mat2D* m) noexcept { frame_ = m; }
    const Mat2D* frame_matrix() const noexcept { return frame_; }

    // ---- a pintura por UID (a tabela lateral — o padrão da casa) ----------
    /// Guarda a pintura (cria/substitui o registo). Por OPERAÇÃO, nunca
    /// por frame (a alocação é do editor montando a cena).
    void set_paint(UID id, PaintStyle pintura);
    /// Consulta sem criar registo (nullptr se não há).
    const PaintStyle* find_paint(UID id) const;
    /// Descarta o registo (a remoção do documento NÃO o faz sozinha — o
    /// MESMO contrato do forget de F2/F3).
    void forget_paint(UID id);
    /// Esquece todas as pinturas.
    void clear_paints();

    // ---- a passagem de documento (consome as FASES 2 e 3) ------------------
    /// A CONTRATADA: layout.layout_if_dirty → trans.update_if_dirty →
    /// descida pré-ordem pela árvore VIVA (ordem dos filhos = z-order);
    /// cada nó com pintura é emitido no SEU rect-base com a SUA matriz
    /// global (set_transform por nó — culling e clip por primitiva).
    /// FASE 5: o nó COM ComponentStyle (a tabela lateral ligada por
    /// set_component_styles) emite a PELE do SEU tipo (draw_component —
    /// o estilo do tipo + a pintura registada); o Scroll EMPURRA CLIP
    /// para os filhos (a passagem abre/fecha no próprio walk). Só LÊ os
    /// motores: NENHUM resultado de layout/transform muda (afervado em
    /// teste — a regressão das F2/F3 é o próprio teste).
    void draw_document(UIDocument& doc, UILayoutEngine& layout,
                       UITransformEngine& trans);

    // ---- submissão à infra-estrutura EXISTENTE (o GL continua lá) ---------
    /// Os runs na ordem REAL de emissão (sólidos↔imagens intercalados, a
    /// regra 0.7.4) por renderer.submit(batch, tex, first, count) — os
    /// glifos por ÚLTIMO com a textura do atlas (a regra «texto legível»
    /// da casa). A textura branca do Renderer cobre os sólidos.
    void submit(vv::Renderer& renderer);

    // ---- acesso de teste (o padrão ForTest da casa) -------------------------
    const vv::QuadBatch& solidsForTest() const { return solids_; }
    const vv::QuadBatch& glyphsForTest() const { return glyphs_; }
    const vv::QuadBatch& imagesForTest(std::uint32_t slot) const {
        return images_[slot];
    }
    std::uint32_t imageBatchCountForTest() const { return imageCount_; }
    std::uint32_t runCountForTest() const {
        return static_cast<std::uint32_t>(runs_.size());
    }
    std::uint32_t runTexForTest(std::uint32_t i) const { return runs_[i].tex; }
    std::uint32_t runFirstVertexForTest(std::uint32_t i) const {
        return runs_[i].firstVertex;
    }
    std::uint32_t runVertexCountForTest(std::uint32_t i) const {
        return runs_[i].vertexCount;
    }
    const UiRect& visibleForTest() const { return visible_; }
    const UiRect& clipForTest() const { return clip_; }
    /// O rect visível em floats (o teste lê sem tipos da engine).
    void visibleRectForTest(float* x, float* y, float* w, float* h) const {
        *x = visible_.x; *y = visible_.y; *w = visible_.w; *h = visible_.h;
    }

    const Stats& stats() const noexcept { return stats_; }
    void reset_stats() noexcept { stats_ = Stats{}; }

private:
    /// O recomeço comum dos dois begin_frame (limpa tudo; a capacidade
    /// reservada SOBREVIVE — zero realloc entre frames).
    void reset_frame_();

    /// Registo de run (o padrão recordRun da casa: extende o corrente
    /// quando é o MESMO batch+textura).
    void record_run(vv::QuadBatch& b, std::uint32_t tex,
                    std::uint32_t firstVertex, std::uint32_t vertexCount);

    /// O NÚCLEO da emissão: culling (AABB contra o visível — a geometria
    /// transformada conta pela CAIXA que envolve os 4 cantos passados
    /// pela matriz), clip (clipQuad com UV interpolado) e a aplicação da
    /// transformação (os cantos do quad clipado passam pela Mat2D →
    /// quadCorners; sem matriz → o quad axis-aligned de sempre).
    bool emit_to(vv::QuadBatch& b, float x, float y, float w, float h,
                 float u0, float v0, float u1, float v1,
                 const float color[4]);

    /// O slot do batch de imagens para a textura (o padrão do UiContext:
    /// 1 textura = 1 batch; cap kMaxImageBatches com recusa honesta).
    std::uint32_t image_slot_for(std::uint32_t tex);

    /// A emissão de um quad texturado já resolvido (o caminho comum de
    /// image()/image_contain() e da neutra): slot + clip/culling + run.
    bool image_quad(float x, float y, float w, float h, const ImageInfo& info,
                    const float tint[4]);

    /// A descida pré-ordem da passagem de documento (a árvore VIVA).
    void walk(const class UIComponent& no, std::size_t profundidade);

    /// Os motores da passagem corrente (só durante draw_document).
    UILayoutEngine* walkLayout_ = nullptr;
    UITransformEngine* walkTrans_ = nullptr;

    // os buffers (TODOS membros — a capacidade reservada sobrevive)
    vv::QuadBatch solids_;
    vv::QuadBatch glyphs_;
    vv::QuadBatch images_[kMaxImageBatches];
    std::uint32_t imageTex_[kMaxImageBatches] = {};
    std::uint32_t imageCount_ = 0;

    struct Run {
        vv::QuadBatch* batch;
        std::uint32_t tex;         // 0 = sólidos (a branca no submit)
        std::uint32_t firstVertex;
        std::uint32_t vertexCount;
    };
    std::vector<Run> runs_;

    // o clip (pilha FIXA — zero alocação; o frame mata a pilha)
    UiRect clipStack_[kMaxClipDepth] = {};
    std::uint32_t clipDepth_ = 0;
    UiRect clip_;            // o clip EFECTIVO (interseção da pilha)
    UiRect visible_;         // a área visível do frame (o culling)

    const Mat2D* xform_ = nullptr;   // a transformação corrente (observação)
    const Mat2D* frame_ = nullptr;   // a matriz do frame (a FASE 6 — o espaço da submissão)
    UIAsset* assets_ = nullptr;      // a camada de assets (fonte/imagens)
    const UIComponentStyles* components_ = nullptr;  // a tabela da FASE 5

    /// A tabela lateral de pinturas (o padrão F2/F3 da casa: valores por
    /// identidade — NÃO uma segunda árvore; por OPERAÇÃO, nunca por frame).
    std::unordered_map<UID::ValueType, PaintStyle> paints_;

    Stats stats_;
};

} // namespace ui2
} // namespace vv
