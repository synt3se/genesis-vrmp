#pragma once

#include <array>

#include "cartography/map_image.hpp"

namespace genesis {

// И тайлы, и кадры декора имеют размер 32 × 32. Один тайл покрывает 4 × 4 клетки.
inline constexpr int kTileSize = 32;
inline constexpr int kGroundScale = 8;

enum class DecorKind { Spruce, Broadleaf, Shrub, Boulder, Reeds, Meadow };

struct TerrainAssets {
    PixelImage atlas;
    std::array<PixelImage, 6> decor;

    [[nodiscard]] bool hasAtlas() const {
        return atlas.valid() && atlas.width == 4 * kTileSize && atlas.height == 3 * kTileSize;
    }
    [[nodiscard]] bool hasDecor() const;
};

// Рельеф рисуется в scale пикселей на клетку. Для служебных слоёв и
// масштаба 1 возвращается обычная раскраска карты. Сдвиг previous в пикселях.
[[nodiscard]] PixelImage paintTerrain(const VisualMap& map, const MapDisplay& display, MapRegion region,
                                      const TerrainAssets& assets, int scale, PreviousImage previous = {});

} // namespace genesis
