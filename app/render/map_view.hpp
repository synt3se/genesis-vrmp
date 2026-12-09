#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

#include "render/camera.hpp"
#include "sdl_ptr.hpp"

namespace genesis {

    struct PixelImage;

    class MapView {
    public:
        // Камера измеряет мир в клетках, даже если изображение имеет больше пикселей.
        bool setBackground(SDL_Renderer* renderer, const PixelImage& image, int32_t columns, int32_t rows);

        // Событие в координатах окна, как его присылает SDL
        void handleEvent(SDL_Renderer* renderer, const SDL_Event& event);

        // Курсор ушёл на панель интерфейса
        void clearHover() { mouseInWindow_ = false; }

        // Область окна под карту, в пикселях рендерера. Пока камеру не двигали,
        // карта вписывается в неё заново при каждом изменении
        void setViewport(const SDL_FRect& area);

        void draw(SDL_Renderer* renderer) const;

        int32_t hoveredCell() const;
        int32_t selectedCell() const { return selectedCell_; }
        void clearSelection() { selectedCell_ = -1; }

    private:
        void fit();
        void drawCellOutline(SDL_Renderer* renderer, int32_t cell, SDL_Color color) const;

        int32_t columns_ = 0;
        int32_t rows_ = 0;
        TexturePtr texture_;
        SDL_FRect viewport_{0.0f, 0.0f, 0.0f, 0.0f};
        bool autoFit_ = true;
        Camera camera_;
        SDL_FPoint mouse_{0.0f, 0.0f};  // в координатах рендерера
        bool mouseInWindow_ = false;
        int32_t selectedCell_ = -1;
    };

} // namespace genesis
