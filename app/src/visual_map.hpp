#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "snapshot.hpp"

namespace genesis {

struct World;
class WorldGenerator;

// Представление заимствует данные до замены карты в App.
struct VisualMap {
    explicit VisualMap(const WorldGenerator& generator);
    explicit VisualMap(const World& world);
    explicit VisualMap(const Snapshot& snapshot);
    VisualMap(const WorldGenerator&&) = delete;
    VisualMap(const World&&) = delete;
    VisualMap(const Snapshot&&) = delete;

    int32_t width = 0;
    int32_t height = 0;
    uint64_t seed = 0;
    std::optional<float> level;
    std::span<const float> elevation;
    std::span<const Resource> resource;
    std::span<const int32_t> cities;
    std::span<const RoadPath> roads;
    std::span<const RiverSegment> rivers;

    [[nodiscard]] const World* generatedWorld() const { return world_; }
    [[nodiscard]] VisualMap withoutSnow() const;
    [[nodiscard]] bool hasElevation() const;
    [[nodiscard]] bool hasBiomes() const;
    [[nodiscard]] bool hasDepths() const;
    [[nodiscard]] Biome biomeAt(int32_t cell) const;
    [[nodiscard]] bool isWater(int32_t cell) const;
    [[nodiscard]] bool isOcean(int32_t cell) const;
    [[nodiscard]] float waterDepthAt(int32_t cell) const;

private:
    const World* world_ = nullptr;
    std::span<const Biome> snapshotBiomes_;
    std::span<const float> snapshotDepths_;
    bool showGround_ = false;
};

} // namespace genesis
