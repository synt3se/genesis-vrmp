#pragma once

#include "cartography/terrain_assets.hpp"

namespace genesis {

// Ошибка чтения одного PNG оставляет пустым только его изображение.
[[nodiscard]] TerrainAssets loadTerrainAssets();

} // namespace genesis
