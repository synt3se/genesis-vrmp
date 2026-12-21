#include "cartography/resource_areas.hpp"

#include <algorithm>
#include <cmath>

#include "genesis/cell_workers.hpp"

namespace genesis {
namespace {

Pixel accent(Resource kind) {
    switch (kind) {
    case Resource::Timber: return {89, 235, 158, 255};
    case Resource::Grain: return {255, 207, 48, 255};
    case Resource::Stone: return {188, 203, 255, 255};
    case Resource::Iron: return {255, 110, 63, 255};
    case Resource::None: return {};
    }
    return {};
}

constexpr Pixel kOutline{33, 37, 45, 255};

void shadeCell(PixelImage& image, int scale, int x, int y, Pixel color, bool left, bool right, bool up, bool down) {
    for (int v = 0; v < scale; ++v) {
        for (int u = 0; u < scale; ++u) {
            auto& pixel = image.pixels[idx(x * scale + u, y * scale + v, image.width)];
            int edge = scale;
            if (left) { edge = std::min(edge, u); }
            if (right) { edge = std::min(edge, scale - 1 - u); }
            if (up) { edge = std::min(edge, v); }
            if (down) { edge = std::min(edge, scale - 1 - v); }
            if (edge == 0) {
                pixel = mixRgb(kOutline, color, .1f);
            } else if (edge == 1 && scale >= 8) {
                pixel = mixRgb(kOutline, color, .44f);
            } else if (edge == (scale >= 8 ? 2 : 1) && scale >= 4) {
                pixel = color;
            } else {
                pixel = mixRgb(pixel, color, .27f);
            }
        }
    }
}

// Расстояние до ближайшей границы по сторонам клеток. Два прохода
// учитывают и внешний край, и отверстия внутри участка.
std::vector<int> distances(GridSize size, std::span<const Resource> mask) {
    std::vector<int> distance(mask.size());
    const auto relax = [&](int i, int neighbor) {
        return neighbor < 0 || mask[neighbor] != mask[i] ? 1 : distance[neighbor] + 1;
    };
    for (int i = 0; i < size.area(); ++i) {
        if (mask[i] == Resource::None) { continue; }
        const auto [left, right, up, down] = neighbors4(size, i);
        distance[i] = std::min(relax(i, left), relax(i, up));
    }
    for (int i = size.area() - 1; i >= 0; --i) {
        if (mask[i] == Resource::None) { continue; }
        const auto [left, right, up, down] = neighbors4(size, i);
        distance[i] = std::min({distance[i], relax(i, right), relax(i, down)});
    }
    return distance;
}

std::vector<ResourceLabel> labels(GridSize size, std::span<const Resource> mask) {
    std::vector<ResourceLabel> result;
    std::vector<int> area;
    auto distance = distances(size, mask);
    for (int start = 0; start < size.area(); ++start) {
        if (distance[start] <= 0) { continue; }
        const auto kind = mask[start];
        area.clear();
        // Отрицательное расстояние помечает уже добавленные клетки.
        distance[start] *= -1;
        area.push_back(start);
        double cx = 0, cy = 0;
        for (std::size_t i = 0; i < area.size(); ++i) {
            const int cell = area[i];
            cx += cellX(cell, size.width);
            cy += cellY(cell, size.width);
            for (int next : neighbors4(size, cell)) {
                if (next >= 0 && distance[next] > 0 && mask[next] == kind) {
                    distance[next] *= -1;
                    area.push_back(next);
                }
            }
        }
        // Центр масс может лежать за пределами изогнутого участка.
        // Выбираем близкую к нему клетку с запасом места для значка.
        cx /= area.size();
        cy /= area.size();
        const double weight = 3. * std::sqrt(double(area.size()));
        const auto cost = [&](int cell) {
            const double dx = cellX(cell, size.width) - cx, dy = cellY(cell, size.width) - cy;
            return dx * dx + dy * dy + weight * distance[cell];
        };
        int best = start;
        double minCost = cost(start);
        for (int cell : area) {
            const double score = cost(cell);
            if (score < minCost) {
                best = cell;
                minCost = score;
            }
        }
        result.push_back({kind, cellX(best, size.width), cellY(best, size.width),
                          static_cast<int>(area.size()), -distance[best]});
    }
    return result;
}

} // namespace

std::vector<Resource> resourceMask(const World& world, MapRegion region) {
    if (region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 ||
        region.x > world.size.width - region.width || region.y > world.size.height - region.height) {
        return {};
    }
    std::vector<Resource> mask(static_cast<std::size_t>(region.width) * region.height);
    forCellRanges(mask.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            mask[i] = world.resourceAt(idx(region.x + cellX(i, region.width), region.y + cellY(i, region.width),
                                          world.size.width));
        }
    });
    return mask;
}

std::vector<ResourceLabel> paintResources(PixelImage& image, GridSize size, std::span<const Resource> mask,
                                          std::span<const uint8_t> riverPixels) {
    if (!image.valid() || size.width <= 0 || size.height <= 0 ||
        (!riverPixels.empty() && riverPixels.size() != mask.size()) ||
        uint64_t(size.width) * size.height != mask.size()) { return {}; }
    const int scale = image.width / size.width;
    if (scale * size.width != image.width || int64_t{scale} * size.height != image.height) { return {}; }

    forCellRanges(mask.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            const auto kind = mask[i];
            if (kind == Resource::None || (!riverPixels.empty() && riverPixels[i])) { continue; }
            const auto [left, right, up, down] = neighbors4(size, i);
            const auto border = [&](int next) { return next < 0 || mask[next] != kind; };
            shadeCell(image, scale, cellX(i, size.width), cellY(i, size.width), accent(kind),
                      border(left), border(right), border(up), border(down));
        }
    });
    return labels(size, mask);
}

} // namespace genesis
