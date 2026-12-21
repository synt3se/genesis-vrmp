#include "render/terrain_3d.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "cartography/rivers.hpp"
#include "cartography/terrain_assets.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

struct Vertex {
    float x, y, depth, z;
    float tx, ty;
    Pixel color;
    int32_t cell;
    bool water;
    bool riverDiagonal = false;
};

float edge(const Vertex& a, const Vertex& b, float x, float y) {
    return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
}

void triangle(TerrainFrame& frame, std::vector<float>& depth, const Vertex& a,
              const Vertex& b, const Vertex& c, bool wireframe,
              const VisualMap& map, MapRegion region, int texels, const PixelImage* ground, const PixelImage* overlay) {
    const float area = edge(a, b, c.x, c.y);
    if (std::abs(area) < 0.0001f) { return; }
    const int width = frame.image.width;
    const int left = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))));
    const int right = std::min(width, int(std::ceil(std::max({a.x, b.x, c.x}))));
    const int top = std::max(0, int(std::floor(std::min({a.y, b.y, c.y}))));
    const int bottom = std::min(frame.image.height, int(std::ceil(std::max({a.y, b.y, c.y}))));
    if (left >= right || top >= bottom) { return; }

    const float inv = 1.0f / area;
    // Convert half a screen pixel to barycentric units along each edge.
    const auto line = [&](const Vertex& p, const Vertex& q) {
        return wireframe ? 0.45f * std::hypot(p.x - q.x, p.y - q.y) * std::abs(inv) : 0.0f;
    };
    const float wa = line(b, c), wb = line(c, a), wc = line(a, b);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            const float u = edge(b, c, x + .5f, y + .5f) * inv;
            const float v = edge(c, a, x + .5f, y + .5f) * inv;
            const float w = 1.0f - u - v;
            if (std::min({u, v, w}) < -0.00001f) { continue; }
            const int i = idx(x, y, width);
            const float z = u * a.depth + v * b.depth + w * c.depth;
            if (z <= depth[i]) { continue; }
            depth[i] = z;
            const auto& nearest = u >= v && u >= w ? a : v >= w ? b : c;
            frame.cells[i] = nearest.cell;
            auto& pixel = frame.image.pixels[i];
            const float shade = wireframe && (u < wa || v < wb || w < wc) ? .55f : 1.f;
            Pixel ink{}, detail{};
            if (ground || overlay) {
                int tx = std::clamp(int(u * a.tx + v * b.tx + w * c.tx), 0, region.width * texels - 1);
                int ty = std::clamp(int(u * a.ty + v * b.ty + w * c.ty), 0, region.height * texels - 1);
                if (overlay) {
                    if (!nearest.water) { detail = overlay->pixels[idx(tx, ty, overlay->width)]; }
                    // При перекрытии хребтом сбрасываем и маску более далёкой поверхности.
                    frame.overlayPixels[i] = detail[3] != 0;
                }
                // Берег на сетке треугольников срезает углы квадратных клеток.
                // Не переносим воду на сушу и наоборот.
                const int sample = idx(region.x + tx / texels, region.y + ty / texels, map.width);
                if (ground && map.isWater(sample) != nearest.water) {
                    const int left = (cellX(nearest.cell, map.width) - region.x) * texels;
                    const int top = (cellY(nearest.cell, map.width) - region.y) * texels;
                    tx = std::clamp(tx, left, left + texels - 1);
                    ty = std::clamp(ty, top, top + texels - 1);
                }
                if (ground) { ink = ground->pixels[idx(tx, ty, ground->width)]; }
            }
            for (int k = 0; k < 3; ++k) {
                float value = ground ? ink[k] : u * a.color[k] + v * b.color[k] + w * c.color[k];
                if (detail[3]) { value += (detail[k] - value) * (detail[3] / 255.f); }
                pixel[k] = static_cast<uint8_t>(value * shade + .5f);
            }
            pixel[3] = 255;
        }
    }
}

} // namespace

void OrbitCamera::rotate(float dx, float dy) {
    yaw = std::remainder(yaw + dx * .008f, 2 * std::numbers::pi_v<float>);
    pitch = std::clamp(pitch + dy * .008f, .08f, std::numbers::pi_v<float> / 2);
}

void OrbitCamera::zoomAt(float x, float y, float steps) {
    // x and y are relative to the viewport center.
    const float next = std::clamp(zoom * std::pow(1.15f, steps), .25f, 24.f);
    offsetX = x + (offsetX - x) * next / zoom;
    offsetY = y + (offsetY - y) * next / zoom;
    zoom = next;
}

int32_t TerrainFrame::pick(int x, int y) const {
    return inBounds(x, y, image.width, image.height) ? cells[idx(x, y, image.width)] : -1;
}

int terrainScale3D(MapRegion region) {
    // При отдалении не выделяем два изображения по 16384 × 16384 пикселей.
    int scale = kGroundScale;
    const int side = std::max(region.width, region.height);
    while (scale > 1 && side > 3072 / scale) { scale /= 2; }
    return scale;
}

TerrainFrame renderTerrain3D(const VisualMap& map, const PixelImage& colors, const MapDisplay& display,
                             const OrbitCamera& camera, int width, int height, const PixelImage* ground,
                             MapRegion region) {
    if (!region.width && !region.height) { region = {0, 0, map.width, map.height}; }
    if (!map.hasElevation() || width <= 0 || height <= 0 || !colors.valid() ||
        region.width != colors.width || region.height != colors.height ||
        region.x < 0 || region.y < 0 || region.x > map.width - region.width || region.y > map.height - region.height) {
        return {};
    }
    const int texels = terrainScale3D(region);
    if (display.layer != MapLayer::Terrain || !ground || !ground->valid() ||
        ground->width != int64_t{region.width} * texels || ground->height != int64_t{region.height} * texels) {
        ground = nullptr;
    }
    const auto count = static_cast<std::size_t>(width) * height;
    TerrainFrame frame{{width, height, std::vector<Pixel>(count)}, std::vector<int32_t>(count, -1), {}, {}};
    std::vector<float> depth(count, -std::numeric_limits<float>::infinity());

    const float cy = std::cos(camera.yaw), sy = std::sin(camera.yaw);
    const float cp = std::cos(camera.pitch), sp = std::sin(camera.pitch);
    const float vertical = display.style.reliefExaggeration;
    // Fit the whole height range, independent of the current seed or water level.
    const float extentX = std::abs(cy) * region.width + std::abs(sy) * region.height;
    const float extentY = (std::abs(sy) * region.width + std::abs(cy) * region.height) * sp + vertical * cp;
    const float scale = .94f * camera.zoom * std::min(width / extentX, height / extentY);
    const float centerX = width * .5f + camera.offsetX;
    const float centerY = height * .5f + camera.offsetY;
    const bool showWater = display.layer == MapLayer::Terrain || display.layer == MapLayer::Water;

    // Прозрачная маска использует те же координаты, что и текстура грунта,
    // в том числе при просмотре снимка без атласа и в режиме «Водоёмы».
    PixelImage overlay;
    std::vector<SettlementLabel> labels;
    const auto* world = map.generatedWorld();
    const bool settlements = world && display.showSettlements() && (!world->settlements.empty() || !world->roads.empty());
    if (((showWater && !map.rivers.empty()) || settlements) &&
        colors.pixels.size() <= std::numeric_limits<int32_t>::max() / (texels * texels)) {
        overlay.width = region.width * texels;
        overlay.height = region.height * texels;
        overlay.pixels.resize(overlay.width * overlay.height);
        auto view = display;
        view.threeD = true;
        // Сохраняем хотя бы один экранный пиксель на пологом участке,
        // но не расширяем русло на всю клетку при почти горизонтальном взгляде.
        const float radius = std::min(.35f * texels, .5f * texels / (scale * sp));
        paintRivers(overlay, map, view, region, radius);
        if (settlements) { labels = paintSettlements(overlay, map, view, region, radius); }
        frame.overlayPixels.resize(count);
    }

    // Duplicate the outermost samples at the boundary to cover the full cell footprint.
    const int stride = region.width + 2;
    std::vector<Vertex> vertices;
    vertices.reserve(stride * (region.height + 2));
    for (int row = -1; row <= region.height; ++row) {
        for (int col = -1; col <= region.width; ++col) {
            const int u = std::clamp(col, 0, region.width - 1);
            const int v = std::clamp(row, 0, region.height - 1);
            const int cell = idx(region.x + u, region.y + v, map.width);
            const float x = std::clamp(col + .5f, 0.f, float(region.width)) - region.width * .5f;
            const float y = std::clamp(row + .5f, 0.f, float(region.height)) - region.height * .5f;
            const bool wet = showWater && map.isWater(cell);
            const float surface = map.elevation[cell] + (wet ? map.waterDepthAt(cell) : 0.f);
            const float z = (surface - .5f) * vertical;
            const float forward = sy * x + cy * y;
            vertices.push_back({centerX + scale * (cy * x - sy * y),
                                centerY + scale * (sp * forward - cp * z),
                                cp * forward + sp * z, z,
                                (x + region.width * .5f) * texels, (y + region.height * .5f) * texels,
                                colors.pixels[idx(u, v, region.width)], cell, wet});
        }
    }

    // У русла между северо-западной и юго-восточной вершинами отрезок
    // должен лежать на ребре сетки. Иначе в середине он поднимется до
    // высоты двух соседних берегов. Устье разрезаем тем же способом.
    if (showWater && map.generatedWorld()) {
        for (const auto& river : map.rivers) {
            const auto [nw, se] = std::minmax(river.from, river.to);
            if (nw < 0 || se >= map.width * map.height || se - nw != map.width + 1) { continue; }
            const int x = cellX(nw, map.width) - region.x;
            const int y = cellY(nw, map.width) - region.y;
            if (inBounds(x, y, region.width - 1, region.height - 1)) {
                vertices[idx(x + 1, y + 1, stride)].riverDiagonal = true;
            }
        }
    }

    // Split a coastal triangle at the boundaries between wet and dry cells.
    // The two sides share positions at water level but keep their own colors and IDs.
    const auto shore = [&](const Vertex& a, const Vertex& b) {
        const float dz = (a.water ? a.z - b.z : b.z - a.z) * .5f;
        Vertex result = a;
        result.x = (a.x + b.x) * .5f;
        result.y = (a.y + b.y) * .5f - scale * cp * dz;
        result.tx = (a.tx + b.tx) * .5f;
        result.ty = (a.ty + b.ty) * .5f;
        result.depth = (a.depth + b.depth) * .5f + sp * dz;
        return result;
    };
    const auto fill = [&](const Vertex& a, const Vertex& b, const Vertex& c) {
        triangle(frame, depth, a, b, c, display.wireframe, map, region, texels, ground,
                 overlay.pixels.empty() ? nullptr : &overlay);
    };
    const auto split = [&](const Vertex& lone, const Vertex& b, const Vertex& c) {
        fill(lone, shore(lone, b), shore(lone, c));
        const auto p = shore(b, lone), q = shore(c, lone);
        fill(b, c, p);
        fill(p, c, q);
    };
    const auto face = [&](const Vertex& a, const Vertex& b, const Vertex& c) {
        if (a.water == b.water && b.water == c.water) { fill(a, b, c); }
        else if (a.water == b.water) { split(c, a, b); }
        else if (a.water == c.water) { split(b, c, a); }
        else { split(a, b, c); }
    };
    for (int y = 0; y <= region.height; ++y) {
        for (int x = 0; x <= region.width; ++x) {
            const auto* v = &vertices[idx(x, y, stride)];
            // Diagonally touching lakes are separate in the model.
            if (v[0].riverDiagonal || (v[1].water && v[stride].water && !v[0].water && !v[stride + 1].water)) {
                face(v[0], v[1], v[stride + 1]);
                face(v[0], v[stride + 1], v[stride]);
            } else {
                face(v[0], v[1], v[stride]);
                face(v[1], v[stride + 1], v[stride]);
            }
        }
    }
    // Проверяем видимость опорной вершины после отрисовки всех склонов.
    for (auto label : labels) {
        const auto center = idx(int(label.x) + 1, int(label.y) + 1, stride);
        const auto& anchor = vertices[center];
        if (frame.pick(int(std::floor(anchor.x)), int(std::floor(anchor.y))) != anchor.cell) { continue; }
        label.x = anchor.x;
        label.y = anchor.y;
        if (label.bridge) {
            // Направление и длина настила зависят от проекции двух берегов.
            const int step = label.angle == 90.f ? stride : 1;
            const auto& a = vertices[center - step];
            const auto& b = vertices[center + step];
            label.angle = std::atan2(b.y - a.y, b.x - a.x) * 180.f / std::numbers::pi_v<float>;
            label.width *= .5f * std::hypot(b.x - a.x, b.y - a.y);
        } else {
            label.width *= scale * std::sqrt(sp);
        }
        frame.settlementLabels.push_back(label);
    }
    return frame;
}

} // namespace genesis
