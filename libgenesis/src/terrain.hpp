#pragma once

#include <cstdint>

#include "genesis/terrain_settings.hpp"
#include "genesis/world.hpp"

namespace genesis {

void sampleTerrainNoise(Terrain& terrain, GridSize size, uint64_t seed, const TerrainSettings& settings);
void applyTerrainSplines(Terrain& terrain, const TerrainSplines& splines);

} // namespace genesis
