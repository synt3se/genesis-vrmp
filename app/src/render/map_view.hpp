#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <optional>

#include "render/camera.hpp"
#include "render/terrain_3d.hpp"
#include "sdl_ptr.hpp"

namespace genesis {

class MapView {
public:
    bool setBackground(SDL_Renderer* renderer, PixelImage image);
    bool prepareView(SDL_Renderer* renderer, const VisualMap& map, const MapDisplay& display);
    void setViewport(const SDL_FRect& area);
    void draw(SDL_Renderer* renderer);
    void drawMinimap(SDL_Renderer* renderer);

    void handleEvent(SDL_Renderer* renderer, const SDL_Event& event);
    void clearHover() { mouse_.reset(); }
    void clearSelection() { selectCell(-1); }
    int32_t hoveredCell() const;
    int32_t selectedCell() const { return selectedCell_; }

private:
    void moveMouse(SDL_FPoint point, SDL_MouseButtonFlags buttons);
    void handleButton(const SDL_MouseButtonEvent& button);
    void zoom(const SDL_MouseWheelEvent& wheel);
    void fit();
    void clampCamera();

    int32_t cellAt(SDL_FPoint point) const;
    void selectCell(int32_t cell);
    void drawCellOutline(SDL_Renderer* renderer, int32_t cell, Pixel color) const;

    PixelImage colors_;
    SDL_FRect viewport_{};
    bool threeD_ = false;

    Camera camera_;
    bool autoFit_ = true;
    TexturePtr texture_;
    TexturePtr minimap_;

    OrbitCamera orbit_;
    TerrainFrame frame_;
    TexturePtr preview_;
    bool frameDirty_ = true;
    bool frameWireframe_ = false;

    // Позиции мыши и область карты измеряются в пикселях рендерера.
    std::optional<SDL_FPoint> mouse_;
    std::optional<SDL_FPoint> press_;
    int32_t selectedCell_ = -1;
};

} // namespace genesis
