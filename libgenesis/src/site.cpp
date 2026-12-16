#include "nature.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "genesis/grid.hpp"

namespace genesis {
namespace {

float localRelief(GridSize size, const Terrain& terrain, int32_t x, int32_t y) {
    float low = terrain.elevation[idx(x, y, size.width)];
    float high = low;
    for (int32_t row = std::max(y - 2, 0); row <= std::min(y + 2, size.height - 1); ++row) {
        for (int32_t col = std::max(x - 2, 0); col <= std::min(x + 2, size.width - 1); ++col) {
            const float value = terrain.elevation[idx(col, row, size.width)];
            low = std::min(low, value);
            high = std::max(high, value);
        }
    }
    return high - low;
}

struct Freshwater {
    float influence = 0.0f;
    int32_t source = -1;
};

Freshwater nearestWater(GridSize size, const Terrain& terrain, const WaterBodies& water,
                        const Hydrology& hydro, int32_t cell) {
    const float z = terrain.elevation[cell];
    // У реки местная отметка берега, даже когда на карте нет озёр.
    const auto reachesBank = [&](int32_t source) {
        if (water.at(source) == WaterKind::Lake) {
            return z - *water.level() <= .02f;
        }
        return hydro.isRiver(source) && std::abs(z - terrain.elevation[source]) <= .02f;
    };
    Freshwater result;
    if (hydro.isRiver(cell)) {
        return {1.0f, cell};
    }
    for (const int32_t neighbor : neighbors4(size, cell)) {
        if (neighbor < 0) {
            continue;
        }

        // Берём ближайший источник. В месте слияния рек бонус не складывается.
        if (reachesBank(neighbor)) {
            return {1.0f, neighbor};
        }
        if (water.at(neighbor) == WaterKind::Dry && result.source == -1) {
            for (const int32_t other : neighbors4(size, neighbor)) {
                if (other >= 0 && reachesBank(other)) {
                    result.source = other;
                    result.influence = .5f;
                    break;
                }
            }
        }
    }
    return result;
}

} // namespace

void measureRelief(GridSize size, const Terrain& terrain, const WaterBodies& water, LandConditions& land) {
    land.slope.assign(size.area(), 0.0f);
    land.relief.assign(size.area(), 0.0f);
    for (int32_t i = 0; i < size.area(); ++i) {
        if (water.at(i) != WaterKind::Dry) {
            continue;
        }
        for (const int32_t neighbor : neighbors4(size, i)) {
            if (neighbor >= 0) {
                const float delta = std::abs(terrain.elevation[i] - terrain.elevation[neighbor]);
                land.slope[i] = std::max(land.slope[i], delta);
            }
        }
        land.relief[i] = localRelief(size, terrain, cellX(i, size.width), cellY(i, size.width));
    }
}

void locateFreshwater(GridSize size, const Terrain& terrain, const WaterBodies& water,
                      const Hydrology& hydro, LandConditions& land) {
    land.freshwaterInfluence.assign(size.area(), 0.0f);
    land.freshwaterSource.assign(size.area(), -1);
    for (int32_t i = 0; i < size.area(); ++i) {
        if (water.at(i) == WaterKind::Dry) {
            const auto fresh = nearestWater(size, terrain, water, hydro, i);
            land.freshwaterInfluence[i] = fresh.influence;
            land.freshwaterSource[i] = fresh.source;
        }
    }
}

void updateMoisture(const WaterBodies& water, const Atmosphere& atmosphere, LandConditions& land) {
    const auto count = static_cast<int32_t>(atmosphere.temperature.size());
    land.moisture.assign(count, 0.0f);
    for (int32_t i = 0; i < count; ++i) {
        if (water.at(i) != WaterKind::Dry) {
            continue;
        }
        const float evaporation = .25f * std::clamp(atmosphere.temperature[i] / 25.0f, 0.0f, 1.0f);
        const float moisture = atmosphere.precipitation[i] - evaporation + .20f * land.freshwaterInfluence[i];
        land.moisture[i] = std::clamp(moisture, 0.0f, 1.0f);
    }
}

LandConditions inspectLand(GridSize size, const Terrain& terrain, const WaterBodies& water,
                           const Atmosphere& atmosphere, const Hydrology& hydro) {
    LandConditions land;
    measureRelief(size, terrain, water, land);
    locateFreshwater(size, terrain, water, hydro, land);
    updateMoisture(water, atmosphere, land);
    return land;
}

} // namespace genesis
