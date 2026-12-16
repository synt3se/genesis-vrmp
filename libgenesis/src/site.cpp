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

struct Neighbors {
    float slope = 0.0f;
    float influence = 0.0f;
    int32_t source = -1;
};

Neighbors inspectNeighbors(GridSize size, const Terrain& terrain, const WaterBodies& water, int32_t cell) {
    const float z = terrain.elevation[cell];
    const auto level = water.level();
    const bool lowBank = level && z - *level <= .02f;
    Neighbors result;
    for (const int32_t neighbor : neighbors4(size, cell)) {
        if (neighbor < 0) {
            continue;
        }
        result.slope = std::max(result.slope, std::abs(z - terrain.elevation[neighbor]));

        // Влажная полоса тянется на две клетки по низкому берегу, но не вверх по обрыву.
        if (!lowBank || result.influence == 1.0f) {
            continue;
        }
        const WaterKind kind = water.at(neighbor);
        if (kind == WaterKind::Lake) {
            result.influence = 1.0f;
            result.source = neighbor;
        } else if (kind == WaterKind::Dry && result.source == -1) {
            result.source = water.neighbor(neighbor, WaterKind::Lake);
            if (result.source != -1) {
                result.influence = .5f;
            }
        }
    }
    return result;
}

} // namespace

LandConditions inspectLand(GridSize size, const Terrain& terrain, const WaterBodies& water,
                           const Atmosphere& atmosphere) {
    LandConditions land;
    land.slope.resize(size.area());
    land.relief.resize(size.area());
    land.moisture.resize(size.area());
    land.freshwaterInfluence.resize(size.area());
    land.freshwaterSource.assign(size.area(), -1);
    for (int32_t i = 0; i < size.area(); ++i) {
        if (water.at(i) != WaterKind::Dry) {
            continue;
        }
        const int32_t x = cellX(i, size.width);
        const int32_t y = cellY(i, size.width);
        const auto neighbors = inspectNeighbors(size, terrain, water, i);
        land.slope[i] = neighbors.slope;
        land.relief[i] = localRelief(size, terrain, x, y);
        land.freshwaterInfluence[i] = neighbors.influence;
        land.freshwaterSource[i] = neighbors.source;

        const float evaporation = .25f * std::clamp(atmosphere.temperature[i] / 25.0f, 0.0f, 1.0f);
        const float moisture = atmosphere.precipitation[i] - evaporation + .35f * neighbors.influence;
        land.moisture[i] = std::clamp(moisture, 0.0f, 1.0f);
    }
    return land;
}

} // namespace genesis
