#pragma once

#include "cartography/terrain_color.hpp"

namespace genesis {

enum class MapLayer { Terrain, Elevation, Water, Continentalness, Erosion, PeaksValleys };

struct MapDisplay {
    MapLayer layer = MapLayer::Terrain;
    MapStyle style{};
    bool threeD = false;
    bool wireframe = false;
};

} // namespace genesis
