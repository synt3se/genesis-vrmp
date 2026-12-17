#pragma once

#include <cstdint>
#include <iosfwd>
#include <vector>

#include "genesis/water_bodies.hpp"

namespace genesis {

// Из снимка v2 нужны только высоты и водоёмы.
struct Snapshot {
    int32_t width = 0;
    int32_t height = 0;
    uint64_t seed = 0;
    double waterFraction = 0.0;
    float seaLevel = 0.0f;
    std::vector<float> elevation;
    std::vector<WaterKind> water;
    std::vector<float> depths;
};

[[nodiscard]] bool readSnapshot(std::istream& in, Snapshot& target);
[[nodiscard]] bool loadDemoMap(const char* path, Snapshot& target);

} // namespace genesis
