#include "cartography/climate_map.hpp"

#include <cstdint>

#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

Pixel color(const World& world, int32_t i, MapLayer layer) {
    if (world.isWater(i)) {
        return world.isOcean(i) ? Pixel{47, 102, 143, 255} : Pixel{54, 168, 170, 255};
    }
    if (layer == MapLayer::Temperature) {
        const float t = world.atmosphere.temperature[i];
        return t <= 0.0f ? mixRgb({89, 111, 163, 255}, {238, 245, 251, 255}, 1.0f + t / 14.0f)
                         : mixRgb({232, 242, 202, 255}, {187, 72, 29, 255}, t / 23.0f);
    }
    if (layer == MapLayer::Moisture) {
        return mixRgb({245, 197, 115, 255}, {14, 86, 60, 255}, world.land.moisture[i]);
    }
    if (world.land.relief[i] < .10f) {
        return {188, 207, 130, 255};
    }
    const bool steep = world.land.slope[i] >= .07f && world.land.relief[i] >= .18f;
    return steep ? Pixel{143, 80, 67, 255} : Pixel{213, 169, 111, 255};
}

} // namespace

PixelImage paintClimateMap(const VisualMap& map, MapLayer layer) {
    const World* world = map.generatedWorld();
    if (!world || !map.hasElevation()) {
        return {};
    }
    if (layer != MapLayer::Temperature && layer != MapLayer::Moisture && layer != MapLayer::Relief) {
        return {};
    }
    PixelImage image{map.width, map.height, {}};
    image.pixels.reserve(map.elevation.size());
    for (int32_t i = 0; i < world->size.area(); ++i) {
        image.pixels.push_back(color(*world, i, layer));
    }
    return image;
}

} // namespace genesis
