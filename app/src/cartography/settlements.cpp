#include "cartography/settlements.hpp"

#include <algorithm>
#include <cmath>

#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

constexpr Pixel kWall{91, 39, 43, 255};
constexpr Pixel kRim{255, 190, 143, 255};
constexpr Pixel kVillage{223, 83, 78, 195};
constexpr Pixel kVerge{87, 55, 37, 255};
constexpr Pixel kDirt{246, 202, 117, 255};
constexpr Pixel kDistantRoad{162, 68, 32, 255};

struct Point {
    int x, y;
};

// Все шаги соединяют соседние клетки. Круглые концы смыкаются и на поворотах.
void segment(PixelImage& image, Point a, Point b, int scale, float radius, Pixel ink) {
    const int dx = b.x - a.x, dy = b.y - a.y;
    if (std::abs(dx) > 1 || std::abs(dy) > 1 || (!dx && !dy)) { return; }
    // На мелких масштабах середина дороги идёт по центрам пикселей.
    const float offset = scale <= 4 ? scale / 2 + .5f : scale * .5f;
    const float x0 = a.x * scale + offset, y0 = a.y * scale + offset;
    const float x1 = x0 + dx * scale, y1 = y0 + dy * scale;
    const int left = std::max(0, int(std::floor(std::min(x0, x1) - radius)));
    const int right = std::min(image.width, int(std::ceil(std::max(x0, x1) + radius)));
    const int top = std::max(0, int(std::floor(std::min(y0, y1) - radius)));
    const int bottom = std::min(image.height, int(std::ceil(std::max(y0, y1) + radius)));
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            const float px = x + .5f - x0, py = y + .5f - y0;
            const float t = std::clamp((px * dx + py * dy) / (dx * dx + dy * dy), 0.f, float(scale));
            const float ex = px - t * dx, ey = py - t * dy;
            if (ex * ex + ey * ey <= radius * radius) { image.pixels[idx(x, y, image.width)] = ink; }
        }
    }
}

void bridge(PixelImage& image, Point center, bool vertical, int scale) {
    // Прямой деревянный настил с двумя перилами заходит на оба берега.
    const int length = std::max(1, int(std::round(scale * .7f)));
    const int half = std::max(2, int(std::round(scale * .35f)));
    for (int u = -length; u < length; ++u) {
        for (int v = -half; v < half; ++v) {
            const int x = center.x * scale + scale / 2 + (vertical ? v : u);
            const int y = center.y * scale + scale / 2 + (vertical ? u : v);
            if (!inBounds(x, y, image.width, image.height)) { continue; }
            const bool rail = v == -half || v == half - 1;
            const bool plank = (u + length) % std::max(2, scale / 5) == 0;
            image.pixels[idx(x, y, image.width)] = rail ? kVerge :
                plank ? Pixel{175, 109, 66, 255} : Pixel{255, 219, 154, 255};
        }
    }
}

void villageCell(PixelImage& image, Point p, int scale, int border, const Settlement& village, GridSize size, int cell) {
    const auto [left, right, up, down] = neighbors4(size, cell);
    const auto outside = [&](int next) { return std::ranges::find(village.cells, next) == village.cells.end(); };
    const bool west = outside(left), east = outside(right), north = outside(up), south = outside(down);
    for (int v = 0; v < scale; ++v) {
        for (int u = 0; u < scale; ++u) {
            auto& out = image.pixels[idx(p.x * scale + u, p.y * scale + v, image.width)];
            const int edge = std::min({west ? u : scale, east ? scale - 1 - u : scale,
                                       north ? v : scale, south ? scale - 1 - v : scale});
            if (edge < border) { out = kWall; }
            else if (scale >= 4 && edge == border) { out = kRim; }
            else { out = out[3] ? mixRgb(out, kVillage, kVillage[3] / 255.f) : kVillage; }
        }
    }
}

} // namespace

std::vector<SettlementLabel> paintSettlements(PixelImage& image, const VisualMap& map,
                                              const MapDisplay& display, MapRegion region, float minRadius) {
    const auto* world = map.generatedWorld();
    if (!world || !display.showSettlements() || !image.valid() || !map.hasElevation() ||
        region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 ||
        region.x > map.width - region.width || region.y > map.height - region.height) { return {}; }
    const int scale = image.width / region.width;
    if (scale * region.width != image.width || int64_t{scale} * region.height != image.height) { return {}; }
    const auto local = [&](int cell) -> Point {
        return {cellX(cell, map.width) - region.x, cellY(cell, map.width) - region.y};
    };
    const auto visible = [&](Point p) { return inBounds(p.x, p.y, region.width, region.height); };

    // Улицы, общие участки дорог и развилки получают одну непрерывную обочину.
    // В проекции оставляем место и для светлой колеи, и для тёмных краёв.
    const float projected = std::min(.3f * scale, 1.35f * minRadius);
    const float radius = std::max({.71f, .12f * scale, projected});
    const float outer = std::min(.46f * scale, radius + std::max({.8f, .075f * scale, projected}));
    for (bool casing : {true, false}) {
        if (casing && scale < 4) { continue; }
        // На обзорной карте для обочины нет места. Светлая колея теряется в снегу.
        const auto ink = scale < 4 ? kDistantRoad : casing ? kVerge : kDirt;
        for (const auto& road : world->roads) {
            for (std::size_t i = 1; i < road.cells.size(); ++i) {
                const auto a = local(road.cells[i - 1]), b = local(road.cells[i]);
                // Даже при двух концах за краем диагональ может задеть угол окна.
                if (!inBounds(a.x + 1, a.y + 1, region.width + 2, region.height + 2)) { continue; }
                segment(image, a, b, scale, casing ? outer : radius, ink);
            }
        }
    }

    std::vector<SettlementLabel> labels;
    for (const auto& road : world->roads) {
        for (std::size_t i = 1; i + 1 < road.cells.size(); ++i) {
            if (!world->hydro.isRiver(road.cells[i])) { continue; }
            const auto p = local(road.cells[i]);
            if (!inBounds(p.x + 1, p.y + 1, region.width + 2, region.height + 2)) { continue; }
            const auto a = local(road.cells[i - 1]), b = local(road.cells[i + 1]);
            if (scale >= 4) { bridge(image, p, a.x == b.x, scale); }
            if (!visible(p)) { continue; }
            const SettlementLabel label{p.x + .5f, p.y + .5f, 1.65f, true, a.x == b.x ? 90.f : 0.f};
            if (std::ranges::none_of(labels, [&](auto l) { return l.x == label.x && l.y == label.y; })) {
                labels.push_back(label);
            }
        }
    }
    const int border = std::max(minRadius > 1.f ? 2 : 1, scale / 12);
    for (const auto& village : world->settlements) {
        for (int cell : village.cells) {
            const auto p = local(cell);
            if (visible(p)) { villageCell(image, p, scale, border, village, world->size, cell); }
        }
        const auto center = local(village.center);
        if (visible(center)) {
            labels.push_back({center.x + .5f, center.y + .5f, .9f * std::sqrt(float(village.cells.size())), false});
        }
    }
    return labels;
}

} // namespace genesis
