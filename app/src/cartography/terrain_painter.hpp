#pragma once

#include <optional>
#include <span>
#include <vector>

#include "cartography/pixel_image.hpp"
#include "cartography/terrain_atlas.hpp"
#include "cartography/terrain_color.hpp"

namespace genesis {

class TerrainPainter {
public:
    TerrainPainter() = default;
    explicit TerrainPainter(const TerrainAtlas& atlas);

    // Глубины снимка заданы в единицах высоты мира. У процедурного превью их может не быть.
    PixelImage paint(const World& world, const MapStyle& style, std::span<const float> depths = {}) const;

private:
    std::optional<TerrainAtlas> atlas_;
    std::vector<int> waveOffsets_;
};

} // namespace genesis