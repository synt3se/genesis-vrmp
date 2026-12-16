#pragma once

#include <cstdint>
#include <vector>

#include "genesis/grid.hpp"
#include "genesis/world_spec.hpp"

namespace genesis {

struct TerrainSample {
    float lowlands = 0.0f;
    float erosion = 0.0f;
    float ridges = 0.0f;
    float detail = 0.0f;
    float hills = 0.0f;
};

[[nodiscard]] std::vector<TerrainSample> terrainNoise(GridSize size, uint64_t seed,
                                                       const TerrainSettings& settings);
[[nodiscard]] std::vector<float> oreNoise(GridSize size, uint64_t seed);
[[nodiscard]] std::vector<float> rainNoise(GridSize size, uint64_t seed, float frequency);

} // namespace genesis
