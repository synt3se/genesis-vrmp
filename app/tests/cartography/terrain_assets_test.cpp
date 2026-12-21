#include <vector>

#include "doctest.h"

#include "cartography/terrain_assets.hpp"
#include "genesis/generation.hpp"
#include "render/terrain_3d.hpp"
#include "terrain_cache.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

// На каждом тайле своя яркость чередующихся полос, среднее везде 128.
TerrainAssets stripedAtlas() {
    TerrainAssets assets;
    assets.atlas = {128, 96, {}};
    for (int y = 0; y < 96; ++y) {
        for (int x = 0; x < 128; ++x) {
            const int tile = x / 32 + 4 * (y / 32);
            const auto red = static_cast<uint8_t>(128 + (x % 2 ? -1 : 1) * (tile + 1));
            assets.atlas.pixels.push_back({red, 128, 128, 255});
        }
    }
    return assets;
}

} // namespace

TEST_CASE("Тайлы моря, горы и снежной шапки выбираются по типу воды и сохранённому флагу") {
    World world;
    world.size = {3, 1};
    world.terrain.elevation = {.1f, .8f, .8f};
    world.terrain.samples.resize(3);
    world.terrain.phenomena.resize(3);
    world.terrain.phenomena[2].set(CellPhenomenon::Snow);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    const VisualMap map{world};
    const auto assets = stripedAtlas();
    const MapRegion region{0, 0, 3, 1};
    const auto image = paintTerrain(map, {}, region, assets, 8);
    REQUIRE(image.valid());
    REQUIRE(image.width == 24);
    REQUIRE(image.height == 8);
    CHECK(image.pixels[2][0] - image.pixels[3][0] == 2);
    // В центре клетки породы сосед слева — вода, поэтому тон не меняется.
    CHECK(image.pixels[10][0] - image.pixels[11][0] == 18);
    CHECK(image.pixels[20][0] - image.pixels[21][0] == 20);
    CHECK_FALSE(paintTerrain(map, {}, {1, 0, 3, 1}, assets, 8).valid());
    CHECK_FALSE(paintTerrain(map, {}, region, assets, 0).valid());

    for (auto layer : {MapLayer::Elevation, MapLayer::Water, MapLayer::Continentalness,
                       MapLayer::Erosion, MapLayer::PeaksValleys}) {
        const MapDisplay display{.layer = layer};
        CHECK(paintTerrain(map, display, region, assets, 8).pixels == paintMap(map, display).pixels);
    }
    CHECK(paintTerrain(map, {}, region, assets, 1).pixels == paintMap(map, {}).pixels);
}

TEST_CASE("Снег на равнине и лёд водоёмов используют снежный тайл, лёд в русле оставляет грунт") {
    World world;
    world.size = {5, 3};
    world.terrain.elevation.assign(15, .4f);
    world.terrain.elevation[0] = world.terrain.elevation[7] = .2f;
    world.terrain.samples.resize(15);
    world.terrain.phenomena.resize(15);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    REQUIRE(world.biomeAt(0) == Biome::Sea);
    REQUIRE(world.biomeAt(7) == Biome::Lake);
    world.terrain.phenomena[0].set(CellPhenomenon::Ice);
    world.terrain.phenomena[7].set(CellPhenomenon::Ice);
    world.terrain.phenomena[1].set(CellPhenomenon::Snow);
    world.terrain.phenomena[3].set(CellPhenomenon::Ice);
    const VisualMap map{world};
    constexpr MapRegion region{0, 0, 5, 3};
    const auto assets = stripedAtlas();
    for (bool threeD : {false, true}) {
        const MapDisplay display{.threeD = threeD};
        const auto plain = paintTerrain(map, display, region, {}, 8);
        const auto textured = paintTerrain(map, display, region, assets, 8);
        REQUIRE(plain.valid());
        REQUIRE(textured.valid());
        const auto stripe = [&](int x, int y) {
            const int i = idx(8 * x + 3, 8 * y + 3, plain.width);
            return plain.pixels[i][0] - textured.pixels[i][0];
        };
        CHECK(stripe(0, 0) == 10);
        CHECK(stripe(2, 1) == 10);
        CHECK(stripe(1, 0) == 10);
        CHECK(stripe(3, 0) == 4);
    }
}

TEST_CASE("Иней покрывает всю крону дерева, в том числе в соседней клетке за краем окна") {
    World world;
    world.size = {1, 2};
    world.origin = {0, -1};
    world.seed = 5; // Дерево в (0, 0), верхушка попадает в (0, −1).
    world.terrain.elevation.assign(2, .4f);
    world.terrain.samples.resize(2);
    world.terrain.phenomena.resize(2);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    world.terrain.samples[1].humidityNoise = .5f;
    auto kind = DecorKind::Broadleaf;
    SUBCASE("Лес") { REQUIRE(world.biomeAt(1) == Biome::Forest); }
    SUBCASE("Тайга") {
        world.terrain.samples[1].temperatureNoise = -.3f;
        REQUIRE(world.biomeAt(1) == Biome::Taiga);
        kind = DecorKind::Spruce;
    }
    TerrainAssets assets;
    constexpr Pixel leaves{20, 84, 36, 255};
    assets.decor[static_cast<int>(kind)] = {96, 64, std::vector<Pixel>(96 * 64, leaves)};
    const VisualMap map{world};
    constexpr MapRegion full{0, 0, 1, 2};
    const auto summer = paintTerrain(map, {}, full, assets, 8);
    REQUIRE(summer.valid());
    constexpr int crown = idx(4, 6, 8), trunk = idx(4, 12, 8);
    REQUIRE(summer.pixels[crown] == leaves);
    REQUIRE(summer.pixels[trunk] == leaves);
    if (kind == DecorKind::Spruce) {
        applyTemperatures(world.terrain, -20.f, 0.f, *world.water.level());
        REQUIRE(world.biomeAt(1) == Biome::Taiga);
        REQUIRE(world.hasSnow(1));
    } else {
        world.terrain.phenomena[1].set(CellPhenomenon::Snow);
    }
    const auto winter = paintTerrain(map, {}, full, assets, 8);
    REQUIRE(winter.valid());
    CHECK(winter.pixels[trunk][0] > leaves[0]);
    CHECK(winter.pixels[crown][0] > winter.pixels[trunk][0]);
    CHECK(winter.pixels[crown][0] < kSnowColor[0]);
    const auto lower = paintTerrain(map, {}, {0, 1, 1, 1}, assets, 8);
    const auto reused = paintTerrain(map, {}, full, assets, 8, {&lower, 0, -8});
    CHECK(reused.pixels == winter.pixels);
    const auto upper = paintTerrain(map, {}, {0, 0, 1, 1}, assets, 8);
    REQUIRE(upper.valid());
    CHECK(upper.pixels[crown] == winter.pixels[crown]);
}

TEST_CASE("Похолодание меняет цвет температурного слоя, но не добавляет деревьев на открытой местности") {
    TerrainAssets trees;
    for (auto kind : {DecorKind::Spruce, DecorKind::Broadleaf}) {
        trees.decor[static_cast<int>(kind)] = {96, 64, std::vector<Pixel>(96 * 64, {20, 84, 36, 255})};
    }
    const auto check = [&](Biome initial, Biome cooled, TerrainSample sample, float height = .4f,
                           const TerrainSettings& settings = {.baseTemperature = -20.f}) {
        World world;
        world.seed = 5; // В лесу и тайге в этой же клетке рисуется дерево.
        world.size = {2, 1};
        world.terrain.elevation = {height, .2f};
        world.terrain.samples = {sample, {}};
        world.water = WaterBodies(world.size, world.terrain.elevation);
        REQUIRE(world.biomeAt(0) == initial);
        applyTemperatures(world.terrain, settings.baseTemperature, settings.seasonalOffset, *world.water.level());
        REQUIRE(world.hasSnow(0));
        CHECK(world.biomeAt(0) == cooled);
        const VisualMap map{world};
        constexpr MapRegion region{0, 0, 1, 1};
        MapDisplay display{.style = {.ambient = 1.f}};
        const auto ground = paintTerrain(map, display, region, {}, 8);
        REQUIRE(ground.valid());
        CHECK(ground.pixels.front() == kSnowColor);
        CHECK(paintTerrain(map, display, region, trees, 8).pixels == ground.pixels);

        display.mode2D = MapMode::Temperature;
        auto seasonal = world.generationClimateAt(0);
        seasonal.temperature += settings.seasonalOffset;
        CHECK(world.climateAt(0) == seasonal);
        const auto tint = climateColor(display.mode2D, seasonal);
        const auto expected = mixRgb(kSnowColor, tint, display.climateOpacity);
        for (int scale : {1, 8}) {
            const auto colored = paintTerrain(map, display, region, trees, scale);
            REQUIRE(colored.valid());
            CHECK(colored.pixels.front() == expected);
        }
    };
    SUBCASE("Луг") { check(Biome::Meadow, Biome::Meadow, {}); }
    SUBCASE("Пустыня становится лугом") {
        check(Biome::Desert, Biome::Meadow, {.temperatureNoise = .5f, .humidityNoise = -.5f});
    }
    SUBCASE("Зимой пустыня остаётся пустыней под снегом") {
        check(Biome::Desert, Biome::Desert, {.temperatureNoise = .5f, .humidityNoise = -.5f},
              .4f, {.seasonalOffset = -30.f});
    }
    SUBCASE("Пляж") { check(Biome::Beach, Biome::Beach, {}, .305f); }
    SUBCASE("Болото у воды становится пляжем") {
        check(Biome::Swamp, Biome::Beach, {.humidityNoise = .5f}, .305f);
    }
}

TEST_CASE("Снег скрывает луговые растения, лёд в русле их не меняет") {
    World world;
    world.size = {1, 1};
    world.terrain.elevation = {.4f};
    world.terrain.samples.resize(1);
    world.terrain.phenomena.resize(1);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    TerrainAssets assets;
    assets.decor[static_cast<int>(DecorKind::Shrub)] = {96, 64, std::vector<Pixel>(96 * 64, {8, 64, 8, 255})};
    const VisualMap map{world};
    constexpr MapRegion region{0, 0, 1, 1};
    const auto plain = paintTerrain(map, {}, region, assets, 8);
    REQUIRE(plain.pixels != paintTerrain(map, {}, region, {}, 8).pixels);
    world.terrain.phenomena[0].set(CellPhenomenon::Ice);
    CHECK(paintTerrain(map, {}, region, assets, 8).pixels == plain.pixels);
    world.terrain.phenomena[0].set(CellPhenomenon::Snow);
    CHECK(paintTerrain(map, {}, region, assets, 8).pixels == paintTerrain(map, {}, region, {}, 8).pixels);
}

TEST_CASE("Декор и текстура не смещаются при смене окна и повторном использовании пикселей") {
    TerrainCache cache;
    cache.configure(42, {});
    World a, b;
    constexpr int pad = kSeaSpan;
    const GridSize size{64 + 2 * pad, 64 + 2 * pad};
    REQUIRE(cache.assemble({-pad - 15, -pad - 2}, size, a));
    REQUIRE(cache.assemble({-pad - 4, -pad + 3}, size, b));
    const MapRegion region{pad, pad, 64, 64};
    auto assets = stripedAtlas();
    const auto plain = paintTerrain(VisualMap{a}, {}, region, assets, 8);
    // Полупрозрачные кадры выявляют повторное наложение на скопированный участок.
    for (auto& sheet : assets.decor) {
        sheet = {96, 64, std::vector<Pixel>(96 * 64, {190, 10, 190, 128})};
    }
    const auto first = paintTerrain(VisualMap{a}, {}, region, assets, 8);
    REQUIRE(first.valid());
    CHECK(first.pixels != plain.pixels);
    const auto second = paintTerrain(VisualMap{b}, {}, region, assets, 8);
    REQUIRE(second.valid());
    const auto reused = paintTerrain(VisualMap{b}, {}, region, assets, 8, {&first, 11 * 8, 5 * 8});
    CHECK(reused.pixels == second.pixels);
    const auto back = paintTerrain(VisualMap{a}, {}, region, assets, 8, {&second, -11 * 8, -5 * 8});
    CHECK(back.pixels == first.pixels);

    MapDisplay filter{.mode2D = MapMode::Humidity, .climateOpacity = 0.f};
    CHECK(paintTerrain(VisualMap{a}, filter, region, assets, 8).pixels == first.pixels);
    filter.climateOpacity = 1.f;
    const auto opaque = paintTerrain(VisualMap{a}, filter, region, assets, 8);
    const auto climate = paintMap(VisualMap{a}, filter, region);
    REQUIRE(opaque.valid());
    REQUIRE(climate.valid());
    for (int y = 0; y < opaque.height; ++y) {
        for (int x = 0; x < opaque.width; ++x) {
            if (opaque.pixels[idx(x, y, opaque.width)] != climate.pixels[idx(x / 8, y / 8, climate.width)]) {
                FAIL("Непрозрачный фильтр пропустил текстуру или декор");
            }
        }
    }
}

TEST_CASE("Текстура на поверхности 3D сохраняет выбор клетки и не попадает на слой высот") {
    Snapshot snapshot;
    snapshot.width = snapshot.height = 2;
    snapshot.elevation = {.2f, .4f, .4f, .4f};
    snapshot.water = {WaterKind::Lake, WaterKind::Dry, WaterKind::Dry, WaterKind::Dry};
    snapshot.depths = {.2f, 0.f, 0.f, 0.f};
    const VisualMap map{snapshot};
    MapDisplay display{.threeD = true};
    const auto ground = paintTerrain(map, display, {0, 0, 2, 2}, stripedAtlas(), kGroundScale);
    REQUIRE(ground.valid());
    const auto check = [&](bool textured) {
        const auto colors = paintMap(map, display);
        const auto flat = renderTerrain3D(map, colors, display, {}, 240, 240);
        const auto frame = renderTerrain3D(map, colors, display, {}, 240, 240, &ground);
        REQUIRE(frame.image.valid());
        CHECK(frame.cells == flat.cells);
        CHECK((frame.image.pixels != flat.image.pixels) == textured);
    };
    check(true);
    display.wireframe = true;
    check(true);
    display.layer = MapLayer::Elevation;
    check(false);
}

} // namespace genesis
