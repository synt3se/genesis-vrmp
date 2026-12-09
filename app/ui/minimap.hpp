#pragma once

#include <cstdint>

#include "render/camera.hpp"
#include "sdl_ptr.hpp"

namespace genesis {

    struct PixelImage;
    struct VisualMap;

    class Minimap {
    public:
        void setBackground(SDL_Renderer* renderer, const PixelImage& image, int32_t columns, int32_t rows);
        bool draw(Camera& camera, const SDL_FRect& viewport, const VisualMap& map) const;

    private:
        TexturePtr texture_;
    };

} // namespace genesis
