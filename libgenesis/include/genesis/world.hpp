#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "genesis/biome.hpp"
#include "genesis/causal_log.hpp"
#include "genesis/grid.hpp"
#include "genesis/water_bodies.hpp"

namespace genesis {

inline constexpr std::string_view GEN_VERSION = "v2";

struct Terrain {
    std::vector<float> elevation;
    std::vector<float> uplift;
};

struct Atmosphere {
    std::vector<float> temperature;
    std::vector<float> precipitation;
};

struct LandConditions {
    std::vector<float> slope;
    std::vector<float> relief;
    std::vector<float> moisture;
    std::vector<float> freshwaterInfluence;
    std::vector<int32_t> freshwaterSource;  // Индекс клетки озера или -1, если берег не увлажнён.
};

struct BiomeMap {
    // Только для суши. Вид водоёма определяет WaterBodies.
    std::vector<Biome> ground;
    std::vector<uint8_t> snow;
};

struct World {
    GridSize size{};
    uint64_t seed = 0;
    std::string_view version = GEN_VERSION;

    Terrain terrain;
    WaterBodies water;
    Atmosphere atmosphere;
    LandConditions land;
    BiomeMap biomes;
    CausalLog log;

    [[nodiscard]] bool isWater(int32_t cell) const { return water.at(cell) != WaterKind::Dry; }
    [[nodiscard]] bool isOcean(int32_t cell) const { return water.at(cell) == WaterKind::Ocean; }

    [[nodiscard]] Biome groundAt(int32_t cell) const {
        if (isWater(cell)) {
            return isOcean(cell) ? Biome::Ocean : Biome::Lake;
        }
        return biomes.ground[cell];
    }

    [[nodiscard]] Biome biomeAt(int32_t cell) const {
        return biomes.snow[cell] ? Biome::Snow : groundAt(cell);
    }

    [[nodiscard]] float waterDepthAt(int32_t cell) const {
        // У затопленной клетки на отметке уровня глубина может быть нулевой.
        return isWater(cell) ? *water.level() - terrain.elevation[cell] : 0.0f;
    }
};

} // namespace genesis
