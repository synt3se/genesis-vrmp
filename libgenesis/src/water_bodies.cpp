#include "genesis/water_bodies.hpp"

#include <cassert>
#include <queue>

#include "genesis/grid.hpp"
#include "genesis/sea_level.hpp"

namespace genesis {

WaterBodies::WaterBodies(GridSize size, std::span<const float> elevation, double waterFraction)
    : size_(size), level_(findSeaLevel(elevation, waterFraction)),
      cells_(elevation.size(), WaterKind::Dry) {
    const int32_t w = size.width;
    const int32_t h = size.height;
    assert(w > 0 && h > 0 && static_cast<uint64_t>(w) * h == elevation.size());
    if (!level_) {
        return;
    }

    // У свободного рельефа выход в море возможен на любой стороне карты.
    std::queue<int32_t> coast;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            const int32_t cell = idx(x, y, w);
            if (elevation[cell] > *level_) {
                continue;
            }
            if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
                cells_[cell] = WaterKind::Ocean;
                coast.push(cell);
            } else {
                cells_[cell] = WaterKind::Lake;
            }
        }
    }

    while (!coast.empty()) {
        const int32_t cell = coast.front();
        coast.pop();
        for (const int32_t next : neighbors4(size, cell)) {
            if (next >= 0 && cells_[next] == WaterKind::Lake) {
                // Отмечаем при добавлении, чтобы две волны обхода не поставили клетку в очередь дважды.
                cells_[next] = WaterKind::Ocean;
                coast.push(next);
            }
        }
    }
}

int32_t WaterBodies::neighbor(int32_t cell, WaterKind kind) const {
    for (const int32_t next : neighbors4(size_, cell)) {
        if (next >= 0 && cells_[next] == kind) {
            return next;
        }
    }
    return -1;
}

} // namespace genesis
