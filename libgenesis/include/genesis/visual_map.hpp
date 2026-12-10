#pragma once

#include <cstdint>
#include <vector>

#include "genesis/world.hpp"

namespace genesis {

    enum class Resource : std::uint8_t {
        None, Ore, Fish, Timber, Stone
    };

    inline constexpr int kResourceCount = static_cast<int>(Resource::Stone) + 1;

    struct RiverSegment {
        int32_t from = 0;
        int32_t to = 0;
        float width = 0.0f;
    };

    struct VisualMap {
        World terrain;
        std::vector<float> depths;
        std::vector<Resource> resource;
        std::vector<int32_t> cities;
        std::vector<std::vector<int32_t>> roads;
        std::vector<RiverSegment> rivers;
    };

    bool loadDemoMap(const char* path, VisualMap& target);

} // namespace genesis
