#pragma once

namespace genesis {

enum class MapLayer { Terrain, Elevation, Water, Continentalness, Erosion, PeaksValleys };
enum class MapMode { Normal, Temperature, Humidity };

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
    MapMode mode2D = MapMode::Normal;

    [[nodiscard]] MapMode activeMode() const { return threeD ? MapMode::Normal : mode2D; }
};

} // namespace genesis
