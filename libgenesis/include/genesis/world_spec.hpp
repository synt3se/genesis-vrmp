#pragma once

#include <cstdint>

#include "genesis/terrain_settings.hpp"

namespace genesis {

struct WorldSpec {
    int32_t width = 100;
    int32_t height = 100;
    TerrainSettings terrain{};
};

// И библиотека, и ползунки используют одни границы и одинаковую точность.
namespace limits {

template<class T>
struct Range {
    T min{};
    T max{};

    // Два прямых сравнения отклоняют и NaN.
    [[nodiscard]] constexpr bool contains(T value) const {
        return value >= min && value <= max;
    }
};

inline constexpr Range<int32_t> side{32, 256};
inline constexpr Range<float> continentalnessScale{1024.f, 8192.f};
inline constexpr Range<float> erosionScale{512.f, 4096.f};
inline constexpr Range<float> peaksValleysScale{160.f, 2048.f};
inline constexpr Range<float> erosionBias{-.60f, .60f};

} // namespace limits
} // namespace genesis
