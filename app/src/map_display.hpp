#pragma once

#include "cartography/terrain_color.hpp"
#include "genesis/generation.hpp"

namespace genesis {

enum class MapLayer { Terrain, Elevation, Water, Ground, Temperature, Moisture, Relief };

inline bool backgroundChanged(MapLayer layer, const WorldGenerator& generator) {
    using S = GenerationStage;
    switch (layer) {
    case MapLayer::Elevation:
        return generator.changed(S::Terrain);
    case MapLayer::Water:
        return generator.changed(S::Rivers);
    case MapLayer::Temperature:
        return generator.changed(S::Temperature) || generator.changed(S::Water);
    case MapLayer::Moisture:
        return generator.changed(S::Moisture);
    case MapLayer::Relief:
        return generator.changed(S::Relief);
    case MapLayer::Ground:
    case MapLayer::Terrain:
        return generator.changed(S::Biomes);
    }
    return true;
}

struct MapDisplay {
    MapLayer layer = MapLayer::Terrain;
    MapStyle style{};
    bool flowArrows = false;
    bool showDecor = true;
};

} // namespace genesis
