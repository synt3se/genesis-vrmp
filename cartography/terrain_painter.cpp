#include "cartography/terrain_painter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

#include "cartography/shoreline.hpp"
#include "genesis/grid.hpp"
#include "genesis/world.hpp"

namespace genesis {
namespace {

constexpr int kTileSize = TerrainAtlas::kTileSize;
constexpr std::array<int, 3> kFoamColor{181, 214, 202};

struct LandInk {
    TerrainTile tile = TerrainTile::Grassland;
    bool dry = false;
};

// Координата пикселя отсчитывается от центров клеток. На границе карты продолжаем крайнее значение.
struct AxisBlend {
    int first, second;
    float weight;
};

AxisBlend betweenCenters(int pixel, int cells) {
    const float position = std::clamp((pixel + 0.5f) / Shoreline::kPixelsPerCell - 0.5f,
                                      0.0f, static_cast<float>(cells - 1));
    const int first = static_cast<int>(position);
    return {first, std::min(first + 1, cells - 1), position - first};
}

struct Surface {
    float landLight = 1.0f;
    float waterLight = 1.0f;
    float oceanDepth = 0.0f;
    float lakeDepth = 0.0f;
};

Surface blend(const Surface& a, const Surface& b, float weight) {
    return {std::lerp(a.landLight, b.landLight, weight), std::lerp(a.waterLight, b.waterLight, weight),
            std::lerp(a.oceanDepth, b.oceanDepth, weight), std::lerp(a.lakeDepth, b.lakeDepth, weight)};
}

uint8_t litChannel(int color, float light) {
    return static_cast<uint8_t>(std::clamp(color * light + 0.5f, 0.0f, 255.0f));
}

// Порядок биомов в модели мира и расположение рисунков в PNG могут меняться независимо.
TerrainTile tileForBiome(Biome biome, bool alternate) {
    switch (biome) {
    case Biome::Ocean:     return TerrainTile::Ocean;
    case Biome::Lake:      return TerrainTile::Lake;
    case Biome::Beach:     return TerrainTile::Beach;
    case Biome::Grassland: return alternate ? TerrainTile::GrasslandVariant : TerrainTile::Grassland;
    case Biome::Forest:    return alternate ? TerrainTile::ForestVariant : TerrainTile::Forest;
    case Biome::Swamp:     return TerrainTile::Swamp;
    case Biome::Desert:    return TerrainTile::Desert;
    case Biome::Hills:     return TerrainTile::Hills;
    case Biome::Mountain:  return TerrainTile::Mountain;
    case Biome::Snow:      return TerrainTile::Snow;
    }
    return TerrainTile::Grassland;
}

// Два пикселя по каждую сторону шва. В середине клетки цвет полностью принадлежит своему биому.
constexpr std::array kNeighborWeight{6, 2, 0, 0, 0, 0, 2, 6};
static_assert(kNeighborWeight.size() == Shoreline::kPixelsPerCell);

std::array<int, 3> groundTint(const TerrainAtlas& atlas, const std::vector<LandInk>& land,
                              int width, int height, int x, int y, const LandInk& source) {
    constexpr int size = Shoreline::kPixelsPerCell;
    const int u = x % size, v = y % size;
    const int wx = kNeighborWeight[u], wy = kNeighborWeight[v];
    if (!source.dry || (wx == 0 && wy == 0)) { return {}; }

    const int cx = x / size, cy = y / size;
    const int nx = wx ? std::clamp(cx + (u < size / 2 ? -1 : 1), 0, width - 1) : cx;
    const int ny = wy ? std::clamp(cy + (v < size / 2 ? -1 : 1), 0, height - 1) : cy;
    const auto& a = land[idx(cx, cy, width)];
    const auto& b = land[idx(nx, cy, width)];
    const auto& c = land[idx(cx, ny, width)];
    const auto& d = land[idx(nx, ny, width)];
    if (!a.dry || !b.dry || !c.dry || !d.dry) { return {}; }
    if (a.tile == source.tile && b.tile == source.tile && c.tile == source.tile && d.tile == source.tile) {
        return {};
    }

    // Смешиваем только средний тон грунта. Рисунок каждого пикселя берём из одного тайла.
    const auto& base = atlas.meanColor(source.tile);
    std::array<int, 3> tint{};
    for (int i = 0; i < 3; ++i) {
        const int top = (16 - wx) * atlas.meanColor(a.tile)[i] + wx * atlas.meanColor(b.tile)[i];
        const int bottom = (16 - wx) * atlas.meanColor(c.tile)[i] + wx * atlas.meanColor(d.tile)[i];
        tint[i] = ((16 - wy) * top + wy * bottom + 128) / 256 - base[i];
    }
    return tint;
}

} // namespace

TerrainPainter::TerrainPainter(const TerrainAtlas& atlas) : atlas_(atlas) {
    waveOffsets_.reserve(kTileSize * kTileSize);

    int total = 0;
    for (int y = 0; y < kTileSize; ++y) {
        for (int x = 0; x < kTileSize; ++x) {
            const auto ink = atlas.color(TerrainTile::Ocean, x, y);
            const int light = (ink[0] + 2 * ink[1] + ink[2]) / 4;
            waveOffsets_.push_back(light);
            total += light;
        }
    }

    // Глубина задаёт основной цвет воды. Из тайла берём только перепады яркости волн.
    const int mean = total / (kTileSize * kTileSize);
    for (int& light : waveOffsets_) {
        light = (light - mean) / 2;
    }
}

PixelImage TerrainPainter::paint(const World& world, const MapStyle& style,
                                std::span<const float> depths) const {
    const int32_t width = world.spec.width;
    const int32_t height = world.spec.height;
    const bool textured = atlas_.has_value() && !waveOffsets_.empty();
    const int scale = textured ? Shoreline::kPixelsPerCell : 1;
    const int64_t count = int64_t{width} * height;

    constexpr int kMaxIndex = std::numeric_limits<int32_t>::max();
    if (width <= 0 || height <= 0 || count > kMaxIndex / (scale * scale) ||
        width > kMaxIndex / (scale * 4) || static_cast<uint64_t>(count) != world.elevation.size()) {
        return {};
    }

    const bool hasBiomes = world.biome.size() == world.elevation.size();
    PixelImage fallback{width, height, {}};
    if (!textured || !hasBiomes) {
        fallback.pixels.reserve(count);
        for (int32_t cell = 0; cell < count; ++cell) {
            const Rgb c = terrainColor(world, cell, style);
            fallback.pixels.push_back({c.r, c.g, c.b, 255});
        }
        if (!textured) {
            return fallback;
        }
    }

    const bool hasDepths = depths.size() == world.elevation.size();
    const auto isSea = [&](int32_t cell) {
        if (hasBiomes && world.biome[cell] == Biome::Lake) {
            return false;
        }
        return world.elevation[cell] < world.seaLevel || (hasBiomes && world.biome[cell] == Biome::Ocean);
    };
    std::vector<LandInk> land(hasBiomes ? count : 0);
    std::vector<Surface> centers(count);
    constexpr int cellsPerTile = kTileSize / Shoreline::kPixelsPerCell;
    static_assert(kTileSize % Shoreline::kPixelsPerCell == 0);
    for (int32_t cell = 0; cell < count; ++cell) {
        auto& surface = centers[cell];
        if (isSea(cell)) {
            const float depth = hasDepths ? depths[cell] : world.seaLevel - world.elevation[cell];
            surface.oceanDepth = world.seaLevel > 0.0f ? std::max(0.0f, depth) / world.seaLevel : 0.0f;
            surface.waterLight = waterShade(world, cell, style);
        } else if (hasBiomes) {
            const Biome biome = world.biome[cell];
            const int column = cellX(cell, width) / cellsPerTile;
            const int row = cellY(cell, width) / cellsPerTile;
            land[cell] = {tileForBiome(biome, (column + row) % 2 != 0), biome != Biome::Lake};
            if (biome == Biome::Lake) {
                surface.lakeDepth = hasDepths ? std::max(0.0f, depths[cell]) : 0.0f;
            } else {
                surface.landLight = terrainShade(world, cell, style);
            }
        }
    }

    const Shoreline shore(world);
    PixelImage image{width * scale, height * scale, {}};
    image.pixels.reserve(static_cast<std::size_t>(image.width) * image.height);
    std::vector<AxisBlend> columns;
    columns.reserve(image.width);
    for (int x = 0; x < image.width; ++x) {
        columns.push_back(betweenCenters(x, width));
    }
    std::vector<Surface> row(width);
    for (int y = 0; y < image.height; ++y) {
        const auto vertical = betweenCenters(y, height);
        for (int x = 0; x < width; ++x) {
            row[x] = blend(centers[idx(x, vertical.first, width)], centers[idx(x, vertical.second, width)],
                           vertical.weight);
        }
        for (int x = 0; x < image.width; ++x) {
            const auto [left, right, weight] = columns[x];
            const Surface surface = blend(row[left], row[right], weight);
            const ShoreSample sample = shore.sample(x, y);
            std::array<uint8_t, 4> pixel{};
            if (isSea(sample.cell)) {
                // Сначала глубина и тень от берега, затем резкие пиксели волн и пены.
                const Rgb base = oceanColor(surface.oceanDepth);
                pixel = {base.r, base.g, base.b, 255};
                const int wave = waveOffsets_[idx(x % kTileSize, y % kTileSize, kTileSize)];
                for (int c = 0; c < 3; ++c) {
                    const int value = std::clamp(litChannel(pixel[c], surface.waterLight) + wave, 0, 255);
                    pixel[c] = static_cast<uint8_t>(sample.foam ? (value + kFoamColor[c]) / 2 : value);
                }
            } else if (hasBiomes) {
                const LandInk& ink = land[sample.cell];
                pixel = atlas_->color(ink.tile, x % kTileSize, y % kTileSize);
                const auto tint = groundTint(*atlas_, land, width, height, x, y, ink);
                float light = surface.landLight;
                if (ink.tile == TerrainTile::Lake) {
                    // Половина перепада тона приходится на первые 0.045 единицы глубины, как на слое воды.
                    const float depth = surface.lakeDepth;
                    light = hasDepths ? 1.12f - 0.43f * depth / (depth + 0.045f) : 1.0f;
                }
                for (int c = 0; c < 3; ++c) {
                    pixel[c] = litChannel(pixel[c] + tint[c], light);
                }
            } else {
                pixel = fallback.pixels[sample.cell];
            }
            image.pixels.push_back(pixel);
        }
    }
    return image;
}

} // namespace genesis
