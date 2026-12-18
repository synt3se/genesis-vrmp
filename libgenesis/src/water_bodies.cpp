#include "genesis/water_bodies.hpp"

#include <algorithm>
#include <cassert>
#include <queue>

namespace genesis {
namespace {

// Вместо отдельных клеток кладём в очередь горизонтальные отрезки воды.
struct WaterRun {
    int32_t left;
    int32_t right;
    int32_t y;
};

void classifyBySpan(GridSize size, std::span<const float> elevation, float level, int32_t span,
                    std::span<WaterKind> cells) {
    std::queue<WaterRun> pending;
    std::vector<WaterRun> lake;
    // При обходе временно помечаем воду морем. Список для перекраски нужен,
    // только пока ширина и высота связной области меньше порога.
    const auto unvisited = [&](int32_t cell) {
        return elevation[cell] <= level && cells[cell] == WaterKind::Dry;
    };
    const auto markRun = [&](int32_t x, int32_t y) {
        const auto row = y * size.width;
        int32_t left = x, right = x;
        while (left > 0 && unvisited(row + left - 1)) { --left; }
        while (right + 1 < size.width && unvisited(row + right + 1)) { ++right; }
        std::fill(cells.begin() + row + left, cells.begin() + row + right + 1, WaterKind::Ocean);
        pending.push({left, right, y});
        return right;
    };

    for (int32_t y = 0; y < size.height; ++y) {
        for (int32_t x = 0; x < size.width; ++x) {
            if (!unvisited(idx(x, y, size.width))) { continue; }
            int32_t xmin = x, xmax = x;
            x = markRun(x, y);
            bool ocean = false;
            lake.clear();
            while (!pending.empty()) {
                const auto run = pending.front();
                pending.pop();
                if (!ocean) {
                    xmin = std::min(xmin, run.left);
                    xmax = std::max(xmax, run.right);
                    // Обход начинается с самой верхней строки водоёма y.
                    ocean = xmax - xmin + 1 >= span || run.y - y + 1 >= span;
                    if (!ocean) { lake.push_back(run); }
                }
                // Пересечение по X даёт соседство по стороне и исключает диагонали.
                for (auto line : {run.y - 1, run.y + 1}) {
                    if (line < 0 || line >= size.height) { continue; }
                    for (int32_t col = run.left; col <= run.right; ++col) {
                        if (unvisited(idx(col, line, size.width))) { col = markRun(col, line); }
                    }
                }
            }
            if (!ocean) {
                for (const auto run : lake) {
                    const auto row = run.y * size.width;
                    std::fill(cells.begin() + row + run.left, cells.begin() + row + run.right + 1, WaterKind::Lake);
                }
            }
        }
    }
}

} // namespace

WaterBodies::WaterBodies(GridSize size, std::span<const float> elevation, const TerrainSplines& splines,
                         int32_t oceanSpan)
    : size_(size), level_(splines.coastHeight()), oceanSpan_(std::max(0, oceanSpan)),
      cells_(elevation.size(), WaterKind::Dry) {
    assert(size.width > 0 && size.height > 0 && static_cast<uint64_t>(size.width) * size.height == elevation.size());
    if (oceanSpan_ > 0) {
        classifyBySpan(size, elevation, *level_, oceanSpan_, cells_);
        return;
    }
    const int32_t w = size.width, h = size.height;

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
