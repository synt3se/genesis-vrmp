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

bool sameHeights(const TerrainSettings& a, const TerrainSettings& b) {
    return a.sameReliefNoise(b) && a.splines == b.splines;
}

} // namespace

TerrainCache::TerrainCache(std::size_t capacity) : capacity_(std::max<std::size_t>(1, capacity)) {
    request_.spec.width = request_.spec.height = tileSide;
}

bool TerrainCache::configure(uint64_t seed, const TerrainSettings& settings, World* window, int32_t padding,
                             float populationDensity) {
    const auto& before = request_.spec.terrain;
    bool rebuild = true;
    if (seed != request_.seed) {
        tiles_.clear();
        recent_.clear();
        start_ = {};
    } else if (settings == before && request_.spec.populationDensity == populationDensity) {
        return false;
    } else if (window && window->seed == seed && !window->terrain.samples.empty() && sameHeights(before, settings)) {
        updateWorldLayers(*window, before, {.terrain = settings, .populationDensity = populationDensity}, padding);
        rebuild = false;
    }
    roads_.clear();
    request_.seed = seed;
    request_.spec.terrain = settings;
    request_.spec.populationDensity = populationDensity;
    return rebuild;
}

const Terrain* TerrainCache::tile(Key key) {
    const auto& settings = request_.spec.terrain;
    if (auto found = tiles_.find(key); found != tiles_.end()) {
        auto& cached = found->second;
        recent_.splice(recent_.begin(), recent_, cached.position);
        // Пока блок лежал за пределами окна, могли измениться несколько независимых полей.
        if (cached.settings != settings) {
            updateTerrainRegion(cached.terrain, {key.first, key.second}, {tileSide, tileSide},
                                request_.seed, cached.settings, settings);
            cached.settings = settings;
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
    return &tiles_.emplace(key, Tile{std::move(terrain), recent_.begin(), settings}).first->second.terrain;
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
    terrain.climate.resize(size.area());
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
                std::copy_n(part->climate.begin() + src, count, terrain.climate.begin() + dst);
                std::copy_n(part->phenomena.begin() + src, count, terrain.phenomena.begin() + dst);
            }
        }
    }
    world.water = WaterBodies(size, terrain.elevation, request_.spec.terrain.splines, kSeaSpan);
    cacheLandCover(world);
    static_assert(kSeaSpan >= kRiverPadding);
    buildScrollingHydrology(world);
    world.settlementSites.clear();
    world.settlements.clear();
    world.roads.clear();
    world.supplies.clear();
    return true;
}

const World* TerrainCache::minimap(GridSize area) {
    if (!limits::side.contains(area.width) || !limits::side.contains(area.height)) { return nullptr; }
    const GridSize size{area.width + 2 * kSeaSpan, area.height + 2 * kSeaSpan};
    const auto& settings = request_.spec.terrain;
    if (start_.size.width != size.width || start_.size.height != size.height || !sameHeights(startSettings_, settings)) {
        if (!assembleLandscape({-kSeaSpan, -kSeaSpan}, size, start_)) {
            start_ = {};
            return nullptr;
        }
    } else if (startSettings_ != settings) {
        updateClimate(start_, startSettings_, settings, std::nullopt);
    }
    startSettings_ = settings;
    return &start_;
}

bool TerrainCache::assemble(GridOrigin origin, GridSize size, World& world, int32_t padding) {
    if (padding < 0 || 2LL * padding >= std::min(size.width, size.height)) { return false; }
    if (!assembleLandscape(origin, size, world)) { return false; }
    world.populationDensity = request_.spec.populationDensity;
    placeSettlements(world);
    buildRoads(world, true, padding, &roads_);
    return true;
}

} // namespace genesis
