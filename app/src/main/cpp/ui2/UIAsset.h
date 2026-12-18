#pragma once
// ui2/UIAsset.h — ILLUSION UI 2.0 (FASE 4 — Renderer): a camada de assets.
//
// POSIÇÃO NA ARQUITECTURA (a ordem da FASE 4): uma camada PEQUENA e
// PREVISÍVEL entre o renderer novo e os assets que a Illusion JÁ TEM:
//  - o atlas de fontes EXISTENTE (ui/FontAtlas.h — nada de duplicado);
//  - a resolução de texturas de imagens pelo GpuAssets EXISTENTE
//    (render/GpuAssets.h — nenhum segundo sistema de texturas);
//  - as dimensões das texturas pelo Texture EXISTENTE (render/Texture.h).
// A ligação faz-se por ADAPTADORES sobreduas interfaces PURAS (FontSource/
// ImageSource): o núcleo do renderer fala com as interfaces — os testes
// puros usam fontes falsas sem GL nenhum, a app liga os adaptadores reais.
//
// O QUE A CAMADA TRAZ (a lista da ordem):
//  - acesso ao atlas de fontes (métricas de glifo por CODE POINT, UTF-8);
//  - resolução de texturas de imagem por referência (ref → id+dims);
//  - tratamento de referências inexistentes (ok=false, NUNCA crash);
//  - textura NEUTRA de substituição para imagens inválidas (o placeholder
//    honesto — o renderer emite o quad neutro em vez de nada);
//  - preservação das proporções das imagens (o contain_fit puro);
//  - modo contain SEM deformar (o ajuste por dentro centrado);
//  - CACHE de referências com capacidade RESERVADA: entradas de chave
//    fixa (sem std::string no caminho por frame), hits E misses em cache
//    (repetir uma ref inexistente NÃO volta ao GpuAssets), LRU por
//    carimbo quando enche — ZERO alocação no estado estável.
//
// DESEMPENHO (Realme C33): o cache é um ARRAY FIXO de 32 entradas com
// comparação strcmp directa (refs ≤ 63 caracteres; refs maiores passam
// SEM cache — resolvem-se na hora, documentado). Nenhuma resolução
// repetida no caminho por frame; nenhuma construção de std::string.
//
// INDEPENDÊNCIA (o contrato herdado): os cabeçalhos da engine que esta
// camada inclui são GL-FREE (o GL vive nos .cpp de render/ e ui/) — o
// teste puro não instância NENHUMA classe com GL; sem Compose, sem
// Android, sem JNI. Os ficheiros das FASES 1–3 seguem intocados.
#include <cstddef>
#include <cstdint>

#include "ui2/UID.h"

namespace vv {

class FontAtlas;   // ui/FontAtlas.h — o atlas EXISTENTE (GL-free no header)
class GpuAssets;   // render/GpuAssets.h — o cache de texturas EXISTENTE

namespace ui2 {

/// As métricas de um glifo do atlas (a forma PURA do Glyph do FontAtlas —
/// a ponte entre o atlas real e o renderer, sem o renderer conhecer o tipo).
struct GlyphMetrics {
    float u0 = 0.f, v0 = 0.f, u1 = 0.f, v1 = 0.f;   // uv no atlas
    float xoff = 0.f, yoff = 0.f;   // offset à caneta (origem: BASELINE)
    float xadv = 0.f;               // avanço horizontal (px)
    float w = 0.f, h = 0.f;         // tamanho do glifo (px)
    bool  ok = false;                // o code point existe no atlas
};

/// A fonte de glifos (a interface PURA — os testes implementam-na sem GL;
/// a app liga o FontAtlasSource sobre o vv::FontAtlas real).
class FontSource {
public:
    virtual ~FontSource() = default;
    /// O id da textura do atlas (0 = sem fonte carregada — texto honesto no-op).
    virtual std::uint32_t texture() const = 0;
    /// A altura do bake (px — o avanço dos code points ausentes usa-a).
    virtual float height() const = 0;
    /// Do baseline ao topo mais alto (px, positivo).
    virtual float ascent() const = 0;
    /// Do baseline ao fundo mais baixo (px, positivo).
    virtual float descent() const = 0;
    /// As métricas do code point (out->ok false se fora do atlas).
    /// «out» só é escrito quando devolve true (nunca inventa valor).
    virtual bool glyph(std::uint32_t codepoint, GlyphMetrics* out) const = 0;
};

/// Uma imagem resolvida (id de textura + dimensões — a forma PURA do
/// Texture*; 0/0/0 = inválida).
struct ImageInfo {
    std::uint32_t tex = 0;
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    bool ok = false;
};

/// A fonte de imagens (a interface PURA — os testes implementam-na sem GL;
/// a app liga o GpuAssetsSource sobre o vv::GpuAssets real).
class ImageSource {
public:
    virtual ~ImageSource() = default;
    /// Resolve a referência (miss: ok=false — nunca crash, nunca inventa).
    virtual ImageInfo resolve(const char* ref) const = 0;
    /// A TEXTURA NEUTRA de substituição (o placeholder das imagens
    /// inválidas — o id da textura branca do Renderer na app).
    virtual ImageInfo neutral() const = 0;
};

// ---------------------------------------------------------------------------
// UIAsset — a camada pequena e previsível
// ---------------------------------------------------------------------------
class UIAsset {
public:
    /// Capacidade do cache (fixa, reservada na construção — zero realloc).
    static constexpr std::uint32_t kCacheEntries = 32;
    /// Comprimento máximo de ref em cache (incluindo o terminador).
    static constexpr std::uint32_t kRefMax = 64;

    /// Os contadores honestos (o cache é AFERVADO, não afirmado).
    struct Stats {
        std::uint64_t queries = 0;      // lookups ao cache
        std::uint64_t hits = 0;         // servidos do cache
        std::uint64_t misses = 0;      // foram ao provedor
        std::uint64_t resolutions = 0; // chamadas ao provedor (misses + directas)
        std::uint64_t evictions = 0;   // entradas expulsas (LRU)
    };

    UIAsset() = default;
    ~UIAsset() = default;
    UIAsset(const UIAsset&) = delete;
    UIAsset& operator=(const UIAsset&) = delete;

    // ---- ligação (a app liga os adaptadores reais; os testes, os falsos) --
    void set_font(FontSource* fonte) noexcept { font_ = fonte; }
    void set_images(ImageSource* imagens) noexcept { images_ = imagens; }
    FontSource* font() const noexcept { return font_; }
    ImageSource* images() const noexcept { return images_; }

    // ---- glifos (passagem ao FontSource; a iteração UTF-8 é do renderer) --
    /// O id da textura do atlas (0 sem fonte).
    std::uint32_t font_texture() const noexcept;
    /// A altura do bake (0 sem fonte).
    float font_height() const noexcept;
    /// Glifo por code point (false sse sem fonte ou fora do atlas; «out»
    /// intocado em falha).
    bool glyph(std::uint32_t codepoint, GlyphMetrics* out) const;
    /// A largura de um texto UTF-8 pela soma dos avanços (0 sem fonte; o
    /// code point ausente avança 0.30·altura — a regra da casa).
    float text_width(const char* texto) const;

    // ---- imagens (o caminho com CACHE) ------------------------------------
    /// A ref resolvida — com CACHE de hits E misses (a ref inexistente
    /// repetida NÃO volta ao provedor). Sem provedor: ImageInfo inválida.
    ImageInfo image(const char* ref);
    /// A textura NEUTRA (o placeholder; sem provedor: inválida).
    ImageInfo neutral() const;

    // ---- proporções (matemática PURA, afervável) ---------------------------
    /// O rect CONTIDO por dentro do destino PRESERVANDO o aspecto da fonte
    /// (escala uniforme = min(dst/src), centrado; false sse dims ≤ 0).
    /// NÃO deforma NUNCA: fitW/fitH têm o MESMO rácio que srcW/srcH.
    static bool contain_fit(float dstW, float dstH, float srcW, float srcH,
                            float* fitX, float* fitY, float* fitW,
                            float* fitH) noexcept;

    // ---- cache (administração explícita) -----------------------------------
    /// Esquece UMA ref (false se não estava em cache).
    bool evict(const char* ref);
    /// Esquece tudo (o TERM_WINDOW da app chama-a — os ids GL morrem).
    void clear_cache() noexcept;
    /// Entradas vivas (hits e misses somados).
    std::uint32_t cache_count() const noexcept { return cacheCount_; }

    // ---- diagnóstico ---------------------------------------------------------
    const Stats& stats() const noexcept { return stats_; }
    void reset_stats() noexcept { stats_ = Stats{}; }

private:
    struct Entry {
        char ref[kRefMax];        // a chave fixa (sem std::string — zero alloc)
        ImageInfo info;           // o valor (ok=false = MISS em cache)
        std::uint64_t stamp = 0;  // o carimbo LRU (toque de consulta)
    };

    /// O lookup no array fixo (nullptr se não está); toca o carimbo (LRU).
    Entry* find_entry(const char* ref) noexcept;

    FontSource*  font_   = nullptr;
    ImageSource* images_ = nullptr;

    Entry  cache_[kCacheEntries] = {};
    std::uint32_t cacheCount_ = 0;
    std::uint64_t stamp_ = 0;
    Stats stats_;
};

// ---------------------------------------------------------------------------
// Os ADAPTADORES sobre os sistemas EXISTENTES (definidos no .cpp — os
// headers reais incluem-se lá; aqui só os contratos)
// ---------------------------------------------------------------------------
/// O FontSource sobre o ATLAS DE FONTES da casa (ui/FontAtlas.h — o MESMO
/// atlas que a UI antiga usa; NENHUM duplicado). A vida do atlas é do
/// chamador (a app): o adaptador NÃO possui nada.
class FontAtlasSource final : public FontSource {
public:
    explicit FontAtlasSource(const vv::FontAtlas* atlas) noexcept;
    std::uint32_t texture() const override;
    float height() const override;
    float ascent() const override;
    float descent() const override;
    bool glyph(std::uint32_t codepoint, GlyphMetrics* out) const override;
private:
    const vv::FontAtlas* atlas_;
};

/// O ImageSource sobre o GPUASSETS da casa (render/GpuAssets.h — o MESMO
/// cache de texturas da engine; NENHUM segundo sistema). «neutralTex» é o
/// id da textura branca do Renderer (o placeholder da app); a vida do
/// GpuAssets é do chamador.
class GpuAssetsSource final : public ImageSource {
public:
    GpuAssetsSource(vv::GpuAssets* gpu, std::uint32_t neutralTex) noexcept;
    ImageInfo resolve(const char* ref) const override;
    ImageInfo neutral() const override;
private:
    vv::GpuAssets* gpu_;
    std::uint32_t neutralTex_;
};

} // namespace ui2
} // namespace vv
