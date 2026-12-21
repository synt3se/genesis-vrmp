#pragma once

#include "genesis/generation.hpp"

namespace genesis {

void buildTerrain(const GenerationRequest& request, Terrain& terrain);
void updateWorldTerrain(World& world, const TerrainSettings& before, const TerrainSettings& after);
Climate climateFor(const TerrainSample& sample, float elevation, float seaLevel, float baseTemperature);
CellPhenomena surfaceFor(Climate climate, bool water, float seasonalOffset);
Biome woodlandBiome(Climate climate, float seasonalOffset);
Biome classifyBiome(const World& world, int32_t cell);

struct LandCoverChanges {
    bool access; // Изменились пригодность земли для поселений или стоимость прохода.
    bool deserts;
};

LandCoverChanges refreshLandCover(World& world, bool reuse);

} // namespace genesis
