#include "terrain_cache.hpp"

#include <algorithm>
#include <limits>

#include "genesis/scrolling_hydrology.hpp"

namespace genesis {
namespace {

// Целочисленное деление в C++ округляет к нулю. Клетка −1 принадлежит блоку [−64, 0).
int32_t tileStart(int32_t coordinate) {
    constexpr auto side = TerrainCache::tileSide;
    return coordinate - coordinate % side - (coordinate % side < 0 ? side : 0);
}

} // namespace

TerrainCache::TerrainCache(std::size_t capacity) : capacity_(std::max<std::size_t>(1, capacity)) {
    request_.spec.width = request_.spec.height = tileSide;
}

bool TerrainCache::configure(uint64_t seed, const TerrainSettings& settings, World* window) {
    if (seed != request_.seed || !settings.sameNoise(request_.spec.terrain)) {
        tiles_.clear();
        recent_.clear();
    } else if (settings.splines != request_.spec.terrain.splines) {
        // При перетаскивании узла пересчитаем только запрошенные блоки.
        for (auto& [key, tile] : tiles_) { tile.heightsDirty = true; }
    } else if (settings.baseTemperature == request_.spec.terrain.baseTemperature) {
        if (settings.seasonalOffset == request_.spec.terrain.seasonalOffset) { return false; }
        if (window && !window->terrain.samples.empty()) {
            request_.spec.terrain.seasonalOffset = settings.seasonalOffset;
            applyTemperatures(window->terrain, settings.baseTemperature, settings.seasonalOffset,
                              settings.splines.coastHeight());
            return false;
        }
    }
    request_.seed = seed;
    request_.spec.terrain = settings;
    return true;
}

const Terrain* TerrainCache::tile(Key key) {
    if (auto found = tiles_.find(key); found != tiles_.end()) {
        auto& cached = found->second;
        recent_.splice(recent_.begin(), recent_, cached.position);
        const auto& settings = request_.spec.terrain;
        if (cached.heightsDirty) {
            cached.terrain.baseTemperature = settings.baseTemperature;
            cached.terrain.seasonalOffset = settings.seasonalOffset;
            applyTerrainSplines(cached.terrain, settings.splines);
            cached.heightsDirty = false;
        } else if (cached.terrain.baseTemperature != settings.baseTemperature ||
                   cached.terrain.seasonalOffset != settings.seasonalOffset) {
            applyTemperatures(cached.terrain, settings.baseTemperature, settings.seasonalOffset,
                              settings.splines.coastHeight());
        }
        return &cached.terrain;
    }

    request_.origin = {key.first, key.second};
    Terrain terrain;
    if (generateTerrainRegion(request_, terrain)) { return nullptr; }
    if (tiles_.size() == capacity_) {
        tiles_.erase(recent_.back());
        recent_.pop_back();
    }
    recent_.push_front(key);
    ++generated_;
    return &tiles_.emplace(key, Tile{std::move(terrain), recent_.begin()}).first->second.terrain;
}

bool TerrainCache::assembleLandscape(GridOrigin origin, GridSize size, World& world) {
    const auto valid = [](int32_t start, int32_t length) {
        return length > 0 && start >= limits::cellCoordinate.min &&
               int64_t{start} + length - 1 <= limits::cellCoordinate.max;
    };
    if (!valid(origin.x, size.width) || !valid(origin.y, size.height) ||
        int64_t{size.width} * size.height > std::numeric_limits<int32_t>::max()) {
        return false;
    }
    world.origin = origin;
    world.size = size;
    world.seed = request_.seed;
    auto& terrain = world.terrain;
    terrain.baseTemperature = request_.spec.terrain.baseTemperature;
    terrain.seasonalOffset = request_.spec.terrain.seasonalOffset;
    terrain.samples.resize(size.area());
    terrain.elevation.resize(size.area());
    terrain.phenomena.resize(size.area());
    const int32_t right = origin.x + size.width, bottom = origin.y + size.height;
    for (int32_t y = tileStart(origin.y); y < bottom; y += tileSide) {
        for (int32_t x = tileStart(origin.x); x < right; x += tileSide) {
            const auto* part = tile({x, y});
            if (!part) { return false; }
            const auto left = std::max(origin.x, x);
            const auto count = std::min(right, x + tileSide) - left;
            for (int32_t row = std::max(origin.y, y); row < std::min(bottom, y + tileSide); ++row) {
                const auto src = idx(left - x, row - y, tileSide);
                const auto dst = idx(left - origin.x, row - origin.y, size.width);
                std::copy_n(part->samples.begin() + src, count, terrain.samples.begin() + dst);
                std::copy_n(part->elevation.begin() + src, count, terrain.elevation.begin() + dst);
                std::copy_n(part->phenomena.begin() + src, count, terrain.phenomena.begin() + dst);
            }
        }
    }
    world.water = WaterBodies(size, terrain.elevation, request_.spec.terrain.splines, kSeaSpan);
    static_assert(kSeaSpan >= kRiverPadding);
    buildScrollingHydrology(world);
    world.settlements.clear();
    world.roads.clear();
    return true;
}

bool TerrainCache::assemble(GridOrigin origin, GridSize size, World& world, int32_t padding) {
    if (padding < 0 || 2LL * padding >= std::min(size.width, size.height)) { return false; }
    if (!assembleLandscape(origin, size, world)) { return false; }
    placeSettlements(world);
    buildRoads(world, true, padding);
    return true;
}

} // namespace genesis
