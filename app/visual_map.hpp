#pragma once

#include <cstdint>
#include <vector>

#include "genesis/world.hpp"
#include "visual_types.hpp"

namespace genesis {

    struct RiverSegment {
        int32_t from = 0;
        int32_t to = 0;
        float width = 0.0f;
    };

    struct VisualMap {
        World terrain;
        std::vector<Biome> biome;
        std::vector<float> depths;
        std::vector<Resource> resource;
        std::vector<int32_t> cities;
        std::vector<std::vector<int32_t>> roads;
        std::vector<RiverSegment> rivers;
    };

    bool loadDemoMap(const char* path, VisualMap& target);
    VisualMap previewTerrain(World terrain);

} // namespace genesis