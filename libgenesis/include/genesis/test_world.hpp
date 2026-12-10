#pragma once

#include <cstdint>

#include "genesis/world.hpp"

namespace genesis {

// Заглушка генератора для отладки отрисовки.
World makeTestWorld(const WorldSpec& spec, uint64_t seed);

} // namespace genesis
