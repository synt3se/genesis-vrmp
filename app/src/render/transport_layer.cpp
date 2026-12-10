#include "render/transport_layer.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "genesis/grid.hpp"
#include "genesis/visual_map.hpp"

namespace genesis {
namespace {

constexpr SDL_FColor kRoadEdge{0.25f, 0.16f, 0.12f, 1.0f};
constexpr SDL_FColor kRoadSurface{0.94f, 0.72f, 0.40f, 1.0f};
constexpr SDL_FColor kFocusedSurface{1.0f, 0.86f, 0.39f, 1.0f};

TexturePtr loadSymbol(SDL_Renderer* renderer, const char* file) {
    const char* base = SDL_GetBasePath();
    if (!base) {
        SDL_Log("Cannot locate %s: %s", file, SDL_GetError());
        return {};
    }
    const std::string path = std::string(base) + "assets/map-symbols/" + file;
    const SurfacePtr image(SDL_LoadPNG(path.c_str()));
    TexturePtr texture(image ? SDL_CreateTextureFromSurface(renderer, image.get()) : nullptr);
    if (texture) {
        SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_PIXELART);
    } else {
        SDL_Log("Cannot load %s: %s", path.c_str(), SDL_GetError());
    }
    return texture;
}

SDL_FPoint cellCenter(const Camera& camera, int width, int32_t cell) {
    const auto rect = worldToScreen(camera, {cellX(cell, width) + 0.5f, cellY(cell, width) + 0.5f, 0, 0});
    return {rect.x, rect.y};
}

void appendSegment(std::vector<SDL_Vertex>& out, SDL_FPoint a, SDL_FPoint b, float radius, SDL_FColor color) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float length = std::hypot(dx, dy);
    if (length == 0.0f) { return; }
    const float x = radius * dx / length;
    const float y = radius * dy / length;
    // Выносим торцы на полширины за центр клетки, чтобы на диагональном повороте не было щели.
    const SDL_Vertex p{{a.x - x - y, a.y - y + x}, color, {}};
    const SDL_Vertex q{{a.x - x + y, a.y - y - x}, color, {}};
    const SDL_Vertex r{{b.x + x + y, b.y + y - x}, color, {}};
    const SDL_Vertex s{{b.x + x - y, b.y + y + x}, color, {}};
    out.insert(out.end(), {p, q, r, p, r, s});
}

} // namespace

SDL_FRect cityMarkerRect(const Camera& camera, int width, int32_t cell) {
    const auto center = cellCenter(camera, width, cell);
    // На общем плане знак крупнее клетки. Для клика используем тот же экранный прямоугольник.
    const float size = std::clamp(std::round(camera.zoom * 1.8f), 18.0f, 48.0f);
    return {std::round(center.x - size / 2), std::round(center.y - size / 2), size, size};
}

void TransportLayer::loadCitySymbol(SDL_Renderer* renderer) {
    city_ = loadSymbol(renderer, "city.png");
}

void TransportLayer::updateCrossings(SDL_Renderer* renderer, const VisualMap& map) {
    crossings_ = findRoadCrossings(map);
    if (!bridge_ && !crossings_.empty()) {
        bridge_ = loadSymbol(renderer, "bridge.png");
    }
}

void TransportLayer::drawBridges(SDL_Renderer* renderer, const Camera& camera, const SDL_FRect& viewport,
                                 int roadNumber, float roadRadius) const {
    if (!bridge_) { return; }
    const float length = std::clamp(camera.zoom * 0.9f, 5.0f, 96.0f);
    const float width = std::clamp(2 * roadRadius + 0.1f * camera.zoom, 4.0f, 20.0f);
    for (const auto& bridge : crossings_) {
        if (!bridge.onRoad(roadNumber)) { continue; }
        const auto center = worldToScreen(camera, {bridge.x, bridge.y, 0, 0});
        const SDL_FRect deck{center.x - length / 2, center.y - width / 2, length, width};
        // После поворота настил может задевать край окна, даже если исходный прямоугольник уже снаружи.
        const float reach = (length + width) / 2;
        const SDL_FRect bounds{center.x - reach, center.y - reach, 2 * reach, 2 * reach};
        if (SDL_HasRectIntersectionFloat(&bounds, &viewport)) {
            SDL_RenderTextureRotated(renderer, bridge_.get(), nullptr, &deck, bridge.angle, nullptr, SDL_FLIP_NONE);
        }
    }
}

int32_t TransportLayer::cityAt(const VisualMap& map, const Camera& camera, SDL_FPoint point) const {
    // При перекрытии значков первым выбирается тот, который нарисован поверх остальных.
    for (auto it = map.cities.rbegin(); it != map.cities.rend(); ++it) {
        const auto bounds = cityMarkerRect(camera, map.terrain.spec.width, *it);
        if (SDL_PointInRectFloat(&point, &bounds)) { return *it; }
    }
    return -1;
}

void TransportLayer::draw(SDL_Renderer* renderer, const VisualMap& map, const Camera& camera,
                          const SDL_FRect& viewport, int roadNumber) {
    const int width = map.terrain.spec.width;
    const float outer = std::clamp(camera.zoom * 0.23f, 1.8f, 6.0f);
    const auto drawRoads = [&](float radius, SDL_FColor color) {
        vertices_.clear();
        for (std::size_t i = 0; i < map.roads.size(); ++i) {
            if (roadNumber != 0 && static_cast<int>(i + 1) != roadNumber) { continue; }
            const auto& road = map.roads[i];
            for (std::size_t j = 1; j < road.size(); ++j) {
                const auto a = cellCenter(camera, width, road[j - 1]);
                const auto b = cellCenter(camera, width, road[j]);
                const float pad = 2 * radius;
                const SDL_FRect bounds{std::min(a.x, b.x) - pad, std::min(a.y, b.y) - pad,
                                       std::abs(a.x - b.x) + 2 * pad, std::abs(a.y - b.y) + 2 * pad};
                if (SDL_HasRectIntersectionFloat(&bounds, &viewport)) {
                    appendSegment(vertices_, a, b, radius, color);
                }
            }
        }
        if (!vertices_.empty()) {
            SDL_RenderGeometry(renderer, nullptr, vertices_.data(), static_cast<int>(vertices_.size()), nullptr, 0);
        }
    };
    // Сначала общий тёмный край, затем светлое полотно. На общих участках не видны торцы соседних дорог.
    drawRoads(outer, kRoadEdge);
    drawRoads(outer * 0.53f, roadNumber == 0 ? kRoadSurface : kFocusedSurface);
    drawBridges(renderer, camera, viewport, roadNumber, outer);

    for (const int32_t cell : map.cities) {
        const auto bounds = cityMarkerRect(camera, width, cell);
        if (!SDL_HasRectIntersectionFloat(&bounds, &viewport)) { continue; }
        if (city_) {
            SDL_RenderTexture(renderer, city_.get(), nullptr, &bounds);
        } else {
            SDL_SetRenderDrawColor(renderer, 250, 245, 220, 255);
            SDL_RenderFillRect(renderer, &bounds);
            SDL_SetRenderDrawColor(renderer, 109, 57, 39, 255);
            SDL_RenderRect(renderer, &bounds);
        }
    }
}

} // namespace genesis
