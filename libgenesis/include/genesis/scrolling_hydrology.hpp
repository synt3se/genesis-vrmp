#pragma once

#include <cstdint>

namespace genesis {

struct World;

// Внутри окна с таким запасом по каждой стороне результат не зависит от камеры.
inline constexpr int32_t kRiverPadding = 128;

void buildScrollingHydrology(World& world);

} // namespace genesis
