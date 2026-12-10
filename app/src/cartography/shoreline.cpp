#include "cartography/shoreline.hpp"

#include <algorithm>

#include "genesis/grid.hpp"
#include "genesis/world.hpp"

namespace genesis {

Shoreline::Shoreline(const World& world)
    : width_(world.spec.width), height_(world.spec.height), tiles_(world.elevation.size()) {
    const bool hasBiomes = world.biome.size() == world.elevation.size();

    const auto cellAt = [&](int x, int y) {
        // Продлеваем край карты, чтобы вдоль рамки не появлялся искусственный берег.
        return idx(std::clamp(x, 0, width_ - 1), std::clamp(y, 0, height_ - 1), width_);
    };
    const auto isWater = [&](int32_t cell) {
        return world.elevation[cell] < world.seaLevel;
    };

    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const int32_t cell = idx(x, y, width_);
            Tile& tile = tiles_[cell];
            tile.water = isWater(cell);

            for (int corner = 0; corner < 4; ++corner) {
                const int dx = (corner % 2 == 0) ? -1 : 1;
                const int dy = (corner < 2) ? -1 : 1;
                const int32_t sideX = cellAt(x + dx, y);
                const int32_t sideY = cellAt(x, y + dy);
                const int32_t diagonal = cellAt(x + dx, y + dy);

                const bool acrossX = isWater(sideX) != tile.water;
                const bool acrossY = isWater(sideY) != tile.water;
                const bool acrossDiagonal = isWater(diagonal) != tile.water;

                if (acrossX || acrossY || acrossDiagonal) {
                    // У воды форму угла определяет берег, даже если на суше сходятся разные биомы.
                    tile.coastal = true;
                    tile.cut[corner] = acrossX && acrossY && acrossDiagonal;
                } else if (!tile.water && hasBiomes) {
                    // Три одинаковых соседа однозначно задают материал срезанного угла.
                    const Biome other = world.biome[sideX];
                    tile.cut[corner] = world.biome[cell] != other && world.biome[sideY] == other
                                    && world.biome[diagonal] == other;
                }
            }
        }
    }
}

int32_t Shoreline::sourceCell(int x, int y) const {
    constexpr int size = kPixelsPerCell;
    const int32_t cell = idx(x / size, y / size, width_);
    const int u = x % size;
    const int v = y % size;
    const bool right = u >= size / 2;
    const bool bottom = v >= size / 2;
    const int corner = (bottom ? 2 : 0) + (right ? 1 : 0);

    if (!tiles_[cell].cut[corner]) {
        return cell;
    }

    const int toSide = right ? size - 1 - u : u;
    const int toTopOrBottom = bottom ? size - 1 - v : v;

    // В клетке 8 x 8 срез занимает ряды по 3, 2 и 1 пикселю.
    if (toSide + toTopOrBottom >= 3) {
        return cell;
    }
    if (toSide <= toTopOrBottom) {
        return cell + (right ? 1 : -1);
    }
    return cell + (bottom ? width_ : -width_);
}

bool Shoreline::landAt(int x, int y) const {
    return inBounds(x, y, width_ * kPixelsPerCell, height_ * kPixelsPerCell)
        && !tiles_[sourceCell(x, y)].water;
}

ShoreSample Shoreline::sample(int x, int y) const {
    const int32_t own = idx(x / kPixelsPerCell, y / kPixelsPerCell, width_);
    const int32_t source = sourceCell(x, y);
    const bool foam = tiles_[own].coastal && tiles_[source].water
                   && (landAt(x - 1, y) || landAt(x + 1, y) || landAt(x, y - 1) || landAt(x, y + 1));
    return {source, foam};
}

} // namespace genesis