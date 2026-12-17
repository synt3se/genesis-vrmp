#include "cartography/elevation_map.hpp"

#include <algorithm>
#include <cstdint>

#include "genesis/world.hpp"
#include "map_display.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

Pixel grayscale(float value) {
    const auto gray = static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    return {gray, gray, gray, 255};
}

} // namespace

PixelImage paintElevation(const VisualMap& map) {
    if (!map.hasElevation()) {
        return {};
    }

    PixelImage image{map.width, map.height, {}};
    image.pixels.reserve(map.elevation.size());
    for (const float heightValue : map.elevation) {
        // Шкала общая для всех seed. Одинаковая высота всегда имеет одинаковую яркость.
        image.pixels.push_back(grayscale(heightValue));
    }
    return image;
}

PixelImage paintNoiseMap(const VisualMap& map, MapLayer layer) {
    const auto* world = map.generatedWorld();
    if (!world || !map.hasElevation() || world->terrain.samples.size() != map.elevation.size()) {
        return {};
    }

    float TerrainSample::*field;
    switch (layer) {
    case MapLayer::Continentalness: field = &TerrainSample::continentalness; break;
    case MapLayer::Erosion: field = &TerrainSample::erosion; break;
    case MapLayer::PeaksValleys: field = &TerrainSample::peaksValleys; break;
    default: return {};
    }
    PixelImage image{map.width, map.height, {}};
    image.pixels.reserve(map.elevation.size());
    for (const auto& sample : world->terrain.samples) {
        image.pixels.push_back(grayscale((sample.*field + 1.0f) * 0.5f));
    }
    return image;
}

} // namespace genesis
