#pragma once

#include <cstdint>

namespace genesis {

    enum class Biome : std::uint8_t {
        Ocean, Lake, Beach, Grassland, Forest,
        Swamp, Desert, Hills, Mountain, Snow
    };

    inline constexpr int kBiomeCount = static_cast<int>(Biome::Snow) + 1;

} // namespace genesis
