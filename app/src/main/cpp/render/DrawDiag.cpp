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
    char reason[112] = {0};   // vazio = desenhou (o estado limpo)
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
        std::snprintf(e->reason, sizeof(e->reason), "%s", reason);
        elog::warn("draw: o TIC «%s» (%s) NÃO desenha — %s", ticName, comp,
                   reason);
    } else {
        e->reason[0] = 0;
        elog::info("draw: o TIC «%s» (%s) voltou a desenhar", ticName, comp);
    }
}

const char* lastReasonOf(u64 key) {
    const Entry* e = find(key);
    return (e != nullptr && e->reason[0] != 0) ? e->reason : nullptr;
}

void resetForTest() {
    for (u32 i = 0; i < kMaxEntries; ++i) {
        g_entries[i].used = false;
        g_entries[i].key = 0;
        g_entries[i].reason[0] = 0;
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
