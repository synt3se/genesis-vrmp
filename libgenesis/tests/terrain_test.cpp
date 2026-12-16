#include <algorithm>
#include <array>
#include <cstdint>

#include "doctest.h"

#include "generated_world.hpp"
#include "genesis/grid.hpp"

namespace genesis {

TEST_CASE("Карта с seed 42 воспроизводит стандартное распределение биомов") {
    const World world = generatedWorld({}, 42);
    REQUIRE(world.size.width == 100);
    REQUIRE(world.size.height == 100);
    std::array<int32_t, kBiomeCount> counts{};
    for (int32_t i = 0; i < world.size.width * world.size.height; ++i) {
        const auto biome = static_cast<std::size_t>(world.biomeAt(i));
        REQUIRE(biome < counts.size());
        ++counts[biome];
    }
    const std::array<int32_t, kBiomeCount> expected{
        340, 1460, 100, 1454, 2991, 248, 547, 1080, 1553, 227
    };
    CHECK(counts == expected);
}

TEST_CASE("У пологой заснеженной вершины основание определяется подъёмом массива") {
    const World world = generatedWorld({}, 42);
    const int32_t peak = idx(52, 83, world.size.width);
    CHECK(world.terrain.elevation[peak] == doctest::Approx(0.854).epsilon(0.001));
    CHECK(world.terrain.uplift[peak] == doctest::Approx(0.460).epsilon(0.002));
    CHECK(world.land.slope[peak] < 0.07f);
    CHECK(world.log.groundRuleAt(peak) == GroundRule::Massif);
    CHECK(world.groundAt(peak) == Biome::Mountain);
    CHECK(world.atmosphere.temperature[peak] == doctest::Approx(-3.34).epsilon(0.002));
    CHECK(world.atmosphere.precipitation[peak] == doctest::Approx(0.559).epsilon(0.001));
    CHECK(world.biomeAt(peak) == Biome::Snow);
}

TEST_CASE("При масштабе 100 процентов осадков на вершине уже не хватает для снега") {
    WorldSpec spec;
    const auto first = generatedWorld(spec, 42);
    spec.climate.biomeScale = 100;
    const auto second = generatedWorld(spec, 42);
    CHECK(first.terrain.elevation == second.terrain.elevation);
    CHECK(first.atmosphere.temperature == second.atmosphere.temperature);
    int32_t changed = 0;
    for (int32_t i = 0; i < spec.width * spec.height; ++i) {
        REQUIRE(first.water.at(i) == second.water.at(i));
        changed += first.biomeAt(i) != second.biomeAt(i);
    }
    CHECK(changed == 1971);
    const int32_t peak = idx(52, 83, spec.width);
    CHECK(second.atmosphere.precipitation[peak] == doctest::Approx(0.222).epsilon(0.003));
    CHECK(second.biomeAt(peak) == Biome::Mountain);
    CHECK(second.biomeAt(idx(52, 85, spec.width)) == Biome::Mountain);
    CHECK(second.log.groundRuleAt(peak) == GroundRule::Massif);
    CHECK(second.log.snowEventAt(peak) == kNoEvent);
}

TEST_CASE("Покров определяется холодом и осадками только на суше") {
    WorldSpec spec;
    for (const float temperature : {-12.0f, 14.0f, 16.0f, 36.0f}) {
        spec.climate.temperature = temperature;
        const auto world = generatedWorld(spec, 42);
        if (temperature == 14.0f) {
            CHECK(std::count(world.biomes.snow.begin(), world.biomes.snow.end(), 1) == 510);
        }
        for (int32_t i = 0; i < world.size.area(); ++i) {
            const bool snow = world.biomeAt(i) == Biome::Snow;
            REQUIRE((world.log.snowEventAt(i) != kNoEvent) == snow);
            const float t = world.atmosphere.temperature[i];
            const float p = world.atmosphere.precipitation[i];
            // При −6,375 °C порог осадков достигает нижней границы 0,10.
            if (world.isWater(i) || t > -2.0f || p < .10f) {
                REQUIRE_FALSE(snow);
            } else if (t <= -6.375f || p >= .45f) {
                REQUIRE(snow);
            }
        }
    }
}

TEST_CASE("Холодной вершине для снега нужно меньше осадков, чем склону") {
    const auto world = generatedWorld({}, 1);
    const auto peak = idx(7, 93, world.size.width);
    const auto slope = idx(6, 92, world.size.width);
    REQUIRE(world.groundAt(peak) == Biome::Mountain);
    REQUIRE(world.terrain.elevation[peak] > world.terrain.elevation[slope]);
    REQUIRE(world.atmosphere.temperature[peak] < world.atmosphere.temperature[slope]);
    REQUIRE(world.atmosphere.precipitation[peak] < world.atmosphere.precipitation[slope]);
    CHECK(world.biomeAt(slope) == Biome::Snow);
    CHECK(world.biomeAt(peak) == Biome::Snow);
}

TEST_CASE("Холодная равнина может покрыться снегом без превращения в горы") {
    WorldSpec spec;
    spec.climate.temperature = -12.0f;
    spec.terrain.mountainLift = 0.0;
    const auto world = generatedWorld(spec, 42);
    int32_t snowyPlains = 0;
    for (int32_t i = 0; i < world.size.area(); ++i) {
        if (world.groundAt(i) == Biome::Grassland && world.biomeAt(i) == Biome::Snow) {
            REQUIRE(world.log.groundRuleAt(i) == GroundRule::Grassland);
            ++snowyPlains;
        }
    }
    CHECK(snowyPlains > 0);
}

TEST_CASE("Масштаб биомов и ветер не двигают берега") {
    WorldSpec spec{.width = 37, .height = 121};
    const auto first = generatedWorld(spec, 17);
    spec.climate.biomeScale = 135;
    const auto second = generatedWorld(spec, 17);
    CHECK(first.atmosphere.precipitation != second.atmosphere.precipitation);
    CHECK(first.terrain.elevation == second.terrain.elevation);
    for (const int32_t wind : {-1, 1}) {
        spec.climate.wind = wind;
        const auto windy = generatedWorld(spec, 17);
        CHECK(windy.atmosphere.temperature == first.atmosphere.temperature);
        CHECK(windy.atmosphere.precipitation != second.atmosphere.precipitation);
        CHECK(windy.water.level() == first.water.level());
        for (int32_t i = 0; i < spec.width * spec.height; ++i) {
            REQUIRE(first.water.at(i) == windy.water.at(i));
        }
    }
}

TEST_CASE("Ветер связывает осадки с границей воды") {
    WorldSpec spec{.waterFraction = 0.0};
    const auto dry = generatedWorld(spec, 42);
    spec.waterFraction = 0.18;
    const auto lakes = generatedWorld(spec, 42);
    CHECK(dry.atmosphere.precipitation == lakes.atmosphere.precipitation);

    spec.climate.wind = 1;
    const auto windWithLakes = generatedWorld(spec, 42);
    spec.waterFraction = 0.0;
    const auto windWithoutLakes = generatedWorld(spec, 42);
    CHECK(windWithLakes.atmosphere.precipitation != windWithoutLakes.atmosphere.precipitation);
}

TEST_CASE("Вокруг тёплой пустыни остаётся полоса без снега") {
    const auto world = generatedWorld({}, 42);
    const int32_t w = world.size.width;
    const int32_t h = world.size.height;
    for (int32_t i = 0; i < w * h; ++i) {
        if (world.biomeAt(i) != Biome::Desert) {
            continue;
        }
        REQUIRE(world.atmosphere.temperature[i] >= 9.0f);
        const int32_t x = cellX(i, w);
        const int32_t y = cellY(i, w);
        for (int32_t b = std::max(y - 4, 0); b <= std::min(y + 4, h - 1); ++b) {
            for (int32_t a = std::max(x - 4, 0); a <= std::min(x + 4, w - 1); ++a) {
                REQUIRE(world.biomeAt(idx(a, b, w)) != Biome::Snow);
            }
        }
    }
}

} // namespace genesis
