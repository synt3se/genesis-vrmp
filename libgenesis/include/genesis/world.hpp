#pragma once

#include <cstdint>
#include <vector>

#include "genesis/biome.hpp"
#include "genesis/world_spec.hpp"

namespace genesis {

struct World {
    WorldSpec spec;
    uint64_t seed = 0;
    std::vector<float> elevation;
    std::vector<Biome> biome;
    float seaLevel = 0.0f; // На сухой карте шкала начинается с нуля.

    [[nodiscard]] bool hasBiomes() const {
        return biome.size() == elevation.size();
    }

    [[nodiscard]] bool isOcean(int32_t cell) const {
        // У снимка и готовой карты тип воды уже определён. По одной высоте
        // нельзя отличить сухой минимум от воды на отметке 0.
        if (hasBiomes()) {
            return biome[cell] == Biome::Ocean;
        }
        return seaLevel > 0.0f && elevation[cell] <= seaLevel;
    }

    [[nodiscard]] bool isWater(int32_t cell) const {
        return isOcean(cell) || (hasBiomes() && biome[cell] == Biome::Lake);
    }
};

} // namespace genesis
