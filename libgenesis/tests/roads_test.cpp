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
    CHECK(world.supplies.at(center) == VillageSupply{});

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
    const auto& supply = world.supplies.at(center);
    CHECK(supply.stone == SupplyRoute{world.roads[0].cells.back(), -1});
    CHECK(supply.iron == SupplyRoute{world.roads[1].cells.back(), -1});

    for (int y = 0; y < size.height; ++y) { world.terrain.elevation[idx(15, y, size.width)] = .1f; }
    world.water = WaterBodies(size, world.terrain.elevation);
    buildRoads(world, false);
    CHECK(world.roads.empty());
    CHECK(world.supplies.at(center) == VillageSupply{});
}

TEST_CASE("Для каждого груза поставщик — первая деревня на пути к месторождению") {
    auto world = plain({81, 1}, {15, 40, 65});
    world.terrain.potentialResources.resize(81);
    world.terrain.elevation[0] = world.terrain.elevation[80] = .65f;
    world.terrain.potentialResources[0] = Resource::Stone;
    world.terrain.potentialResources[80] = Resource::Iron;
    world.hydro.channel[57] = 1;
    buildRoads(world, false);
    const auto& middle = world.supplies.at(40);
    CHECK(middle.stone == SupplyRoute{0, 15});
    CHECK(middle.iron == SupplyRoute{80, 65});
    CHECK(world.supplies.at(15).stone == SupplyRoute{0, -1});
    CHECK(world.supplies.at(15).iron == SupplyRoute{80, 40});
    CHECK(world.supplies.at(65).stone == SupplyRoute{0, 40});
    CHECK(world.supplies.at(65).iron == SupplyRoute{80, -1});

    // Удвоенное русло разрывает путь. Сосед за рекой больше не поставляет руду.
    world.hydro.channel[58] = 1;
    buildRoads(world, false);
    CHECK(world.supplies.at(40).stone == SupplyRoute{0, 15});
    CHECK(world.supplies.at(40).iron == SupplyRoute{});
    CHECK(world.supplies.at(65).stone == SupplyRoute{});
    CHECK(world.supplies.at(65).iron == SupplyRoute{80, -1});
}

TEST_CASE("Месторождение на общей дороге доступно напрямую без отдельной ветви") {
    auto world = plain({31, 1}, {0, 30});
    world.terrain.potentialResources.resize(31);
    world.terrain.elevation[14] = world.terrain.elevation[16] = .65f;
    world.terrain.potentialResources[14] = Resource::Stone;
    world.terrain.potentialResources[16] = Resource::Iron;
    buildRoads(world, false);
    REQUIRE(world.roads.size() == 1);
    CHECK(world.roads.front().destination == Resource::None);
    for (int center : {0, 30}) {
        CHECK(world.supplies.at(center).stone == SupplyRoute{14, -1});
        CHECK(world.supplies.at(center).iron == SupplyRoute{16, -1});
    }
}

TEST_CASE("На развилке между деревнями обеим доступен карьер без посредника") {
    constexpr GridSize size{31, 17};
    auto world = plain(size, {0, 30});
    const int quarry = idx(15, 16, size.width);
    world.terrain.elevation[quarry] = .65f;
    world.terrain.potentialResources.resize(size.area());
    world.terrain.potentialResources[quarry] = Resource::Stone;
    buildRoads(world, false);
    REQUIRE(world.roads.size() == 2);
    CHECK(world.roads.back().cells.front() == 15);
    for (int center : {0, 30}) {
        CHECK(world.supplies.at(center).stone == SupplyRoute{quarry, -1});
        CHECK(world.supplies.at(center).iron == SupplyRoute{});
    }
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

TEST_CASE("Кэш дорог переносит пути и поставщиков в другое окно только для устойчивых районов") {
    const auto window = [](int margin) {
        const int width = 2 * margin + 2 * kDistrictSide;
        const int a = idx(margin + 20, margin + 20, width);
        auto world = plain({width, width}, {a, a + 50, a + kDistrictSide, a + kDistrictSide * width});
        world.origin = {-margin - kDistrictSide, -margin - kDistrictSide};
        const int quarry = a + 15 * width;
        world.terrain.elevation[quarry] = .65f;
        world.terrain.potentialResources.resize(world.size.area());
        world.terrain.potentialResources[quarry] = Resource::Stone;
        return world;
    };

    RoadCache cache;
    const auto check = [&](int margin) {
        auto world = window(margin);
        buildRoads(world, true, 0, &cache);
        const auto roads = world.roads;
        const auto supplies = world.supplies;
        buildRoads(world, true);
        REQUIRE(world.roads.size() == 4);
        REQUIRE(world.supplies.at(world.settlements.front().center).stone.deposit >= 0);
        CHECK(roads == world.roads);
        CHECK(supplies == world.supplies);
    };
    check(280);
    CHECK(cache.hits() == 0);
    check(301);
    CHECK(cache.hits() == 5); // Три района (включая пустые сети), восток и юг.
    check(150);
    CHECK(cache.hits() == 9); // Для южного пути уже нет бокового запаса.
    check(140);
    CHECK(cache.hits() == 9);
    cache.clear();
    check(280);
    CHECK(cache.hits() == 0);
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
