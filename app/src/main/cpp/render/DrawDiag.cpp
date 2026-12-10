// render/DrawDiag.cpp — o EDGE-TRIGGERED do diagnóstico de draw (o
// contrato vive no DrawDiag.h).
//
// O mapa é ESTÁTICO (64 entradas — o teto da casa para o editor mobile):
// um array linear + busca linear é MAIS barato que um hash aqui (o
// editor tem dezenas de TICs, não milhares) e a alocação em runtime é
// ZERO (a regra «nada caro por frame»). A escrita acontece SÓ no passe
// de draw da thread da engine (a mesma disciplina do DrawStats).
#include "render/DrawDiag.h"

#include <cstdio>
#include <cstring>

#include "platform/EngineLog.h"

namespace vv {
namespace drawdiag {
namespace {

constexpr u32 kMaxEntries = 64;

struct Entry {
    u64  key = 0;
    bool used = false;
    bool drawn = false;          // 1.2.20: já logou a linha POSITIVA
    // 1.2.30 (R-088 · o print do dono 1.2.29): 112→256 — O EDGE-TRIGGER
    // PARTIA-SE nos motivos LONGOS: o snprintf guardava a cópia TRUNCADA
    // (111 chars) e o strcmp do frame seguinte comparava o ORIGINAL
    // (124 — o kMotivo do Parked.h) com a cópia cortada → DIFERENTE em
    // TODOS os frames → o warn «componente estacionado» repetia-se a
    // CADA FRAME (PROVADO no harness: 2050 linhas ≈ 3 TICs × ~683
    // frames). 256 carrega o motivo MAIS longo da casa (o buffer do
    // motivoAgua é 224) INTEIRO — a cópia fica IGUAL ao original e o
    // edge assenta: UMA linha por TIC e por carregamento de cena.
    char reason[256] = {0};   // vazio = desenhou (o estado limpo)
    char note[64] = {0};      // 1.2.26: a nota da última linha positiva
};

Entry g_entries[kMaxEntries];

Entry* find(u64 key) {
    for (u32 i = 0; i < kMaxEntries; ++i) {
        if (g_entries[i].used && g_entries[i].key == key) {
            return &g_entries[i];
        }
    }
    return nullptr;
}

Entry* alloc(u64 key) {
    for (u32 i = 0; i < kMaxEntries; ++i) {
        if (!g_entries[i].used) {
            g_entries[i].used = true;
            g_entries[i].key = key;
            g_entries[i].reason[0] = 0;
            return &g_entries[i];
        }
    }
    return nullptr;   // o teto (64 motivos simultâneos) — o log já avisou
}

} // namespace

void report(u64 key, const char* ticName, const char* comp,
            const char* reason) {
    Entry* e = find(key);
    const char* prev = (e != nullptr && e->reason[0] != 0) ? e->reason
                                                           : nullptr;
    // a MUDANÇA: nascer, mudar de motivo ou recuperar (fora disso é
    // silêncio — o spam por frame morre)
    const bool changed =
        (reason == nullptr) != (prev == nullptr) ||
        (reason != nullptr && prev != nullptr &&
         std::strcmp(reason, prev) != 0);
    if (!changed) {
        return;
    }
    if (e == nullptr) {
        e = alloc(key);
        if (e == nullptr) {
            return;   // sem vaga: o motivo já não cabe — o próximo tenta
        }
    }
    if (reason != nullptr) {
        // 1.2.20 (Bloco A): um motivo NOVO apaga a linha positiva — a
        // RECUPERAÇÃO volta a logar o que o passe fez (o par honesto)
        e->drawn = false;
        std::snprintf(e->reason, sizeof(e->reason), "%s", reason);
        elog::warn("draw: o TIC «%s» (%s) NÃO desenha — %s", ticName, comp,
                   reason);
    } else {
        e->reason[0] = 0;
        elog::info("draw: o TIC «%s» (%s) voltou a desenhar", ticName, comp);
    }
}

void reportDrawn(u64 key, const char* ticName, const char* comp,
                 u32 drawCalls, u32 vertices, const f32 pos[3],
                 const f32 scale[3], const char* note) {
    // o edge da linha POSITIVA: 1× por nascimento/recuperação (o drawn
    // apaga-se quando um motivo novo chega no report de cima)
    Entry* e = find(key);
    if (e != nullptr && e->drawn) {
        return;
    }
    if (e == nullptr) {
        e = alloc(key);
        if (e == nullptr) {
            return;
        }
    }
    e->drawn = true;
    std::snprintf(e->note, sizeof(e->note), "%s", note ? note : "");
    elog::info("draw: o TIC «%s» (%s) desenha — %u draw(s), %u vértices, "
               "pos (%.1f, %.1f, %.1f), escala (%.1f, %.1f, %.1f)%s%s",
               ticName, comp, drawCalls, vertices,
               pos ? pos[0] : 0.0f, pos ? pos[1] : 0.0f, pos ? pos[2] : 0.0f,
               scale ? scale[0] : 0.0f, scale ? scale[1] : 0.0f,
               scale ? scale[2] : 0.0f,
               e->note[0] ? " — " : "", e->note);
}

const char* lastReasonOf(u64 key) {
    const Entry* e = find(key);
    return (e != nullptr && e->reason[0] != 0) ? e->reason : nullptr;
}

const char* lastNoteOf(u64 key) {
    const Entry* e = find(key);
    return (e != nullptr && e->note[0] != 0) ? e->note : nullptr;
}

void resetForTest() {
    for (u32 i = 0; i < kMaxEntries; ++i) {
        g_entries[i].used = false;
        g_entries[i].key = 0;
        g_entries[i].reason[0] = 0;
        g_entries[i].note[0] = 0;
    }
}

u32 entryCountForTest() {
    u32 n = 0;
    for (u32 i = 0; i < kMaxEntries; ++i) {
        if (g_entries[i].used) ++n;
    }
    return n;
}

} // namespace drawdiag
} // namespace vv
