#include "terrain.hpp"

#include <algorithm>

namespace genesis {

Climate climateFor(const TerrainSample& sample, float elevation, float seaLevel, float baseTemperature) {
    // Над водой используем высоту поверхности. Перемещение узла берега
    // меняет поправку на высоту, сохраняя оба исходных шума.
    const float altitude = std::max(0.f, elevation - seaLevel);
    // Ниже −10 °C каждый градус похолодания уменьшает амплитуду на градус.
    // При базе −20 °C даже самый тёплый участок остаётся при −4 °C или ниже.
    const float amplitude = 26.f + std::min(0.f, baseTemperature + 10.f);
    const float temperature = baseTemperature + amplitude * sample.temperatureNoise - 32.f * altitude;
    return {
        std::clamp(temperature, Climate::minTemperature, Climate::maxTemperature),
        std::clamp(.5f + .6f * sample.humidityNoise, 0.f, 1.f)
    };
}

static float seasonalTemperature(float temperature, float offset) {
    return std::clamp(temperature + offset, Climate::minTemperature, Climate::maxTemperature);
}

Climate World::generationClimateAt(int32_t cell) const {
    if (!terrain.climate.empty()) { return terrain.climate[cell]; }
    return climateFor(terrain.samples[cell], terrain.elevation[cell], *water.level(), terrain.baseTemperature);
}

Climate World::climateAt(int32_t cell) const {
    const auto [temperature, humidity] = generationClimateAt(cell);
    return {seasonalTemperature(temperature, terrain.seasonalOffset), humidity};
}

Biome World::biomeAt(int32_t cell) const {
    if (!terrain.biomes.empty()) { return terrain.biomes[cell]; }
    return classifyBiome(*this, cell);
}

Biome woodlandBiome(Climate climate, float seasonalOffset) {
    return seasonalTemperature(climate.temperature, seasonalOffset) <= 5.f ? Biome::Taiga : Biome::Forest;
}

Biome classifyBiome(const World& world, int32_t cell) {
    switch (world.water.at(cell)) {
    case WaterKind::Sea: return Biome::Sea;
    case WaterKind::Lake: return Biome::Lake;
    case WaterKind::Dry: break;
    }

    // Верхняя часть рельефа остаётся горной при любом климате.
    if (world.terrain.elevation[cell] >= .60f) { return Biome::Mountain; }

    const auto climate = world.generationClimateAt(cell);
    const auto [temperature, humidity] = climate;
    const float altitude = world.terrain.elevation[cell] - *world.water.level();
    if (altitude <= .012f && temperature > 5.f && humidity >= .76f) { return Biome::Swamp; }
    // Пляж идёт узкой полосой по кромке воды. Равнина той же высоты вдали
    // от водоёмов получает биом по климату.
    if (altitude <= .010f) {
        for (const int32_t neighbor : neighbors8(world.size, cell)) {
            if (neighbor >= 0 && world.isWater(neighbor)) { return Biome::Beach; }
        }
    }
    if (temperature >= 18.f && humidity < .32f) { return Biome::Desert; }
    // Даже в мороз для тайги требуется та же влажность, что и для леса.
    if (humidity < .55f) { return Biome::Meadow; }
    return woodlandBiome(climate, world.terrain.seasonalOffset);
}

CellPhenomena terrainPhenomena(const TerrainSample& sample, float elevation, float seaLevel, float baseTemperature,
                               float seasonalOffset) {
    return surfaceFor(climateFor(sample, elevation, seaLevel, baseTemperature), elevation <= seaLevel, seasonalOffset);
}

CellPhenomena surfaceFor(Climate climate, bool water, float seasonalOffset) {
    const float temperature = seasonalTemperature(climate.temperature, seasonalOffset);
    CellPhenomena phenomena;
    if (water) {
        // Над озёрами и морями температура вычисляется на поверхности воды.
        phenomena.set(CellPhenomenon::Ice, temperature <= 0.f);
    } else {
        // В оттепель снег сохраняется лишь при высокой влажности, в мороз и на сухой почве.
        const float minimumHumidity = std::max(0.f, .45f + .08f * (temperature + 2.f));
        phenomena.set(CellPhenomenon::Snow, temperature <= 2.f && climate.humidity >= minimumHumidity);
    }
    return phenomena;
}

CellPhenomena World::phenomenaAt(int32_t cell) const {
    auto flags = terrain.phenomena.empty() ? CellPhenomena{} : terrain.phenomena[cell];
    // Русло определяется после сборки блоков. Лёд на реке может соседствовать со снегом на суше.
    if (hydro.isRiver(cell) && !terrain.samples.empty() && climateAt(cell).temperature <= -3.f) {
        flags.set(CellPhenomenon::Ice);
    }
    return flags;
}

} // namespace genesis
