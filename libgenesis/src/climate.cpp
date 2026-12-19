#include "genesis/world.hpp"

#include <algorithm>

namespace genesis {

Climate World::climateAt(int32_t cell) const {
    const auto& sample = terrain.samples[cell];
    // Над водой используем высоту поверхности. Перемещение узла берега
    // меняет поправку на высоту, сохраняя оба исходных шума.
    const float altitude = std::max(0.f, terrain.elevation[cell] - *water.level());
    const float temperature = 14.f + 26.f * sample.temperatureNoise - 32.f * altitude;
    return {
        std::clamp(temperature, Climate::minTemperature, Climate::maxTemperature),
        std::clamp(.5f + .6f * sample.humidityNoise, 0.f, 1.f)
    };
}

Biome World::biomeAt(int32_t cell) const {
    switch (water.at(cell)) {
    case WaterKind::Sea: return Biome::Sea;
    case WaterKind::Lake: return Biome::Lake;
    case WaterKind::Dry: break;
    }

    // Верхняя часть рельефа остаётся горной при любом климате.
    if (terrain.elevation[cell] >= .60f) { return Biome::Mountain; }

    const auto [temperature, humidity] = climateAt(cell);
    const float altitude = terrain.elevation[cell] - *water.level();
    if (altitude <= .012f && temperature > 5.f && humidity >= .76f) { return Biome::Swamp; }
    // Пляж идёт узкой полосой по кромке воды. Равнина той же высоты вдали
    // от водоёмов получает биом по климату.
    if (altitude <= .010f) {
        for (const int32_t neighbor : neighbors8(size, cell)) {
            if (neighbor >= 0 && isWater(neighbor)) { return Biome::Beach; }
        }
    }
    if (temperature <= 5.f) { return Biome::Taiga; }
    if (temperature >= 18.f && humidity < .32f) { return Biome::Desert; }
    return humidity >= .55f ? Biome::Forest : Biome::Meadow;
}

bool World::hasSnow(int32_t cell) const {
    if (terrain.elevation[cell] < .70f || biomeAt(cell) != Biome::Mountain) { return false; }
    // Чем холоднее вершина, тем меньше влаги требуется для сохранения снега.
    const auto [temperature, humidity] = climateAt(cell);
    const float minimumHumidity = std::max(.10f, .45f + .08f * (temperature + 2.f));
    return temperature <= -2.f && humidity >= minimumHumidity;
}

} // namespace genesis
