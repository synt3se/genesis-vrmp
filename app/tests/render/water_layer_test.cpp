#include "doctest.h"

#include "genesis/world.hpp"
#include "render/water_layer.hpp"
#include "visual_map.hpp"

namespace genesis {

TEST_CASE("Сохранённая глубина озера задаёт его цвет даже выше уровня моря") {
    Snapshot map;
    map.width = 3;
    map.height = 1;
    map.seaLevel = 0.1f;
    map.elevation = {0.7f, 0.7f, 0.7f};
    map.biome = {Biome::Lake, Biome::Lake, Biome::Grassland};
    map.depths = {0.01f, 0.2f, 0.0f};

    const auto image = paintWaterMap(VisualMap{map});
    REQUIRE(image.width == 24);
    REQUIRE(image.height == 8);
    const auto shallow = image.pixels[idx(4, 4, image.width)];
    const auto deep = image.pixels[idx(12, 4, image.width)];
    CHECK(deep[1] < shallow[1]);
    CHECK(deep != image.pixels[idx(20, 4, image.width)]);
}

TEST_CASE("При развороте речного отрезка русло сохраняется, а стрелка меняет направление") {
    Snapshot map;
    map.width = 3;
    map.height = 1;
    map.elevation.assign(3, 0.6f);
    map.biome.assign(3, Biome::Grassland);

    const auto base = paintWaterMap(VisualMap{map});
    auto forward = base;
    auto reverse = base;
    map.rivers = {{0, 1, 1.0f}};
    paintRivers(forward, VisualMap{map}, false);
    map.rivers = {{1, 0, 1.0f}};
    paintRivers(reverse, VisualMap{map}, false);
    CHECK(forward.pixels == reverse.pixels);
    CHECK(forward.pixels[idx(8, 4, forward.width)] != base.pixels[idx(8, 4, base.width)]);
    CHECK(forward.pixels[idx(20, 4, forward.width)] == base.pixels[idx(20, 4, base.width)]);

    paintRivers(reverse, VisualMap{map}, true);
    map.rivers = {{0, 1, 1.0f}};
    paintRivers(forward, VisualMap{map}, true);
    CHECK(forward.pixels != reverse.pixels);
}

TEST_CASE("Река на границе доходит до края изображения") {
    World world;
    world.size = {3, 3};
    world.terrain.elevation.assign(9, .5f);
    world.hydro.rivers.push_back({1, -1, 1.0f});
    PixelImage image{24, 24, std::vector<Pixel>(24 * 24)};
    const auto original = image.pixels[12];
    paintRivers(image, VisualMap{world}, true);
    CHECK(image.pixels[12] != original);
    CHECK(image.pixels[idx(12, 12, 24)] == original);
}

TEST_CASE("На карте с шагом восемь пикселей ручей уже основного русла") {
    World world;
    world.size = {3, 1};
    world.hydro.rivers = {{0, 1, .5f}, {1, 2, 1.5f}};
    PixelImage image{24, 8, std::vector<Pixel>(24 * 8)};
    const auto background = image.pixels.front();
    paintRivers(image, VisualMap{world}, false);
    const auto thickness = [&](int32_t x) {
        int32_t count = 0;
        for (int32_t y = 0; y < image.height; ++y) {
            count += image.pixels[idx(x, y, image.width)] != background;
        }
        return count;
    };
    CHECK(thickness(8) == 1);
    CHECK(thickness(16) > 1);
}

} // namespace genesis
