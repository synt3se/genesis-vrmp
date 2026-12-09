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
};

// Порядок биомов в модели мира и расположение рисунков в PNG могут меняться независимо.
TerrainTile tileForBiome(Biome biome) {
    switch (biome) {
    case Biome::Ocean:     return TerrainTile::Ocean;
    case Biome::Lake:      return TerrainTile::Lake;
    case Biome::Beach:     return TerrainTile::Beach;
    case Biome::Grassland: return TerrainTile::Grassland;
    case Biome::Forest:    return TerrainTile::Forest;
    case Biome::Swamp:     return TerrainTile::Swamp;
    case Biome::Desert:    return TerrainTile::Desert;
    case Biome::Hills:     return TerrainTile::Hills;
    case Biome::Mountain:  return TerrainTile::Mountain;
    case Biome::Snow:      return TerrainTile::Snow;
    }
    return TerrainTile::Grassland;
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
            land[cell] = {tileForBiome(world.biome[cell]), terrainShade(world, cell, style)};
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
                for (int channel = 0; channel < 3; ++channel) {
                    const float lit = pixel[channel] * ink.shade;
                    pixel[channel] = static_cast<uint8_t>(std::clamp(lit + 0.5f, 0.0f, 255.0f));
                }
            }

            image.pixels.push_back(pixel);
        }
    }

    return image;
}

} // namespace genesis