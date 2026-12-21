#pragma once

#include "cartography/map_image.hpp"

namespace genesis {

// Минимальный радиус в пикселях текстуры сохраняет ручьи при уменьшении
// карты в 2D и сжатии поверхности при проекции на экран в 3D.
void paintRivers(PixelImage& image, const VisualMap& map, const MapDisplay& display, MapRegion region,
                 float minRadius = 0.f);

} // namespace genesis
