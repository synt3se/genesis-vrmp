#include <array>
#include <cstddef>
#include <cstdint>

#include "doctest.h"

#include "cartography/elevation_map.hpp"
#include "genesis/world.hpp"

namespace genesis {

    TEST_CASE("Слой высот сохраняет порядок клеток и абсолютную шкалу яркости") {
        World world;
        world.spec.width = 3;
        world.spec.height = 2;
        world.elevation = {0.0f, 0.5f, 1.0f, 0.25f, 0.75f, 0.5f};

        const PixelImage image = paintElevation(world);
        REQUIRE(image.width == 3);
        REQUIRE(image.height == 2);
        REQUIRE(image.pixels.size() == 6);
        constexpr std::array<uint8_t, 6> expected{0, 128, 255, 64, 191, 128};
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const std::array<uint8_t, 4> pixel{expected[i], expected[i], expected[i], 255};
            CHECK(image.pixels[i] == pixel);
        }
        world.elevation.assign(6, 0.5f);
        CHECK(paintElevation(world).pixels[0] == image.pixels[1]);
    }

    TEST_CASE("Неполное поле высот не даёт частичную карту") {
        World world;
        world.spec.width = 2;
        world.spec.height = 2;
        world.elevation = {0.5f};
        CHECK(paintElevation(world).pixels.empty());
    }

} // namespace genesis
