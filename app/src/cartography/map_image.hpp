#pragma once

#include <cstdint>

#include "cartography/pixel_image.hpp"
#include "genesis/climate.hpp"
#include "map_display.hpp"

namespace genesis {

struct VisualMap;

// Карта и легенда используют одну палитру. Позиция на шкале от 0 до 1.
inline constexpr Pixel kSnowColor{234, 243, 252, 255};
inline constexpr Pixel kIceColor{166, 213, 242, 255};
[[nodiscard]] Pixel biomeColor(Biome biome);
[[nodiscard]] Pixel heatmapColor(MapMode mode, float fraction);
[[nodiscard]] Pixel climateColor(MapMode mode, Climate climate);

// Координаты в клетках относительно левого верхнего угла переданной карты.
struct MapRegion {
    int32_t x, y, width, height;
};

// Смещение нового участка в пикселях предыдущего изображения того же слоя.
struct PreviousImage {
    const PixelImage* image = nullptr;
    int32_t dx = 0, dy = 0;
};

// Для рельефа нужен запас сверху и слева по длине тени, справа и снизу — одна
// клетка для расчёта уклона. Остальные слои не используют соседние клетки.
[[nodiscard]] int32_t mapPadding(const MapDisplay& display, float seaLevel);

// Одна раскраска для 2D-карты, мини-карты и 3D-рельефа.
// Возвращает пустое изображение, если у карты нет данных для выбранного слоя.
[[nodiscard]] PixelImage paintMap(const VisualMap& map, const MapDisplay& display);
[[nodiscard]] PixelImage paintMap(const VisualMap& map, const MapDisplay& display, MapRegion region,
                                  PreviousImage previous = {});

} // namespace genesis
