#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace genesis {

    struct World;

    struct ShoreSample {
        int32_t cell = 0;    // Клетка, из которой берём цвет и тень для этого пикселя.
        bool foam = false;
    };

    class Shoreline {
    public:
        static constexpr int kPixelsPerCell = 8;

        explicit Shoreline(const World& world);
        ShoreSample sample(int x, int y) const;  // Координаты пикселя внутри изображения карты.

    private:
        struct Tile {
            bool water = false;
            bool coastal = false;
            std::array<bool, 4> cut{};  // Слева направо, сверху вниз.
        };

        int32_t sourceCell(int x, int y) const;
        bool landAt(int x, int y) const;

        int32_t width_ = 0;
        int32_t height_ = 0;
        std::vector<Tile> tiles_;
    };

} // namespace genesis
