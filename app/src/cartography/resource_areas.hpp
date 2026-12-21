#pragma once

#include <span>
#include <vector>

#include "cartography/map_image.hpp"
#include "genesis/world.hpp"

namespace genesis {

struct ResourceLabel {
    Resource kind;
    int x, y; // Клетка внутри участка, в локальных координатах маски.
    int area;
    int radius;
};

[[nodiscard]] std::vector<Resource> resourceMask(const World& world, MapRegion region);

// В 2D элемент маски соответствует клетке, в проекции 3D — видимому пикселю.
// Пропускаем видимые пиксели рек, сохраняя связность участков при выборе места для значка.
[[nodiscard]] std::vector<ResourceLabel> paintResources(PixelImage& image, GridSize size,
                                                        std::span<const Resource> mask,
                                                        std::span<const uint8_t> riverPixels = {});

} // namespace genesis
