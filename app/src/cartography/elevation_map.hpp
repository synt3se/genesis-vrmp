#pragma once

#include "cartography/pixel_image.hpp"

namespace genesis {

struct VisualMap;
enum class MapLayer;

PixelImage paintElevation(const VisualMap& map);
PixelImage paintNoiseMap(const VisualMap& map, MapLayer layer);

} // namespace genesis
