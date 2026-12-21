#pragma once

#include <cstdint>
#include <iosfwd>
#include <vector>

#include "genesis/hydrology.hpp"
#include "genesis/water_bodies.hpp"

namespace genesis {

// Снимок v2 хранит готовые отрезки рек, но не расчётные поля стока.
struct Snapshot {
    int32_t width = 0;
    int32_t height = 0;
    uint64_t seed = 0;
    float seaLevel = 0.0f;
    std::vector<float> elevation;
    std::vector<WaterKind> water;
    std::vector<float> depths;
    std::vector<RiverSegment> rivers;
};

[[nodiscard]] bool readSnapshot(std::istream& in, Snapshot& target);
[[nodiscard]] bool loadDemoMap(const char* path, Snapshot& target);

} // namespace genesis
