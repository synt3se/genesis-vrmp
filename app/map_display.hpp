#pragma once

#include "cartography/terrain_color.hpp"

namespace genesis {

    enum class MapLayer { Terrain, Elevation, Water, Resources };

    // Оба вида используют одну текстуру рельефа. Переключение значков не требует её перерисовки.
    constexpr MapLayer backgroundLayer(MapLayer layer) {
        return layer == MapLayer::Resources ? MapLayer::Terrain : layer;
    }

    struct MapDisplay {
        MapLayer layer = MapLayer::Terrain;
        MapStyle style{};
        bool flowArrows = false;
        bool showDecor = true;
    };

} // namespace genesis
