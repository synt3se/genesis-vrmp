#include "cartography/elevation_map.hpp"

#include <algorithm>
#include <cstdint>

#include "genesis/world.hpp"

namespace genesis {

    PixelImage paintElevation(const World& world) {
        const int32_t width = world.spec.width;
        const int32_t height = world.spec.height;
        if (width <= 0 || height <= 0 || static_cast<uint64_t>(width) * height != world.elevation.size()) {
            return {};
        }

        PixelImage image{width, height, {}};
        image.pixels.reserve(world.elevation.size());
        for (const float heightValue : world.elevation) {
            // Шкала общая для всех seed. Одинаковая высота всегда имеет одинаковую яркость.
            const float normalized = std::clamp(heightValue, 0.0f, 1.0f);
            const auto gray = static_cast<uint8_t>(normalized * 255.0f + 0.5f);
            image.pixels.push_back({gray, gray, gray, 255});
        }
        return image;
    }

} // namespace genesis
