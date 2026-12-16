#pragma once

#include "cartography/pixel_image.hpp"

namespace genesis {

struct VisualMap;

PixelImage paintElevation(const VisualMap& map);

} // namespace genesis
