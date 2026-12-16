#include <array>

#include "doctest.h"

#include "generated_world.hpp"
#include "genesis/grid.hpp"
#include "genesis/sea_level.hpp"
#include "genesis/water_bodies.hpp"

namespace genesis {

TEST_CASE("Порог включает всю отметку и не перескакивает через плато") {
    constexpr float heights[] = {0.5f, 0.1f, 0.5f, 0.8f, 0.5f, 0.2f};
    CHECK(findSeaLevel(heights, 0.75) == 0.2f);
    CHECK(findSeaLevel(heights, 5.0 / 6.0) == 0.5f);
    CHECK(findSeaLevel(heights, 1.0) == 0.8f);
}

TEST_CASE("Сухая карта отличается от затопленного нулевого плато") {
    constexpr float heights[] = {0.0f, 0.0f, 0.5f, 1.0f};
    CHECK_FALSE(findSeaLevel(heights, 0.0).has_value());
    CHECK_FALSE(findSeaLevel(heights, 0.49).has_value());
    CHECK(findSeaLevel(heights, 0.50) == 0.0f);
}

TEST_CASE("При лимите 29 процентов из 100 разных высот под водой ровно 29") {
    std::array<float, 100> heights{};
    for (int32_t i = 0; i < 100; ++i) {
        heights[i] = static_cast<float>(i) / 100.0f;
    }
    CHECK(findSeaLevel(heights, 0.29) == heights[28]);
}

TEST_CASE("Смена лимита на прямоугольной карте сохраняет рельеф") {
    WorldSpec spec{.width = 33, .height = 37, .waterFraction = 0.0};
    const World dry = generatedWorld(spec, 42);
    REQUIRE_FALSE(dry.water.level().has_value());
    const int32_t area = spec.width * spec.height;
    for (int32_t cell = 0; cell < area; ++cell) {
        REQUIRE_FALSE(dry.isWater(cell));
        REQUIRE(dry.waterDepthAt(cell) == 0.0f);
    }
    for (const double limit : {0.01, 0.18, 0.29, 0.60, 1.0}) {
        CAPTURE(limit);
        spec.waterFraction = limit;
        const World world = generatedWorld(spec, 42);
        REQUIRE(world.terrain.elevation == dry.terrain.elevation);
        const auto level = world.water.level();
        int32_t wet = 0;
        for (int32_t cell = 0; cell < area; ++cell) {
            const bool flooded = level && world.terrain.elevation[cell] <= *level;
            REQUIRE(world.isWater(cell) == flooded);
            wet += world.isWater(cell);
            if (limit == 1.0) {
                REQUIRE(world.isOcean(cell));
            }
        }
        CHECK(static_cast<double>(wet) / area <= limit);
        if (limit == 0.60) {
            CHECK(wet == 732);
        }
    }
}

TEST_CASE("Вода на высоте ноль отличается от сухого минимума") {
    WorldSpec spec;
    spec.terrain.normalize = true;
    spec.waterFraction = 0.0;
    const World dry = generatedWorld(spec, 42);
    const int32_t area = spec.width * spec.height;
    int32_t minima = 0;
    for (const float height : dry.terrain.elevation) {
        minima += height == 0.0f;
    }
    REQUIRE(minima > 0);
    spec.waterFraction = static_cast<double>(minima) / area;
    const World wet = generatedWorld(spec, 42);
    REQUIRE_FALSE(dry.water.level().has_value());
    REQUIRE(wet.water.level() == 0.0f);
    for (int32_t cell = 0; cell < area; ++cell) {
        REQUIRE_FALSE(dry.isWater(cell));
        REQUIRE(wet.isWater(cell) == (dry.terrain.elevation[cell] == 0.0f));
        REQUIRE(wet.waterDepthAt(cell) == 0.0f);
    }
}

TEST_CASE("Диагональ не соединяет озеро с морем, затопленный пролив соединяет") {
    constexpr GridSize size{5, 4};
    constexpr float heights[] = {
        1, 0, 1,    1, 1,
        1, 0, 0.5f, 1, 1,
        1, 1, 0,    0, 1,
        1, 1, 1,    1, 1
    };
    const WaterBodies isolated(size, heights, 0.20);
    REQUIRE(isolated.level() == 0.0f);
    CHECK(isolated.at(idx(1, 1, 5)) == WaterKind::Ocean);
    CHECK(isolated.at(idx(2, 1, 5)) == WaterKind::Dry);
    CHECK(isolated.at(idx(2, 2, 5)) == WaterKind::Lake);
    CHECK(isolated.at(idx(3, 2, 5)) == WaterKind::Lake);

    const WaterBodies connected(size, heights, 0.25);
    REQUIRE(connected.level() == 0.5f);
    CHECK(connected.at(idx(2, 1, 5)) == WaterKind::Ocean);
    CHECK(connected.at(idx(3, 2, 5)) == WaterKind::Ocean);
}

TEST_CASE("Из двух соседних озер выбирается левое, за границей карты соседей нет") {
    constexpr GridSize size{5, 3};
    constexpr float heights[] = {
        1, 1, 1, 1, 0,
        1, 0, 1, 0, 1,
        1, 1, 1, 1, 1
    };
    const WaterBodies water(size, heights, 0.20);
    CHECK(water.neighbor(idx(2, 1, size.width), WaterKind::Lake) == idx(1, 1, size.width));
    CHECK(water.neighbor(idx(0, 1, size.width), WaterKind::Ocean) == -1);
    CHECK(water.neighbor(idx(3, 0, size.width), WaterKind::Ocean) == idx(4, 0, size.width));
}

TEST_CASE("Замкнутая вода без выхода к краям карты не требует моря") {
    constexpr GridSize size{3, 3};
    constexpr float heights[] = {1, 1, 1, 1, 0, 1, 1, 1, 1};
    const WaterBodies lake(size, heights, 0.20);
    CHECK(lake.at(idx(1, 1, 3)) == WaterKind::Lake);
    const WaterBodies dry(size, heights, 0.0);
    CHECK_FALSE(dry.level().has_value());
    CHECK(dry.at(idx(1, 1, 3)) == WaterKind::Dry);
}

TEST_CASE("Глубина моря и озера измеряется от общей поверхности, на суше равна нулю") {
    const World world = generatedWorld({}, 42);
    REQUIRE(world.water.level().has_value());
    const float level = *world.water.level();
    int32_t ocean = 0;
    int32_t lakes = 0;
    for (int32_t i = 0; i < world.size.width * world.size.height; ++i) {
        const auto kind = world.water.at(i);
        REQUIRE(world.isOcean(i) == (kind == WaterKind::Ocean));
        REQUIRE(world.isWater(i) == (kind != WaterKind::Dry));
        if (kind == WaterKind::Dry) {
            REQUIRE(world.waterDepthAt(i) == 0.0f);
            continue;
        }
        ocean += kind == WaterKind::Ocean;
        lakes += kind == WaterKind::Lake;
        const auto biome = kind == WaterKind::Ocean ? Biome::Ocean : Biome::Lake;
        REQUIRE(world.groundAt(i) == biome);
        REQUIRE(world.biomeAt(i) == biome);
        REQUIRE(world.waterDepthAt(i) == level - world.terrain.elevation[i]);
    }
    CHECK(ocean == 340);
    CHECK(lakes == 1460);
}

} // namespace genesis
