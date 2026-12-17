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
    map.water = {WaterKind::Lake, WaterKind::Lake, WaterKind::Dry};
    map.depths = {0.01f, 0.2f, 0.0f};

    const auto image = paintWaterMap(VisualMap{map});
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
    const auto image = paintWaterMap(VisualMap{map});
    REQUIRE(image.pixels.size() == 3);
    CHECK(image.pixels[0] != image.pixels[1]);
    CHECK(image.pixels[1] != image.pixels[2]);
}

} // namespace genesis
