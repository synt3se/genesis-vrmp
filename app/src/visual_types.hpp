#pragma once

#include <array>

#include "genesis/visual_map.hpp"

namespace genesis {

    inline constexpr std::array kBiomeNames{
        "море", "озеро", "пляж", "луг", "лес",
        "болото", "пустыня", "холмы", "горы", "снег"
    };

    inline constexpr std::array kResourceNames{
        "нет", "руда", "рыба", "древесина", "камень"
    };

    static_assert(kBiomeNames.size() == kBiomeCount);
    static_assert(kResourceNames.size() == kResourceCount);

} // namespace genesis