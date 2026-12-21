#include <algorithm>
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
    snapshot.water = {WaterKind::Sea, WaterKind::Lake, WaterKind::Dry};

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

TEST_CASE("Фильтры климата накладываются на рельеф, воду и снег только в 2D") {
    World world;
    world.size = {3, 1};
    world.terrain.elevation = {.1f, .425f, 1.f};
    world.terrain.samples = {
        {.temperatureNoise = 1.f, .humidityNoise = -1.f}, {},
        {.temperatureNoise = -1.f, .humidityNoise = 1.f}
    };
    world.terrain.phenomena.resize(3);
    world.terrain.phenomena[2].set(CellPhenomenon::Snow);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    const VisualMap map{world};
    const auto normal = paintMap(map, {});
    REQUIRE(normal.valid());
    for (auto mode : {MapMode::Temperature, MapMode::Humidity}) {
        MapDisplay display{.mode2D = mode};
        const auto image = paintMap(map, display);
        REQUIRE(image.valid());
        const bool temp = mode == MapMode::Temperature;
        const std::array scale{heatmapColor(mode, temp ? 1.f : 0.f), heatmapColor(mode, .5f),
                               heatmapColor(mode, temp ? 0.f : 1.f)};
        REQUIRE(display.climateOpacity > 0.f);
        REQUIRE(display.climateOpacity < 1.f);
        for (std::size_t i = 0; i < scale.size(); ++i) {
            CHECK(image.pixels[i] == mixRgb(normal.pixels[i], scale[i], display.climateOpacity));
        }
        CHECK(mapPadding(display, .3f) == mapPadding({}, .3f));
        display.threeD = true;
        CHECK(paintMap(map, display).pixels == normal.pixels);
        display.threeD = false;
        display.layer = MapLayer::Elevation;
        CHECK(paintMap(map, display).pixels == image.pixels);
        display.climateOpacity = 0.f;
        CHECK(paintMap(map, display).pixels == normal.pixels);
        display.climateOpacity = 1.f;
        const auto opaque = paintMap(map, display);
        REQUIRE(opaque.valid());
        CHECK(std::equal(scale.begin(), scale.end(), opaque.pixels.begin(), opaque.pixels.end()));
    }
}

TEST_CASE("Снег виден на равнине и в горах в обоих видах") {
    World world;
    world.size = {4, 1};
    world.terrain.elevation = {1.f, 1.f, .4f, .4f};
    world.terrain.samples.assign(4, {.temperatureNoise = -.5f});
    world.terrain.phenomena.resize(4);
    world.terrain.phenomena[1].set(CellPhenomenon::Snow);
    world.terrain.phenomena[2].set(CellPhenomenon::Snow);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    for (bool threeD : {false, true}) {
        MapDisplay display{.threeD = threeD};
        display.style.ambient = 1.f;
        const auto colors = paintMap(VisualMap{world}, display);
        REQUIRE(colors.valid());
        CHECK(colors.pixels[0][0] < 190);
        CHECK(colors.pixels[1] == kSnowColor);
        CHECK(colors.pixels[2] == kSnowColor);
        CHECK(colors.pixels[3] != kSnowColor);
    }
}

TEST_CASE("Лёд различим на рельефе и слое воды без изменения высоты дна и климатических шкал") {
    World world;
    world.size = {3, 1};
    world.terrain.elevation = {.3f, .3f, .1f};
    world.terrain.samples.resize(3);
    world.terrain.phenomena.resize(3);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    const VisualMap map{world};
    const MapDisplay heights{.layer = MapLayer::Elevation};
    const MapDisplay climate{.mode2D = MapMode::Temperature, .climateOpacity = 1.f};
    const auto floor = paintMap(map, heights);
    const auto air = paintMap(map, climate);
    world.terrain.phenomena[0].set(CellPhenomenon::Ice);
    world.terrain.phenomena[2].set(CellPhenomenon::Ice);
    CHECK(paintMap(map, heights).pixels == floor.pixels);
    CHECK(paintMap(map, climate).pixels == air.pixels);
    for (auto layer : {MapLayer::Terrain, MapLayer::Water}) {
        for (bool threeD : {false, true}) {
            const auto colors = paintMap(map, {.layer = layer, .threeD = threeD});
            REQUIRE(colors.valid());
            CHECK(colors.pixels[0] == kIceColor);
            CHECK(colors.pixels[1] != kIceColor);
            CHECK(colors.pixels[2][0] < colors.pixels[0][0]);
            CHECK(colors.pixels[2][0] > colors.pixels[1][0]);
        }
    }
}

TEST_CASE("На обычной карте биомы различаются при одной высоте и одинаковом освещении") {
    World world;
    world.size = {4, 1};
    world.terrain.elevation.assign(4, .305f);
    world.terrain.samples = {{}, {.humidityNoise = .2f}, {.temperatureNoise = -.9f, .humidityNoise = .2f},
                             {.temperatureNoise = .8f, .humidityNoise = -.8f}};
    world.water = WaterBodies(world.size, world.terrain.elevation);
    const auto image = paintMap(VisualMap{world}, {});
    REQUIRE(image.valid());
    for (std::size_t i = 0; i < image.pixels.size(); ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            CHECK(image.pixels[i] != image.pixels[j]);
        }
    }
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
    map.water = {WaterKind::Sea, WaterKind::Lake, WaterKind::Dry};
    const auto image = paintMap(VisualMap{map}, {.layer = MapLayer::Water});
    REQUIRE(image.pixels.size() == 3);
    CHECK(image.pixels[0] != image.pixels[1]);
    CHECK(image.pixels[1] != image.pixels[2]);
}

TEST_CASE("Раскраска участка с соседями совпадает с полной картой вплоть до краёв") {
    const auto sample = [](MapRegion area) {
        World world;
        world.size = {area.width, area.height};
        for (int y = area.y; y < area.y + area.height; ++y) {
            for (int x = area.x; x < area.x + area.width; ++x) {
                // Наклонный берег пересекает все четыре стороны участка.
                float height = x >= 24 || y >= 24 ? .4f + .01f * x + .004f * y : .12f;
                if (x == 6 && y == 6) { height = 1.f; } // Тень до (20, 20).
                world.terrain.elevation.push_back(height);
                world.terrain.samples.push_back({x * .025f, y * .025f, (x - y) * .025f});
            }
        }
        world.water = WaterBodies(world.size, world.terrain.elevation);
        return world;
    };
    const auto whole = sample({0, 0, 40, 40});
    for (auto layer : {MapLayer::Terrain, MapLayer::Elevation, MapLayer::Water, MapLayer::Continentalness,
                       MapLayer::Erosion, MapLayer::PeaksValleys}) {
        const MapDisplay display{.layer = layer};
        const auto before = mapPadding(display, *whole.water.level());
        const int after = layer == MapLayer::Terrain ? 1 : 0;
        REQUIRE(before == (layer == MapLayer::Terrain ? 14 : 0));
        const auto part = sample({20 - before, 20 - before, 10 + before + after, 8 + before + after});
        const auto image = paintMap(VisualMap{part}, display, {before, before, 10, 8});
        const auto reference = paintMap(VisualMap{whole}, display);
        REQUIRE(image.width == 10);
        REQUIRE(image.height == 8);
        REQUIRE(image.pixels.size() == 80);
        if (layer == MapLayer::Terrain) {
            CHECK(image.pixels[0][0] < image.pixels[1][0]);
        }
        for (int y = 0; y < image.height; ++y) {
            for (int x = 0; x < image.width; ++x) {
                const auto expected = reference.pixels[idx(x + 20, y + 20, reference.width)];
                CHECK(image.pixels[idx(x, y, image.width)] == expected);
            }
        }
    }
}

TEST_CASE("Область раскраски должна целиком помещаться в карте") {
    Snapshot snapshot;
    snapshot.width = snapshot.height = 2;
    snapshot.elevation.assign(4, .5f);
    const VisualMap map{snapshot};
    CHECK(paintMap(map, {}, {-1, 0, 1, 1}).pixels.empty());
    CHECK(paintMap(map, {}, {0, 0, 0, 1}).pixels.empty());
    CHECK(paintMap(map, {}, {1, 1, 2, 1}).pixels.empty());
    CHECK(paintMap(map, {}, {0, 0, 2, 3}).pixels.empty());
}

} // namespace genesis
