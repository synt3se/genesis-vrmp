#pragma once

#include "cartography/pixel_image.hpp"
#include "map_display.hpp"

namespace genesis {

struct VisualMap;

// Одна раскраска для 2D-карты, мини-карты и 3D-рельефа.
// Возвращает пустое изображение, если у карты нет данных для выбранного слоя.
[[nodiscard]] PixelImage paintMap(const VisualMap& map, const MapDisplay& display);

} // namespace genesis
