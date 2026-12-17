#include <array>
#include <cstddef>
#include <cstdint>

#include "doctest.h"

#include "cartography/elevation_map.hpp"
#include "genesis/world.hpp"
#include "map_display.hpp"
#include "visual_map.hpp"

namespace genesis {

TEST_CASE("Слой высот сохраняет порядок клеток и абсолютную шкалу яркости") {
    Snapshot snapshot;
    snapshot.width = 3;
    snapshot.height = 2;
    snapshot.elevation = {0.0f, 0.5f, 1.0f, 0.25f, 0.75f, 0.5f};

    const PixelImage image = paintElevation(VisualMap{snapshot});
    REQUIRE(image.width == 3);
    REQUIRE(image.height == 2);
    REQUIRE(image.pixels.size() == 6);
    constexpr std::array<uint8_t, 6> expected{0, 128, 255, 64, 191, 128};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const std::array<uint8_t, 4> pixel{expected[i], expected[i], expected[i], 255};
        CHECK(image.pixels[i] == pixel);
    }
    snapshot.elevation.assign(6, 0.5f);
    CHECK(paintElevation(VisualMap{snapshot}).pixels[0] == image.pixels[1]);
}

TEST_CASE("Неполное поле высот не даёт частичную карту") {
    Snapshot snapshot;
    snapshot.width = 2;
    snapshot.height = 2;
    snapshot.elevation = {0.5f};
    CHECK(paintElevation(VisualMap{snapshot}).pixels.empty());
}

TEST_CASE("Три слоя шума используют одну шкалу от −1 до +1") {
    World world;
    world.size = {2, 1};
    world.terrain.elevation = {.1f, .8f};
    world.terrain.samples = {
        {.continentalness = -1.f, .erosion = 0.f, .peaksValleys = 1.f},
        {.continentalness = .5f, .erosion = 1.f, .peaksValleys = -.5f}
    };
    const VisualMap map{world};
    const auto check = [&](MapLayer layer, uint8_t left, uint8_t right) {
        const auto image = paintNoiseMap(map, layer);
        REQUIRE(image.pixels.size() == 2);
        CHECK(image.pixels[0] == Pixel{left, left, left, 255});
        CHECK(image.pixels[1] == Pixel{right, right, right, 255});
    };
    check(MapLayer::Continentalness, 0, 191);
    check(MapLayer::Erosion, 128, 255);
    check(MapLayer::PeaksValleys, 255, 64);
}

TEST_CASE("Снимок без полей шума не подменяет их высотами") {
    Snapshot snapshot;
    snapshot.width = snapshot.height = 1;
    snapshot.elevation = {.5f};
    CHECK(paintNoiseMap(VisualMap{snapshot}, MapLayer::Erosion).pixels.empty());
}

} // namespace genesis
