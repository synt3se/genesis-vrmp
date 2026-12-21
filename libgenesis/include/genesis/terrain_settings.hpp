#pragma once

#include "genesis/climate.hpp"
#include "genesis/terrain_splines.hpp"

namespace genesis {

struct TerrainSettings {
    // Масштаб первой октавы каждого шума в метрах.
    float continentalnessScale = 1920.f;
    float erosionScale = 1792.f;
    float peaksValleysScale = 896.f;
    float erosionBias = 0.f;
    TerrainSplines splines{};
    float temperatureScale = 2048.f;
    float humidityScale = 1280.f;
    float baseTemperature = Climate::defaultBaseTemperature; // °C на уровне воды при нулевом шуме.
    float seasonalOffset = 0.f; // Поправка к местной температуре после генерации, °C.

    [[nodiscard]] bool sameReliefNoise(const TerrainSettings& other) const {
        return continentalnessScale == other.continentalnessScale && erosionScale == other.erosionScale &&
               peaksValleysScale == other.peaksValleysScale && erosionBias == other.erosionBias;
    }

    [[nodiscard]] bool sameNoise(const TerrainSettings& other) const {
        return sameReliefNoise(other) && temperatureScale == other.temperatureScale && humidityScale == other.humidityScale;
    }

    bool operator==(const TerrainSettings&) const = default;
};

} // namespace genesis
