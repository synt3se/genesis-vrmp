#include "pipeline.hpp"

#include <algorithm>

#include "nature.hpp"
#include "noise.hpp"

namespace genesis {

bool Pipeline::changed(GenerationStage stage) const {
    return std::find(changes.begin(), changes.end(), stage) != changes.end();
}

void Pipeline::evaluate(const GenerationRequest& request, bool restart) {
    auto& world = result.world;
    const auto& spec = request.spec;
    const auto& old = result.request.spec;
    const bool noiseChanged = restart || request.seed != world.seed || !spec.terrain.sameNoise(old.terrain) ||
                              spec.width != world.size.width || spec.height != world.size.height;
    changes.clear();
    if (noiseChanged) {
        world.size = {spec.width, spec.height};
        world.seed = request.seed;
        world.terrain.samples = terrainNoise(world.size, world.seed, spec.terrain);
    }
    // При перетаскивании узлов повторно используем уже рассчитанные поля шума.
    if (noiseChanged || spec.terrain.splines != old.terrain.splines) {
        applyTerrainSplines(world.terrain, spec.terrain.splines);
        changes.push_back(GenerationStage::Terrain);
        world.water = WaterBodies(world.size, world.terrain.elevation, spec.terrain.splines);
        changes.push_back(GenerationStage::Water);
    }
    result.request = request;
}

} // namespace genesis
