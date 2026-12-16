#pragma once

#include "cartography/terrain_color.hpp"
#include "genesis/generation.hpp"

namespace genesis {

enum class MapLayer { Terrain, Elevation, Water, Resources, Ground, Temperature, Moisture, Relief };

// Оба вида используют одну текстуру рельефа. Переключение значков не требует её перерисовки.
constexpr MapLayer backgroundLayer(MapLayer layer) {
    return layer == MapLayer::Resources ? MapLayer::Terrain : layer;
}

// Учитываются только поля, из которых рисуется фон. Значки и дороги рисуются отдельно.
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
    case MapLayer::Resources:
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
