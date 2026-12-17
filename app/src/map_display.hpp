#pragma once

namespace genesis {

enum class MapLayer { Terrain, Elevation, Water, Continentalness, Erosion, PeaksValleys };

struct MapStyle {
    float reliefExaggeration = 30.0f;
    float ambient = 0.35f;

    bool operator==(const MapStyle&) const = default;
};

struct MapDisplay {
    MapLayer layer = MapLayer::Terrain;
    MapStyle style{};
    bool threeD = false;
    bool wireframe = false;
};

} // namespace genesis
