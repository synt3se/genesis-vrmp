#include "render/water_layer.hpp"

#include <cstdint>

#include "visual_map.hpp"

namespace genesis {
namespace {

constexpr Pixel kGround{86, 90, 77, 255};
constexpr Pixel kCoast{91, 158, 190, 255};
constexpr Pixel kDeepSea{27, 55, 100, 255};
constexpr Pixel kShallowLake{101, 202, 180, 255};
constexpr Pixel kDeepLake{29, 122, 129, 255};

} // namespace

PixelImage paintWaterMap(const VisualMap& map) {
    if (!map.hasElevation()) { return {}; }
    PixelImage image{map.width, map.height, {}};
    image.pixels.reserve(map.elevation.size());
    for (int32_t cell = 0; cell < map.width * map.height; ++cell) {
        Pixel pixel = kGround;
        if (map.isWater(cell)) {
            const float depth = map.waterDepthAt(cell);
            // Одинаковая глубина дает одинаковый оттенок на разных картах.
            const float weight = depth / (depth + 0.045f);
            pixel = map.isOcean(cell) ? mixRgb(kCoast, kDeepSea, weight)
                                     : mixRgb(kShallowLake, kDeepLake, weight);
        }
        image.pixels.push_back(pixel);
    }
    return image;
}

} // namespace genesis
