#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <optional>

#include "render/camera.hpp"
#include "render/terrain_3d.hpp"
#include "sdl_ptr.hpp"
#include "terrain_cache.hpp"

namespace genesis {

class MapView {
public:
    bool setBackground(SDL_Renderer* renderer, PixelImage image, const GenerationRequest* request);
    bool prepareView(SDL_Renderer* renderer, const VisualMap& map, const MapDisplay& display);
    VisualMap activeMap(const VisualMap& base) const;
    void setViewport(const SDL_FRect& area);
    void draw(SDL_Renderer* renderer);
    void drawMinimap(SDL_Renderer* renderer, const MapDisplay& display);

    void handleEvent(SDL_Renderer* renderer, const SDL_Event& event);
    void clearHover() { mouse_.reset(); }
    void clearSelection() { selectCell({}); }
    int32_t hoveredCell() const;
    int32_t selectedCell() const;

private:
    void moveMouse(SDL_FPoint point, SDL_MouseButtonFlags buttons);
    void handleButton(const SDL_MouseButtonEvent& button);
    void zoom(const SDL_MouseWheelEvent& wheel);
    void fit();
    void clampCamera(std::optional<SDL_FPoint> anchor = {});

    bool prepareWindow(SDL_Renderer* renderer, const MapDisplay& display);
    std::optional<SDL_Point> cellAt(SDL_FPoint point) const;
    int32_t localIndex(std::optional<SDL_Point> cell) const;
    void selectCell(std::optional<SDL_Point> cell);
    void drawCellOutline(SDL_Renderer* renderer, std::optional<SDL_Point> cell, Pixel color) const;

    PixelImage colors_;
    SDL_FRect viewport_{};
    bool threeD_ = false;

    Camera camera_;
    bool autoFit_ = true;
    TexturePtr texture_;
    TexturePtr minimap_;

    std::optional<TerrainCache> cache_;
    World window_;
    SDL_Rect painted_{};
    PixelImage windowColors_;
    bool repaint_ = false;

    OrbitCamera orbit_;
    TerrainFrame frame_;
    TexturePtr preview_;
    bool frameDirty_ = true;
    bool frameWireframe_ = false;

    // Позиции мыши и область карты измеряются в пикселях рендерера.
    std::optional<SDL_FPoint> mouse_;
    std::optional<SDL_FPoint> press_;
    std::optional<SDL_Point> selected_;
};

} // namespace genesis
