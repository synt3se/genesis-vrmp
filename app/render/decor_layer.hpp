#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <vector>

#include "sdl_ptr.hpp"

namespace genesis {

    struct VisualMap;

    class DecorLayer {
    public:
        bool available() const { return layer_ != nullptr; }
        void rebuild(SDL_Renderer* renderer, const VisualMap& map);
        void draw(SDL_Renderer* renderer, const SDL_FRect& mapBounds) const;

    private:
        struct Stamp {
            std::size_t sheet;
            SDL_FRect source;
            SDL_FRect target;  // Координаты в пикселях обзорного слоя.
        };

        std::array<SurfacePtr, 6> sheets_;
        std::array<TexturePtr, 6> textures_;
        std::vector<Stamp> stamps_;
        bool loaded_ = false;
        TexturePtr layer_;
    };

} // namespace genesis
