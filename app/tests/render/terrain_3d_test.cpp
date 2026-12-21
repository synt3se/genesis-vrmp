#include <cmath>
#include <numbers>

#include "doctest.h"

#include "cartography/map_image.hpp"
#include "genesis/generation.hpp"
#include "render/terrain_3d.hpp"
#include "visual_map.hpp"

namespace genesis {

TEST_CASE("Вид сверху сохраняет ориентацию карты, выбор клетки и рамку") {
    Snapshot snapshot;
    snapshot.width = 3;
    snapshot.height = 2;
    snapshot.elevation = {.1f, .5f, .3f, .4f, .8f, .2f};
    const VisualMap map{snapshot};
    const auto colors = paintMap(map, {.layer = MapLayer::Elevation});
    OrbitCamera camera{.yaw = 0, .pitch = std::numbers::pi_v<float> / 2};
    const auto frame = renderTerrain3D(map, colors, {}, camera, 300, 200);
    CHECK(frame.pick(0, 0) == -1);
    CHECK(frame.pick(-1, 150) == -1);
    CHECK(frame.pick(300, 200) == -1);
    for (int i = 0; i < 6; ++i) {
        CHECK(frame.pick(56 + 94 * (i % 3), 53 + 94 * (i / 3)) == i);
    }
    CHECK(renderTerrain3D(map, {}, {}, camera, 300, 200).cells.empty());
    CHECK(renderTerrain3D(map, colors, {}, camera, 0, 200).cells.empty());
}

TEST_CASE("Водоёмы дают ровную поверхность, слой высот показывает дно") {
    Snapshot snapshot;
    snapshot.width = snapshot.height = 3;
    snapshot.elevation.assign(9, .5f);
    snapshot.water.assign(9, WaterKind::Lake);
    snapshot.depths.assign(9, 0.f);
    const VisualMap map{snapshot};
    const auto colors = paintMap(map, {.layer = MapLayer::Water});
    MapDisplay display;
    display.style.reliefExaggeration = 3.f;
    const auto flat = renderTerrain3D(map, colors, display, {}, 200, 200);
    snapshot.elevation[4] = .125f;
    snapshot.depths[4] = .375f;
    CHECK(renderTerrain3D(map, colors, display, {}, 200, 200).cells == flat.cells);
    display.layer = MapLayer::Elevation;
    const auto bottom = renderTerrain3D(map, colors, display, {}, 200, 200);
    CHECK(bottom.cells != flat.cells);
    for (const auto layer : {MapLayer::Continentalness, MapLayer::Erosion, MapLayer::PeaksValleys}) {
        display.layer = layer;
        CHECK(renderTerrain3D(map, colors, display, {}, 200, 200).cells == bottom.cells);
    }
}

TEST_CASE("Поворот, масштаб и сетка меняют только изображение") {
    WorldGenerator generator;
    REQUIRE_FALSE(generator.generateTerrain({.seed = 42}));
    const VisualMap map{generator};
    const auto original = generator.world().terrain.elevation;
    const auto colors = paintMap(map, {.layer = MapLayer::Elevation});
    OrbitCamera camera;
    MapDisplay display{.layer = MapLayer::Elevation};
    const auto base = renderTerrain3D(map, colors, display, camera, 320, 240);
    REQUIRE(base.pick(160, 120) >= 0);
    display.wireframe = true;
    const auto mesh = renderTerrain3D(map, colors, display, camera, 320, 240);
    CHECK(mesh.cells == base.cells);
    CHECK(mesh.image.pixels != base.image.pixels);
    camera.rotate(100, -12);
    const auto rotated = renderTerrain3D(map, colors, display, camera, 320, 240);
    CHECK(rotated.cells != base.cells);
    camera.zoomAt(32.f, -18.f, 4.f);
    CHECK((32.f - camera.offsetX) / camera.zoom == doctest::Approx(32.f));
    CHECK((-18.f - camera.offsetY) / camera.zoom == doctest::Approx(-18.f));
    CHECK(renderTerrain3D(map, colors, display, camera, 320, 240).cells != rotated.cells);
    CHECK(generator.world().terrain.elevation == original);
}

TEST_CASE("Инспектор выбирает ближнюю вершину, перекрывающую центр карты") {
    Snapshot snapshot;
    snapshot.width = 3;
    snapshot.height = 5;
    snapshot.elevation.assign(15, .5f);
    const VisualMap map{snapshot};
    MapDisplay display{.layer = MapLayer::Elevation};
    display.style.reliefExaggeration = 2.f;
    OrbitCamera camera{.yaw = 0.f, .pitch = std::atan(.5f)};
    const auto center = [&] {
        return renderTerrain3D(map, paintMap(map, {.layer = MapLayer::Elevation}), display, camera, 301, 301).pick(150, 150);
    };
    CHECK(center() == 7);
    snapshot.elevation[10] = .75f;
    CHECK(center() == 10);
    camera.yaw = std::numbers::pi_v<float>;
    CHECK(center() == 7);
    snapshot.elevation[4] = .75f;
    CHECK(center() == 4);
}

TEST_CASE("Между озёрами, касающимися углами, остаётся суша") {
    Snapshot snapshot;
    snapshot.width = snapshot.height = 2;
    snapshot.elevation.assign(4, .5f);
    snapshot.water = {WaterKind::Dry, WaterKind::Lake, WaterKind::Lake, WaterKind::Dry};
    const VisualMap map{snapshot};
    const OrbitCamera camera{.yaw = 0.f, .pitch = std::numbers::pi_v<float> / 2};
    const auto frame = renderTerrain3D(map, paintMap(map, {.layer = MapLayer::Water}), {}, camera, 201, 201);
    REQUIRE(frame.pick(100, 100) >= 0);
    CHECK_FALSE(map.isWater(frame.pick(100, 100)));
    CHECK(map.isWater(frame.pick(147, 53)));
}

TEST_CASE("Диагональная река проходит между высокими берегами по ребру сетки") {
    World world;
    world.size = {2, 2};
    world.terrain.elevation = {.6f, .9f, .9f, .4f};
    world.water = WaterBodies(world.size, world.terrain.elevation);
    SUBCASE("На юго-восток") { world.hydro.rivers = {{0, 3, 1.f}}; }
    SUBCASE("На северо-запад") {
        std::swap(world.terrain.elevation[0], world.terrain.elevation[3]);
        world.hydro.rivers = {{3, 0, 1.f}};
    }
    const VisualMap map{world};
    const auto colors = paintMap(map, {.layer = MapLayer::Elevation});
    const OrbitCamera camera{.yaw = 0.f, .pitch = std::numbers::pi_v<float> / 4};
    const auto render = [&](const VisualMap& view, MapLayer layer) {
        MapDisplay display{.layer = layer, .threeD = true};
        display.style.reliefExaggeration = 1.f;
        return renderTerrain3D(view, colors, display, camera, 201, 201);
    };
    // У середины русла высота 0,5, поэтому она проецируется в центр экрана.
    for (auto layer : {MapLayer::Terrain, MapLayer::Water}) {
        const auto frame = render(map, layer);
        const int center = frame.pick(100, 100);
        CHECK((center == 0 || center == 3));
        REQUIRE(frame.overlayPixels.size() == frame.cells.size());
        CHECK(frame.overlayPixels[idx(100, 100, 201)] == 1);
    }
    Snapshot snapshot;
    snapshot.width = snapshot.height = 2;
    snapshot.elevation = world.terrain.elevation;
    snapshot.rivers = world.hydro.rivers;
    const auto heights = render(map, MapLayer::Elevation);
    const int bank = heights.pick(100, 100);
    CHECK((bank == 1 || bank == 2));
    CHECK(render(VisualMap{snapshot}, MapLayer::Terrain).cells == heights.cells);
}

TEST_CASE("Диагональное устье доходит до середины ребра и не закрашивает воду") {
    World world;
    world.size = {2, 2};
    world.terrain.elevation = {.6f, .9f, .9f, .1f};
    world.water = WaterBodies(world.size, world.terrain.elevation);
    world.hydro.rivers = {{0, 3, 1.f}};
    const VisualMap map{world};
    const MapDisplay display{.layer = MapLayer::Water, .threeD = true};
    const OrbitCamera camera{.yaw = 0.f, .pitch = std::numbers::pi_v<float> / 2};
    const auto frame = renderTerrain3D(map, paintMap(map, display), display, camera, 201, 201);
    REQUIRE(frame.overlayPixels.size() == frame.cells.size());
    CHECK(frame.pick(85, 85) == 0);
    CHECK(frame.overlayPixels[idx(85, 85, 201)] == 1);
    CHECK(frame.pick(115, 115) == 3);
    CHECK(frame.overlayPixels[idx(115, 115, 201)] == 0);
}

} // namespace genesis
