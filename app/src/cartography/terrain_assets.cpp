#include "cartography/terrain_assets.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

#include "genesis/cell_workers.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

// Порядок кадров в genesis-biomes_v2.png, слева направо и сверху вниз.
enum Tile {
    Sea, Lake, Beach, Meadow,
    Forest, Swamp, Desert, Hills,
    Mountain, Snow, ForestVariant, MeadowVariant
};

constexpr int kCellsPerTile = kTileSize / kGroundScale;
static_assert(kTileSize % kGroundScale == 0);

Tile tileFor(const World& world, int cell, bool alternate) {
    // У снега и льда общий рисунок, но разные цвета. Лёд в русле
    // не меняет поверхность всей клетки суши.
    if (world.isWater(cell) ? world.hasIce(cell) : world.hasSnow(cell)) { return Snow; }
    switch (world.biomeAt(cell)) {
    case Biome::Sea: return Sea;
    case Biome::Lake: return Lake;
    case Biome::Beach: return Beach;
    case Biome::Meadow: return alternate ? MeadowVariant : Meadow;
    case Biome::Forest:
    case Biome::Taiga: return alternate ? ForestVariant : Forest;
    case Biome::Swamp: return Swamp;
    case Biome::Desert: return Desert;
    case Biome::Mountain: return Mountain;
    }
    return Meadow;
}

// У снимков нет биомов. Используем рельеф, сохраняя исходную шкалу высот.
Tile snapshotTile(const VisualMap& map, int cell) {
    if (map.isWater(cell)) { return map.isSea(cell) ? Sea : Lake; }
    const float height = map.elevation[cell];
    if (height >= .6f) { return Mountain; }
    return height > map.level.value_or(0.f) + .1f ? Hills : Meadow;
}

Pixel texel(const PixelImage& atlas, Tile tile, int x, int y) {
    return atlas.pixels[idx(tile % 4 * kTileSize + x, tile / 4 * kTileSize + y, atlas.width)];
}

Pixel meanColor(const PixelImage& atlas, Tile tile) {
    std::array<int, 3> sum{};
    for (int y = 0; y < kTileSize; ++y) {
        for (int x = 0; x < kTileSize; ++x) {
            const auto color = texel(atlas, tile, x, y);
            for (int c = 0; c < 3; ++c) { sum[c] += color[c]; }
        }
    }
    Pixel mean{};
    constexpr int area = kTileSize * kTileSize;
    for (int c = 0; c < 3; ++c) { mean[c] = (sum[c] + area / 2) / area; }
    return mean;
}

uint64_t decorHash(uint64_t seed, uint32_t x, uint32_t y) {
    // Положение и вариант зависят только от seed и мировых координат.
    uint64_t h = seed + ((uint64_t{y} << 32) | x) * 0x9e3779b97f4a7c15ULL;
    h = (h ^ (h >> 30)) * 0xbf58476d1ce4e5b9ULL;
    h = (h ^ (h >> 27)) * 0x94d049bb133111ebULL;
    return h ^ (h >> 31);
}

std::optional<DecorKind> decoration(Biome biome, uint64_t hash) {
    switch (biome) {
    case Biome::Forest:
        if (hash % 3 == 0) { return (hash >> 32) % 4 ? DecorKind::Broadleaf : DecorKind::Spruce; }
        break;
    case Biome::Taiga:
        if (hash % 3 == 0) { return DecorKind::Spruce; }
        break;
    case Biome::Meadow:
        if (hash % 11 == 0) { return (hash >> 32) % 4 ? DecorKind::Meadow : DecorKind::Shrub; }
        break;
    case Biome::Swamp:
        if (hash % 6 == 0) { return DecorKind::Reeds; }
        break;
    case Biome::Mountain:
        if (hash % 13 == 0) { return DecorKind::Boulder; }
        break;
    default: break;
    }
    return {};
}

bool validSheet(const PixelImage& sheet) {
    return sheet.valid() && sheet.width == 3 * kTileSize && sheet.height == 2 * kTileSize;
}

struct Sprite {
    const PixelImage* sheet = nullptr;
    int x, y, size;
    uint8_t variant;
    bool tree, frosted;
};

Sprite spriteFor(const TerrainAssets& assets, const World& world, int x, int y, int scale) {
    const int cell = idx(x, y, world.size.width);
    if (world.isWater(cell)) { return {}; }
    const auto hash = decorHash(world.seed, uint32_t(world.origin.x) + x, uint32_t(world.origin.y) + y);
    const auto kind = decoration(world.biomeAt(cell), hash);
    if (!kind) { return {}; }
    const auto& sheet = assets.decor[static_cast<int>(*kind)];
    if (!validSheet(sheet)) { return {}; }

    // Деревья выше клетки. Сдвигаем основание внутри неё, чтобы стволы не стояли рядами.
    const bool tree = *kind == DecorKind::Spruce || *kind == DecorKind::Broadleaf;
    const bool snowy = world.hasSnow(cell);
    if (snowy && !tree) { return {}; }
    const int size = tree ? scale * 3 / 2 : scale;
    const int dx = (int((hash >> 16) % 9) - 4) * scale / 16;
    const int dy = int((hash >> 24) % 7) * scale / 16;
    // Шестой кадр в PNG пуст.
    return {&sheet, (scale - size) / 2 + dx, scale - size - dy, size,
            static_cast<uint8_t>((hash >> 8) % 5), tree, snowy};
}

void stamp(PixelImage& image, int dst, int scale, const Sprite& sprite, int dx, int dy) {
    if (!sprite.sheet) { return; }
    const int left = sprite.variant % 3 * kTileSize, top = sprite.variant / 3 * kTileSize;
    const int x = sprite.x + dx * scale, y = sprite.y + dy * scale;
    // Рисуем только часть кроны внутри этой клетки. Потоки не пишут в одни и те же пиксели.
    for (int v = std::max(y, 0); v < std::min(y + sprite.size, scale); ++v) {
        const int sy = top + (2 * (v - y) + 1) * kTileSize / (2 * sprite.size);
        // Иней светлее у верхушки. Привязка к кадру сохраняет оттенок за границей клетки.
        const float frost = .32f - .26f * (sy - top) / kTileSize;
        for (int u = std::max(x, 0); u < std::min(x + sprite.size, scale); ++u) {
            const int sx = left + (2 * (u - x) + 1) * kTileSize / (2 * sprite.size);
            auto ink = sprite.sheet->pixels[idx(sx, sy, sprite.sheet->width)];
            if (!ink[3]) { continue; }
            if (sprite.frosted) { ink = mixRgb(ink, kSnowColor, frost); }
            auto& base = image.pixels[dst + v * image.width + u];
            base = mixRgb(base, ink, ink[3] / 255.f);
        }
    }
}

struct GroundPainter {
    const VisualMap& map;
    const PixelImage& colors;
    const PixelImage* atlas;
    int scale;
    std::array<Pixel, 12> means{};

    GroundPainter(const VisualMap& map, const PixelImage& colors, const TerrainAssets& assets, int scale)
        : map(map), colors(colors), atlas(assets.hasAtlas() ? &assets.atlas : nullptr), scale(scale) {
        if (atlas) {
            for (int i = 0; i < 12; ++i) { means[i] = meanColor(*atlas, static_cast<Tile>(i)); }
        }
    }

    void paintCell(PixelImage& image, int dst, int mx, int my, int center) const {
        const auto* world = map.generatedWorld();
        const auto origin = world ? world->origin : GridOrigin{};
        const int cell = idx(mx, my, map.width);
        // Беззнаковые остатки от степеней двойки продолжают тайл через начало координат.
        const uint32_t wx = uint32_t(origin.x) + mx, wy = uint32_t(origin.y) + my;
        const bool alternate = ((wx / kCellsPerTile) ^ (wy / kCellsPerTile)) & 1;
        const Tile tile = world ? tileFor(*world, cell, alternate) : snapshotTile(map, cell);
        const int tx = wx % kCellsPerTile * kGroundScale, ty = wy % kCellsPerTile * kGroundScale;
        const bool wet = map.isWater(cell);
        const auto base = colors.pixels[center];
        const auto neighbor = [&](int dx, int dy) {
            if (!inBounds(mx + dx, my + dy, map.width, map.height) ||
                map.isWater(cell + dy * map.width + dx) != wet) { return base; }
            return colors.pixels[center + dy * colors.width + dx];
        };
        for (int v = 0; v < scale; ++v) {
            const int dy = v < scale / 2 ? -1 : 1;
            const float fy = std::abs((v + .5f) / scale - .5f);
            const auto middle = mixRgb(base, neighbor(0, dy), fy);
            const auto west = mixRgb(neighbor(-1, 0), neighbor(-1, dy), fy);
            const auto east = mixRgb(neighbor(1, 0), neighbor(1, dy), fy);
            for (int u = 0; u < scale; ++u) {
                const float fx = std::abs((u + .5f) / scale - .5f);
                auto pixel = mixRgb(middle, u < scale / 2 ? west : east, fx);
                if (atlas) {
                    // Рисунок из PNG, средний тон из карты с учётом глубины, влажности и света.
                    const auto ink = texel(*atlas, tile, tx + u * kGroundScale / scale,
                                           ty + v * kGroundScale / scale);
                    for (int c = 0; c < 3; ++c) {
                        pixel[c] = std::clamp(pixel[c] + ink[c] - means[tile][c], 0, 255);
                    }
                }
                image.pixels[dst + v * image.width + u] = pixel;
            }
        }
    }
};

bool copyCell(PixelImage& image, int x, int y, int scale, PreviousImage previous) {
    const auto* old = previous.image;
    const auto px = int64_t{x} + previous.dx, py = int64_t{y} + previous.dy;
    if (!old || px < 0 || py < 0 || px + scale > old->width || py + scale > old->height) { return false; }
    for (int v = 0; v < scale; ++v) {
        std::copy_n(&old->pixels[idx(px, py + v, old->width)], scale, &image.pixels[idx(x, y + v, image.width)]);
    }
    return true;
}

} // namespace

bool TerrainAssets::hasDecor() const {
    return std::ranges::any_of(decor, validSheet);
}

PixelImage paintTerrain(const VisualMap& map, const MapDisplay& display, MapRegion region,
                        const TerrainAssets& assets, int scale, PreviousImage previous) {
    if (scale == 1 || display.activeLayer() != MapLayer::Terrain) {
        return paintMap(map, display, region, previous);
    }
    if (scale < 1 || scale > kTileSize || !map.hasElevation() ||
        region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 ||
        region.x > map.width - region.width || region.y > map.height - region.height ||
        int64_t{region.width} * region.height > std::numeric_limits<int32_t>::max() / (scale * scale)) {
        return {};
    }
    const auto* world = map.generatedWorld();
    const auto mode = display.activeMode();
    if (!world && mode != MapMode::Normal) { return {}; }

    // Ещё один ряд по краям для плавного перехода между цветами центров клеток.
    const int left = std::min(region.x, 1), top = std::min(region.y, 1);
    const MapRegion padded{region.x - left, region.y - top,
                          region.width + left + (region.x + region.width < map.width),
                          region.height + top + (region.y + region.height < map.height)};
    const auto colors = paintMap(map, {.style = display.style}, padded);
    if (!colors.valid()) { return {}; }

    const GroundPainter ground(map, colors, assets, scale);
    std::vector<Sprite> sprites;
    if (world && !display.threeD && scale >= 4 && assets.hasDecor()) {
        sprites.resize(colors.pixels.size());
        forCellRanges(sprites.size(), [&](std::size_t begin, std::size_t end) {
            for (auto i = begin; i < end; ++i) {
                const int x = padded.x + cellX(i, padded.width), y = padded.y + cellY(i, padded.width);
                sprites[i] = spriteFor(assets, *world, x, y, scale);
            }
        });
    }
    PixelImage image{region.width * scale, region.height * scale, {}};
    image.pixels.resize(static_cast<std::size_t>(image.width) * image.height);
    if (previous.image && !previous.image->valid()) { previous = {}; }

    forCellRanges(region.width * region.height, [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            const int x = cellX(i, region.width), y = cellY(i, region.width);
            const int dst = idx(x * scale, y * scale, image.width);
            if (copyCell(image, x * scale, y * scale, scale, previous)) { continue; }

            const int mx = region.x + x, my = region.y + y, cell = idx(mx, my, map.width);
            const int center = idx(x + left, y + top, padded.width);
            ground.paintCell(image, dst, mx, my, center);

            if (!sprites.empty() && !world->isWater(cell)) {
                const bool snowy = world->hasSnow(cell);
                for (int dy = 0; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (!inBounds(x + left + dx, y + top + dy, padded.width, padded.height)) { continue; }
                        const auto& sprite = sprites[center + dy * padded.width + dx];
                        if (!snowy || sprite.tree) { stamp(image, dst, scale, sprite, dx, dy); }
                    }
                }
            }
            if (mode != MapMode::Normal && display.climateOpacity > 0.f) {
                const auto tint = climateColor(mode, world->climateAt(cell));
                for (int v = 0; v < scale; ++v) {
                    for (int u = 0; u < scale; ++u) {
                        auto& pixel = image.pixels[dst + v * image.width + u];
                        pixel = mixRgb(pixel, tint, display.climateOpacity);
                    }
                }
            }
        }
    });
    return image;
}

} // namespace genesis
