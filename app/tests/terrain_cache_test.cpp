#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>

#include "doctest.h"

#include "cartography/map_image.hpp"
#include "cartography/rivers.hpp"
#include "cartography/settlements.hpp"
#include "scrolling_window.hpp"
#include "terrain_cache.hpp"
#include "visual_map.hpp"
#include "window_cache.hpp"

namespace genesis {
namespace {

void checkLandscape(const World& world, const World& fresh) {
    REQUIRE(world.origin == fresh.origin);
    REQUIRE(world.size.width == fresh.size.width);
    REQUIRE(world.size.height == fresh.size.height);
    CHECK(world.terrain.samples == fresh.terrain.samples);
    CHECK(world.terrain.elevation == fresh.terrain.elevation);
    CHECK(world.terrain.climate == fresh.terrain.climate);
    CHECK(world.terrain.phenomena == fresh.terrain.phenomena);
    CHECK(world.water.level() == fresh.water.level());
    CHECK(world.hydro.order == fresh.hydro.order);
    CHECK(world.hydro.downstream == fresh.hydro.downstream);
    CHECK(world.hydro.flow == fresh.hydro.flow);
    CHECK(world.hydro.channel == fresh.hydro.channel);
    CHECK(world.hydro.rivers == fresh.hydro.rivers);
    CHECK(world.settlements == fresh.settlements);
    CHECK(world.roads == fresh.roads);
    CHECK(world.supplies == fresh.supplies);
    for (int i = 0; i < world.size.area(); ++i) {
        if (world.water.at(i) != fresh.water.at(i) || world.climateAt(i) != fresh.climateAt(i) ||
            world.biomeAt(i) != fresh.biomeAt(i) || world.resourceAt(i) != fresh.resourceAt(i) ||
            world.potentialResourceAt(i) != fresh.potentialResourceAt(i)) {
            FAIL("Отличие от новой сборки в клетке " << i);
        }
    }
}

} // namespace

TEST_CASE("Прокрутка меняет готовые окна в фоне и возвращает прежние клетки из памяти") {
    ScrollingWindow window;
    GenerationRequest request{.seed = 42};
    window.configure(request);
    constexpr GridSize area{120, 120};
    REQUIRE(window.prepare({}, area));
    const auto first = window.world().origin;
    const auto* samples = window.world().terrain.samples.data();
    const auto* channels = window.world().hydro.channel.data();
    REQUIRE(window.prepare({16, 0}, area));
    CHECK_FALSE(window.pending());
    CHECK(window.world().terrain.samples.data() == samples);

    constexpr GridOrigin west{-128, 0};
    REQUIRE(window.prepare(west, area));
    REQUIRE(window.pending());
    CHECK(window.world().origin == first);
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!window.ready() && std::chrono::steady_clock::now() < limit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(window.ready());
    REQUIRE(window.prepare(west, area));
    CHECK(window.world().origin.x == first.x - kDistrictSide);
    REQUIRE(window.prepare({}, area));
    CHECK_FALSE(window.pending());
    CHECK(window.world().terrain.samples.data() == samples);
    CHECK(window.world().hydro.channel.data() == channels);

    // Смена настроек до готовности нового окна исключает публикацию старых данных.
    REQUIRE(window.prepare({128, 0}, area));
    REQUIRE(window.pending());
    request.spec.terrain.seasonalOffset = -34.f;
    window.configure(request);
    CHECK_FALSE(window.pending());
    CHECK(window.world().terrain.seasonalOffset == -34.f);
    CHECK(window.world().terrain.samples.data() == samples);
    REQUIRE(window.prepare(west, area));
    CHECK(window.pending());
}

TEST_CASE("Возврат в готовое окно сохраняет все данные без копирования и требует точного совпадения границ") {
    TerrainCache tiles;
    tiles.configure(42, {});
    constexpr GridOrigin origin{-8, -8};
    constexpr GridSize size{144, 144};
    constexpr int pad = 8;
    World world;
    REQUIRE(tiles.assemble(origin, size, world, pad));
    const auto expected = world;
    const auto* samples = world.terrain.samples.data();
    const auto* flow = world.hydro.flow.data();

    WindowCache cache;
    cache.store(std::move(world), pad);
    CHECK_FALSE(cache.take({-7, -8}, size, pad));
    CHECK_FALSE(cache.take({-8, -7}, size, pad));
    CHECK_FALSE(cache.take(origin, {143, 144}, pad));
    CHECK_FALSE(cache.take(origin, {144, 143}, pad));
    CHECK_FALSE(cache.take(origin, size, pad - 1));
    const auto restored = cache.take(origin, size, pad);
    REQUIRE(restored);
    CHECK(restored->terrain.samples.data() == samples);
    CHECK(restored->hydro.flow.data() == flow);
    checkLandscape(*restored, expected);
    CHECK_FALSE(cache.take(origin, size, pad));
}

TEST_CASE("Кэш окон учитывает резерв массивов и вытесняет самое старое окно") {
    constexpr GridSize size{32, 32};
    const auto window = [size](int x) {
        World world;
        world.origin = {x, 0};
        world.size = size;
        world.terrain.elevation.assign(size.area(), .4f);
        world.terrain.samples.resize(size.area());
        return world;
    };
    // Вмещаются два таких окна, но не три.
    WindowCache cache(64 * 1024);
    cache.store(window(0), 0);
    cache.store(window(32), 0);
    auto latest = window(0);
    latest.terrain.elevation[0] = .5f;
    cache.store(std::move(latest), 0);
    cache.store(window(64), 0);
    CHECK_FALSE(cache.take({32, 0}, size, 0));

    // Окно с большой ёмкостью вложенного массива не вытесняет остальные.
    auto large = window(96);
    large.roads.resize(1);
    large.roads.front().cells.reserve(20 * 1024);
    cache.store(std::move(large), 0);
    CHECK_FALSE(cache.take({96, 0}, size, 0));
    const auto first = cache.take({0, 0}, size, 0);
    REQUIRE(first);
    CHECK(first->terrain.elevation[0] == .5f);
    CHECK_FALSE(cache.take({0, 0}, size, 0));
    REQUIRE(cache.take({64, 0}, size, 0));
    cache.store(window(128), 0);
    cache.clear();
    CHECK_FALSE(cache.take({128, 0}, size, 0));
    cache.store(window(160), 0);
    cache.store(window(192), 0);
    CHECK(cache.take({160, 0}, size, 0));
    CHECK(cache.take({192, 0}, size, 0));
}

TEST_CASE("Сдвиг окна через границу районов и смена сезона сохраняют поселения, дороги и мосты") {
    TerrainCache cache;
    cache.configure(42, {});
    constexpr int pad = kMapPadding;
    const auto overlay = [](const World& world) {
        const MapRegion region{-16 - world.origin.x, -16 - world.origin.y, 160, 160};
        PixelImage image{640, 640, std::vector<Pixel>(640 * 640)};
        const auto labels = paintSettlements(image, VisualMap{world}, {}, region);
        CHECK(std::ranges::any_of(labels, [](const auto& label) { return !label.bridge; }));
        CHECK(std::ranges::any_of(labels, [](const auto& label) { return label.bridge; }));
        return image.pixels;
    };
    World world;
    REQUIRE(cache.assemble({-16 - pad, -16 - pad}, {160 + 2 * pad, 160 + 2 * pad}, world, pad));
    const auto before = overlay(world);
    const auto* roads = world.roads.data();
    const auto* sites = world.settlements.data();
    const auto supplies = world.supplies;
    const auto initial = world.terrain.phenomena;
    REQUIRE_FALSE(cache.configure(42, {.seasonalOffset = -34.f}, &world));
    CHECK(world.terrain.phenomena != initial);
    CHECK(world.roads.data() == roads);
    CHECK(world.settlements.data() == sites);
    CHECK(world.supplies == supplies);
    CHECK(overlay(world) == before);

    REQUIRE(cache.assemble({-53 - pad, -35 - pad}, {197 + 2 * pad, 179 + 2 * pad}, world, pad));
    CHECK(overlay(world) == before);
}

TEST_CASE("Поставщик из соседнего района сохраняется, даже когда его местная дорога скрыта за краем окна") {
    TerrainCache cache;
    constexpr int pad = kMapPadding;
    cache.configure(0, {}, nullptr, pad, 4.f);
    World world;
    for (int margin : {0, 32}) {
        const int offset = pad + margin;
        const int width = kDistrictSide + 2 * offset;
        REQUIRE(cache.assemble({-offset, -offset}, {width, width}, world, pad));
        const auto cell = [&](int x, int y) { return idx(x + offset, y + offset, width); };
        const auto& north = world.supplies.at(cell(74, 19));
        CHECK(north.iron == SupplyRoute{cell(77, -123), cell(58, -19)});
        const auto& east = world.supplies.at(cell(101, 48));
        CHECK(east.iron == SupplyRoute{cell(77, -123), cell(74, 19)});
        CHECK(east.stone == SupplyRoute{cell(181, 114), cell(118, 67)});
    }
}

TEST_CASE("Миниатюра сохраняет рельеф и реки без пересчёта сети поселений") {
    TerrainCache cache;
    cache.configure(42, {});
    World world;
    constexpr GridOrigin origin{-kSeaSpan, -kSeaSpan};
    constexpr GridSize size{128 + 2 * kSeaSpan, 128 + 2 * kSeaSpan};
    REQUIRE(cache.assemble(origin, size, world));
    REQUIRE_FALSE(world.settlements.empty());
    REQUIRE_FALSE(world.roads.empty());
    REQUIRE_FALSE(world.supplies.empty());
    const auto heights = world.terrain.elevation;
    const auto channels = world.hydro.channel;
    REQUIRE(cache.assembleLandscape(origin, size, world));
    CHECK(world.terrain.elevation == heights);
    CHECK(world.hydro.channel == channels);
    CHECK(world.settlements.empty());
    CHECK(world.roads.empty());
    CHECK(world.supplies.empty());
}

TEST_CASE("Миниатюра обновляет климат даже после вытеснения исходных блоков") {
    TerrainCache cache(1);
    cache.configure(42, {});
    constexpr GridSize area{64, 64};
    const auto* start = cache.minimap(area);
    REQUIRE(start);
    const auto generated = cache.generatedTiles();
    const auto* heights = start->terrain.elevation.data();
    REQUIRE(cache.minimap(area) == start);
    // Пока миниатюра скрыта, изменились оба параметра температуры и масштаб влажности.
    TerrainSettings settings{.baseTemperature = 6.f};
    cache.configure(42, settings);
    settings.seasonalOffset = -34.f;
    settings.humidityScale = 512.f;
    cache.configure(42, settings);
    start = cache.minimap(area);
    REQUIRE(start);
    CHECK(start->terrain.elevation.data() == heights);
    CHECK(cache.generatedTiles() == generated);
    CHECK(start->settlements.empty());
    CHECK(start->roads.empty());
    World fresh;
    TerrainCache reference;
    reference.configure(42, settings);
    REQUIRE(reference.assembleLandscape({-kSeaSpan, -kSeaSpan}, {64 + 2 * kSeaSpan, 64 + 2 * kSeaSpan}, fresh));
    checkLandscape(*start, fresh);

    cache.configure(43, settings);
    start = cache.minimap(area);
    REQUIRE(start);
    CHECK(start->seed == 43);
    CHECK(start->terrain.samples != fresh.terrain.samples);
}

TEST_CASE("Прокрутка сохраняет сток, притоки и русла на общей части карты") {
    TerrainCache cache;
    cache.configure(7, {});
    World a, b;
    constexpr int pad = kSeaSpan;
    constexpr MapRegion cropA{pad, pad, 160, 160};
    constexpr MapRegion cropB{pad + 37, pad + 19, 160, 160};
    REQUIRE(cache.assemble({-pad - 16, -pad - 16}, {160 + 2 * pad, 160 + 2 * pad}, a));
    REQUIRE(cache.assemble({-pad - 53, -pad - 35}, {197 + 2 * pad, 179 + 2 * pad}, b));

    int channels = 0, crossings = 0, resources = 0, sinks = 0;
    for (int y = 0; y < cropA.height; ++y) {
        for (int x = 0; x < cropA.width; ++x) {
            const int i = idx(cropA.x + x, cropA.y + y, a.size.width);
            const int j = idx(cropB.x + x, cropB.y + y, b.size.width);
            REQUIRE(a.hydro.flow[i] == b.hydro.flow[j]);
            REQUIRE(a.hydro.isRiver(i) == b.hydro.isRiver(j));
            const auto next = a.hydro.downstream[i];
            const auto other = b.hydro.downstream[j];
            if (next < 0) {
                REQUIRE(other == next);
                if (a.hydro.isRiver(i)) {
                    REQUIRE(a.hydro.isInlandSink(i));
                    REQUIRE_FALSE(a.isWater(i));
                    ++sinks;
                }
                continue;
            }
            REQUIRE(other >= 0);
            REQUIRE(cellX(next, a.size.width) - cropA.x == cellX(other, b.size.width) - cropB.x);
            REQUIRE(cellY(next, a.size.width) - cropA.y == cellY(other, b.size.width) - cropB.y);
            REQUIRE(a.hydro.flow[next] >= a.hydro.flow[i]);
            if (!a.hydro.isRiver(i)) { continue; }
            ++channels;
            if (a.resourceAt(i) != Resource::None) { ++resources; }
            const auto boundary = [](int v) { return v / TerrainCache::tileSide; };
            if (boundary(cellX(i, a.size.width) - 16) != boundary(cellX(next, a.size.width) - 16) ||
                boundary(cellY(i, a.size.width) - 16) != boundary(cellY(next, a.size.width) - 16)) {
                ++crossings;
            }
        }
    }
    REQUIRE(channels > 0);
    CHECK(sinks > 0);
    CHECK(crossings > 0);
    CHECK(resources > 0);
    for (const auto& segment : a.hydro.rivers) {
        REQUIRE(segment.to >= 0);
        REQUIRE((a.isWater(segment.to) || a.hydro.isRiver(segment.to)));
        const auto level = a.isWater(segment.to) ? *a.water.level() : a.terrain.elevation[segment.to];
        REQUIRE(a.terrain.elevation[segment.from] > level);
    }
    const auto rendered = [](const World& world, MapRegion region) {
        const MapDisplay display{.layer = MapLayer::Water, .flowArrows = true};
        PixelImage image{region.width * 8, region.height * 8, {}};
        image.pixels.resize(image.width * image.height);
        paintRivers(image, VisualMap{world}, display, region);
        return image;
    };
    CHECK(rendered(a, cropA).pixels == rendered(b, cropB).pixels);
}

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

TEST_CASE("Кэш обновляет снежный покров при изменении сплайнов и seed") {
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
    // На холодных холмах тоже бывает снег.
    for (int32_t cell = 0; cell < world.size.area(); ++cell) {
        REQUIRE(world.biomeAt(cell) != Biome::Mountain);
        if (world.climateAt(cell).temperature > 2.f) { REQUIRE_FALSE(world.hasSnow(cell)); }
    }
    // Возвращаем горы и одновременно меняем сезон.
    settings.splines = {};
    settings.seasonalOffset = -50.f;
    refresh(42);
    settings.seasonalOffset = 0.f;
    refresh(42);
    CHECK(cache.generatedTiles() == 4);
    CHECK(world.terrain.phenomena == original);
    refresh(43);
    CHECK(world.terrain.phenomena != original);
}

TEST_CASE("Изменения сплайнов и масштабов сохраняют блоки, смена seed очищает кэш") {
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
    CHECK(cache.size() == 2);
    REQUIRE(cache.assemble({-64, 0}, {128, 64}, world));
    CHECK(cache.generatedTiles() == 4);
    Terrain expected;
    REQUIRE_FALSE(generateTerrainRegion({.spec = {.width = 128, .height = 64, .terrain = settings},
                                         .seed = 43, .origin = {-64, 0}}, expected));
    CHECK(world.terrain.elevation == expected.elevation);
    CHECK(world.terrain.samples == expected.samples);
    CHECK(world.terrain.climate == expected.climate);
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

TEST_CASE("Смена масштаба климата обновляет сохранённые блоки без повторной генерации") {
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
    CHECK(cache.size() == generated);
    REQUIRE(cache.assemble(first.origin, first.size, second));
    CHECK(cache.generatedTiles() == generated);
    CHECK(first.terrain.elevation == second.terrain.elevation);
    CHECK(first.terrain.samples != second.terrain.samples);
}

TEST_CASE("Плотность сохраняется в прокручиваемом окне, смена сезона и повторная сборка дают те же деревни") {
    TerrainCache cache;
    TerrainSettings settings;
    constexpr GridOrigin origin{-128, 0};
    constexpr GridSize size{384, 128};
    constexpr int pad = 16;
    World world;
    cache.configure(42, settings);
    REQUIRE(cache.assemble(origin, size, world, pad));
    const auto generated = cache.generatedTiles();
    const auto* heights = world.terrain.elevation.data();
    const auto* sites = world.settlementSites.data();
    REQUIRE_FALSE(cache.configure(42, settings, &world, pad, 0.f));
    CHECK(world.settlements.empty());
    CHECK(world.roads.empty());
    CHECK(world.supplies.empty());
    settings.seasonalOffset = -34.f;
    REQUIRE_FALSE(cache.configure(42, settings, &world, pad, 4.f));
    CHECK(world.terrain.elevation.data() == heights);
    CHECK(world.settlementSites.data() == sites);
    CHECK(world.settlements.size() > 3);
    REQUIRE_FALSE(world.roads.empty());
    const auto dense = world;
    REQUIRE(cache.assemble({}, {128, 128}, world));
    REQUIRE(cache.assemble(origin, size, world, pad));
    CHECK(cache.generatedTiles() == generated);
    checkLandscape(world, dense);
    settings.humidityScale = 512.f;
    REQUIRE_FALSE(cache.configure(42, settings, &world, pad, 2.5f));
    TerrainCache reference;
    reference.configure(42, settings, nullptr, 0, 2.5f);
    World fresh;
    REQUIRE(reference.assemble(origin, size, fresh, pad));
    checkLandscape(world, fresh);
}

TEST_CASE("Изменения климата обновляют собранное окно и отложенные блоки при прокрутке") {
    TerrainCache cache;
    TerrainSettings settings;
    cache.configure(42, settings);
    // Окно пересекает начало координат и границу точности шума при x = 256.
    constexpr GridOrigin origin{-7, -9};
    constexpr GridSize size{271, 155};
    constexpr int pad = 10;
    World world;
    REQUIRE(cache.assemble(origin, size, world, pad));
    const auto generated = cache.generatedTiles();
    const auto* heights = world.terrain.elevation.data();
    const auto* samples = world.terrain.samples.data();
    const auto flow = world.hydro.flow;
    const auto order = world.hydro.order;
    const auto compare = [&] {
        TerrainCache reference;
        reference.configure(42, settings);
        World fresh;
        REQUIRE(reference.assemble(origin, size, fresh, pad));
        checkLandscape(world, fresh);
        CHECK(cache.generatedTiles() == generated);
    };
    const auto update = [&] {
        REQUIRE_FALSE(cache.configure(42, settings, &world, pad));
        CHECK(world.terrain.elevation.data() == heights);
        CHECK(world.terrain.samples.data() == samples);
        compare();
    };
    settings.baseTemperature = 6.f;
    update();
    settings.temperatureScale = 1024.f;
    settings.seasonalOffset = -34.f;
    update();
    CHECK(world.hydro.flow == flow);
    CHECK(world.hydro.order == order);
    settings.humidityScale = 512.f;
    update();
    CHECK(world.hydro.flow != flow);

    // Один блок догоняет изменения сразу, остальные — после правки рельефа.
    REQUIRE(cache.assemble({}, {64, 64}, world));
    settings.splines.setHeight(3, 0, 0, .28f);
    settings.erosionBias = .15f;
    settings.seasonalOffset = 0.f;
    REQUIRE(cache.configure(42, settings, &world));
    REQUIRE(cache.assemble(origin, size, world, pad));
    compare();
}

TEST_CASE("Базовая температура обновляет снег и лёд в отложенных блоках без пересоздания рельефа") {
    TerrainCache cache;
    TerrainSettings settings{.temperatureScale = 512.f, .humidityScale = 512.f, .baseTemperature = -5.f};
    cache.configure(42, settings);
    World before, after;
    REQUIRE(cache.assemble({}, {128, 128}, before));
    const auto generated = cache.generatedTiles();

    bool dryFrost = false, openWater = false, snowyPlain = false;
    for (int i = 0; i < before.size.area(); ++i) {
        const auto [temperature, humidity] = before.climateAt(i);
        const bool frozenWater = before.isWater(i) && temperature <= 0.f;
        // Лёд на реке появляется после сборки окна и не входит в данные блока.
        REQUIRE(before.terrain.phenomena[i].has(CellPhenomenon::Ice) == frozenWater);
        const bool frozenRiver = before.hydro.isRiver(i) && temperature <= -3.f;
        REQUIRE(before.hasIce(i) == (frozenWater || frozenRiver));
        if (before.isWater(i)) {
            REQUIRE_FALSE(before.hasSnow(i));
            dryFrost |= frozenWater && humidity < .32f;
            openWater |= !frozenWater;
        } else if (temperature < -10.f) {
            REQUIRE(before.hasSnow(i));
            snowyPlain |= humidity < .32f && before.biomeAt(i) != Biome::Mountain;
        }
    }
    REQUIRE(dryFrost);
    REQUIRE(openWater);
    REQUIRE(snowyPlain);

    settings.baseTemperature = 40.f;
    REQUIRE(cache.configure(42, settings));
    // Сначала виден только северо-западный блок. Остальные понадобятся при отдалении.
    REQUIRE(cache.assemble({}, {64, 64}, after));
    REQUIRE(cache.assemble(before.origin, before.size, after));
    CHECK(cache.generatedTiles() == generated);
    CHECK(after.terrain.samples == before.terrain.samples);
    CHECK(after.terrain.elevation == before.terrain.elevation);

    WorldGenerator fresh;
    REQUIRE_FALSE(fresh.generate({.spec = {.terrain = settings}, .seed = 42}));
    CHECK(after.terrain.phenomena == fresh.world().terrain.phenomena);
    int melted = 0;
    for (int i = 0; i < after.size.area(); ++i) {
        REQUIRE(after.climateAt(i) == fresh.world().climateAt(i));
        if (before.isWater(i)) { REQUIRE_FALSE(after.hasIce(i)); }
        if (before.hasSnow(i) && !after.hasSnow(i)) {
            REQUIRE(after.climateAt(i).temperature > before.climateAt(i).temperature);
            ++melted;
        }
    }
    CHECK(melted > 0);
    const MapDisplay temperature{.mode2D = MapMode::Temperature, .climateOpacity = 1.f};
    const auto colors = paintMap(VisualMap{after}, temperature);
    CHECK(colors.pixels != paintMap(VisualMap{before}, temperature).pixels);
    CHECK(colors.pixels == paintMap(VisualMap{fresh}, temperature).pixels);

    // Возвращаем мороз при сдвинутом окне, затрагивающем все четыре блока.
    settings.baseTemperature = before.terrain.baseTemperature;
    REQUIRE(cache.configure(42, settings));
    REQUIRE(cache.assemble({32, 32}, {96, 96}, after));
    CHECK(cache.generatedTiles() == generated);
    for (int i = 0; i < after.size.area(); ++i) {
        const int x = after.origin.x + cellX(i, after.size.width);
        const int y = after.origin.y + cellY(i, after.size.width);
        REQUIRE(after.terrain.phenomena[i] == before.terrain.phenomena[idx(x, y, before.size.width)]);
    }
}

TEST_CASE("Кэш пересчитывает биомы по местной температуре при похолодании и потеплении") {
    TerrainCache cache;
    World initial, current;
    cache.configure(42, {});
    REQUIRE(cache.assemble({}, {128, 128}, initial));
    const auto generated = cache.generatedTiles();

    bool snowyMeadow = false, snowyFormerDesert = false, snowyTaiga = false;
    for (float base : {6.f, -20.f, Climate::defaultBaseTemperature}) {
        CAPTURE(base);
        const TerrainSettings settings{.baseTemperature = base};
        REQUIRE(cache.configure(42, settings));
        REQUIRE(cache.assemble({}, initial.size, current));
        CHECK(cache.generatedTiles() == generated);

        TerrainCache fresh;
        World expected;
        fresh.configure(42, settings);
        REQUIRE(fresh.assemble({}, initial.size, expected));
        CHECK(current.hydro.channel == expected.hydro.channel);
        CHECK(current.hydro.rivers == expected.hydro.rivers);
        CHECK(current.terrain.phenomena == expected.terrain.phenomena);
        for (int i = 0; i < initial.size.area(); ++i) {
            const auto climate = current.climateAt(i);
            const auto biome = current.biomeAt(i);
            const auto resource = current.resourceAt(i);
            REQUIRE(climate == expected.climateAt(i));
            REQUIRE(biome == expected.biomeAt(i));
            REQUIRE(resource == expected.resourceAt(i));
            if (biome == Biome::Desert) {
                REQUIRE(climate.temperature >= 18.f);
                REQUIRE(climate.humidity < .32f);
            }
            if (biome == Biome::Swamp) { REQUIRE(climate.temperature > 5.f); }
            switch (initial.biomeAt(i)) {
            case Biome::Meadow:
                REQUIRE(biome == Biome::Meadow);
                snowyMeadow |= current.hasSnow(i);
                break;
            case Biome::Desert:
                REQUIRE(biome == (climate.temperature >= 18.f ? Biome::Desert : Biome::Meadow));
                REQUIRE(resource != Resource::Timber);
                snowyFormerDesert |= current.hasSnow(i);
                break;
            case Biome::Forest:
                REQUIRE(biome == (climate.temperature > 5.f ? Biome::Forest : Biome::Taiga));
                snowyTaiga |= current.hasSnow(i);
                break;
            default: break;
            }
        }
    }
    CHECK(current.hydro.channel == initial.hydro.channel);
    CHECK(current.terrain.phenomena == initial.terrain.phenomena);
    CHECK(snowyMeadow);
    CHECK(snowyFormerDesert);
    CHECK(snowyTaiga);
}

TEST_CASE("Сезонное похолодание покрывает песок снегом, замораживает воду и скрывает только зерно") {
    TerrainCache cache;
    World initial, current;
    cache.configure(42, {});
    REQUIRE(cache.assemble({}, {128, 128}, initial));
    const auto generated = cache.generatedTiles();
    REQUIRE_FALSE(initial.hydro.rivers.empty());

    const TerrainSettings winter{.seasonalOffset = -50.f};
    REQUIRE(cache.configure(42, winter));
    CHECK_FALSE(cache.configure(42, winter));
    REQUIRE(cache.assemble({64, 64}, {64, 64}, current));
    REQUIRE(cache.assemble({}, initial.size, current));
    CHECK(current.hydro.rivers == initial.hydro.rivers);
    CHECK(current.hydro.channel == initial.hydro.channel);
    bool desert = false, beach = false, water = false, grain = false;
    for (int i = 0; i < initial.size.area(); ++i) {
        const auto biome = initial.biomeAt(i);
        auto climate = initial.climateAt(i);
        REQUIRE(current.generationClimateAt(i) == climate);
        climate.temperature = std::max(Climate::minTemperature, climate.temperature + winter.seasonalOffset);
        REQUIRE(current.climateAt(i) == climate);
        REQUIRE(current.biomeAt(i) == (biome == Biome::Forest ? Biome::Taiga : biome));
        const auto resource = initial.resourceAt(i);
        REQUIRE(current.resourceAt(i) == (resource == Resource::Grain ? Resource::None : resource));
        REQUIRE(current.hasSnow(i) == !initial.isWater(i));
        REQUIRE(current.hasIce(i) == (initial.isWater(i) || initial.hydro.isRiver(i)));
        desert |= biome == Biome::Desert;
        beach |= biome == Biome::Beach;
        water |= initial.isWater(i);
        grain |= resource == Resource::Grain;
    }
    CHECK(desert);
    CHECK(beach);
    CHECK(water);
    CHECK(grain);

    REQUIRE(cache.configure(42, {}));
    REQUIRE(cache.assemble({}, initial.size, current));
    CHECK(cache.generatedTiles() == generated);
    CHECK(current.terrain.seasonalOffset == 0.f);
    CHECK(current.terrain.phenomena == initial.terrain.phenomena);
    for (int i = 0; i < initial.size.area(); ++i) {
        REQUIRE(current.resourceAt(i) == initial.resourceAt(i));
    }
}

TEST_CASE("При −20 °C озеро на стартовой карте seed 42 полностью замерзает и остаётся подо льдом при прокрутке") {
    TerrainCache cache;
    World world;
    const auto checkWater = [&](GridOrigin origin, bool frozen) {
        // Оба окна включают всю стартовую область, в том числе тёплый участок озера.
        REQUIRE(cache.assemble(origin, {128 - origin.x, 128 - origin.y}, world));
        bool foundWater = false;
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                const int i = idx(x - origin.x, y - origin.y, world.size.width);
                if (!world.isWater(i)) { continue; }
                foundWater = true;
                REQUIRE(world.hasIce(i) == frozen);
            }
        }
        REQUIRE(foundWater);
    };

    cache.configure(42, {.baseTemperature = 40.f});
    checkWater({}, false);
    cache.configure(42, {.baseTemperature = -20.f});
    checkWater({}, true);
    checkWater({-23, -11}, true);
    cache.configure(42, {.baseTemperature = 40.f});
    checkWater({}, false);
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
