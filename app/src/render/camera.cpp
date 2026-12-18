#include "render/camera.hpp"

#include <algorithm>
#include <cmath>

#include "genesis/grid.hpp"

namespace genesis {

namespace {

double worldAt(double position, double zoom, float pixel) {
    const double world = position + pixel / zoom;
    // Учитываем точность SDL_FPoint ровно на границе клеток. После дробного
    // зума обратная проекция может дать 63.99999999999999 вместо 64.
    const double edge = std::round(world);
    return static_cast<float>((edge - position) * zoom) == pixel ? edge : world;
}

SDL_FRect project(const Camera& camera, double x, double y, double w, double h) {
    // У соседних участков одна и та же граница. Округляем её до float
    // только после перехода к экранным координатам.
    const auto left = static_cast<float>((x - camera.x) * camera.zoom);
    const auto top = static_cast<float>((y - camera.y) * camera.zoom);
    const auto right = static_cast<float>((x + w - camera.x) * camera.zoom);
    const auto bottom = static_cast<float>((y + h - camera.y) * camera.zoom);
    return {left, top, right - left, bottom - top};
}

// Положение камеры по одной оси при уже выбранном зуме
double clampAxis(double position, double zoom, double mapSize, double areaOffset, double areaSize) {
    const double nearEdge = -areaOffset / zoom;
    const double farEdge = mapSize - (areaOffset + areaSize) / zoom;
    if (farEdge <= nearEdge) { return (nearEdge + farEdge) * .5; }
    return std::clamp(position, nearEdge, farEdge);
}

} // namespace

SDL_Point cellAtScreen(const Camera& camera, SDL_FPoint screen) {
    // Усечение к нулю отнесло бы координаты из (-1, 0) к нулевой клетке.
    return {static_cast<int>(std::floor(worldAt(camera.x, camera.zoom, screen.x))),
            static_cast<int>(std::floor(worldAt(camera.y, camera.zoom, screen.y)))};
}

SDL_Rect visibleCells(const Camera& camera, SDL_FRect viewport) {
    if (viewport.w <= 0 || viewport.h <= 0) { return {}; }
    const auto first = cellAtScreen(camera, {viewport.x, viewport.y});
    const auto right = worldAt(camera.x, camera.zoom, viewport.x + viewport.w);
    const auto bottom = worldAt(camera.y, camera.zoom, viewport.y + viewport.h);
    return {first.x, first.y, static_cast<int>(std::ceil(right) - first.x),
            static_cast<int>(std::ceil(bottom) - first.y)};
}

SDL_FRect cellsToScreen(const Camera& camera, SDL_Rect cells) {
    return project(camera, cells.x, cells.y, cells.w, cells.h);
}

SDL_FPoint screenToWorld(const Camera& camera, SDL_FPoint screen) {
    return {static_cast<float>(worldAt(camera.x, camera.zoom, screen.x)),
            static_cast<float>(worldAt(camera.y, camera.zoom, screen.y))};
}

SDL_FRect worldToScreen(const Camera& camera, SDL_FRect world) {
    return project(camera, world.x, world.y, world.w, world.h);
}

float fitZoom(int32_t mapWidth, int32_t mapHeight, const SDL_FRect& area) {
    const float zoom = std::min(area.w / static_cast<float>(mapWidth), area.h / static_cast<float>(mapHeight));
    return std::clamp(zoom, kMinZoom, kMaxZoom);
}

Camera fitCamera(int32_t mapWidth, int32_t mapHeight, const SDL_FRect& area) {
    Camera camera;
    camera.zoom = fitZoom(mapWidth, mapHeight, area);
    clampToMap(camera, mapWidth, mapHeight, area);
    return camera;
}

void clampToMap(Camera& camera, int32_t mapWidth, int32_t mapHeight, const SDL_FRect& area) {
    camera.zoom = std::clamp(camera.zoom, fitZoom(mapWidth, mapHeight, area), kMaxZoom);
    camera.x = clampAxis(camera.x, camera.zoom, mapWidth, area.x, area.w);
    camera.y = clampAxis(camera.y, camera.zoom, mapHeight, area.y, area.h);
}

void pan(Camera& camera, float dx, float dy) {
    camera.x -= static_cast<double>(dx) / camera.zoom;
    camera.y -= static_cast<double>(dy) / camera.zoom;
}

void zoomAt(Camera& camera, SDL_FPoint screen, float factor) {
    const float zoom = std::clamp(camera.zoom * factor, kMinZoom, kMaxZoom);
    if (zoom == camera.zoom) { return; }
    camera.x = worldAt(camera.x, camera.zoom, screen.x) - static_cast<double>(screen.x) / zoom;
    camera.y = worldAt(camera.y, camera.zoom, screen.y) - static_cast<double>(screen.y) / zoom;
    camera.zoom = zoom;
}

int32_t pickCell(const Camera& camera, SDL_FPoint screen, int32_t mapWidth, int32_t mapHeight) {
    const auto cell = cellAtScreen(camera, screen);
    return inBounds(cell.x, cell.y, mapWidth, mapHeight) ? idx(cell.x, cell.y, mapWidth) : -1;
}

} // namespace genesis
