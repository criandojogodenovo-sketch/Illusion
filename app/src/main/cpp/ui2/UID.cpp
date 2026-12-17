// ui2/UID.cpp — ILLUSION UI 2.0 (FASE 1): implementação do UID + gerador.
#include "ui2/UID.h"

#include <cstdio>
#include <cstdlib>

namespace vv {
namespace ui2 {

std::string UID::to_string() const {
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "0x%llx",
                  static_cast<unsigned long long>(value_));
    return std::string(buffer);
}

UID UID::from_string(const std::string& texto) {
    // a forma canónica: 0x + dígitos hexadecimais; 0/lixo = UID nulo
    if (texto.size() < 3 || texto.compare(0, 2, "0x") != 0) {
        return UID::null();
    }
    const std::string digitos = texto.substr(2);
    if (digitos.empty()) {
        return UID::null();
    }
    for (char c : digitos) {
        const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                         (c >= 'A' && c <= 'F');
        if (!hex) {
            return UID::null();
        }
    }
    const unsigned long long valor =
        std::strtoull(digitos.c_str(), nullptr, 16);
    if (valor == 0ull) {
        return UID::null();   // o 0 é o nulo — nunca um UID válido
    }
    return UID(static_cast<ValueType>(valor));
}

UID UIDGenerator::next() noexcept {
    const UID id(next_);
    last_ = next_;
    next_ += 1u;
    return id;
}

void UIDGenerator::reserve(UID::ValueType upto) noexcept {
    if (upto == ~UID::ValueType(0)) {
        return;   // não há espaço acima — nada a fazer
    }
    if (upto + 1u > next_) {
        next_ = upto + 1u;   // o contador nunca recua (só sobe)
    }
}

} // namespace ui2
} // namespace vv
