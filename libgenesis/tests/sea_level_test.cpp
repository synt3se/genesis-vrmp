#include "doctest.h"

#include <algorithm>
#include <array>

#include "genesis/sea_level.hpp"
#include "genesis/test_world.hpp"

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
    WorldSpec spec{.width = 33, .height = 37, .waterFraction = 0.0, .terrain = {}};
    const World dry = makeTestWorld(spec, 42);
    CHECK(std::count(dry.biome.begin(), dry.biome.end(), Biome::Ocean) == 0);

    spec.waterFraction = 0.60;
    const World mixed = makeTestWorld(spec, 42);
    CHECK(mixed.elevation == dry.elevation);
    const auto wet = std::count(mixed.biome.begin(), mixed.biome.end(), Biome::Ocean);
    CHECK(wet == 732);  // 33 * 37 * 0.60 = 732.6, следующая клетка уже превысит лимит.
    for (int32_t cell = 0; cell < spec.width * spec.height; ++cell) {
        REQUIRE(mixed.isWater(cell) == (mixed.elevation[cell] <= mixed.seaLevel));
    }

    spec.waterFraction = 1.0;
    const World flooded = makeTestWorld(spec, 42);
    CHECK(flooded.elevation == dry.elevation);
    CHECK(std::count(flooded.biome.begin(), flooded.biome.end(), Biome::Ocean) == spec.width * spec.height);
}

} // namespace genesis
