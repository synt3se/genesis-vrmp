#pragma once

#include <cstdint>

#include "genesis/settlements.hpp"
#include "genesis/terrain_settings.hpp"

namespace genesis {

struct WorldSpec {
    int32_t width = 128;
    int32_t height = 128;
    TerrainSettings terrain{};
    float populationDensity = kDefaultPopulationDensity; // Деревень на район 128 × 128.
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
inline constexpr Range<float> populationDensity{0.f, kMaxVillagesPerDistrict};
// Координата решётки OpenSimplex2 даже на четвёртой октаве P&V помещается в int32_t.
inline constexpr Range<int32_t> cellCoordinate{-(1 << 30), (1 << 30) - 1};
inline constexpr Range<float> continentalnessScale{1024.f, 8192.f};
inline constexpr Range<float> erosionScale{512.f, 4096.f};
inline constexpr Range<float> peaksValleysScale{160.f, 2048.f};
inline constexpr Range<float> erosionBias{-.60f, .60f};
inline constexpr Range<float> temperatureScale{512.f, 8192.f};
inline constexpr Range<float> humidityScale{256.f, 4096.f};
inline constexpr Range<float> baseTemperature{Climate::minTemperature, Climate::maxTemperature};
inline constexpr Range<float> seasonalOffset{-50.f, 50.f};

} // namespace limits
} // namespace genesis
