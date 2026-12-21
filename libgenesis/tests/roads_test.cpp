#include <algorithm>

#include "doctest.h"
#include "genesis/world.hpp"

namespace genesis {
namespace {

World plain(GridSize size, std::initializer_list<int> centers) {
    World world;
    world.size = size;
    world.seed = 42;
    world.terrain.elevation.assign(size.area(), .35f);
    world.terrain.samples.resize(size.area());
    world.water = WaterBodies(size, world.terrain.elevation);
    world.hydro.channel.resize(size.area());
    for (int center : centers) { world.settlements.push_back({center, {center}}); }
    return world;
}

} // namespace

TEST_CASE("Ветвь к третьей деревне начинается на готовой дороге") {
    const int a = idx(1, 1, 11), b = idx(9, 1, 11), c = idx(5, 12, 11);
    auto world = plain({11, 13}, {a, b, c});
    buildRoads(world, false);
    REQUIRE(world.roads.size() == 2);
    CHECK(world.roads[0].cells.front() == a);
    CHECK(world.roads[0].cells.back() == b);
    CHECK(world.roads[1].cells.front() == idx(5, 1, 11));
    CHECK(world.roads[1].cells.back() == c);

    const auto roads = world.roads;
    std::reverse(world.settlements.begin(), world.settlements.end());
    buildRoads(world, false);
    CHECK(world.roads == roads);
}

TEST_CASE("Дорога обходит крутой подъём и дорогие биомы независимо от сезона") {
    auto world = plain({7, 3}, {7, 13});
    const int center = 10;
    SUBCASE("Пологий объезд") { world.terrain.elevation[center] = .55f; }
    SUBCASE("Лес и тайга") {
        world.terrain.samples[center].humidityNoise = .5f;
        REQUIRE(world.biomeAt(center) == Biome::Forest);
    }
    buildRoads(world, false);
    REQUIRE(world.roads.size() == 1);
    const auto& road = world.roads[0].cells;
    CHECK(std::find(road.begin(), road.end(), center) == road.end());
    const auto roads = world.roads;
    world.terrain.seasonalOffset = -34.f;
    buildRoads(world, false);
    CHECK(world.roads == roads);
}

TEST_CASE("Диагональная дорога не срезает угол озера или реки") {
    auto world = plain({2, 2}, {0, 3});
    buildRoads(world, false);
    REQUIRE(world.roads.size() == 1);
    CHECK(world.roads[0].cells == std::vector<int>{0, 3});

    world.hydro.channel[1] = 1;
    buildRoads(world, false);
    REQUIRE(world.roads.size() == 1);
    CHECK(world.roads[0].cells == std::vector<int>{0, 2, 3});

    world.terrain.elevation[2] = .1f;
    world.water = WaterBodies(world.size, world.terrain.elevation);
    buildRoads(world, false);
    CHECK(world.roads.empty());
}

TEST_CASE("Мост соединяет два противоположных берега через одну клетку русла") {
    auto world = plain({5, 3}, {0, 14});
    for (int row = 0; row < 3; ++row) { world.hydro.channel[idx(2, row, 5)] = 1; }
    buildRoads(world, false);
    REQUIRE(world.roads.size() == 1);
    const auto& road = world.roads[0].cells;
    REQUIRE(road.size() == 5);
    CHECK(road == std::vector<int>{0, 6, 7, 8, 14});

    for (int row = 0; row < 3; ++row) { world.hydro.channel[idx(3, row, 5)] = 1; }
    buildRoads(world, false);
    CHECK(world.roads.empty());
}

TEST_CASE("Даже подо льдом вода разделяет независимые сети дорог") {
    auto world = plain({7, 1}, {0, 2, 4, 6});
    world.terrain.elevation[3] = .1f;
    world.water = WaterBodies(world.size, world.terrain.elevation);
    world.terrain.phenomena.resize(7);
    world.terrain.phenomena[3] = terrainPhenomena({}, .1f, *world.water.level(), -10.f);
    REQUIRE(world.hasIce(3));
    buildRoads(world, false);
    REQUIRE(world.roads.size() == 2);
    CHECK(world.roads[0].cells == std::vector<int>{0, 1, 2});
    CHECK(world.roads[1].cells == std::vector<int>{4, 5, 6});
}

TEST_CASE("Сеть получает ответвления к удалённым камню и руде только по суше") {
    constexpr GridSize size{36, 32};
    const int center = idx(1, 16, size.width);
    auto world = plain(size, {center});
    world.terrain.elevation[center + 10] = .65f;
    buildRoads(world, false);
    CHECK(world.roads.empty());

    for (int y = 0; y < size.height; ++y) {
        for (int x = 20; x < size.width; ++x) { world.terrain.elevation[idx(x, y, size.width)] = .65f; }
    }
    buildRoads(world, false);
    REQUIRE(world.roads.size() == 2);
    CHECK(world.roads[0].cells.front() == center);
    CHECK(world.roads[0].destination == Resource::Stone);
    CHECK(world.roads[1].destination == Resource::Iron);
    for (const auto& road : world.roads) {
        CHECK(world.resourceAt(road.cells.back()) == road.destination);
        CHECK(cellX(road.cells.back(), size.width) >= 20);
    }

    for (int y = 0; y < size.height; ++y) { world.terrain.elevation[idx(15, y, size.width)] = .1f; }
    world.water = WaterBodies(size, world.terrain.elevation);
    buildRoads(world, false);
    CHECK(world.roads.empty());
}

TEST_CASE("Соседние районы соединяются по одному разу, через ближайшие деревни") {
    constexpr int side = kDistrictSide;
    constexpr int width = side * 2;
    const int a = idx(1, 1, width), b = idx(side - 2, 1, width);
    const int east = idx(side + 1, 1, width), south = idx(1, side + 1, width);
    auto world = plain({width, width}, {a, b, east, south});
    world.origin = {-side, -side};
    buildRoads(world, true);
    REQUIRE(world.roads.size() == 3);
    CHECK(world.roads[0].cells.front() == a);
    CHECK(world.roads[0].cells.back() == b);
    CHECK(world.roads[1].cells.front() == b);
    CHECK(world.roads[1].cells.back() == east);
    CHECK(world.roads[2].cells.front() == a);
    CHECK(world.roads[2].cells.back() == south);
}

TEST_CASE("Запас окна скрывает внешние дороги и сохраняет все четыре входа в видимый район") {
    constexpr int side = kDistrictSide;
    constexpr int width = 3 * side;
    const auto center = [](int x, int y) { return idx(x * side + side / 2, y * side + side / 2, width); };
    auto world = plain({width, width}, {center(1, 1), center(1, 1) + 10, center(0, 1), center(1, 0),
                                       center(2, 1), center(1, 2), center(0, 0), center(0, 0) + 10});
    buildRoads(world, true);
    auto expected = world.roads;
    const auto outside = [](int c) { return cellX(c, width) / side != 1 || cellY(c, width) / side != 1; };
    std::erase_if(expected, [&](const Road& road) { return outside(road.cells.front()) && outside(road.cells.back()); });
    REQUIRE(expected.size() == 5);
    buildRoads(world, true, side);
    CHECK(world.roads == expected);
}

TEST_CASE("Диагональная дорога остаётся в окне, даже если виден только промежуточный пустой район") {
    constexpr int side = kDistrictSide;
    constexpr int width = 3 * side;
    const auto middle = [](int cell) { return cellX(cell, width) / side == 1 && cellY(cell, width) / side == 1; };
    int startX = side - 2, endX = 2 * side - 2;
    SUBCASE("На юго-восток") {}
    SUBCASE("На юго-запад") {
        startX = width - 1 - startX;
        endX = width - 1 - endX;
    }
    const int from = idx(startX, side + 4, width), to = idx(endX, 2 * side + 4, width);
    auto world = plain({width, width}, {from, to});
    world.origin = {-side, -side};
    buildRoads(world, true);
    REQUIRE(world.roads.size() == 1);
    const auto roads = world.roads;
    const auto& path = roads.front().cells;
    CHECK(path.front() == from);
    CHECK(path.back() == to);
    CHECK(std::any_of(path.begin(), path.end(), middle));
    buildRoads(world, true, side);
    CHECK(world.roads == roads);

    // При появлении деревни на одном из двух путей по сторонам диагональ лишняя.
    const int third = idx(side + side / 2, side + side / 2, width);
    world.settlements.push_back({third, {third}});
    buildRoads(world, true);
    REQUIRE(world.roads.size() == 2);
    for (const auto& road : world.roads) {
        CHECK((road.cells.front() == third || road.cells.back() == third));
    }
}

TEST_CASE("Диагональная дорога в полностью скрытой группе районов не строится") {
    constexpr int side = kDistrictSide;
    constexpr int width = 4 * side + 1;
    auto world = plain({width, width}, {idx(3, 3, width), idx(side + 3, side + 3, width)});
    buildRoads(world, true);
    REQUIRE(world.roads.size() == 1);
    buildRoads(world, true, 2 * side);
    CHECK(world.roads.empty());
}

} // namespace genesis
