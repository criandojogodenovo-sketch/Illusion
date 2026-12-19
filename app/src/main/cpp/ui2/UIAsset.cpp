// ui2/UIAsset.cpp — ILLUSION UI 2.0 (FASE 4 — Renderer): a camada de assets.
//
// Onde vive o que a ordem pediu: os ADAPTADORES sobre o atlas de fontes e
// o GpuAssets EXISTENTES (nenhum duplicado), o CACHE de referências com
// array fixo (zero alocação no estado estável — hits e misses em cache,
// LRU por carimbo), o contain_fit puro e a textura neutra de substituição.
#include "ui2/UIAsset.h"

#include <cstring>

#include "ui/FontAtlas.h"      // o atlas de SEMPRE (glifos por code point)
#include "render/GpuAssets.h" // o cache de texturas de SEMPRE
#include "render/Texture.h"   // as dimensões/handle de SEMPRE

namespace vv {
namespace ui2 {

// ---------------------------------------------------------------------------
// FontAtlasSource — o atlas de fontes da casa visto pela interface pura
// ---------------------------------------------------------------------------
FontAtlasSource::FontAtlasSource(const vv::FontAtlas* atlas) noexcept
    : atlas_(atlas) {}

std::uint32_t FontAtlasSource::texture() const {
    return atlas_ ? atlas_->texture() : 0u;
}

float FontAtlasSource::height() const {
    return atlas_ ? atlas_->height() : 0.f;
}

float FontAtlasSource::ascent() const {
    return atlas_ ? atlas_->ascent() : 0.f;
}

float FontAtlasSource::descent() const {
    return atlas_ ? atlas_->descent() : 0.f;
}

bool FontAtlasSource::glyph(std::uint32_t codepoint, GlyphMetrics* out) const {
    if (atlas_ == nullptr || out == nullptr) {
        return false;
    }
    const vv::Glyph* g = atlas_->glyphFor(codepoint);
    if (g == nullptr) {   // fora do atlas — o chamador avança 0.30·altura
        return false;
    }
    out->u0 = g->u0;
    out->v0 = g->v0;
    out->u1 = g->u1;
    out->v1 = g->v1;
    out->xoff = g->xoff;
    out->yoff = g->yoff;
    out->xadv = g->xadv;
    out->w = g->w;
    out->h = g->h;
    out->ok = true;
    return true;
}

// ---------------------------------------------------------------------------
// GpuAssetsSource — o GpuAssets da casa visto pela interface pura
// ---------------------------------------------------------------------------
GpuAssetsSource::GpuAssetsSource(vv::GpuAssets* gpu,
                                 std::uint32_t neutralTex) noexcept
    : gpu_(gpu), neutralTex_(neutralTex) {}

ImageInfo GpuAssetsSource::resolve(const char* ref) const {
    if (gpu_ == nullptr || ref == nullptr || ref[0] == '\0') {
        return ImageInfo{};   // inválida honesta — nunca crash
    }
    const vv::Texture* tex = gpu_->texture(std::string(ref));
    if (tex == nullptr || !tex->ok()) {
        return ImageInfo{};   // a ref não resolveu — o neutro decide o que desenhar
    }
    ImageInfo info;
    info.tex = tex->handle();
    info.w = tex->width();
    info.h = tex->height();
    info.ok = true;
    return info;
}

ImageInfo GpuAssetsSource::neutral() const {
    ImageInfo info;
    info.tex = neutralTex_;   // a textura branca do Renderer na app
    info.w = 1u;
    info.h = 1u;
    info.ok = (neutralTex_ != 0u);
    return info;
}

// ---------------------------------------------------------------------------
// UIAsset — glifos
// ---------------------------------------------------------------------------
std::uint32_t UIAsset::font_texture() const noexcept {
    return font_ ? font_->texture() : 0u;
}

float UIAsset::font_height() const noexcept {
    return font_ ? font_->height() : 0.f;
}

bool UIAsset::glyph(std::uint32_t codepoint, GlyphMetrics* out) const {
    if (font_ == nullptr || out == nullptr) {
        return false;
    }
    return font_->glyph(codepoint, out);
}

float UIAsset::text_width(const char* texto) const {
    if (font_ == nullptr || texto == nullptr || texto[0] == '\0') {
        return 0.f;
    }
    const float altura = font_->height();
    float largura = 0.f;
    const char* s = texto;
    while (*s != '\0') {
        std::uint32_t bytes = 1;
        const std::uint32_t cp = vv::utf8Decode(s, &bytes);
        GlyphMetrics g;
        if (font_->glyph(cp, &g)) {
            largura += g.xadv;
        } else {
            largura += 0.30f * altura;   // a regra da casa: ausente avança
        }
        s += bytes;
    }
    return largura;
}

// ---------------------------------------------------------------------------
// UIAsset — o cache de referências (array fixo; hits E misses)
// ---------------------------------------------------------------------------
UIAsset::Entry* UIAsset::find_entry(const char* ref) noexcept {
    for (std::uint32_t i = 0; i < cacheCount_; ++i) {
        if (std::strcmp(cache_[i].ref, ref) == 0) {
            cache_[i].stamp = ++stamp_;   // o toque LRU (zero alocação)
            return &cache_[i];
        }
    }
    return nullptr;
}

ImageInfo UIAsset::image(const char* ref) {
    ++stats_.queries;
    if (ref == nullptr || ref[0] == '\0' || images_ == nullptr) {
        // sem provedor/ref: o caminho honesto (inválida; SEM cache — nada
        // para guardar de útil, o toque do placeholder não paga resolução)
        return ImageInfo{};
    }
    Entry* e = find_entry(ref);
    if (e != nullptr) {
        ++stats_.hits;
        return e->info;
    }
    // MISS: a resolução pesada (uma vez; as seguintes servem do cache)
    ++stats_.misses;
    ++stats_.resolutions;
    const ImageInfo info = images_->resolve(ref);
    if (std::strlen(ref) < kRefMax) {
        if (cacheCount_ < kCacheEntries) {
            e = &cache_[cacheCount_++];
        } else {
            // LRU: expulsa o carimbo MAIS ANTIGO (o menos consultado)
            std::uint32_t maisAntiga = 0;
            for (std::uint32_t i = 1; i < cacheCount_; ++i) {
                if (cache_[i].stamp < cache_[maisAntiga].stamp) {
                    maisAntiga = i;
                }
            }
            e = &cache_[maisAntiga];
            ++stats_.evictions;
        }
        std::memcpy(e->ref, ref, std::strlen(ref) + 1);
        e->info = info;
        e->stamp = ++stamp_;
    }
    // ref COMPRIDA (≥64 chars): resolve SEM cache (documentado — o caminho
    // raro; a capacidade fixa protege o caminho por frame)
    return info;
}

ImageInfo UIAsset::neutral() const {
    if (images_ == nullptr) {
        return ImageInfo{};
    }
    return images_->neutral();
}

// ---------------------------------------------------------------------------
// contain_fit — a matemática pura do modo contain
// ---------------------------------------------------------------------------
bool UIAsset::contain_fit(float dstW, float dstH, float srcW, float srcH,
                          float* fitX, float* fitY, float* fitW,
                          float* fitH) noexcept {
    if (!(dstW > 0.f) || !(dstH > 0.f) || !(srcW > 0.f) || !(srcH > 0.f)) {
        return false;   // dims degeneradas — o chamador decide o defeito
    }
    const float escala = (dstW / srcW < dstH / srcH) ? (dstW / srcW)
                                                     : (dstH / srcH);
    const float w = srcW * escala;
    const float h = srcH * escala;
    if (fitX != nullptr) *fitX = (dstW - w) * 0.5f;
    if (fitY != nullptr) *fitY = (dstH - h) * 0.5f;
    if (fitW != nullptr) *fitW = w;
    if (fitH != nullptr) *fitH = h;
    return true;
}

// ---------------------------------------------------------------------------
// cache — administração explícita
// ---------------------------------------------------------------------------
bool UIAsset::evict(const char* ref) {
    if (ref == nullptr) {
        return false;
    }
    Entry* e = find_entry(ref);
    if (e == nullptr) {
        return false;
    }
    // compacta para o fim do array vivo (a ordem não é contrato — a
    // MEMBERSHIP sim; o LRU só usa carimbos)
    *e = cache_[cacheCount_ - 1];
    --cacheCount_;
    return true;
}

void UIAsset::clear_cache() noexcept {
    cacheCount_ = 0;
}

} // namespace ui2
} // namespace vv
