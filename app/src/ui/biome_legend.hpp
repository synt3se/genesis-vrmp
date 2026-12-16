#pragma once

#include <array>
#include <cstdint>

#include "visual_types.hpp"

namespace genesis {

struct PixelImage;
struct VisualMap;

class BiomeLegend {
public:
    void update(const VisualMap& map, const PixelImage& image);
    void draw() const;

private:
    struct Entry {
        uint32_t count = 0;
        std::array<uint64_t, 3> colorSum{};
    };

    std::array<Entry, kBiomeNames.size()> entries_{};
    uint32_t cellCount_ = 0;
};

} // namespace genesis
