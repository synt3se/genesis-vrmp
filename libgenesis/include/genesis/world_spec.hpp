#pragma once

#include <cstdint>

#include "genesis/terrain_settings.hpp"

namespace genesis {

    struct WorldSpec {
        int32_t width = 100;
        int32_t height = 100;
        double waterFraction = 0.40;  // Верхняя граница доли водных клеток на всей карте.
        TerrainSettings terrain;
    };

} // namespace genesis
