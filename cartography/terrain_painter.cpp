#include "cartography/terrain_painter.hpp"

#include <algorithm>
#include <array>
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
    float shade = 1.0f;
    bool dry = false;
};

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

    // Смешиваем только средний тон грунта. Деталь из атласа и светотень по-прежнему берём в одной точке.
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

PixelImage TerrainPainter::paint(const World& world, const MapStyle& style) const {
    const int32_t width = world.spec.width;
    const int32_t height = world.spec.height;
    const int scale = waveOffsets_.empty() ? 1 : Shoreline::kPixelsPerCell;
    const int64_t count = int64_t{width} * height;

    constexpr int kMaxIndex = std::numeric_limits<int32_t>::max();
    if (width <= 0 || height <= 0 || count > kMaxIndex / (scale * scale) ||
        width > kMaxIndex / (scale * 4) || static_cast<uint64_t>(count) != world.elevation.size()) {
        return {};
    }

    const bool hasLandTiles = atlas_.has_value() && world.biome.size() == world.elevation.size();
    std::vector<LandInk> land(hasLandTiles ? world.elevation.size() : 0);
    PixelImage cells{width, height, {}};
    cells.pixels.resize(world.elevation.size());

    for (int32_t cell = 0; cell < count; ++cell) {
        if (hasLandTiles && world.elevation[cell] >= world.seaLevel) {
            // Все пиксели клетки лежат на одном склоне. Нормаль достаточно вычислить один раз.
            const Biome biome = world.biome[cell];
            // Соседние повторы чередуют целые тайлы, поэтому рисунок 32 x 32 не режется между клетками.
            constexpr int cellsPerTile = kTileSize / Shoreline::kPixelsPerCell;
            static_assert(kTileSize % Shoreline::kPixelsPerCell == 0);
            const int column = cellX(cell, width) / cellsPerTile;
            const int row = cellY(cell, width) / cellsPerTile;
            land[cell] = {tileForBiome(biome, (column + row) % 2 != 0), terrainShade(world, cell, style),
                          biome != Biome::Ocean && biome != Biome::Lake};
        } else {
            const Rgb color = terrainColor(world, cell, style);
            cells.pixels[cell] = {color.r, color.g, color.b, 255};
        }
    }

    if (waveOffsets_.empty()) {
        return cells;
    }

    const Shoreline shore(world);
    PixelImage image{width * scale, height * scale, {}};
    image.pixels.reserve(static_cast<std::size_t>(image.width) * image.height);

    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            // На закруглённом берегу часть пикселей принадлежит соседней клетке.
            // Цвет, биом и освещение должны прийти из той же клетки, что и форма берега.
            const ShoreSample sample = shore.sample(x, y);
            auto pixel = cells.pixels[sample.cell];

            if (world.elevation[sample.cell] < world.seaLevel) {
                const int offset = waveOffsets_[idx(x % kTileSize, y % kTileSize, kTileSize)];
                for (int channel = 0; channel < 3; ++channel) {
                    int value = std::clamp(pixel[channel] + offset, 0, 255);
                    if (sample.foam) {
                        // Тень берега остаётся видна и под пеной.
                        value = (value + kFoamColor[channel]) / 2;
                    }
                    pixel[channel] = static_cast<uint8_t>(value);
                }
            } else if (hasLandTiles) {
                const LandInk& ink = land[sample.cell];

                // Координаты отсчитываются от края карты, поэтому узор продолжается через границу клеток.
                pixel = atlas_->color(ink.tile, x % kTileSize, y % kTileSize);
                const auto tint = groundTint(*atlas_, land, width, height, x, y, ink);
                for (int channel = 0; channel < 3; ++channel) {
                    const float lit = (pixel[channel] + tint[channel]) * ink.shade;
                    pixel[channel] = static_cast<uint8_t>(std::clamp(lit + 0.5f, 0.0f, 255.0f));
                }
            }

            image.pixels.push_back(pixel);
        }
    }

    return image;
}

} // namespace genesis
