#pragma once

#include <vector>

#include "cartography/map_image.hpp"

namespace genesis {

struct SettlementLabel {
    // В 2D центр и ширина измеряются в клетках от начала участка, в 3D — в пикселях экрана.
    float x, y, width;
    bool bridge;
    float angle = 0.f; // Градусы по часовой стрелке от горизонтали.
};

// Рисуем поверх ресурсов и рек. Для проекции можно передать прозрачную текстуру.
[[nodiscard]] std::vector<SettlementLabel> paintSettlements(PixelImage& image, const VisualMap& map,
                                                           const MapDisplay& display, MapRegion region,
                                                           float minRadius = 0.f);

} // namespace genesis
