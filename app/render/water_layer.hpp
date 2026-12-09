#pragma once

#include "cartography/pixel_image.hpp"

namespace genesis {

    struct VisualMap;

    PixelImage paintWaterMap(const VisualMap& map);
    void paintRivers(PixelImage& image, const VisualMap& map, bool arrows);

} // namespace genesis
