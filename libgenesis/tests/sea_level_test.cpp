#include <cmath>
#include <vector>

#include "doctest.h"

#include "generated_world.hpp"
#include "genesis/grid.hpp"
#include "genesis/sea_level.hpp"
#include "genesis/water_bodies.hpp"

namespace genesis {

TEST_CASE("Порог воды задаёт береговой узел сплайна, включая равенство") {
    const float lower = std::nextafter(kCoastHeight, 0.f);
    const float higher = std::nextafter(kCoastHeight, 1.f);
    const float heights[] = {lower, kCoastHeight, higher};
    const WaterBodies water({3, 1}, heights);
    REQUIRE(water.level() == kCoastHeight);
    CHECK(water.at(0) == WaterKind::Ocean);
    CHECK(water.at(1) == WaterKind::Ocean);
    CHECK(water.at(2) == WaterKind::Dry);
}

TEST_CASE("Уровень моря одинаков на полностью сухой и полностью затопленной карте") {
    constexpr GridSize size{2, 2};
    constexpr float land[] = {.9f, .8f, .7f, .6f};
    constexpr float bottom[] = {.1f, 0.f, .2f, .1f};
    const WaterBodies dry(size, land);
    const WaterBodies wet(size, bottom);
    REQUIRE(dry.level() == kCoastHeight);
    REQUIRE(wet.level() == kCoastHeight);
    for (int32_t cell = 0; cell < size.area(); ++cell) {
        CHECK(dry.at(cell) == WaterKind::Dry);
        CHECK(wet.at(cell) == WaterKind::Ocean);
    }
}

TEST_CASE("Диагональ не соединяет озеро с морем, затопленный пролив соединяет") {
    constexpr GridSize size{5, 4};
    float heights[] = {
        1, 0, 1,    1, 1,
        1, 0, 0.5f, 1, 1,
        1, 1, 0,    0, 1,
        1, 1, 1,    1, 1
    };
    const WaterBodies isolated(size, heights);
    CHECK(isolated.at(idx(1, 1, 5)) == WaterKind::Ocean);
    CHECK(isolated.at(idx(2, 1, 5)) == WaterKind::Dry);
    CHECK(isolated.at(idx(2, 2, 5)) == WaterKind::Lake);
    CHECK(isolated.at(idx(3, 2, 5)) == WaterKind::Lake);

    heights[idx(2, 1, 5)] = kCoastHeight;
    const WaterBodies connected(size, heights);
    CHECK(connected.at(idx(2, 1, 5)) == WaterKind::Ocean);
    CHECK(connected.at(idx(3, 2, 5)) == WaterKind::Ocean);
}

TEST_CASE("В бескрайнем мире море определяется шириной или высотой связного водоёма") {
    constexpr GridSize size{8, 5};
    constexpr float heights[] = {
        0, 0, 1, 1, 1, 1, 1, 1,
        0, 0, 1, 1, 1, 1, 0, 1,
        1, 1, 0, kCoastHeight, 0, 1, 0, 1,
        1, 1, 1, 1, 1, 1, 0, 1,
        1, 1, 1, 1, 1, 1, 1, 1,
    };
    const WaterBodies finite(size, heights);
    const WaterBodies region(size, heights, {}, 3);
    CHECK(finite.oceanSpan() == 0);
    CHECK(region.oceanSpan() == 3);
    // Угловой водоём 2 × 2 касается полосы 3 × 1 только по диагонали.
    CHECK(finite.at(0) == WaterKind::Ocean);
    CHECK(region.at(0) == WaterKind::Lake);
    CHECK(region.at(idx(1, 1, size.width)) == WaterKind::Lake);
    CHECK(region.at(idx(2, 1, size.width)) == WaterKind::Dry);
    for (int i = 0; i < 3; ++i) {
        for (auto cell : {idx(i + 2, 2, size.width), idx(6, i + 1, size.width)}) {
            CHECK(finite.at(cell) == WaterKind::Lake);
            CHECK(region.at(cell) == WaterKind::Ocean);
        }
    }
}

TEST_CASE("При сдвиге окна с запасом типы воды в общей видимой части сохраняются") {
    constexpr int32_t span = 128;
    constexpr GridSize size{2 * span + 96, 3};
    const auto window = [&](int32_t origin) {
        std::vector<float> heights(size.area(), 1.f);
        for (int32_t x = 0; x < size.width; ++x) {
            const auto wx = x + origin;
            // Первое море на одном окне касается края. Ширина озера ровно на клетку меньше порога.
            if ((wx >= -128 && wx <= 8) || (wx >= 10 && wx <= 136)) {
                heights[idx(x, 1, size.width)] = 0.f;
            }
        }
        return WaterBodies(size, heights, {}, span);
    };
    const auto west = window(-192);
    const auto east = window(-128);
    for (int x = 0; x < 32; ++x) {
        const auto kind = west.at(idx(x + 192, 1, size.width));
        CHECK(kind == east.at(idx(x + 128, 1, size.width)));
        CHECK(kind == (x <= 8 ? WaterKind::Ocean : x == 9 ? WaterKind::Dry : WaterKind::Lake));
    }
}

TEST_CASE("Из двух соседних озер выбирается левое, за границей карты соседей нет") {
    constexpr GridSize size{5, 3};
    constexpr float heights[] = {
        1, 1, 1, 1, 0,
        1, 0, 1, 0, 1,
        1, 1, 1, 1, 1
    };
    const WaterBodies water(size, heights);
    CHECK(water.neighbor(idx(2, 1, size.width), WaterKind::Lake) == idx(1, 1, size.width));
    CHECK(water.neighbor(idx(0, 1, size.width), WaterKind::Ocean) == -1);
    CHECK(water.neighbor(idx(3, 0, size.width), WaterKind::Ocean) == idx(4, 0, size.width));
}

TEST_CASE("Глубина моря и озера измеряется от общей поверхности, на суше равна нулю") {
    World world;
    world.size = {4, 3};
    world.terrain.elevation = {
        .1f, kCoastHeight, 1, 1,
        1,   1,           .2f, 1,
        1,   1,            1, 1
    };
    world.water = WaterBodies(world.size, world.terrain.elevation);
    CHECK(world.isOcean(0));
    CHECK(world.waterDepthAt(0) == kCoastHeight - .1f);
    CHECK(world.isWater(1));
    CHECK(world.waterDepthAt(1) == 0.f);
    CHECK_FALSE(world.isWater(2));
    CHECK(world.waterDepthAt(2) == 0.f);
    CHECK(world.water.at(6) == WaterKind::Lake);
    CHECK(world.waterDepthAt(6) == kCoastHeight - .2f);
}

TEST_CASE("У сгенерированной карты граница воды совпадает с берегом сплайна") {
    WorldSpec spec;
    auto& s = spec.terrain.splines;
    SUBCASE("Исходный берег") {
        REQUIRE(s.coastContinentalness() == kCoastContinentalness);
        REQUIRE(s.coastHeight() == kCoastHeight);
    }
    SUBCASE("Берег перемещён по обеим осям") {
        s.continentalness[s.coastIndex] = -.06f;
        s.setHeight(s.coastIndex, 1, 2, .25f);
        REQUIRE(s.coastHeight() == .25f);
    }
    SUBCASE("Дно совпадает с нулевой поверхностью") {
        for (std::size_t c = 0; c <= s.coastIndex; ++c) {
            s.setHeight(c, 4, 4, 0.f);
        }
    }
    const float shore = s.coastContinentalness();
    const float level = s.coastHeight();
    CHECK(terrainHeight({std::nextafter(shore, -1.f), 1.f, -1.f}, s) <= level);
    CHECK(terrainHeight({shore, 1.f, -1.f}, s) == level);
    CHECK(terrainHeight({std::nextafter(shore, 1.f), 1.f, -1.f}, s) > level);
    const World world = generatedWorld(spec, 42);
    REQUIRE(world.water.level() == level);
    int32_t wet = 0;
    for (int32_t cell = 0; cell < world.size.area(); ++cell) {
        const auto c = world.terrain.samples[cell].continentalness;
        const float h = world.terrain.elevation[cell];
        REQUIRE(world.isWater(cell) == (c <= shore));
        REQUIRE(world.isWater(cell) == (h <= level));
        REQUIRE(world.waterDepthAt(cell) == (world.isWater(cell) ? level - h : 0.f));
        wet += world.isWater(cell);
    }
    CHECK(wet > 0);
    CHECK(wet < world.size.area());
}

} // namespace genesis
