#pragma once

#include <cstdint>
#include <optional>

#include "genesis/world.hpp"
#include "genesis/world_spec.hpp"

namespace genesis {

struct GroundDecision {
    Biome ground = Biome::Grassland;
    GroundRule rule = GroundRule::Grassland;
};

[[nodiscard]] Terrain buildTerrain(GridSize size, uint64_t seed, const TerrainSettings& settings);
[[nodiscard]] Atmosphere buildAtmosphere(GridSize size, uint64_t seed, const ClimateSettings& settings,
                                         const Terrain& terrain, const WaterBodies& water);
[[nodiscard]] Hydrology drain(GridSize size, const Terrain& terrain, const WaterBodies& water,
                              const Atmosphere& atmosphere);
[[nodiscard]] LandConditions inspectLand(GridSize size, const Terrain& terrain, const WaterBodies& water,
                                         const Atmosphere& atmosphere, const Hydrology& hydro);
[[nodiscard]] GroundDecision classifyLand(const World& world, int32_t cell);
[[nodiscard]] std::optional<SnowFormed> snowAt(const Atmosphere& atmosphere, int32_t cell);

} // namespace genesis
