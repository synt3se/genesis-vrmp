#include <array>
#include <cstddef>
#include <cstdint>

#include "doctest.h"

#include "cartography/map_image.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {

TEST_CASE("Раскраска рельефа использует глубину в воде и относительную высоту на суше") {
    Snapshot snapshot;
    snapshot.width = 3;
    snapshot.height = 1;
    snapshot.seaLevel = .5f;
    snapshot.elevation = {0.f, .5f, 1.f};
    snapshot.depths = {.5f, 0.f, 0.f};
    snapshot.water = {WaterKind::Ocean, WaterKind::Lake, WaterKind::Dry};

    MapDisplay display;
    display.style.ambient = 1.f;
    const VisualMap map{snapshot};
    const auto colors = paintMap(map, display);
    REQUIRE(colors.pixels.size() == 3);
    CHECK(colors.pixels[0] == Pixel{22, 54, 104, 255});
    CHECK(colors.pixels[1] == Pixel{104, 178, 204, 255});
    CHECK(colors.pixels[2] == Pixel{246, 246, 246, 255});

    display.threeD = display.wireframe = true;
    CHECK(paintMap(map, display).pixels == colors.pixels);
}

TEST_CASE("При одинаковой поверхности озера глубина дна не меняет освещение берега") {
    Snapshot snapshot;
    snapshot.width = 3;
    snapshot.height = 1;
    snapshot.seaLevel = .25f;
    snapshot.elevation = {.5f, .501f, .501f};
    snapshot.depths = {0.f, 0.f, 0.f};
    snapshot.water = {WaterKind::Lake, WaterKind::Dry, WaterKind::Dry};

    const auto shallow = paintMap(VisualMap{snapshot}, {});
    snapshot.elevation[0] = .125f;
    snapshot.depths[0] = .375f;
    const auto deep = paintMap(VisualMap{snapshot}, {});
    CHECK(shallow.pixels[0] != deep.pixels[0]);
    CHECK(shallow.pixels[1] == deep.pixels[1]);
}

TEST_CASE("Слой высот сохраняет порядок клеток и абсолютную шкалу яркости") {
    Snapshot snapshot;
    snapshot.width = 3;
    snapshot.height = 2;
    snapshot.elevation = {0.0f, 0.5f, 1.0f, 0.25f, 0.75f, 0.5f};

    const PixelImage image = paintMap(VisualMap{snapshot}, {.layer = MapLayer::Elevation});
    REQUIRE(image.width == 3);
    REQUIRE(image.height == 2);
    REQUIRE(image.pixels.size() == 6);
    constexpr std::array<uint8_t, 6> expected{0, 128, 255, 64, 191, 128};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const std::array<uint8_t, 4> pixel{expected[i], expected[i], expected[i], 255};
        CHECK(image.pixels[i] == pixel);
    }
    snapshot.elevation.assign(6, 0.5f);
    CHECK(paintMap(VisualMap{snapshot}, {.layer = MapLayer::Elevation}).pixels[0] == image.pixels[1]);
}

TEST_CASE("Неполное поле высот не даёт частичную карту") {
    Snapshot snapshot;
    snapshot.width = 2;
    snapshot.height = 2;
    snapshot.elevation = {0.5f};
    CHECK(paintMap(VisualMap{snapshot}, {.layer = MapLayer::Elevation}).pixels.empty());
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
        const auto image = paintMap(map, {.layer = layer});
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
    CHECK(paintMap(VisualMap{snapshot}, {.layer = MapLayer::Erosion}).pixels.empty());
}

TEST_CASE("Сохранённая глубина озера задаёт его цвет даже выше уровня моря") {
    Snapshot map;
    map.width = 3;
    map.height = 1;
    map.seaLevel = 0.1f;
    map.elevation = {0.7f, 0.7f, 0.7f};
    map.water = {WaterKind::Lake, WaterKind::Lake, WaterKind::Dry};
    map.depths = {0.01f, 0.2f, 0.0f};

    const auto image = paintMap(VisualMap{map}, {.layer = MapLayer::Water});
    REQUIRE(image.width == 3);
    REQUIRE(image.height == 1);
    CHECK(image.pixels[1][1] < image.pixels[0][1]);
    CHECK(image.pixels[1] != image.pixels[2]);
}

TEST_CASE("Море и озеро разного цвета даже на нулевой глубине") {
    Snapshot map;
    map.width = 3;
    map.height = 1;
    map.elevation.assign(3, 0.f);
    map.water = {WaterKind::Ocean, WaterKind::Lake, WaterKind::Dry};
    const auto image = paintMap(VisualMap{map}, {.layer = MapLayer::Water});
    REQUIRE(image.pixels.size() == 3);
    CHECK(image.pixels[0] != image.pixels[1]);
    CHECK(image.pixels[1] != image.pixels[2]);
}

} // namespace genesis
