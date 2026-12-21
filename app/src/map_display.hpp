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
    float climateOpacity = .55f;
    bool resources = true;
    bool flowArrows = false;
    bool settlements = true;

    [[nodiscard]] MapMode activeMode() const { return threeD ? MapMode::Normal : mode2D; }
    [[nodiscard]] bool showResources() const {
        return resources && activeMode() == MapMode::Normal && layer == MapLayer::Terrain;
    }
    [[nodiscard]] bool showSettlements() const {
        return settlements && activeMode() == MapMode::Normal && layer == MapLayer::Terrain;
    }
    // Климат всегда накладывается на рельеф, даже если в 3D выбран другой слой.
    [[nodiscard]] MapLayer activeLayer() const {
        return activeMode() == MapMode::Normal ? layer : MapLayer::Terrain;
    }
};

} // namespace genesis
