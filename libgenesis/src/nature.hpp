#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "genesis/world.hpp"
#include "genesis/world_spec.hpp"

namespace genesis {

struct GroundDecision {
    Biome ground = Biome::Grassland;
    GroundRule rule = GroundRule::Grassland;
};

[[nodiscard]] Terrain buildTerrain(GridSize size, uint64_t seed, const TerrainSettings& settings);
[[nodiscard]] std::vector<float> buildTemperature(const Terrain& terrain, float temperature);
[[nodiscard]] std::vector<float> buildPrecipitation(GridSize size, uint64_t seed, const ClimateSettings& settings,
                                                    const Terrain& terrain, const WaterBodies& water);
void routeDrainage(GridSize size, const Terrain& terrain, const WaterBodies& water,
                   Hydrology& hydro, std::vector<int32_t>& order);
void accumulateFlow(const Terrain& terrain, const std::vector<float>& precipitation,
                    const std::vector<int32_t>& order, Hydrology& hydro);
[[nodiscard]] Hydrology drain(GridSize size, const Terrain& terrain, const WaterBodies& water,
                              const Atmosphere& atmosphere);
[[nodiscard]] LandConditions inspectLand(GridSize size, const Terrain& terrain, const WaterBodies& water,
                                         const Atmosphere& atmosphere, const Hydrology& hydro);
void measureRelief(GridSize size, const Terrain& terrain, const WaterBodies& water, LandConditions& land);
void locateFreshwater(GridSize size, const Terrain& terrain, const WaterBodies& water,
                      const Hydrology& hydro, LandConditions& land);
void updateMoisture(const WaterBodies& water, const Atmosphere& atmosphere, LandConditions& land);
[[nodiscard]] GroundDecision classifyLand(const World& world, int32_t cell);
[[nodiscard]] std::optional<SnowFormed> snowAt(const Atmosphere& atmosphere, int32_t cell);

} // namespace genesis
