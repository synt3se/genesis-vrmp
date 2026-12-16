#include "cartography/elevation_map.hpp"

#include <algorithm>
#include <cstdint>

#include "visual_map.hpp"

namespace genesis {

PixelImage paintElevation(const VisualMap& map) {
    if (!map.hasElevation()) {
        return {};
    }

    PixelImage image{map.width, map.height, {}};
    image.pixels.reserve(map.elevation.size());
    for (const float heightValue : map.elevation) {
        // Шкала общая для всех seed. Одинаковая высота всегда имеет одинаковую яркость.
        const float normalized = std::clamp(heightValue, 0.0f, 1.0f);
        const auto gray = static_cast<uint8_t>(normalized * 255.0f + 0.5f);
        image.pixels.push_back({gray, gray, gray, 255});
    }
    return image;
}

} // namespace genesis
