#pragma once

#include <array>

#include "visual_map.hpp"

namespace genesis {

inline constexpr std::array kBiomeNames{
    "море", "озеро", "пляж", "луг", "лес",
    "болото", "пустыня", "холмы", "горы", "снег"
};

static_assert(kBiomeNames.size() == kBiomeCount);

} // namespace genesis