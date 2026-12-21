#pragma once

#include <cstdint>

namespace genesis {

// В одной клетке могут одновременно присутствовать несколько явлений.
enum class CellPhenomenon : uint16_t {
    None = 0,
    Snow = 1 << 0,
    Ice = 1 << 1,
    Flooding = 1 << 2,
    Fire = 1 << 3,
};

class CellPhenomena {
public:
    [[nodiscard]] constexpr bool empty() const { return bits_ == 0; }
    [[nodiscard]] constexpr bool has(CellPhenomenon phenomenon) const {
        return (bits_ & static_cast<uint16_t>(phenomenon)) != 0;
    }

    constexpr void set(CellPhenomenon phenomenon, bool enabled = true) & {
        const auto mask = static_cast<uint16_t>(phenomenon);
        if (enabled) { bits_ |= mask; }
        else { bits_ &= ~mask; }
    }

    constexpr bool operator==(const CellPhenomena&) const = default;

private:
    uint16_t bits_ = 0;
};

} // namespace genesis
