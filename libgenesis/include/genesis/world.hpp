#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "genesis/grid.hpp"
#include "genesis/water_bodies.hpp"

namespace genesis {

inline constexpr std::string_view GEN_VERSION = "v2";

struct Terrain {
    std::vector<float> elevation;
    std::vector<float> uplift;
};

struct World {
    GridSize size{};
    uint64_t seed = 0;
    std::string_view version = GEN_VERSION;

    Terrain terrain;
    WaterBodies water;

    [[nodiscard]] bool isWater(int32_t cell) const { return water.at(cell) != WaterKind::Dry; }
    [[nodiscard]] bool isOcean(int32_t cell) const { return water.at(cell) == WaterKind::Ocean; }

    [[nodiscard]] float waterDepthAt(int32_t cell) const {
        // У затопленной клетки на отметке уровня глубина может быть нулевой.
        return isWater(cell) ? *water.level() - terrain.elevation[cell] : 0.0f;
    }
};

} // namespace genesis
