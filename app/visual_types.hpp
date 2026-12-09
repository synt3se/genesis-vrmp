#pragma once

#include <array>
#include <cstdint>
#include "genesis/biome.hpp"

namespace genesis {

    inline constexpr std::array kBiomeNames{
        "море", "озеро", "пляж", "луг", "лес",
        "болото", "пустыня", "холмы", "горы", "снег"
    };

    enum class Resource : uint8_t {
        None, Ore, Fish, Timber, Stone
    };

    inline constexpr std::array kResourceNames{
        "нет", "руда", "рыба", "древесина", "камень"
    };

    inline constexpr int kBiomeCount = static_cast<int>(kBiomeNames.size());
    inline constexpr int kResourceCount = static_cast<int>(kResourceNames.size());

} // namespace genesis