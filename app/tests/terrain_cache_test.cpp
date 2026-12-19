#include "doctest.h"

#include "cartography/map_image.hpp"
#include "terrain_cache.hpp"
#include "visual_map.hpp"

namespace genesis {

TEST_CASE("Пересечение нуля и отрицательных границ блоков не меняет ни одну клетку рельефа") {
    // Включаем всю начальную область со снежными вершинами и клетки к западу и северу от неё.
    const GenerationRequest request{.spec = {.width = 193, .height = 129}, .seed = 42, .origin = {-65, -1}};
    const GridSize size{request.spec.width, request.spec.height};
    TerrainCache cache;
    cache.configure(request.seed, request.spec.terrain);
    World world;
    REQUIRE(cache.assemble(request.origin, size, world));
    CHECK(world.origin == request.origin);
    CHECK(world.seed == request.seed);
    CHECK(cache.generatedTiles() == 12);
    Terrain expected;
    REQUIRE_FALSE(generateTerrainRegion(request, expected));
    CHECK(world.terrain.samples == expected.samples);
    CHECK(world.terrain.elevation == expected.elevation);
    CHECK(world.terrain.phenomena == expected.phenomena);

    REQUIRE(cache.assemble({-64, -1}, {130, 77}, world));
    CHECK(cache.generatedTiles() == 12);
    REQUIRE(cache.assemble({-129, -1}, {64, 1}, world));
    CHECK(cache.generatedTiles() == 13);
    REQUIRE(cache.assemble(request.origin, size, world));
    CHECK(cache.generatedTiles() == 13);
    CHECK(world.terrain.elevation == expected.elevation);
    CHECK(world.terrain.phenomena == expected.phenomena);
}

TEST_CASE("Кэш обновляет снежные шапки при изменении сплайнов и seed") {
    TerrainCache cache;
    TerrainSettings settings;
    World world;
    const auto refresh = [&](uint64_t seed) {
        REQUIRE(cache.configure(seed, settings));
        REQUIRE(cache.assemble({}, {128, 128}, world));
        Terrain expected;
        REQUIRE_FALSE(generateTerrainRegion({.spec = {.width = 128, .height = 128, .terrain = settings},
                                             .seed = seed}, expected));
        REQUIRE(world.terrain.phenomena.size() == 128 * 128);
        CHECK(world.terrain.phenomena == expected.phenomena);
    };

    refresh(42);
    const auto original = world.terrain.phenomena;
    bool snowy = false, bare = false;
    for (int32_t cell = 0; cell < world.size.area(); ++cell) {
        const bool snow = original[cell].has(CellPhenomenon::Snow);
        REQUIRE(world.hasSnow(cell) == snow);
        if (world.biomeAt(cell) == Biome::Mountain) {
            snowy |= snow;
            bare |= !snow;
        }
    }
    REQUIRE(snowy);
    REQUIRE(bare);

    // Заменяем оба горных профиля холмами, не меняя шумы.
    auto& heights = settings.splines.heights;
    heights[6] = heights[7] = heights[5];
    refresh(42);
    for (const auto& cell : world.terrain.phenomena) { REQUIRE_FALSE(cell.has(CellPhenomenon::Snow)); }
    settings.splines = {};
    refresh(42);
    CHECK(cache.generatedTiles() == 4);
    CHECK(world.terrain.phenomena == original);
    refresh(43);
    CHECK(world.terrain.phenomena != original);
}

TEST_CASE("Изменения сплайнов используют шумы, смена seed или масштаба удаляет старые блоки") {
    TerrainCache cache;
    TerrainSettings settings;
    cache.configure(42, settings);
    World world;
    REQUIRE(cache.assemble({-64, 0}, {128, 64}, world));
    REQUIRE(cache.size() == 2);
    const auto original = world.terrain;
    const MapDisplay temperature{.mode2D = MapMode::Temperature, .climateOpacity = 1.f};
    const MapDisplay humidity{.mode2D = MapMode::Humidity, .climateOpacity = 1.f};
    const auto originalColors = paintMap(VisualMap{world}, temperature);
    const auto originalHumidity = paintMap(VisualMap{world}, humidity);
    CHECK_FALSE(cache.configure(42, settings));
    settings.splines.setHeight(3, 0, 0, .28f);
    CHECK(cache.configure(42, settings));
    REQUIRE(cache.assemble({0, 0}, {64, 64}, world));
    REQUIRE(cache.assemble({-64, 0}, {128, 64}, world));
    CHECK(cache.generatedTiles() == 2);
    CHECK(world.terrain.samples == original.samples);
    CHECK(world.terrain.elevation != original.elevation);
    CHECK(world.water.level() == .28f);
    CHECK(paintMap(VisualMap{world}, temperature).pixels != originalColors.pixels);
    CHECK(paintMap(VisualMap{world}, humidity).pixels == originalHumidity.pixels);

    CHECK(cache.configure(43, settings));
    CHECK(cache.size() == 0);
    REQUIRE(cache.assemble({-64, 0}, {128, 64}, world));
    CHECK(world.terrain.samples != original.samples);
    CHECK(cache.generatedTiles() == 4);
    settings.erosionScale = 1024;
    CHECK(cache.configure(43, settings));
    CHECK(cache.size() == 0);
    REQUIRE(cache.assemble({-64, 0}, {128, 64}, world));
    Terrain expected;
    REQUIRE_FALSE(generateTerrainRegion({.spec = {.width = 128, .height = 64, .terrain = settings},
                                         .seed = 43, .origin = {-64, 0}}, expected));
    CHECK(world.terrain.elevation == expected.elevation);
    CHECK(world.terrain.samples == expected.samples);
}

TEST_CASE("При заполнении кэша вытесняется давно не использованный блок") {
    TerrainCache cache(2);
    World world;
    const auto load = [&](int32_t x) {
        REQUIRE(cache.assemble({x, 0}, {1, 1}, world));
        CHECK(cache.size() <= 2);
        return world.terrain.elevation.front();
    };
    load(0);
    const auto previous = load(64);
    load(1);
    load(128);
    load(0);
    CHECK(cache.generatedTiles() == 3);
    CHECK(load(64) == previous);
    CHECK(cache.generatedTiles() == 4);
    CHECK_FALSE(cache.assemble({limits::cellCoordinate.max, 0}, {2, 1}, world));
}

TEST_CASE("Кэш сохраняет климат при прокрутке и сбрасывает шумы при смене масштаба климата") {
    TerrainCache cache;
    TerrainSettings settings;
    cache.configure(42, settings);
    World first, second;
    REQUIRE(cache.assemble({-61, -33}, {96, 96}, first));
    const auto generated = cache.generatedTiles();
    REQUIRE(cache.assemble({-53, -25}, {80, 80}, second));
    CHECK(cache.generatedTiles() == generated);
    for (int i = 0; i < second.size.area(); ++i) {
        const int x = cellX(i, second.size.width) + 8;
        const int y = cellY(i, second.size.width) + 8;
        REQUIRE(first.climateAt(idx(x, y, first.size.width)) == second.climateAt(i));
    }
    SUBCASE("Температура") { settings.temperatureScale = 1024.f; }
    SUBCASE("Влажность") { settings.humidityScale = 512.f; }
    CHECK(cache.configure(42, settings));
    CHECK(cache.size() == 0);
    REQUIRE(cache.assemble(first.origin, first.size, second));
    CHECK(first.terrain.elevation == second.terrain.elevation);
    CHECK(first.terrain.samples != second.terrain.samples);
}

TEST_CASE("Сдвиг окна сохраняет подсветку и тип водоёмов на общей части карты") {
    TerrainCache cache;
    cache.configure(43, {});
    World a, b;
    constexpr int pad = kSeaSpan;
    REQUIRE(cache.assemble({-pad, -pad}, {128 + 2 * pad, 128 + 2 * pad}, a));
    REQUIRE(cache.assemble({32 - pad, 19 - pad}, {128 + 2 * pad, 128 + 2 * pad}, b));
    for (auto display : {MapDisplay{}, MapDisplay{.layer = MapLayer::Water}, MapDisplay{.layer = MapLayer::Elevation},
                         MapDisplay{.layer = MapLayer::Continentalness}, MapDisplay{.layer = MapLayer::Erosion},
                         MapDisplay{.layer = MapLayer::PeaksValleys}, MapDisplay{.mode2D = MapMode::Temperature},
                         MapDisplay{.mode2D = MapMode::Humidity}}) {
        display.style.reliefExaggeration = 80.f;
        const MapRegion crop{pad, pad, 128, 128};
        const auto first = paintMap(VisualMap{a}, display, crop);
        const auto second = paintMap(VisualMap{b}, display, crop);
        REQUIRE(first.pixels.size() == 128 * 128);
        REQUIRE(second.pixels.size() == first.pixels.size());
        const auto forward = paintMap(VisualMap{b}, display, crop, {&first, 32, 19});
        CHECK(forward.pixels == second.pixels);
        const auto back = paintMap(VisualMap{a}, display, crop, {&second, -32, -19});
        CHECK(back.pixels == first.pixels);
    }
}

} // namespace genesis
