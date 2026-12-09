#pragma once

#include <array>
#include <vector>

#include "render/camera.hpp"
#include "sdl_ptr.hpp"
#include "visual_types.hpp"

namespace genesis {

    struct VisualMap;

    class ResourceLayer {
    public:
        void loadSymbols(SDL_Renderer* renderer);
        void setMap(const VisualMap& map);
        void drawMap(const Camera& camera, const SDL_FRect& viewport) const;
        void drawLegend(const Camera& camera);

    private:
        struct Kind {
            TexturePtr icon;
            std::vector<SDL_FPoint> centers;
            bool visible = true;
        };
        std::array<Kind, kResourceCount> kinds_{};
    };

} // namespace genesis
