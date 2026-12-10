#include "render/water_layer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

#include "cartography/shoreline.hpp"
#include "genesis/grid.hpp"
#include "genesis/visual_map.hpp"

namespace genesis {
namespace {

using Pixel = std::array<uint8_t, 4>;
constexpr Pixel kGround{86, 90, 77, 255};
constexpr Pixel kCoast{91, 158, 190, 255};
constexpr Pixel kDeepSea{27, 55, 100, 255};
constexpr Pixel kShallowLake{101, 202, 180, 255};
constexpr Pixel kDeepLake{29, 122, 129, 255};
constexpr Pixel kRiver{116, 214, 240, 255};
constexpr Pixel kArrow{19, 51, 74, 255};

Pixel mix(Pixel shallow, Pixel deep, float depth) {
    // Одинаковая физическая глубина даёт одинаковый оттенок на разных картах.
    const float weight = depth / (depth + 0.045f);
    for (int i = 0; i < 3; ++i) {
        shallow[i] = static_cast<uint8_t>(std::lerp(float(shallow[i]), float(deep[i]), weight) + 0.5f);
    }
    return shallow;
}

struct Point {
    float x;
    float y;
};

// Расстояние до конечного отрезка даёт круглые концы. У двух притоков не расходятся стыки.
void stroke(PixelImage& image, Point a, Point b, float radius, Pixel color) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float lengthSquared = dx * dx + dy * dy;
    if (lengthSquared == 0.0f) { return; }
    const int left = std::max(0, static_cast<int>(std::floor(std::min(a.x, b.x) - radius)));
    const int right = std::min(image.width - 1, static_cast<int>(std::ceil(std::max(a.x, b.x) + radius)));
    const int top = std::max(0, static_cast<int>(std::floor(std::min(a.y, b.y) - radius)));
    const int bottom = std::min(image.height - 1, static_cast<int>(std::ceil(std::max(a.y, b.y) + radius)));
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const float px = x + 0.5f - a.x;
            const float py = y + 0.5f - a.y;
            const float t = std::clamp((px * dx + py * dy) / lengthSquared, 0.0f, 1.0f);
            const float ex = px - t * dx;
            const float ey = py - t * dy;
            if (ex * ex + ey * ey <= radius * radius) {
                image.pixels[idx(x, y, image.width)] = color;
            }
        }
    }
}

} // namespace

PixelImage paintWaterMap(const VisualMap& map) {
    const World& world = map.terrain;
    const int32_t w = world.spec.width;
    const int32_t h = world.spec.height;
    constexpr int scale = Shoreline::kPixelsPerCell;
    const int64_t count = int64_t{w} * h;
    if (w <= 0 || h <= 0 || count > std::numeric_limits<int32_t>::max() / (scale * scale) ||
        static_cast<uint64_t>(count) != world.elevation.size() || world.biome.size() != world.elevation.size()) {
        return {};
    }
    PixelImage image{w * scale, h * scale, {}};
    image.pixels.resize(static_cast<std::size_t>(image.width) * image.height);
    const bool hasDepth = map.depths.size() == world.elevation.size();
    for (int32_t cell = 0; cell < count; ++cell) {
        const Biome biome = world.biome[cell];
        Pixel pixel = kGround;
        if (biome == Biome::Ocean || biome == Biome::Lake) {
            const float oceanDepth = std::max(0.0f, world.seaLevel - world.elevation[cell]);
            const float depth = hasDepth ? map.depths[cell] : (biome == Biome::Ocean ? oceanDepth : 0.0f);
            pixel = biome == Biome::Ocean ? mix(kCoast, kDeepSea, depth) : mix(kShallowLake, kDeepLake, depth);
        }
        const int x = cellX(cell, w) * scale;
        const int y = cellY(cell, w) * scale;
        for (int row = 0; row < scale; ++row) {
            std::fill_n(image.pixels.begin() + idx(x, y + row, image.width), scale, pixel);
        }
    }
    return image;
}

void paintRivers(PixelImage& image, const VisualMap& map, bool arrows) {
    const int w = map.terrain.spec.width;
    const int h = map.terrain.spec.height;
    if (map.rivers.empty() || w <= 0 || h <= 0 || image.width <= 0 || image.height <= 0) { return; }
    const int scale = image.width / w;
    if (scale == 0 || image.width % w != 0 || int64_t{scale} * h != image.height ||
        static_cast<uint64_t>(image.width) * image.height != image.pixels.size()) { return; }

    const auto center = [w, scale](int32_t cell) -> Point {
        return {(cellX(cell, w) + 0.5f) * scale, (cellY(cell, w) + 0.5f) * scale};
    };
    // Сначала соединяем все русла, затем рисуем стрелки поверх целой сети.
    for (const RiverSegment& river : map.rivers) {
        const float width = std::clamp(river.width, 0.5f, 3.4f);
        const float radius = std::max(0.71f, (0.5f + width * 0.55f) * scale / 8.0f);
        stroke(image, center(river.from), center(river.to), radius, kRiver);
    }
    if (!arrows || scale < 6) { return; }
    for (const RiverSegment& river : map.rivers) {
        const Point a = center(river.from);
        const Point b = center(river.to);
        const float dx = b.x - a.x;
        const float dy = b.y - a.y;
        const Point tip{a.x + 0.75f * dx, a.y + 0.75f * dy};
        const Point base{a.x + 0.40f * dx, a.y + 0.40f * dy};
        stroke(image, {base.x - 0.18f * dy, base.y + 0.18f * dx}, tip, 0.65f, kArrow);
        stroke(image, {base.x + 0.18f * dy, base.y - 0.18f * dx}, tip, 0.65f, kArrow);
    }
}

} // namespace genesis
