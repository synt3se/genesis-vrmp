#include "nature.hpp"

#include <algorithm>

namespace genesis {
namespace {

bool warmRegion(const World& world, int32_t cell) {
    const GridSize size = world.size;
    const int32_t x = cellX(cell, size.width);
    const int32_t y = cellY(cell, size.width);
    // Вдоль холодного хребта оставляем переходную зону даже при низкой влажности.
    for (int32_t row = std::max(y - 4, 0); row <= std::min(y + 4, size.height - 1); ++row) {
        for (int32_t col = std::max(x - 4, 0); col <= std::min(x + 4, size.width - 1); ++col) {
            if (world.atmosphere.temperature[idx(col, row, size.width)] < 1.0f) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

GroundDecision classifyLand(const World& world, int32_t cell) {
    const float elevation = world.terrain.elevation[cell];
    const float slope = world.land.slope[cell];
    const float relief = world.land.relief[cell];
    const float moisture = world.land.moisture[cell];
    const float temperature = world.atmosphere.temperature[cell];
    const float freshwater = world.land.freshwaterInfluence[cell];

    if (slope >= .07f && relief >= .18f) {
        return {Biome::Mountain, GroundRule::Cliff};
    }
    if (world.terrain.isMassif(cell)) {
        return {Biome::Mountain, GroundRule::Massif};
    }
    // Малый перепад в окрестности отличает широкую пойму от уступа на склоне.
    if (!world.hydro.isRiver(cell) && freshwater > 0.0f &&
        slope <= .015f && relief <= .06f && moisture >= .80f) {
        return {Biome::Swamp, GroundRule::Swamp};
    }
    const auto level = world.water.level();
    if (slope <= .035f && level && elevation - *level <= .02f &&
        world.water.neighbor(cell, WaterKind::Ocean) >= 0) {
        return {Biome::Beach, GroundRule::Beach};
    }
    // Окрестность 9x9 нужна только сухим, теплым и пологим участкам.
    if (freshwater < 1.0f && moisture < .25f && temperature >= 9.0f &&
        relief < .18f && warmRegion(world, cell)) {
        return {Biome::Desert, GroundRule::Desert};
    }
    // В сухом климате низкий берег зеленеет, но одной близости воды для леса мало.
    if (temperature >= 4.0f && moisture >= .55f && world.atmosphere.precipitation[cell] >= .55f) {
        return {Biome::Forest, GroundRule::Forest};
    }
    if (relief >= .10f) {
        return {Biome::Hills, GroundRule::Hills};
    }
    return {Biome::Grassland, GroundRule::Grassland};
}

} // namespace genesis
