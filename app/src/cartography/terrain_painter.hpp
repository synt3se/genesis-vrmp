#pragma once

#include <optional>
#include <vector>

#include "cartography/pixel_image.hpp"
#include "cartography/terrain_atlas.hpp"
#include "cartography/terrain_color.hpp"

namespace genesis {

class TerrainPainter {
public:
    TerrainPainter() = default;
    explicit TerrainPainter(const TerrainAtlas& atlas);

    PixelImage paint(const VisualMap& map, const MapStyle& style) const;

private:
    std::optional<TerrainAtlas> atlas_;
    std::vector<int> waveOffsets_;
};

} // namespace genesis