#include "cartography/rivers.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

constexpr Pixel kBank{42, 110, 156, 255};
constexpr Pixel kRiver{105, 207, 239, 255};
constexpr Pixel kArrow{19, 51, 74, 255};

struct Point {
    float x, y;
};

struct Stroke {
    Point a, b;
    float radius;
    float endRadius = radius;
    bool iceA = false, iceB = false;
};

// Расстояние до конечного отрезка даёт круглые стыки, в том числе у притоков.
template<class Paint>
void stroke(const Stroke& line, int width, int height, Paint paint) {
    const auto a = line.a, b = line.b;
    const float radius = line.radius;
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float lengthSquared = dx * dx + dy * dy;
    if (lengthSquared <= 0.f) { return; }
    const int left = std::max(0, int(std::floor(std::min(a.x, b.x) - radius)));
    const int right = std::min(width, int(std::ceil(std::max(a.x, b.x) + radius)));
    const int top = std::max(0, int(std::floor(std::min(a.y, b.y) - radius)));
    const int bottom = std::min(height, int(std::ceil(std::max(a.y, b.y) + radius)));
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            const float px = x + .5f - a.x, py = y + .5f - a.y;
            const float t = std::clamp((px * dx + py * dy) / lengthSquared, 0.f, 1.f);
            const float ex = px - t * dx, ey = py - t * dy;
            const float r = std::lerp(radius, line.endRadius, t);
            if (ex * ex + ey * ey <= r * r) { paint(x, y, t); }
        }
    }
}

} // namespace

void paintRivers(PixelImage& image, const VisualMap& map, const MapDisplay& display, MapRegion region,
                 float minRadius) {
    const auto layer = display.activeLayer();
    if ((layer != MapLayer::Terrain && layer != MapLayer::Water) || map.rivers.empty() ||
        !map.hasElevation() || !image.valid() ||
        region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 ||
        region.x > map.width - region.width || region.y > map.height - region.height) { return; }
    const int scale = image.width / region.width;
    if (scale * region.width != image.width || int64_t{scale} * region.height != image.height) { return; }
    const auto* world = map.generatedWorld();
    const auto mode = display.activeMode();
    const bool tint = mode != MapMode::Normal && display.climateOpacity > 0.f;
    if (tint && (display.climateOpacity >= 1.f || !world || !map.level ||
                 world->terrain.samples.size() != map.elevation.size())) { return; }

    const auto center = [&](int cell) -> Point {
        return {(cellX(cell, map.width) - region.x + .5f) * scale,
                (cellY(cell, map.width) - region.y + .5f) * scale};
    };
    const auto draw = [&](Stroke line, Pixel ink) {
        stroke(line, image.width, image.height, [&](int x, int y, float t) {
            auto& out = image.pixels[idx(x, y, image.width)];
            out = (t < .5f ? line.iceA : line.iceB) ? kIceColor : ink;
            if (tint) {
                const int cell = idx(region.x + x / scale, region.y + y / scale, map.width);
                out = mixRgb(out, climateColor(mode, world->climateAt(cell)), display.climateOpacity);
            }
        });
    };

    // Сначала берега всей сети, затем вода. На слиянии тёмная кромка
    // одного отрезка не должна пересекать светлую середину другого.
    std::vector<Stroke> channels;
    const int64_t cells = int64_t{map.width} * map.height;
    for (const auto& river : map.rivers) {
        if (river.from < 0 || river.from >= cells || river.to < -1 || river.to >= cells ||
            !std::isfinite(river.width)) { continue; }
        Point a = center(river.from);
        // Отрезок идёт до соседней клетки. Дальние русла в запасе окна можно пропустить.
        if (a.x < -scale || a.y < -scale || a.x - image.width > scale || a.y - image.height > scale) { continue; }
        Point b = a;
        if (river.to >= 0) {
            b = center(river.to);
            // В 3D отрезок обрежется по берегу на сетке треугольников.
            if (!display.threeD && map.level && map.isWater(river.to)) {
                b = {(a.x + b.x) * .5f, (a.y + b.y) * .5f};
            }
        } else {
            const int x = cellX(river.from, map.width), y = cellY(river.from, map.width);
            if (x == 0 || x == map.width - 1) { b.x += (x == 0 ? -.5f : .5f) * scale; }
            else if (y == 0 || y == map.height - 1) { b.y += (y == 0 ? -.5f : .5f) * scale; }
            else { continue; }
        }
        const float width = std::clamp(river.width, .5f, 3.4f);
        const bool stream = world && width < 1.f && scale >= 6;
        const float radius = std::max(minRadius, stream ? .55f * scale / 8.f :
                                      std::max(.71f, (.5f + width * .55f) * scale / 8.f));
        if (radius < .71f) {
            // Однопиксельный ручей ведём по центрам пикселей даже на чётной сетке.
            a = {std::floor(a.x) + .5f, std::floor(a.y) + .5f};
            b = {std::floor(b.x) + .5f, std::floor(b.y) + .5f};
        }
        // В бессточной впадине русло и берега сходятся к одной видимой точке.
        const bool sink = world && river.to >= 0 && world->hydro.isInlandSink(river.to);
        const auto channel = [&](float r) {
            return Stroke{a, b, r, sink ? std::min(r, std::max(.71f, minRadius)) : r};
        };
        if (!stream && scale >= 6) { draw(channel(radius + scale * .07f), kBank); }
        auto water = channel(radius);
        if (world) {
            // Лёд меняет цвет только русла. До берега действует температура последней клетки реки.
            water.iceA = world->hasIce(river.from);
            water.iceB = world->hydro.isRiver(river.to) ? world->hasIce(river.to) : water.iceA;
        }
        channels.push_back(water);
    }
    for (const auto& channel : channels) { draw(channel, kRiver); }

    if (layer != MapLayer::Water || !display.flowArrows || scale < 6) { return; }
    for (const auto& channel : channels) {
        const auto a = channel.a, b = channel.b;
        const float dx = b.x - a.x, dy = b.y - a.y;
        const Point tip{a.x + .75f * dx, a.y + .75f * dy};
        const Point base{a.x + .4f * dx, a.y + .4f * dy};
        const float radius = std::max(.65f, .08f * scale);
        draw({{base.x - .18f * dy, base.y + .18f * dx}, tip, radius}, kArrow);
        draw({{base.x + .18f * dy, base.y - .18f * dx}, tip, radius}, kArrow);
    }
}

} // namespace genesis
