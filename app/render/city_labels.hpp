#pragma once

#include <cstdint>
#include <vector>

#include "render/camera.hpp"

namespace genesis {

    struct VisualMap;

    class CityLabels {
    public:
        void draw(const VisualMap* map, const Camera& camera, const SDL_FRect& viewport, int roadNumber);
        int32_t cellAt(SDL_FPoint screen) const;

    private:
        struct Label {
            int32_t cell;
            SDL_FRect pixels;
        };
        // Для клика нужны именно прямоугольники последнего показанного кадра.
        std::vector<Label> drawn_;
    };

} // namespace genesis
