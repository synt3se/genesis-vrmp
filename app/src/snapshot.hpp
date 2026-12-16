#pragma once

#include <cstdint>
#include <iosfwd>
#include <vector>

#include "genesis/biome.hpp"
#include "genesis/features.hpp"

namespace genesis {

// Формат v1 хранит видимую поверхность. Восстановить по ней климат и причины нельзя.
struct Snapshot {
    int32_t width = 0;
    int32_t height = 0;
    uint64_t seed = 0;
    double waterFraction = 0.0;
    float seaLevel = 0.0f;
    std::vector<float> elevation;
    std::vector<Biome> biome;
    std::vector<float> depths;
    std::vector<Resource> resource;
    std::vector<int32_t> cities;
    std::vector<RoadPath> roads;
    std::vector<RiverSegment> rivers;
};

[[nodiscard]] bool readSnapshot(std::istream& in, Snapshot& target);
[[nodiscard]] bool loadDemoMap(const char* path, Snapshot& target);

} // namespace genesis
