#pragma once
// ui2/UILibrary.h — ILLUSION UI 2.0 (FASE 8 — Hierarquia e Biblioteca).
//
// POSIÇÃO NA ARQUITECTURA (a ordem da FASE 8): a BIBLIOTECA de recursos —
// o MODELO puro da lista do que a UI2 REALMENTE usa. A auditoria do §4 da
// ordem: os recursos suportados pelo sistema REAL são as IMAGENS (as refs
// resolvidas pela camada UIAsset da F4 sobre o GpuAssets de sempre — a
// forma image_ref dos componentes) e a FONTE (o atlas único da casa).
// NÃO há catálogo próprio: a lista ENCHE-SE pelo HOSPEDEIRO (o UIApp liga
// o catálogo REAL do projecto — o g_catalog da app, no main.cpp) e a
// VALIDAÇÃO de cada ref é a resolução REAL (o ImageSource/GpuAssets de
// sempre: «valid» = resolve; o inválido fica marcado — a ordem manda
// «identificar recursos inválidos ou indisponíveis»).
//
// NENHUM sistema paralelo de assets: a associação de um recurso a um
// elemento é a escrita da «imagem» no ComponentStyle REAL (o MESMO
// caminho do Inspector da FASE 7-complemento — inspector.set_text("imagem",
// ref)); os formatos são os que o MOTOR resolve (.gtext pelo GpuAssets —
// nada inventado, nada de extensões que o motor não suporta).
//
// A APRESENTAÇÃO: linhas {ref, tipo, validade, dimensões} — o painel da
// Biblioteca desenha-as (o host); a actualização é por OPERAÇÃO (o scan
// quando o catálogo muda — nunca por frame).
#include <cstddef>
#include <cstdint>

#include "ui2/UID.h"

namespace vv {
namespace ui2 {

class UIInspector;   // o modelo da FASE 7-complemento (a via da associação)

/// A Biblioteca de recursos da UI2 (o modelo — FASE 8).
class UILibrary {
public:
    /// O tipo de recurso (a auditoria: o que o sistema REAL suporta).
    enum class ResKind : unsigned char {
        Image = 0,   // as refs resolvidas pela UIAsset/GpuAssets (F4)
        Font,        // o atlas de glifos único da casa
    };

    /// Uma linha da biblioteca.
    struct Entry {
        char ref[64] = {};       // a referência REAL (a forma image_ref)
        ResKind kind = ResKind::Image;
        bool valid = false;      // resolve na fonte REAL? (a auditoria)
        std::uint32_t w = 0;     // as dimensões resolvidas (0 se inválida)
        std::uint32_t h = 0;
    };

    /// Capacidade da lista (fixa — zero alocação). A AUDITORIA FORENSE D3:
    /// os 48 antigos deixavam cair em silêncio as refs do catálogo REAL
    /// (dinâmico — o projecto pode ter mais) — 96 cobre o real com folga
    /// e a JANELA VIRTUAL do painel torna TODAS alcançáveis.
    static constexpr int kMaxEntries = 96;

    /// Os contadores honestos.
    struct Stats {
        std::uint64_t scans = 0;       // begin_scan's executados
        std::uint64_t adds = 0;        // entradas acrescentadas
        std::uint64_t invalid = 0;     // entradas marcadas inválidas
        std::uint64_t associates = 0;  // associações pedidas
        std::uint64_t assoc_refused = 0;
    };

    UILibrary() = default;
    ~UILibrary() = default;
    UILibrary(const UILibrary&) = delete;
    UILibrary& operator=(const UILibrary&) = delete;

    // ---- o scan (o host enche a lista do catálogo REAL) --------------
    /// Abre um scan (limpa a lista; o host segue com add_image/add_font).
    void begin_scan();
    /// Acrescenta um recurso de IMAGEM: «valid»/w/h são a resolução REAL
    /// (o host resolve pela UIAsset de sempre — a fonte da verdade).
    void add_image(const char* ref, bool valid, std::uint32_t w,
                   std::uint32_t h);
    /// Acrescenta a FONTE (o atlas: a altura do bake em w e h — o real).
    void add_font(const char* ref, std::uint32_t altura);
    /// Fecho do scan (nada pendente — a lista fica coerente).
    void end_scan();

    // ---- a leitura ----------------------------------------------------
    int count() const noexcept { return count_; }
    const Entry* entry(int i) const noexcept;
    /// A ref da linha i ("" se fora do intervalo).
    const char* ref_of(int i) const noexcept;
    int find(const char* ref) const noexcept;   // −1 se ausente

    // ---- a associação (a ordem §5: pelos mecanismos EXISTENTES) ------
    /// Associa a linha i ao elemento SELECIONADO do inspector: a escrita
    /// da propriedade «imagem» no ComponentStyle REAL (o MESMO caminho
    /// do Inspector — set_text("imagem", ref)). Recusa: linha inválida,
    /// sem selecção, ou o seleccionado NÃO é um Image (a honestidade —
    /// só o Image suporta a ref; os outros tipos recusam SEM corromper).
    bool associate(UIInspector& insp, int i);

    // ---- diagnóstico ----------------------------------------------------
    const Stats& stats() const noexcept { return stats_; }
    void reset_stats() noexcept { stats_ = Stats{}; }

private:
    Entry entries_[kMaxEntries];
    int count_ = 0;
    bool scanning_ = false;
    Stats stats_;
};

} // namespace ui2
} // namespace vv
