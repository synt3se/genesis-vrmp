#include <cmath>

#include "doctest.h"

#include "cartography/rivers.hpp"
#include "cartography/terrain_assets.hpp"
#include "genesis/world.hpp"
#include "render/terrain_3d.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

PixelImage channels(const VisualMap& map, MapDisplay display, MapRegion region, int scale = 8) {
    PixelImage image{region.width * scale, region.height * scale, {}};
    image.pixels.resize(image.width * image.height);
    paintRivers(image, map, display, region);
    return image;
}

int thickness(const PixelImage& image, int x) {
    int count = 0;
    for (int y = 0; y < image.height; ++y) { count += image.pixels[idx(x, y, image.width)][3] != 0; }
    return count;
}

} // namespace

TEST_CASE("Ручей уже основного русла, река доходит до края карты и до озера") {
    World world;
    world.size = {5, 3};
    world.terrain.elevation.assign(15, .5f);
    world.terrain.elevation[9] = .2f;
    world.water = WaterBodies(world.size, world.terrain.elevation);
    world.hydro.rivers = {{2, -1, 1.f}, {5, 6, .5f}, {6, 7, 1.5f}, {7, 8, 2.f}, {8, 9, 3.f}};
    const auto image = channels(VisualMap{world}, {}, {0, 0, 5, 3});
    const auto wet = [&](int x, int y) { return image.pixels[idx(x, y, image.width)][3] != 0; };
    CHECK(thickness(image, 8) == 1);
    CHECK(thickness(image, 16) > 1);
    CHECK(wet(20, 0));
    for (int x = 4; x < 32; ++x) { CHECK(wet(x, 12)); }
    CHECK_FALSE(wet(36, 12));
}

TEST_CASE("В бессточной впадине река сужается до центра последней сухой клетки") {
    World world;
    world.size = {5, 3};
    world.terrain.elevation.assign(15, .6f);
    world.terrain.elevation[7] = .5f;
    world.terrain.elevation[8] = .4f;
    world.water = WaterBodies(world.size, world.terrain.elevation);
    world.hydro.downstream.assign(15, -1);
    world.hydro.downstream[6] = 7;
    world.hydro.downstream[7] = 8;
    world.hydro.downstream[8] = kInlandSink;
    world.hydro.channel.assign(15, 0);
    world.hydro.channel[6] = world.hydro.channel[7] = world.hydro.channel[8] = 1;
    world.hydro.rivers = {{6, 7, 3.4f}, {7, 8, 3.4f}};

    constexpr MapRegion full{0, 0, 5, 3};
    const VisualMap map{world};
    MapDisplay display{.layer = MapLayer::Water};
    const auto image = channels(map, display, full, 16);
    CHECK(thickness(image, 32) > thickness(image, 48));
    CHECK(thickness(image, 48) > thickness(image, 56));
    CHECK(thickness(image, 56) > 0);
    CHECK(thickness(image, 57) == 0);
    display.flowArrows = true;
    const auto arrows = channels(map, display, full, 16);
    CHECK(arrows.pixels[idx(51, 24, arrows.width)] != image.pixels[idx(51, 24, image.width)]);
    CHECK(arrows.pixels[idx(60, 24, arrows.width)][3] == 0);
}

TEST_CASE("Лёд покрывает только холодную часть русла и сохраняет стрелки течения") {
    World world;
    world.size = {3, 1};
    world.terrain.elevation = {.425f, .4f, .375f};
    world.terrain.samples.resize(3);
    world.terrain.baseTemperature = 1.f;
    world.water = WaterBodies(world.size, world.terrain.elevation);
    world.hydro.channel = {1, 1, 1};
    world.hydro.rivers = {{0, 1, 2.f}, {1, 2, 2.f}};
    const VisualMap map{world};
    constexpr MapRegion full{0, 0, 3, 1};
    for (auto layer : {MapLayer::Terrain, MapLayer::Water}) {
        for (bool threeD : {false, true}) {
            const auto image = channels(map, {.layer = layer, .threeD = threeD}, full, 16);
            CHECK(image.pixels[idx(15, 8, image.width)] == kIceColor);
            CHECK(image.pixels[idx(16, 8, image.width)] != kIceColor);
            CHECK(image.pixels[idx(16, 8, image.width)] == image.pixels[idx(32, 8, image.width)]);
        }
    }
    const auto arrows = channels(map, {.layer = MapLayer::Water, .flowArrows = true}, full, 16);
    CHECK(arrows.pixels[idx(15, 6, arrows.width)] != kIceColor);
    CHECK(arrows.pixels[idx(15, 6, arrows.width)][3] == 255);
}

TEST_CASE("Река со стрелками совпадает при обрезке участка, направление видно только на слое воды") {
    Snapshot snapshot;
    snapshot.width = 5;
    snapshot.height = 3;
    snapshot.elevation.assign(15, .5f);
    snapshot.rivers = {{0, 6, .5f}, {6, 7, 1.f}, {7, 8, 2.f}, {8, 14, 3.4f}};
    const VisualMap map{snapshot};
    constexpr MapRegion full{0, 0, 5, 3};
    MapDisplay display{.layer = MapLayer::Water, .flowArrows = true};
    for (int scale : {1, 4, 8, 16, 32}) {
        const auto all = channels(map, display, full, scale);
        const auto crop = channels(map, display, {1, 1, 3, 1}, scale);
        for (int y = 0; y < crop.height; ++y) {
            for (int x = 0; x < crop.width; ++x) {
                REQUIRE(crop.pixels[idx(x, y, crop.width)] == all.pixels[idx(x + scale, y + scale, all.width)]);
            }
        }
    }
    const auto forward = channels(map, display, full);
    for (auto& river : snapshot.rivers) { std::swap(river.from, river.to); }
    CHECK(channels(map, display, full).pixels != forward.pixels);
    display.layer = MapLayer::Terrain;
    const auto plain = channels(map, display, full);
    for (auto& river : snapshot.rivers) { std::swap(river.from, river.to); }
    display.flowArrows = false;
    CHECK(channels(map, display, full).pixels == plain.pixels);
    display.layer = MapLayer::Elevation;
    CHECK(channels(map, display, full).pixels == std::vector<Pixel>(40 * 24));
}

TEST_CASE("Климат окрашивает пиксели русла по клетке, непрозрачный фильтр скрывает реку") {
    World world;
    world.size = {2, 1};
    world.terrain.elevation.assign(2, .5f);
    world.terrain.samples = {{.humidityNoise = -.4f}, {.humidityNoise = .6f}};
    world.water = WaterBodies(world.size, world.terrain.elevation);
    world.hydro.rivers = {{0, 1, 2.f}};
    const VisualMap map{world};
    constexpr MapRegion full{0, 0, 2, 1};
    const auto plain = channels(map, {}, full);
    MapDisplay display{.mode2D = MapMode::Humidity};
    const auto filtered = channels(map, display, full);
    for (int x : {7, 8}) {
        const auto i = idx(x, 4, plain.width);
        const auto tint = climateColor(display.mode2D, world.climateAt(x / 8));
        CHECK(filtered.pixels[i] == mixRgb(plain.pixels[i], tint, display.climateOpacity));
    }
    display.climateOpacity = 1.f;
    auto image = paintMap(map, display);
    const auto before = image.pixels;
    paintRivers(image, map, display, full);
    CHECK(image.pixels == before);
}

TEST_CASE("Река в 3D следует поверхности, скрывается за хребтом и не меняет выбор клетки") {
    Snapshot snapshot;
    snapshot.width = 3;
    snapshot.height = 5;
    snapshot.elevation.assign(15, .5f);
    snapshot.rivers = {{7, 8, 2.f}};
    const VisualMap map{snapshot};
    MapDisplay display{.threeD = true};
    display.style.reliefExaggeration = 2.f;
    const OrbitCamera camera{.yaw = 0.f, .pitch = std::atan(.5f)};
    const auto render = [&](const VisualMap& view, const PixelImage* ground = nullptr) {
        return renderTerrain3D(view, paintMap(view, display), display, camera, 301, 301, ground);
    };
    const int center = idx(150, 150, 301);
    auto dry = map;
    dry.rivers = {};
    const auto frame = render(map);
    REQUIRE(frame.overlayPixels.size() == frame.cells.size());
    CHECK(frame.cells == render(dry).cells);
    CHECK(frame.cells[center] == 7);
    CHECK(frame.overlayPixels[center] == 1);
    const auto ground = paintTerrain(map, display, {0, 0, 3, 5}, {}, kGroundScale);
    const auto textured = render(map, &ground);
    CHECK(frame.overlayPixels == textured.overlayPixels);
    CHECK(frame.image.pixels[center] == textured.image.pixels[center]);
    display.layer = MapLayer::Water;
    const auto water = render(map);
    display.flowArrows = true;
    CHECK(render(map).image.pixels != water.image.pixels);
    snapshot.elevation[10] = .75f;
    const auto ridge = render(map);
    CHECK(ridge.cells[center] == 10);
    CHECK(ridge.overlayPixels[center] == 0);
    CHECK(ridge.image.pixels[center] == render(dry).image.pixels[center]);
    display.layer = MapLayer::Elevation;
    CHECK(render(map).overlayPixels.empty());
}

} // namespace genesis
