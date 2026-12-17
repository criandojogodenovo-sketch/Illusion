#pragma once
// ui2/UID.h — ILLUSION UI 2.0 (FASE 1 — UI Core): o identificador estável.
//
// O UID é a IDENTIDADE de um componente dentro de um documento:
//  - único por documento (um gerador monotónico por UIDocument — os valores
//    nunca se repetem enquanto o documento viver, nem com remoções);
//  - estável: não muda com renomeações, reordenações ou movimentos na
//    árvore (é o âncora do undo/redo e da serialização das fases seguintes);
//  - textual: a forma canónica fecha o round-trip (a carga da FASE 8
//    «reserva» no gerador os valores que o ficheiro traz).
//
// O valor 0 é o UID NULO (inválido) por definição — nunca é emitido.
//
// INDEPENDÊNCIA (FASE 1): apenas C++17 standard. Sem OpenGL, sem Android,
// sem JNI, sem Compose — e sem UM único header da engine (o núcleo novo
// não inclui o sistema antigo; UiCanvas/Control/TouchControls seguem vivos
// nas suas pastas, intocados).
#include <cstdint>
#include <string>

namespace vv {
namespace ui2 {

/// Identificador estável e único de um componente dentro de um documento.
class UID {
public:
    using ValueType = std::uint64_t;

    /// Constrói o UID nulo (inválido).
    constexpr UID() noexcept : value_(0) {}

    /// Constrói a partir do valor bruto (uso interno: carga/serialização;
    /// os UIDs vivos nascem sempre do UIDGenerator de um documento).
    constexpr explicit UID(ValueType value) noexcept : value_(value) {}

    /// O UID nulo — is_valid() == false.
    static constexpr UID null() noexcept { return UID(); }

    constexpr bool is_valid() const noexcept { return value_ != 0; }
    constexpr ValueType value() const noexcept { return value_; }

    constexpr bool operator==(const UID& o) const noexcept { return value_ == o.value_; }
    constexpr bool operator!=(const UID& o) const noexcept { return value_ != o.value_; }
    constexpr bool operator<(const UID& o) const noexcept { return value_ < o.value_; }

    /// Forma textual canónica (0x + hexadecimal, sem zeros à esquerda).
    std::string to_string() const;

    /// Reconstrói um UID da forma textual canónica; UID nulo se inválido.
    static UID from_string(const std::string& texto);

private:
    ValueType value_;
};

/// Gerador monotónico de UIDs — UMA instância por documento.
class UIDGenerator {
public:
    UIDGenerator() noexcept : next_(1), last_(0) {}

    /// Emite o próximo UID (nunca 0, sempre crescente).
    UID next() noexcept;

    /// Garante que valores <= «upto» nunca voltam a ser emitidos (a carga
    /// de um documento gravado reserva os UIDs que ele já traz).
    void reserve(UID::ValueType upto) noexcept;

    /// O maior valor já emitido (0 se ainda nenhum saiu).
    UID::ValueType last_issued() const noexcept { return last_; }

private:
    UID::ValueType next_;
    UID::ValueType last_;
};

} // namespace ui2
} // namespace vv
