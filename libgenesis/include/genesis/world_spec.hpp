#pragma once

#include <cstdint>

#include "genesis/terrain_settings.hpp"

namespace genesis {

struct WorldSpec {
    int32_t width = 100;
    int32_t height = 100;
    double waterFraction = 0.18;  // Верхний предел для общей площади моря и озёр.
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
inline constexpr Range<double> waterFraction{0.0, 1.0};
inline constexpr Range<float> lowlandFrequency{0.008f, 0.070f};
inline constexpr Range<float> ridgeFrequency{0.008f, 0.050f};
inline constexpr Range<float> erosionFrequency{0.008f, 0.050f};
inline constexpr Range<double> erosion{-0.60, 0.60};
inline constexpr Range<double> mountainLift{0.0, 1.4};
inline constexpr Range<double> baseAmplitude{0.2, 1.2};
inline constexpr Range<double> foothillHeight{0.0, 0.13};
inline constexpr Range<double> valleyDepth{0.0, 1.2};

} // namespace limits
} // namespace genesis
