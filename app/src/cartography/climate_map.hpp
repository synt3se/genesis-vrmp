#pragma once

#include "cartography/pixel_image.hpp"
#include "map_display.hpp"

namespace genesis {

struct VisualMap;

PixelImage paintClimateMap(const VisualMap& map, MapLayer layer);

} // namespace genesis
