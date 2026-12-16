#include "doctest.h"

#include "render/road_crossings.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

// Клетки идут строками 0..2, 3..5, 6..8. Центр имеет индекс 4.
Snapshot smallMap() {
    Snapshot map;
    map.width = 3;
    map.height = 3;
    return map;
}

} // namespace

TEST_CASE("Встречные диагонали дают одну переправу для общих маршрутов") {
    auto map = smallMap();
    map.roads = {{{0, 4, 0}}, {{4, 0}}, {{7, 8}}};
    map.rivers = {{1, 3, 1}};
    const auto bridges = findRoadCrossings(VisualMap{map});
    REQUIRE(bridges.size() == 1);
    const auto& bridge = bridges.front();
    CHECK(bridge.x == 1.0f);
    CHECK(bridge.y == 1.0f);
    CHECK(bridge.angle == doctest::Approx(45.0));
    CHECK(bridge.roads.size() == 2);
    CHECK(bridge.onRoad(0));
    CHECK(bridge.onRoad(1));
    CHECK(bridge.onRoad(2));
    CHECK_FALSE(bridge.onRoad(3));
}

TEST_CASE("В общей клетке русло должно проходить по обе стороны дороги") {
    auto map = smallMap();
    map.roads = {{{3, 4, 5}}};
    map.rivers = {{1, 4, 1}, {4, 7, 1}, {0, 4, 1}};
    const auto through = findRoadCrossings(VisualMap{map});
    REQUIRE(through.size() == 1);
    CHECK(through[0].x == 1.5f);
    CHECK(through[0].y == 1.5f);
    CHECK(through[0].angle == 0.0);

    map.rivers = {{0, 4, 1}, {4, 2, 1}};
    CHECK(findRoadCrossings(VisualMap{map}).empty());
    map.rivers = {{1, 4, 1}};
    CHECK(findRoadCrossings(VisualMap{map}).empty());
    map.rivers = {{1, 4, 1}, {4, 5, 1}};
    CHECK(findRoadCrossings(VisualMap{map}).empty());
}

TEST_CASE("Выход к реке и разворот на берегу не образуют переправу") {
    auto map = smallMap();
    map.rivers = {{1, 4, 1}, {4, 7, 1}};
    map.roads = {{{3, 4}}, {{4, 5}}, {{3, 4, 3}}};
    CHECK(findRoadCrossings(VisualMap{map}).empty());
    map.roads = {{{3, 4, 5}}};
    map.rivers.clear();
    CHECK(findRoadCrossings(VisualMap{map}).empty());
}

TEST_CASE("На повороте река может пересечь внутреннюю сторону угла") {
    auto map = smallMap();
    map.roads = {{{1, 4, 5}}, {{5, 4, 1}}};
    map.rivers = {{2, 4, 1}, {4, 6, 1}};
    const auto bridges = findRoadCrossings(VisualMap{map});
    REQUIRE(bridges.size() == 1);
    CHECK(bridges[0].angle == doctest::Approx(45.0));
    CHECK(bridges[0].roads.size() == 2);
}

} // namespace genesis
