#include "visual_map.hpp"

#include <algorithm>

#include "genesis/generation.hpp"

namespace genesis {

VisualMap::VisualMap(const WorldGenerator& generator) : VisualMap(generator.world()) {
    if (!generator.request().features.resources) {
        resource = {};
    }
}

VisualMap::VisualMap(const World& world)
    : width(world.size.width), height(world.size.height), seed(world.seed), level(world.water.level()),
      elevation(world.terrain.elevation), resource(world.resource), cities(world.cities),
      roads(world.roads), rivers(world.hydro.rivers), world_(&world) {}

VisualMap::VisualMap(const Snapshot& snapshot)
    : width(snapshot.width), height(snapshot.height), seed(snapshot.seed), level(snapshot.seaLevel),
      elevation(snapshot.elevation), resource(snapshot.resource), cities(snapshot.cities),
      roads(snapshot.roads), rivers(snapshot.rivers), snapshotBiomes_(snapshot.biome),
      snapshotDepths_(snapshot.depths) {}

VisualMap VisualMap::withoutSnow() const {
    VisualMap ground = *this;
    ground.showGround_ = true;
    return ground;
}

bool VisualMap::hasElevation() const {
    return width > 0 && height > 0 && static_cast<uint64_t>(width) * height == elevation.size();
}

bool VisualMap::hasBiomes() const {
    return world_ || snapshotBiomes_.size() == elevation.size();
}

bool VisualMap::hasDepths() const {
    return world_ || snapshotDepths_.size() == elevation.size();
}

Biome VisualMap::biomeAt(int32_t cell) const {
    if (world_) {
        return showGround_ ? world_->groundAt(cell) : world_->biomeAt(cell);
    }
    return snapshotBiomes_[cell];
}

bool VisualMap::isWater(int32_t cell) const {
    if (world_) {
        return world_->isWater(cell);
    }
    return isOcean(cell) || (hasBiomes() && snapshotBiomes_[cell] == Biome::Lake);
}

bool VisualMap::isOcean(int32_t cell) const {
    if (world_) {
        return world_->isOcean(cell);
    }
    return hasBiomes() && snapshotBiomes_[cell] == Biome::Ocean;
}

float VisualMap::waterDepthAt(int32_t cell) const {
    if (world_) {
        return world_->waterDepthAt(cell);
    }
    if (!isWater(cell)) {
        return 0.0f;
    }
    // У озёр снимка поверхность может быть выше моря.
    if (hasDepths()) {
        return snapshotDepths_[cell];
    }
    return isOcean(cell) ? std::max(0.0f, level.value_or(0.0f) - elevation[cell]) : 0.0f;
}

} // namespace genesis
