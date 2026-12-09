#pragma once

#include "cartography/terrain_color.hpp"

namespace genesis {

    enum class MapLayer { Terrain, Elevation, Water };

    struct MapDisplay {
        MapLayer layer = MapLayer::Terrain;
        MapStyle style{};
        bool flowArrows = false;
    };

} // namespace genesis
