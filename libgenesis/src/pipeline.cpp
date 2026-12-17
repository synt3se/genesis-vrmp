#include "pipeline.hpp"

#include <algorithm>

#include "nature.hpp"

namespace genesis {

bool Pipeline::changed(GenerationStage stage) const {
    return std::find(changes.begin(), changes.end(), stage) != changes.end();
}

void Pipeline::evaluate(const GenerationRequest& request, bool restart) {
    auto& world = result.world;
    const auto& spec = request.spec;
    const auto& old = result.request.spec;
    const bool terrainChanged = restart || request.seed != world.seed || spec.terrain != old.terrain ||
                                spec.width != world.size.width || spec.height != world.size.height;
    changes.clear();
    if (terrainChanged) {
        world.size = {spec.width, spec.height};
        world.seed = request.seed;
        world.terrain = buildTerrain(world.size, world.seed, spec.terrain);
        changes.push_back(GenerationStage::Terrain);
    }
    if (terrainChanged || spec.waterFraction != old.waterFraction) {
        world.water = WaterBodies(world.size, world.terrain.elevation, spec.waterFraction);
        changes.push_back(GenerationStage::Water);
    }
    result.request = request;
}

} // namespace genesis
