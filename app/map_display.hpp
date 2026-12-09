#pragma once

#include "cartography/terrain_color.hpp"

namespace genesis {

    enum class MapLayer { Terrain, Elevation };

    struct MapDisplay {
        MapLayer layer = MapLayer::Terrain;
        MapStyle style{};
    };

} // namespace genesis
