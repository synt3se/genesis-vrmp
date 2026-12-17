#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

#include "render/camera.hpp"
#include "render/terrain_3d.hpp"
#include "sdl_ptr.hpp"
#include "ui/minimap.hpp"

namespace genesis {

    class MapView {
    public:
        bool setBackground(SDL_Renderer* renderer, PixelImage image);
        bool prepareView(SDL_Renderer* renderer, const VisualMap& map, const MapDisplay& display);

        // Событие в координатах окна, как его присылает SDL
        void handleEvent(SDL_Renderer* renderer, const SDL_Event& event);

        // Курсор ушёл на панель интерфейса
        void clearHover() { mouseInWindow_ = false; }

        // Область окна под карту, в пикселях рендерера. Пока камеру не двигали,
        // карта вписывается в неё заново при каждом изменении
        void setViewport(const SDL_FRect& area);

        void draw(SDL_Renderer* renderer);
        void drawMinimap(const VisualMap& map);

        int32_t hoveredCell() const;
        int32_t selectedCell() const { return selectedCell_; }
        void clearSelection() { selectedCell_ = -1; dirty_ = true; }

    private:
        void fit();
        int32_t cellAt(SDL_FPoint point) const;
        void drawCellOutline(SDL_Renderer* renderer, int32_t cell, SDL_Color color) const;

        int32_t columns_ = 0;
        int32_t rows_ = 0;
        TexturePtr texture_;
        Minimap minimap_;
        SDL_FRect viewport_{0.0f, 0.0f, 0.0f, 0.0f};
        bool autoFit_ = true;
        Camera camera_;
        PixelImage colors_;
        OrbitCamera orbit_;
        TerrainFrame frame_;
        TexturePtr preview_;
        bool threeD_ = false;
        bool dirty_ = true;
        bool wireframe_ = false;
        bool leftDown_ = false;
        SDL_FPoint press_{};
        SDL_FPoint mouse_{0.0f, 0.0f};  // в координатах рендерера
        bool mouseInWindow_ = false;
        int32_t selectedCell_ = -1;
    };

} // namespace genesis
