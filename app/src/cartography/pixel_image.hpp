#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace genesis {

using Pixel = std::array<uint8_t, 4>;

inline Pixel mixRgb(Pixel from, Pixel to, float weight) {
    const float t = std::clamp(weight, 0.0f, 1.0f);
    for (int32_t c = 0; c < 3; ++c) {
        from[c] = static_cast<uint8_t>(std::lerp(float(from[c]), float(to[c]), t) + 0.5f);
    }
    return from;
}

struct PixelImage {
    int32_t width = 0;
    int32_t height = 0;
    // Строки RGBA идут сверху вниз, поэтому SDL принимает весь буфер за один вызов.
    std::vector<Pixel> pixels;

    [[nodiscard]] bool valid() const {
        const auto count = int64_t{width} * height;
        return width > 0 && height > 0 && count <= std::numeric_limits<int32_t>::max() &&
               static_cast<std::size_t>(count) == pixels.size();
    }
};

} // namespace genesis
