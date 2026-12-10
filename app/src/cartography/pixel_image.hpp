#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace genesis {

    struct PixelImage {
        // Размер в пикселях. При детализации 8×8 карта 100×100 даст изображение 800×800.
        int32_t width = 0;
        int32_t height = 0;

        // Порядок каналов совпадает с SDL_PIXELFORMAT_RGBA32.
        // Строки идут сверху вниз, поэтому весь буфер можно передать в текстуру за один вызов.
        std::vector<std::array<uint8_t, 4>> pixels;
    };

} // namespace genesis