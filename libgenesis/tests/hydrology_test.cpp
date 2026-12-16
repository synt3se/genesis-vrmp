#include <numeric>

#include "doctest.h"

#include "../src/nature.hpp"
#include "generated_world.hpp"

namespace genesis {

TEST_CASE("D8 учитывает длину диагонали и при равном уклоне выбирает меньший индекс") {
    const GridSize size{3, 3};
    const Terrain terrain{{.1f, .3f, .9f,
                           .3f, .9f, .9f,
                           .9f, .9f, .9f}, {}};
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
    hydro.flow.assign(size.area(), 0.0);
    hydro.flow[7] = kRiverFlow;
    const auto land = inspectLand(size, terrain, water, air, hydro);
    CHECK(land.freshwaterSource[6] == 7);
    CHECK(land.moisture[5] == doctest::Approx(.275));
    CHECK(land.moisture[6] == doctest::Approx(.45));
    CHECK(land.moisture[7] == doctest::Approx(.45));
    CHECK(land.moisture[8] == doctest::Approx(.1));
}

} // namespace genesis
