// ui2/UILibrary.cpp — ILLUSION UI 2.0 (FASE 8 — Hierarquia e Biblioteca).
//
// O MODELO puro da lista de recursos: o host enche-o com o catálogo REAL
// (o g_catalog da app) e a validação REAL (a resolução pela UIAsset/GpuAssets
// de sempre); a ASSOCIAÇÃO escreve a «imagem» no ComponentStyle REAL pelo
// UIInspector (o mecanismo EXISTENTE da FASE 7-complemento — zero caminho
// novo para a mesma escrita).
#include "ui2/UILibrary.h"

#include <cstring>

#include "ui2/UIComponents.h"
#include "ui2/UIInspector.h"

namespace vv {
namespace ui2 {

namespace {

inline void copia_(char* dst, std::size_t cap, const char* src) noexcept {
    std::size_t i = 0;
    if (src != nullptr) {
        for (; src[i] != '\0' && i + 1 < cap; ++i) {
            dst[i] = src[i];
        }
    }
    dst[i] = '\0';
}

} // namespace

void UILibrary::begin_scan() {
    count_ = 0;
    scanning_ = true;
    ++stats_.scans;
}

void UILibrary::add_image(const char* ref, bool valid, std::uint32_t w,
                          std::uint32_t h) {
    if (!scanning_ || count_ >= kMaxEntries || ref == nullptr) {
        return;
    }
    Entry& e = entries_[count_++];
    copia_(e.ref, sizeof(e.ref), ref);
    e.kind = ResKind::Image;
    e.valid = valid;
    e.w = valid ? w : 0;
    e.h = valid ? h : 0;
    ++stats_.adds;
    if (!valid) {
        ++stats_.invalid;
    }
}

void UILibrary::add_font(const char* ref, std::uint32_t altura) {
    if (!scanning_ || count_ >= kMaxEntries || ref == nullptr) {
        return;
    }
    Entry& e = entries_[count_++];
    copia_(e.ref, sizeof(e.ref), ref);
    e.kind = ResKind::Font;
    e.valid = true;    // o atlas é a fonte REAL de sempre (carregada)
    e.w = altura;      // a altura do bake (o que o FontSource publica)
    e.h = altura;
    ++stats_.adds;
}

void UILibrary::end_scan() {
    scanning_ = false;
}

const UILibrary::Entry* UILibrary::entry(int i) const noexcept {
    if (i < 0 || i >= count_) {
        return nullptr;
    }
    return &entries_[i];
}

const char* UILibrary::ref_of(int i) const noexcept {
    const Entry* e = entry(i);
    return (e != nullptr) ? e->ref : "";
}

int UILibrary::find(const char* ref) const noexcept {
    if (ref == nullptr) {
        return -1;
    }
    for (int i = 0; i < count_; ++i) {
        if (std::strcmp(entries_[i].ref, ref) == 0) {
            return i;
        }
    }
    return -1;
}

bool UILibrary::associate(UIInspector& insp, int i) {
    const Entry* e = entry(i);
    if (e == nullptr || e->kind != ResKind::Image) {
        ++stats_.assoc_refused;
        return false;   // linha inválida ou não-imagem (a fonte não se
                        // associa — só o Image tem o campo image_ref)
    }
    // o SELECIONADO tem de existir e ser um Image (o inspector valida o
    // suporte por tipo — SEM corromper: a recusa deixa tudo intacto)
    const UID sel = insp.selection();
    if (sel.value() == 0 || !insp.selection_attached()) {
        ++stats_.assoc_refused;
        return false;
    }
    const bool ok = insp.set_text("imagem", e->ref);
    if (ok) {
        ++stats_.associates;
    } else {
        ++stats_.assoc_refused;
    }
    return ok;
}

} // namespace ui2
} // namespace vv
