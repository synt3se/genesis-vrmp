#include <algorithm>
#include <array>
#include <cstddef>
#include <variant>

#include "doctest.h"

#include "generated_world.hpp"
#include "../src/pipeline.hpp"

namespace genesis {

TEST_CASE("Деревни получают разные имена и сохраняют расстояние в шесть клеток") {
    WorldSpec spec;
    spec.cityCount = 10;
    const auto world = generatedWorld(spec, 42);
    REQUIRE(world.cities.size() == 10);
    REQUIRE(world.settlements.size() == world.cities.size());
    for (std::size_t i = 0; i < world.cities.size(); ++i) {
        const auto cell = world.cities[i];
        const auto& village = world.settlements[i];
        CHECK_FALSE(world.isWater(cell));
        CHECK_FALSE(world.hydro.isRiver(cell));
        CHECK(world.biomeAt(cell) != Biome::Mountain);
        CHECK(world.biomeAt(cell) != Biome::Snow);
        CHECK_FALSE(village.name.empty());
        REQUIRE(village.event != kNoEvent);
        const auto& event = world.log.events()[village.event];
        const auto* rule = std::get_if<SettlementFounded>(&event.data);
        REQUIRE(rule);
        CHECK(rule->cell == cell);
        REQUIRE_FALSE(event.because.empty());
        CHECK(event.because.front() == world.log.groundEventAt(cell));
        const int32_t w = world.size.width;
        for (std::size_t j = 0; j < i; ++j) {
            CHECK(village.name != world.settlements[j].name);
            const auto dx = cellX(cell, w) - cellX(world.cities[j], w);
            const auto dy = cellY(cell, w) - cellY(world.cities[j], w);
            CHECK(dx * dx + dy * dy >= 36);
        }
    }
}

TEST_CASE("Запасы учитывают участки один раз, рыбу с берега и преграду в виде русла") {
    World world;
    world.size = {11, 11};
    const int32_t n = world.size.area();
    const auto cell = [](int32_t x, int32_t y) { return idx(x, y, 11); };
    const int32_t center = cell(5, 5);
    world.terrain.elevation.assign(n, .5f);
    world.terrain.elevation[cell(1, 6)] = 0;
    world.water = WaterBodies(world.size, world.terrain.elevation, .01);
    world.biomes.ground.assign(n, Biome::Mountain);
    world.biomes.ground[center] = Biome::Grassland;
    world.biomes.snow.assign(n, 0);
    world.land.slope.assign(n, 0);
    world.hydro.downstream.assign(n, -1);
    world.hydro.flow.assign(n, 0);
    world.log = CausalLog(n);
    world.log.append(GroundChosen{center, GroundRule::Grassland});
    for (int32_t y = 4; y <= 6; ++y) {
        const int32_t river = cell(6, y);
        world.hydro.downstream[river] = cell(6, y + 1);
        world.hydro.flow[river] = kRiverFlow;
        world.log.append(RiverFormed{river, cell(6, y + 1), kRiverFlow});
    }
    world.resource.assign(n, Resource::None);
    world.patch.assign(n, -1);
    const auto deposit = [&](int32_t c, Resource kind, int32_t patch) {
        world.resource[c] = kind;
        world.patch[c] = patch;
        world.log.append(ResourceFound{c, kind});
    };
    deposit(cell(5, 3), Resource::Ore, cell(5, 3));
    deposit(cell(5, 4), Resource::Ore, cell(5, 3));
    deposit(cell(7, 5), Resource::Ore, cell(7, 5));
    deposit(cell(1, 6), Resource::Fish, cell(1, 6));

    const WorldSpec spec;
    GenContext context{spec};
    context.land = world.log.append(LandAssessed{});
    SettlementStage{}.apply(world, context);
    REQUIRE(world.settlements.size() == 1);
    const auto& village = world.settlements.front();
    CHECK(village.stock[static_cast<std::size_t>(Resource::Ore)] == 1);
    CHECK(village.stock[static_cast<std::size_t>(Resource::Fish)] == 1);
    const auto& event = world.log.events()[village.event];
    const auto& rule = std::get<SettlementFounded>(event.data);
    CHECK(rule.water == 1.0f);
    CHECK(rule.crossing == 1.0f);
    CHECK(rule.resources == doctest::Approx(2.0 / 3.0));
    CHECK(rule.score == doctest::Approx(.75 + .25 * 2.0 / 3.0));
    const auto blocked = world.log.resourceEventAt(cell(7, 5));
    CHECK(std::find(event.because.begin(), event.because.end(), blocked) == event.because.end());
}

TEST_CASE("На полностью затопленной карте нет мест для деревень") {
    WorldSpec spec;
    spec.waterFraction = 1.0;
    const auto world = generatedWorld(spec, 42);
    CHECK(world.cities.empty());
    CHECK(world.settlements.empty());
    CHECK(world.roads.empty());
}

TEST_CASE("Промысловые участки объединяют соседние по стороне клетки одного ресурса") {
    const auto world = generatedWorld({}, 2);
    std::array<int32_t, kResourceCount> counts{};
    for (int32_t i = 0; i < world.size.area(); ++i) {
        const auto kind = world.resource[i];
        const auto patch = world.patch[i];
        const auto event = world.log.resourceEventAt(i);
        REQUIRE((patch == -1) == (kind == Resource::None));
        REQUIRE((event == kNoEvent) == (kind == Resource::None));
        if (kind == Resource::None) {
            continue;
        }
        ++counts[static_cast<std::size_t>(kind)];
        REQUIRE(patch >= 0);
        REQUIRE(patch <= i);
        CHECK(world.resource[patch] == kind);
        CHECK(world.patch[patch] == patch);
        CHECK_FALSE(world.hydro.isRiver(i));
        const auto ground = world.groundAt(i);
        bool hasBank = false;
        for (const int32_t other : neighbors4(world.size, i)) {
            if (other < 0) {
                continue;
            }
            if (world.resource[other] == kind) {
                CHECK(world.patch[other] == patch);
            }
            hasBank |= !world.isWater(other) && !world.hydro.isRiver(other);
        }
        if (kind == Resource::Fish) {
            CHECK(world.isWater(i));
            CHECK(hasBank);
        } else if (kind == Resource::Timber) {
            CHECK(ground == Biome::Forest);
        } else if (kind == Resource::Stone) {
            CHECK(ground == Biome::Mountain);
        } else {
            CHECK((ground == Biome::Mountain || ground == Biome::Hills));
        }
    }
    CHECK(std::all_of(counts.begin() + 1, counts.end(), [](int32_t n) { return n > 0; }));
}

} // namespace genesis
