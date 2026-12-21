#include "visual_map.hpp"

#include <algorithm>

#include "genesis/generation.hpp"

namespace genesis {

VisualMap::VisualMap(const WorldGenerator& generator) : VisualMap(generator.world()) {}

VisualMap::VisualMap(const World& world)
    : width(world.size.width), height(world.size.height), seed(world.seed), level(world.water.level()),
      elevation(world.terrain.elevation), rivers(world.hydro.rivers), world_(&world) {}

VisualMap::VisualMap(const Snapshot& snapshot)
    : width(snapshot.width), height(snapshot.height), seed(snapshot.seed), level(snapshot.seaLevel),
      elevation(snapshot.elevation), rivers(snapshot.rivers), snapshotWater_(snapshot.water),
      snapshotDepths_(snapshot.depths) {}

bool VisualMap::hasElevation() const {
    return width > 0 && height > 0 && static_cast<uint64_t>(width) * height == elevation.size();
}

bool VisualMap::isWater(int32_t cell) const {
    return world_ ? world_->isWater(cell) :
        snapshotWater_.size() == elevation.size() && snapshotWater_[cell] != WaterKind::Dry;
}

bool VisualMap::isSea(int32_t cell) const {
    return world_ ? world_->isSea(cell) :
        snapshotWater_.size() == elevation.size() && snapshotWater_[cell] == WaterKind::Sea;
}

float VisualMap::waterDepthAt(int32_t cell) const {
    if (world_) {
        return world_->waterDepthAt(cell);
    }
    if (!isWater(cell)) {
        return 0.0f;
    }
    // У озёр снимка поверхность может быть выше моря.
    if (snapshotDepths_.size() == elevation.size()) {
        return snapshotDepths_[cell];
    }
    return isSea(cell) ? std::max(0.0f, level.value_or(0.0f) - elevation[cell]) : 0.0f;
}

} // namespace genesis
