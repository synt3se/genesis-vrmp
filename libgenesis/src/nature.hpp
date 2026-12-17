#pragma once

#include <cstdint>

#include "genesis/world.hpp"
#include "genesis/world_spec.hpp"

namespace genesis {

[[nodiscard]] Terrain buildTerrain(GridSize size, uint64_t seed, const TerrainSettings& settings);

} // namespace genesis
