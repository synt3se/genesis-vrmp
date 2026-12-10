#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "render/camera.hpp"
#include "genesis/road_crossings.hpp"
#include "sdl_ptr.hpp"

namespace genesis {

    struct VisualMap;

    SDL_FRect cityMarkerRect(const Camera& camera, int width, int32_t cell);

    class TransportLayer {
    public:
        void loadCitySymbol(SDL_Renderer* renderer);
        void updateCrossings(SDL_Renderer* renderer, const VisualMap& map);
        void draw(SDL_Renderer* renderer, const VisualMap& map, const Camera& camera,
                  const SDL_FRect& viewport, int roadNumber);
        int32_t cityAt(const VisualMap& map, const Camera& camera, SDL_FPoint point) const;

    private:
        void drawBridges(SDL_Renderer* renderer, const Camera& camera, const SDL_FRect& viewport,
                         int roadNumber, float roadRadius) const;

        TexturePtr city_;
        TexturePtr bridge_;
        std::vector<RoadCrossing> crossings_;
        std::vector<SDL_Vertex> vertices_;  // одна порция геометрии на цвет, буфер живёт между кадрами
    };

} // namespace genesis
