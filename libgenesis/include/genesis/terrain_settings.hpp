#pragma once

namespace genesis {

struct TerrainSettings {
    // Масштаб первой октавы каждого шума в метрах.
    float continentalnessScale = 1536.f;
    float erosionScale = 1152.f;
    float peaksValleysScale = 512.f;
    float erosionBias = 0.f;

    bool operator==(const TerrainSettings&) const = default;
};

} // namespace genesis
