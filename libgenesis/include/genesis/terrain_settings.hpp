#pragma once

#include "genesis/terrain_splines.hpp"

namespace genesis {

struct TerrainSettings {
    // Масштаб первой октавы каждого шума в метрах.
    float continentalnessScale = 1536.f;
    float erosionScale = 1152.f;
    float peaksValleysScale = 512.f;
    float erosionBias = 0.f;
    TerrainSplines splines{};

    [[nodiscard]] bool sameNoise(const TerrainSettings& other) const {
        return continentalnessScale == other.continentalnessScale && erosionScale == other.erosionScale &&
               peaksValleysScale == other.peaksValleysScale && erosionBias == other.erosionBias;
    }

    bool operator==(const TerrainSettings&) const = default;
};

} // namespace genesis
