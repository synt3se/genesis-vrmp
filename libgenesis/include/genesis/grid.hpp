#pragma once

#include <array>
#include <cstdint>

namespace genesis {

inline constexpr int32_t kCellSizeMeters = 16;

constexpr int64_t cellCenterMeters(int32_t coordinate) {
    return int64_t{coordinate} * kCellSizeMeters + kCellSizeMeters / 2;
}

// Глобальные координаты верхней левой клетки. Индексы в массивах остаются локальными.
struct GridOrigin {
    int32_t x = 0;
    int32_t y = 0;

    bool operator==(const GridOrigin&) const = default;
};

struct GridSize {
    int32_t width = 0;
    int32_t height = 0;

    [[nodiscard]] constexpr int32_t widthMeters() const { return width * kCellSizeMeters; }
    [[nodiscard]] constexpr int32_t heightMeters() const { return height * kCellSizeMeters; }
    [[nodiscard]] constexpr int32_t area() const { return width * height; }
};

// Все поля мира хранятся плоскими массивами по строкам
constexpr int32_t idx(int32_t x, int32_t y, int32_t w) {
    return y * w + x;
}

constexpr int32_t cellX(int32_t i, int32_t w) {
    return i % w;
}

constexpr int32_t cellY(int32_t i, int32_t w) {
    return i / w;
}

constexpr bool inBounds(int32_t x, int32_t y, int32_t w, int32_t h) {
    return x >= 0 && y >= 0 && x < w && y < h;
}

// За краем карты возвращаем -1.
constexpr std::array<int32_t, 4> neighbors4(GridSize size, int32_t cell) {
    const int32_t x = cellX(cell, size.width);
    const int32_t y = cellY(cell, size.width);
    return {
        x > 0 ? idx(x - 1, y, size.width) : -1,
        x + 1 < size.width ? idx(x + 1, y, size.width) : -1,
        y > 0 ? idx(x, y - 1, size.width) : -1,
        y + 1 < size.height ? idx(x, y + 1, size.width) : -1,
    };
}

constexpr std::array<int32_t, 8> neighbors8(GridSize size, int32_t cell) {
    const auto [left, right, up, down] = neighbors4(size, cell);
    return {left, right, up, down,
            left >= 0 && up >= 0 ? up - 1 : -1,
            right >= 0 && up >= 0 ? up + 1 : -1,
            left >= 0 && down >= 0 ? down - 1 : -1,
            right >= 0 && down >= 0 ? down + 1 : -1};
}

} // namespace genesis
