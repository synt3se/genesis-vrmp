#include <algorithm>
#include <numeric>

#include "doctest.h"

#include "../src/nature.hpp"
#include "generated_world.hpp"

namespace genesis {

TEST_CASE("D8 учитывает длину диагонали и при равном уклоне выбирает меньший индекс") {
    const GridSize size{3, 3};
    const Terrain terrain{{.1f, .3f, .9f,
                           .3f, .9f, .9f,
                           .9f, .9f, .9f}, std::vector<float>(size.area())};
    Atmosphere air;
    air.precipitation.assign(size.area(), .5f);
    const auto hydro = drain(size, terrain, WaterBodies(size, terrain.elevation, 0), air);
    CHECK(hydro.downstream[4] == 1);
    CHECK(hydro.flow[1] == 1.0);
    CHECK(hydro.rivers.empty());
}

TEST_CASE("Priority-Flood выводит поток из впадины через плоский порог без затопления") {
    const GridSize size{5, 5};
    Terrain terrain;
    terrain.elevation.assign(size.area(), .9f);
    terrain.uplift.resize(size.area());
    terrain.elevation[2] = terrain.elevation[7] = .4f;
    terrain.elevation[12] = terrain.elevation[17] = .1f;
    Atmosphere air;
    air.precipitation.assign(size.area(), 0.0f);
    air.precipitation[17] = .75f;
    const WaterBodies water(size, terrain.elevation, 0);
    const auto hydro = drain(size, terrain, water, air);
    CHECK(hydro.downstream[17] == 12);
    CHECK(hydro.downstream[12] == 7);
    CHECK(hydro.downstream[7] == 2);
    CHECK(hydro.downstream[2] == -1);
    CHECK(hydro.flow[2] == .75);
    CHECK(water.at(12) == WaterKind::Dry);
    CHECK(terrain.elevation[12] == .1f);
}

TEST_CASE("Для истока на склоне хватает меньшего потока, а на равнине ручей не обрывается") {
    // Только средний столбец собирает осадки. В строке y поток равен y.
    const GridSize size{3, 49};
    const auto middle = [](int32_t y) { return idx(1, y, 3); };
    Terrain terrain;
    terrain.elevation.assign(size.area(), 1.0f);
    terrain.uplift.resize(size.area());
    Atmosphere air;
    air.precipitation.assign(size.area(), 1.0f);
    for (int32_t y = 1; y < size.height; ++y) {
        terrain.elevation[middle(y)] = .8f - .01f * y;
    }
    const auto runoff = [&] { return drain(size, terrain, WaterBodies(size, terrain.elevation, 0), air); };
    const auto plain = runoff();
    CHECK_FALSE(plain.isRiver(middle(44)));
    CHECK(plain.isRiver(middle(45)));

    // Два последних сухих шага уже не образуют самостоятельный исток.
    const GridSize shortValley{3, 47};
    Terrain shorter = terrain;
    shorter.elevation.resize(shortValley.area());
    shorter.uplift.resize(shortValley.area());
    Atmosphere rain;
    rain.precipitation.assign(shortValley.area(), 1.0f);
    const WaterBodies dry(shortValley, shorter.elevation, 0);
    const auto outlet = drain(shortValley, shorter, dry, rain);
    CHECK(outlet.flow[middle(45)] == 45.0);
    CHECK(outlet.rivers.empty());

    for (int32_t y = 7; y < size.height; ++y) {
        terrain.elevation[middle(y)] -= .12f;
    }
    const auto slope = runoff();
    CHECK(slope.flow == plain.flow);
    CHECK_FALSE(slope.isRiver(middle(5)));
    for (int32_t y = 6; y < size.height; ++y) {
        REQUIRE(slope.isRiver(middle(y)));
    }
    REQUIRE_FALSE(slope.rivers.empty());
    CHECK(slope.rivers.front().width < slope.rivers.back().width);

    // При одинаковом спуске поток 5,5 даёт исток только на горном массиве.
    air.precipitation[middle(1)] = .5f;
    CHECK_FALSE(runoff().isRiver(middle(6)));
    terrain.uplift[middle(6)] = .21f;
    CHECK(runoff().isRiver(middle(6)));
    air.precipitation[middle(1)] = .49f;
    CHECK_FALSE(runoff().isRiver(middle(6)));
}

TEST_CASE("Осадки доходят до выходов, а у каждого участка реки есть причина") {
    const auto world = generatedWorld({}, 42);
    const auto& hydro = world.hydro;
    const auto& rain = world.atmosphere.precipitation;
    double discharge = 0.0;
    std::size_t riverCells = 0;
    REQUIRE_FALSE(hydro.rivers.empty());
    for (int32_t i = 0; i < world.size.area(); ++i) {
        const int32_t next = hydro.downstream[i];
        REQUIRE((next == kWaterOutlet) == world.isWater(i));
        riverCells += hydro.isRiver(i);
        REQUIRE((world.log.riverEventAt(i) != kNoEvent) == hydro.isRiver(i));
        if (next < 0) {
            discharge += hydro.flow[i];
        } else {
            REQUIRE(next < world.size.area());
            REQUIRE(hydro.flow[next] >= hydro.flow[i]);
        }
    }
    for (const auto& segment : hydro.rivers) {
        const int32_t cell = segment.from;
        CHECK(world.groundAt(cell) != Biome::Swamp);
        CHECK((segment.to < 0 || world.isWater(segment.to) || hydro.isRiver(segment.to)));
        const auto& event = world.log.events()[world.log.riverEventAt(cell)];
        const auto& river = std::get<RiverFormed>(event.data);
        if (river.sourceThreshold > 0) {
            REQUIRE(river.flow >= river.sourceThreshold);
            REQUIRE(segment.to >= 0);
            const int32_t third = hydro.downstream[segment.to];
            REQUIRE(third >= 0);
            CHECK(hydro.isRiver(third));
        }
        for (const auto neighbor : neighbors8(world.size, cell)) {
            if (neighbor >= 0 && hydro.downstream[neighbor] == cell && hydro.isRiver(neighbor)) {
                CHECK(river.sourceThreshold == 0.0);
                const auto& parents = event.because;
                CHECK(std::find(parents.begin(), parents.end(), world.log.riverEventAt(neighbor)) != parents.end());
            }
        }
    }
    CHECK(hydro.rivers.size() == riverCells);
    CHECK(discharge == doctest::Approx(std::accumulate(rain.begin(), rain.end(), 0.0)).epsilon(1e-10));
}

TEST_CASE("Река увлажняет низкий берег даже без озёр, но не вершину обрыва") {
    const GridSize size{5, 3};
    Terrain terrain;
    terrain.elevation.assign(size.area(), .7f);
    terrain.elevation[8] = .8f;
    const WaterBodies water(size, terrain.elevation, 0);
    Atmosphere air;
    air.temperature.assign(size.area(), 0.0f);
    air.precipitation.assign(size.area(), .1f);
    Hydrology hydro;
    hydro.downstream.assign(size.area(), -1);
    hydro.channel.resize(size.area());
    hydro.channel[7] = 1;
    const auto land = inspectLand(size, terrain, water, air, hydro);
    CHECK(land.freshwaterSource[6] == 7);
    CHECK(land.moisture[5] == doctest::Approx(.20));
    CHECK(land.moisture[6] == doctest::Approx(.30));
    CHECK(land.moisture[7] == doctest::Approx(.30));
    CHECK(land.moisture[8] == doctest::Approx(.1));
}

TEST_CASE("Ровный берег заболачивается только при избытке влаги, само русло остаётся рекой") {
    World world;
    world.size = {1, 1};
    world.terrain.elevation = {.4f};
    world.water = WaterBodies(world.size, world.terrain.elevation, 0);
    world.hydro.channel = {0};
    world.atmosphere = {{10.0f}, {.70f}};
    world.land.slope = {.015f};
    world.land.relief = {.06f};
    world.land.moisture = {.80f};
    world.land.freshwaterInfluence = {1.0f};
    const auto ground = [&] { return classifyLand(world, 0).ground; };
    CHECK(ground() == Biome::Swamp);
    world.hydro.channel[0] = 1;
    CHECK(ground() == Biome::Forest);
    world.hydro.channel[0] = 0;
    world.land.relief[0] = .061f;
    CHECK(ground() == Biome::Forest);
    world.land.relief[0] = .04f;
    world.land.moisture[0] = .79f;
    CHECK(ground() == Biome::Forest);

    world.atmosphere.precipitation[0] = .46f;
    world.land.moisture[0] = .56f;
    CHECK(ground() == Biome::Grassland);
    world.atmosphere.precipitation[0] = .10f;
    world.land.moisture[0] = .20f;
    CHECK(ground() == Biome::Grassland);
    world.land.freshwaterInfluence[0] = 0.0f;
    world.land.moisture[0] = 0.0f;
    CHECK(ground() == Biome::Desert);
}

} // namespace genesis
