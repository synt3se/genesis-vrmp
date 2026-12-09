#include "cartography/shoreline.hpp"

#include <algorithm>

#include "genesis/grid.hpp"
#include "genesis/world.hpp"

namespace genesis {

Shoreline::Shoreline(const World& world)
    : width_(world.spec.width), height_(world.spec.height), tiles_(world.elevation.size()) {
    const auto waterAt = [&](int x, int y) {
        // У края продолжаем крайнюю клетку. Иначе вокруг карты появилась бы полоса прибоя.
        x = std::clamp(x, 0, width_ - 1);
        y = std::clamp(y, 0, height_ - 1);
        return world.elevation[idx(x, y, width_)] < world.seaLevel;
    };

    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            Tile& tile = tiles_[idx(x, y, width_)];
            tile.water = waterAt(x, y);
            for (int corner = 0; corner < 4; ++corner) {
                const int dx = (corner % 2 == 0) ? -1 : 1;
                const int dy = (corner < 2) ? -1 : 1;
                const bool acrossX = waterAt(x + dx, y) != tile.water;
                const bool acrossY = waterAt(x, y + dy) != tile.water;
                const bool diagonal = waterAt(x + dx, y + dy) != tile.water;

                // Один материал против трёх: срезаем его выступающий угол.
                // При диагонали два на два сохраняем исходное соседство клеток.
                tile.cut[corner] = acrossX && acrossY && diagonal;
                tile.coastal |= acrossX || acrossY || diagonal;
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
    if (!tiles_[cell].cut[corner]) { return cell; }

    const int toSide = right ? size - 1 - u : u;
    const int toTopOrBottom = bottom ? size - 1 - v : v;
    // В тайле 8 x 8 срезаются ряды по 3, 2 и 1 пикселю. Центр клетки всегда остаётся её собственным.
    if (toSide + toTopOrBottom >= 3) { return cell; }
    if (toSide <= toTopOrBottom) { return cell + (right ? 1 : -1); }
    return cell + (bottom ? width_ : -width_);
}

bool Shoreline::landAt(int x, int y) const {
    return inBounds(x, y, width_ * kPixelsPerCell, height_ * kPixelsPerCell)
        && !tiles_[sourceCell(x, y)].water;
}

ShoreSample Shoreline::sample(int x, int y) const {
    const int32_t own = idx(x / kPixelsPerCell, y / kPixelsPerCell, width_);
    if (!tiles_[own].coastal) { return {own, false}; }

    const int32_t source = sourceCell(x, y);
    // Пена лежит на воде вдоль уже срезанного контура, ровно в один пиксель.
    const bool foam = tiles_[source].water && (landAt(x - 1, y) || landAt(x + 1, y)
                                            || landAt(x, y - 1) || landAt(x, y + 1));
    return {source, foam};
}

} // namespace genesis
