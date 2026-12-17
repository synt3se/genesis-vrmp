#pragma once

#include <cstdint>
#include <vector>

#include "genesis/world.hpp"
#include "genesis/world_spec.hpp"

namespace genesis {

[[nodiscard]] std::vector<TerrainSample> terrainNoise(GridSize size, uint64_t seed,
                                                       const TerrainSettings& settings);

} // namespace genesis
