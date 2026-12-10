#include "doctest.h"

#include "genesis/grid.hpp"
#include "render/water_layer.hpp"
#include "genesis/visual_map.hpp"

namespace genesis {

    TEST_CASE("Сохранённая глубина озера задаёт его цвет даже выше уровня моря") {
        VisualMap map;
        map.terrain.spec.width = 3;
        map.terrain.spec.height = 1;
        map.terrain.seaLevel = 0.1f;
        map.terrain.elevation = {0.7f, 0.7f, 0.7f};
        map.terrain.biome = {Biome::Lake, Biome::Lake, Biome::Grassland};
        map.depths = {0.01f, 0.2f, 0.0f};

        const auto image = paintWaterMap(map);
        REQUIRE(image.width == 24);
        REQUIRE(image.height == 8);
        const auto shallow = image.pixels[idx(4, 4, image.width)];
        const auto deep = image.pixels[idx(12, 4, image.width)];
        CHECK(deep[1] < shallow[1]);
        CHECK(deep != image.pixels[idx(20, 4, image.width)]);
    }

    TEST_CASE("При развороте речного отрезка русло сохраняется, а стрелка меняет направление") {
        VisualMap map;
        map.terrain.spec.width = 3;
        map.terrain.spec.height = 1;
        map.terrain.elevation.assign(3, 0.6f);
        map.terrain.biome.assign(3, Biome::Grassland);

        const auto base = paintWaterMap(map);
        auto forward = base;
        auto reverse = base;
        map.rivers = {{0, 1, 1.0f}};
        paintRivers(forward, map, false);
        map.rivers = {{1, 0, 1.0f}};
        paintRivers(reverse, map, false);
        CHECK(forward.pixels == reverse.pixels);
        CHECK(forward.pixels[idx(8, 4, forward.width)] != base.pixels[idx(8, 4, base.width)]);
        CHECK(forward.pixels[idx(20, 4, forward.width)] == base.pixels[idx(20, 4, base.width)]);

        paintRivers(reverse, map, true);
        map.rivers = {{0, 1, 1.0f}};
        paintRivers(forward, map, true);
        CHECK(forward.pixels != reverse.pixels);
    }

} // namespace genesis
