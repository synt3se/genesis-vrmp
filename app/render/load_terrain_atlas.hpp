#pragma once

#include <optional>

#include "cartography/terrain_atlas.hpp"

namespace genesis {

    std::optional<TerrainAtlas> loadTerrainAtlas();

} // namespace genesis
