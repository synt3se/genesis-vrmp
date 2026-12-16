#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <variant>
#include <vector>

#include "doctest.h"

#include "../src/pipeline.hpp"

namespace genesis {
namespace {

// Фиксируем расположение деревень, чтобы проверить решение о трассе отдельно от отбора мест.
World market(GridSize size, std::initializer_list<int32_t> cities) {
    World world;
    world.size = size;
    world.terrain.elevation.assign(size.area(), 1.0f);
    world.water = WaterBodies(size, world.terrain.elevation, 0.0);
    world.hydro.downstream.assign(size.area(), -1);
    world.hydro.flow.resize(size.area());
    world.land.slope.resize(size.area());
    world.biomes.ground.assign(size.area(), Biome::Grassland);
    world.biomes.snow.resize(size.area());
    world.log = CausalLog(size.area());
    world.cities = cities;
    for (const int32_t cell : cities) {
        world.settlements.emplace_back().event = world.log.append(SettlementFounded{cell});
    }
    world.settlements[0].stock[static_cast<std::size_t>(Resource::Ore)] = 2;
    world.settlements[1].stock[static_cast<std::size_t>(Resource::Timber)] = 2;
    return world;
}

void connect(World& world) {
    const WorldSpec spec;
    GenContext context{spec};
    TradeStage{}.apply(world, context);
    RoadStage{}.apply(world, context);
}

} // namespace

TEST_CASE("Взаимный обмен использует одну дорогу и один прямой мост") {
    auto world = market({5, 1}, {0, 4});
    world.hydro.flow[2] = kRiverFlow;
    connect(world);
    REQUIRE(world.roads.size() == 1);
    const auto& road = world.roads.front();
    CHECK(road.cells == std::vector<int32_t>{0, 1, 2, 3, 4});
    CHECK(road.cost == 10.0);
    REQUIRE(world.trades.size() == 2);
    CHECK(world.trades[0].supplier == 1);
    CHECK(world.trades[1].supplier == 0);
    const auto events = world.log.events();
    const auto& parents = events[road.event].because;
    REQUIRE(parents.size() == 2);
    CHECK(std::holds_alternative<TradeRequested>(events[parents[0]].data));
    CHECK(parents[1] == world.settlements[1].event);
    for (const auto& trade : world.trades) {
        const auto& causes = events[trade.event].because;
        CHECK(std::find(causes.begin(), causes.end(), road.event) != causes.end());
    }
}

TEST_CASE("Недоступный поставщик оставляет неудовлетворённый спрос") {
    auto world = market({4, 1}, {0, 3});
    SUBCASE("Нельзя поставить мост через две клетки русла") {
        world.hydro.flow[1] = world.hydro.flow[2] = kRiverFlow;
    }
    SUBCASE("Нельзя пройти по диагонали между затопленными клетками") {
        world = market({2, 2}, {0, 3});
        world.terrain.elevation[1] = world.terrain.elevation[2] = 0.0f;
        world.water = WaterBodies(world.size, world.terrain.elevation, 0.5);
    }
    connect(world);
    CHECK(world.roads.empty());
    REQUIRE(world.trades.size() == 2);
    CHECK(world.trades[0].supplier == -1);
    CHECK(world.trades[1].supplier == -1);
}

TEST_CASE("Перевал с высокой стоимостью выгоднее обойти") {
    auto world = market({5, 3}, {5, 9});
    world.biomes.ground[7] = Biome::Mountain;
    connect(world);
    REQUIRE(world.roads.size() == 1);
    const auto& road = world.roads.front();
    CHECK(std::find(road.cells.begin(), road.cells.end(), 7) == road.cells.end());
    CHECK(road.cost == doctest::Approx(4.828427));
}

TEST_CASE("При равной цене взаимный обмен получает приоритет, лишние деревни остаются отдельно") {
    auto world = market({8, 1}, {0, 2, 4, 7});
    std::swap(world.settlements[0].stock, world.settlements[2].stock);
    world.settlements[0].stock[static_cast<std::size_t>(Resource::Fish)] = 1;
    connect(world);
    REQUIRE(world.roads.size() == 2);
    CHECK(world.roads[0].from == 1);
    CHECK(world.roads[0].to == 2);
    CHECK(world.roads[1].cost == doctest::Approx(1.7));
    CHECK(world.settlements[3].demand == Resource::None);
}

TEST_CASE("Поставка через третью деревню использует обе готовые дороги без новой стройки") {
    auto world = market({5, 1}, {0, 4, 2});
    const auto east = world.log.append(RoadBuilt{2, 1, Resource::Timber, 2.0});
    const auto west = world.log.append(RoadBuilt{0, 2, Resource::Ore, 2.0});
    world.roads = {{{2, 3, 4}, 2, 1, 2.0, east}, {{0, 1, 2}, 0, 2, 2.0, west}};
    connect(world);
    CHECK(world.roads.size() == 2);
    REQUIRE(world.trades.size() == 2);
    CHECK(world.trades[0].supplier == 1);
    const auto& causes = world.log.events()[world.trades[0].event].because;
    CHECK(std::find(causes.begin(), causes.end(), east) != causes.end());
    CHECK(std::find(causes.begin(), causes.end(), west) != causes.end());
}

TEST_CASE("Построенная дорога закрепляет выбранного поставщика даже при наличии другого в сети") {
    auto world = market({26, 1}, {0, 6, 12, 25});
    world.settlements[2].stock = world.settlements[0].stock;
    world.settlements[3].stock = world.settlements[1].stock;
    connect(world);
    REQUIRE(world.roads.size() == 3);
    CHECK(world.roads.back().from == 3);
    CHECK(world.roads.back().to == 2);
    CHECK(world.trades.back().supplier == 2);
}

TEST_CASE("Выполненная заявка не даёт приоритета взаимного обмена") {
    auto world = market({20, 1}, {0, 18, 9, 19});
    world.settlements[2].stock = world.settlements[1].stock;
    world.settlements[3].stock = world.settlements[1].stock;
    world.settlements[1].stock = world.settlements[0].stock;
    world.settlements[0].stock[static_cast<std::size_t>(Resource::Timber)] = 1;
    const auto link = world.log.append(RoadBuilt{1, 3, Resource::Timber, 1.0});
    world.roads = {{{18, 19}, 1, 3, 1.0, link}};
    connect(world);
    REQUIRE(world.roads.size() == 2);
    CHECK(world.roads.back().from == 2);
    CHECK(world.roads.back().to == 0);
}

} // namespace genesis
