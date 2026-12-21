#include <cmath>

#include "doctest.h"

#include "cartography/resource_areas.hpp"
#include "cartography/rivers.hpp"
#include "cartography/settlements.hpp"
#include "render/terrain_3d.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

World crossing() {
    World world;
    world.size = {12, 7};
    world.terrain.elevation.assign(84, .5f);
    world.terrain.samples.resize(84);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    world.settlements = {{.center = 38, .cells = {25, 26, 27, 37, 38, 39, 49, 50, 51}}};
    // Две дороги из деревни пересекают реку в (7, 3) по одному мосту.
    world.roads = {{{39, 40, 41, 42, 43, 44, 45, 46}}, {{42, 43, 44, 33, 22}, Resource::Stone}};
    world.hydro.channel.resize(84);
    for (int i = 19; i <= 67; i += 12) {
        world.hydro.channel[i] = 1;
        if (i < 67) { world.hydro.rivers.push_back({i, i + 12, 2.f}); }
    }
    return world;
}

constexpr Pixel kGround{100, 145, 90, 255};
constexpr MapRegion kFull{0, 0, 12, 7};

PixelImage background(MapRegion region, int scale) {
    return {region.width * scale, region.height * scale,
            std::vector<Pixel>(region.width * region.height * scale * scale, kGround)};
}

} // namespace

TEST_CASE("Контур окружает деревню целиком, на общей дороге один мост поверх русла") {
    const auto world = crossing();
    const VisualMap map{world};
    auto image = background(kFull, 8);
    paintRivers(image, map, {}, kFull);
    const auto at = [&](int x, int y) { return image.pixels[idx(x, y, image.width)]; };
    const auto water = at(60, 28);
    const auto labels = paintSettlements(image, map, {.resources = false}, kFull);
    REQUIRE(labels.size() == 2);
    for (const auto& label : labels) {
        CHECK(label.x == (label.bridge ? 7.5f : 2.5f));
        CHECK(label.y == 3.5f);
    }
    const auto fill = at(20, 28);
    CHECK(fill[0] > fill[1]);
    CHECK(at(15, 28) == fill);
    CHECK(at(16, 28) == fill);
    CHECK(at(8, 28)[0] < fill[0]);
    CHECK(at(7, 28) == kGround);
    CHECK(at(44, 28)[0] > at(44, 29)[0]); // Светлая колея и тёмная обочина.
    CHECK(at(60, 28) != water);
    CHECK(at(60, 27) == at(60, 28));
    CHECK(at(60, 24) == water);
    CHECK(at(76, 20) != kGround);
}

TEST_CASE("Значок моста следует направлению дороги и повороту камеры") {
    auto world = crossing();
    world.roads = {{{31, 43, 55}}};
    world.hydro.channel.assign(world.size.area(), 0);
    world.hydro.channel[43] = 1;
    world.hydro.rivers.clear();
    const VisualMap map{world};
    auto image = background(kFull, 8);
    const auto labels = paintSettlements(image, map, {}, kFull);
    REQUIRE_FALSE(labels.empty());
    REQUIRE(labels.front().bridge);
    CHECK(labels.front().angle == 90.f);

    const OrbitCamera camera{.yaw = -std::acos(0.f), .pitch = .8f};
    const auto frame = renderTerrain3D(map, paintMap(map, {}), {.threeD = true}, camera, 320, 320);
    REQUIRE_FALSE(frame.settlementLabels.empty());
    REQUIRE(frame.settlementLabels.front().bridge);
    CHECK(std::abs(frame.settlementLabels.front().angle) < .001f);
}

TEST_CASE("Участки деревни и дорог у края окна совпадают с полной картой") {
    const auto world = crossing();
    const VisualMap map{world};
    constexpr MapRegion crop{3, 2, 5, 3};
    for (int scale : {1, 2, 4, 8, 16, 32}) {
        auto full = background(kFull, scale);
        auto part = background(crop, scale);
        REQUIRE(paintSettlements(full, map, {}, kFull).size() == 2);
        const auto labels = paintSettlements(part, map, {}, crop);
        REQUIRE(labels.size() == 1);
        CHECK(labels.front().bridge);
        CHECK(labels.front().x == 4.5f);
        for (int y = 0; y < part.height; ++y) {
            for (int x = 0; x < part.width; ++x) {
                if (part.pixels[idx(x, y, part.width)] !=
                    full.pixels[idx(crop.x * scale + x, crop.y * scale + y, full.width)]) {
                    FAIL("Прокрутка меняет границу деревни или дорогу");
                }
            }
        }
    }
}

TEST_CASE("Поселения скрыты на снимках, диагностических слоях и при выключенной подсветке поселений") {
    const auto world = crossing();
    const auto plain = background(kFull, 8);
    auto image = plain;
    const auto hidden = [&](const VisualMap& map, MapDisplay display) {
        CHECK(paintSettlements(image, map, display, kFull).empty());
        CHECK(image.pixels == plain.pixels);
    };
    hidden(VisualMap{world}, {.settlements = false});
    hidden(VisualMap{world}, {.layer = MapLayer::Water});
    hidden(VisualMap{world}, {.mode2D = MapMode::Temperature});
    Snapshot snapshot;
    snapshot.width = 12;
    snapshot.height = 7;
    snapshot.elevation = world.terrain.elevation;
    hidden(VisualMap{snapshot}, {});
}

TEST_CASE("В 3D склон скрывает значок вместе с дорогой или деревней, выбор клетки не меняется") {
    World world;
    world.size = {3, 5};
    world.terrain.elevation.assign(15, .5f);
    world.terrain.samples.resize(15);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    SUBCASE("Деревня") { world.settlements = {{.center = 7, .cells = {7}}}; }
    SUBCASE("Мост") {
        world.roads = {{{6, 7, 8}}};
        world.hydro.channel.resize(15);
        world.hydro.channel[7] = 1;
    }
    const VisualMap map{world};
    const OrbitCamera camera{.yaw = 0.f, .pitch = std::atan(.5f)};
    const auto render = [&](bool show) {
        MapDisplay display{.threeD = true, .settlements = show};
        display.style.reliefExaggeration = 2.f;
        return renderTerrain3D(map, paintMap(map, display), display, camera, 301, 301);
    };
    auto visible = render(true);
    const auto hidden = render(false);
    CHECK(hidden.settlementLabels.empty());
    CHECK(visible.cells == hidden.cells);
    REQUIRE(visible.settlementLabels.size() == 1);
    const auto& label = visible.settlementLabels.front();
    CHECK(visible.pick(int(label.x), int(label.y)) == 7);
    const int center = idx(150, 150, 301);
    REQUIRE(visible.overlayPixels.size() == visible.cells.size());
    CHECK(visible.overlayPixels[center] == 1);
    const auto ink = visible.image.pixels[center];
    CHECK(ink != hidden.image.pixels[center]);
    std::vector<Resource> iron(visible.cells.size(), Resource::Iron);
    REQUIRE_FALSE(paintResources(visible.image, {301, 301}, iron, visible.overlayPixels).empty());
    CHECK(visible.image.pixels[center] == ink);
    world.terrain.elevation[10] = .75f;
    const auto ridge = render(true);
    REQUIRE(ridge.pick(150, 150) == 10);
    CHECK(ridge.settlementLabels.empty());
    CHECK(ridge.overlayPixels[center] == 0);
    CHECK(ridge.image.pixels[center] == render(false).image.pixels[center]);
}

} // namespace genesis
