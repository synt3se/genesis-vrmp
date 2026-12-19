#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "genesis/climate.hpp"
#include "genesis/grid.hpp"
#include "genesis/terrain_splines.hpp"
#include "genesis/water_bodies.hpp"

namespace genesis {

inline constexpr std::string_view GEN_VERSION = "v3";

struct TerrainSample {
    float continentalness = 0.f;
    float erosion = 0.f;  // С учётом смещения, как на входе сплайна.
    float peaksValleys = 0.f;
    float temperatureNoise = 0.f;
    float humidityNoise = 0.f;

    bool operator==(const TerrainSample&) const = default;
};

[[nodiscard]] float terrainHeight(TerrainSample sample);
[[nodiscard]] float terrainHeight(TerrainSample sample, const TerrainSplines& splines);

struct Terrain {
    std::vector<float> elevation;
    std::vector<TerrainSample> samples;
};

struct World {
    GridSize size{};
    uint64_t seed = 0;
    std::string_view version = GEN_VERSION;

    Terrain terrain;
    WaterBodies water;
    GridOrigin origin{};

    [[nodiscard]] bool isWater(int32_t cell) const { return water.at(cell) != WaterKind::Dry; }
    [[nodiscard]] bool isSea(int32_t cell) const { return water.at(cell) == WaterKind::Sea; }

    [[nodiscard]] Climate climateAt(int32_t cell) const;
    [[nodiscard]] Biome biomeAt(int32_t cell) const;
    [[nodiscard]] bool hasSnow(int32_t cell) const;

    [[nodiscard]] float waterDepthAt(int32_t cell) const {
        // У затопленной клетки на отметке уровня глубина может быть нулевой.
        return isWater(cell) ? *water.level() - terrain.elevation[cell] : 0.0f;
    }
};

} // namespace genesis
