#pragma once

#include "cartography/pixel_image.hpp"

namespace genesis {

    struct World;

    PixelImage paintElevation(const World& world);

} // namespace genesis
