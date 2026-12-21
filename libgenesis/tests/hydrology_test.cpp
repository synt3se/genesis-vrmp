#include <algorithm>
#include <cmath>

#include "generated_world.hpp"
#include "genesis/scrolling_hydrology.hpp"

namespace genesis {
namespace {

World drain(GridSize size, std::vector<float> elevation, float humidityNoise = 0.f) {
    World world;
    world.size = size;
    world.terrain.elevation = std::move(elevation);
    world.terrain.samples.assign(size.area(), {.humidityNoise = humidityNoise});
    TerrainSplines splines;
    splines.setHeight(TerrainSplines::coastIndex, 0, 0, 0.f);
    world.water = WaterBodies(size, world.terrain.elevation, splines);
    buildHydrology(world);
    return world;
}

} // namespace

TEST_CASE("D8 учитывает длину диагонали и при равном уклоне выбирает меньший индекс") {
    const auto world = drain({3, 3}, {.1f, .3f, .9f,
                                     .3f, .9f, .9f,
                                     .9f, .9f, .9f});
    CHECK(world.hydro.downstream[4] == 1);
    CHECK(world.hydro.flow[1] == 1.);
    CHECK(world.hydro.rivers.empty());
}

TEST_CASE("Priority-Flood выводит поток из впадины через плоский порог без затопления") {
    std::vector<float> elevation(25, .9f);
    elevation[2] = elevation[7] = .4f;
    elevation[12] = elevation[17] = .1f;
    const auto world = drain({5, 5}, elevation);
    CHECK(world.hydro.downstream[17] == 12);
    CHECK(world.hydro.downstream[12] == 7);
    CHECK(world.hydro.downstream[7] == 2);
    CHECK(world.hydro.downstream[2] == -1);
    CHECK(world.hydro.flow[2] >= 2.);
    CHECK_FALSE(world.isWater(12));
    CHECK(world.terrain.elevation == elevation);
}

TEST_CASE("Река может закончиться в сухой впадине без водоёма") {
    constexpr GridSize size{31, 31};
    const int center = idx(15, 15, size.width);
    std::vector<float> height(size.area());
    for (int i = 0; i < size.area(); ++i) {
        const int x = cellX(i, size.width) - 15, y = cellY(i, size.width) - 15;
        height[i] = .05f + .002f * (x * x + y * y);
    }
    auto world = drain(size, height, 1.f);
    auto build = buildHydrology;
    SUBCASE("Конечная карта") {}
    SUBCASE("Прокручиваемая карта") { build = buildScrollingHydrology; }

    const auto& hydro = world.hydro;
    build(world);
    CHECK_FALSE(hydro.isInlandSink(center));
    CHECK(hydro.rivers.empty());

    world.terrain.samples[center].humidityNoise = -.4f;
    build(world);
    CHECK(world.terrain.elevation == height);
    REQUIRE_FALSE(world.isWater(center));
    REQUIRE(hydro.isInlandSink(center));
    REQUIRE(hydro.isRiver(center));
    double inflow = world.climateAt(center).humidity;
    for (const int neighbor : neighbors8(size, center)) {
        if (hydro.downstream[neighbor] == center) { inflow += hydro.flow[neighbor]; }
    }
    CHECK(hydro.flow[center] == doctest::Approx(inflow));
    int mouths = 0;
    for (const auto& segment : hydro.rivers) {
        REQUIRE(segment.from != center);
        REQUIRE(segment.to >= 0);
        REQUIRE(height[segment.from] > height[segment.to]);
        if (segment.to == center) { ++mouths; }
    }
    CHECK(mouths > 0);

    // Углубление с плоским дном не является строгим минимумом.
    world.terrain.elevation[center + 1] = height[center];
    build(world);
    CHECK_FALSE(hydro.isInlandSink(center));
}

TEST_CASE("На равнине истоку нужен поток 120 и путь по суше из восьми клеток") {
    const auto middle = [](int y) { return idx(1, y, 3); };
    const auto valley = [&](int rows, float top, float drop, float grade = .01f) {
        std::vector<float> elevation(3 * rows, 1.f);
        for (int y = 1; y < rows; ++y) {
            elevation[middle(y)] = top - grade * y - (y >= 7 ? drop : 0.f);
        }
        // Воду собирает только средний столбец. В строке y поток равен y.
        return drain({3, rows}, std::move(elevation), 1.f);
    };
    const auto plain = valley(128, .8f, 0.f, .002f);
    CHECK_FALSE(plain.hydro.isRiver(middle(119)));
    CHECK(plain.hydro.isRiver(middle(120)));
    const auto shortValley = valley(127, .8f, 0.f, .002f);
    CHECK(shortValley.hydro.flow[middle(120)] == 120.);
    CHECK(shortValley.hydro.rivers.empty());

    const auto reference = valley(49, .8f, 0.f);
    for (const float top : {.8f, .64f}) {
        auto slope = valley(49, top, .12f);
        const auto& hydro = slope.hydro;
        CHECK(hydro.flow == reference.hydro.flow);
        CHECK_FALSE(hydro.isRiver(middle(5)));
        for (int y = 6; y < 49; ++y) { REQUIRE(hydro.isRiver(middle(y))); }
        REQUIRE_FALSE(hydro.rivers.empty());
        CHECK(hydro.rivers.front() == RiverSegment{middle(6), middle(7), .5f});
        CHECK(hydro.rivers.back().width > hydro.rivers.front().width);
        CHECK(hydro.rivers.back().to == -1);

        // При потоке 5,5 исток на крутом склоне появляется только в горах.
        slope.terrain.samples[middle(1)].humidityNoise = 0.f;
        buildHydrology(slope);
        CHECK(hydro.flow[middle(6)] == 5.5);
        CHECK(hydro.isRiver(middle(6)) == (slope.terrain.elevation[middle(6)] >= .60f));
    }
}

TEST_CASE("Плоский участок или подъём ниже по течению исключает исток выше него") {
    const GridSize size{3, 140};
    const auto cell = [](int y) { return idx(1, y, 3); };
    std::vector<float> height(size.area(), 1.f);
    for (int y = 1; y < size.height; ++y) { height[cell(y)] = .8f - .003f * y; }
    bool blocked = true;
    SUBCASE("Плато") { height[cell(125)] = height[cell(124)]; }
    SUBCASE("Подъём") { height[cell(125)] = height[cell(124)] + .002f; }
    SUBCASE("Малый спуск, невидимый при округлении до тысячных") {
        height[cell(125)] = std::nextafter(height[cell(124)], 0.f);
        blocked = false;
    }
    const auto world = drain(size, height, 1.f);
    CHECK(world.terrain.elevation == height);
    CHECK(world.hydro.downstream[cell(124)] == cell(125));
    CHECK(world.hydro.flow[cell(125)] == 125.);
    CHECK(world.hydro.isRiver(cell(120)) == !blocked);
    CHECK(world.hydro.isRiver(cell(124)) == !blocked);
    CHECK(world.hydro.isRiver(cell(125)));
}

TEST_CASE("Пустыню пересекает только полноводная река с истоком в более влажном биоме") {
    const GridSize size{3, 240};
    const auto cell = [](int y) { return idx(1, y, 3); };
    std::vector<float> height(size.area(), 1.f);
    for (int y = 1; y < size.height; ++y) { height[cell(y)] = .55f - .001f * y; }
    auto world = drain(size, std::move(height), 1.f);
    for (int y = 220; y < size.height; ++y) {
        world.terrain.samples[cell(y)] = {.temperatureNoise = 1.f, .humidityNoise = -.5f};
        REQUIRE(world.biomeAt(cell(y)) == Biome::Desert);
    }
    buildHydrology(world);
    CHECK(world.hydro.flow[cell(219)] == 219.);
    CHECK(world.hydro.flow[cell(230)] > 220.);
    CHECK(world.hydro.rivers.empty());

    world.terrain.samples[cell(220)] = {.humidityNoise = 1.f};
    buildHydrology(world);
    REQUIRE_FALSE(world.hydro.rivers.empty());
    CHECK(world.hydro.rivers.front().from == cell(220));
    CHECK(world.hydro.flow[cell(220)] == 220.);
    CHECK(world.biomeAt(cell(221)) == Biome::Desert);
    for (int y = 220; y < size.height; ++y) { REQUIRE(world.hydro.isRiver(cell(y))); }
}

TEST_CASE("Изменение температуры открывает и закрывает русло через пустыню при прежнем стоке") {
    auto build = buildHydrology;
    SUBCASE("Конечная карта") {}
    SUBCASE("Прокручиваемая карта") { build = buildScrollingHydrology; }

    // У крутого истока хватает притока для обычной реки, но не для прохода через пустыню.
    constexpr GridSize size{3, 24};
    const auto middle = [](int y) { return idx(1, y, 3); };
    std::vector<float> heights(size.area(), 1.f);
    for (int y = 1; y < 23; ++y) {
        heights[middle(y)] = .56f - .01f * y - (y >= 8 ? .12f : 0.f);
    }
    heights[middle(23)] = 0.f;
    auto world = drain(size, std::move(heights), 1.f);
    const int crossing = middle(18);
    world.terrain.samples[crossing].humidityNoise = -.5f;
    build(world);
    const auto original = world.hydro;
    REQUIRE(original.isRiver(crossing));
    const auto* order = world.hydro.order.data();
    for (const float base : {40.f, Climate::defaultBaseTemperature}) {
        applyTemperatures(world.terrain, base, 0.f, *world.water.level());
        const bool desert = world.biomeAt(crossing) == Biome::Desert;
        REQUIRE(desert == (base == 40.f));
        refreshRiverChannels(world);
        CHECK(world.hydro.isRiver(crossing) == !desert);
        CHECK(world.hydro.order.data() == order);
        CHECK(world.hydro.order == original.order);
        CHECK(world.hydro.downstream == original.downstream);
        CHECK(world.hydro.flow == original.flow);

        auto fresh = world;
        build(fresh);
        CHECK(world.hydro.channel == fresh.hydro.channel);
        CHECK(world.hydro.rivers == fresh.hydro.rivers);
    }
    CHECK(world.hydro.rivers == original.rivers);
}

TEST_CASE("Осадки из влажности доходят до выходов, а ширина русла учитывает весь приток") {
    const auto world = generatedWorld({}, 7);
    const auto& hydro = world.hydro;
    REQUIRE_FALSE(hydro.rivers.empty());
    const auto count = world.terrain.elevation.size();
    REQUIRE(hydro.flow.size() == count);
    REQUIRE(hydro.downstream.size() == count);
    REQUIRE(hydro.channel.size() == count);
    std::size_t channels = 0, sinks = 0;
    double rain = 0., discharge = 0.;
    for (int32_t i = 0; i < world.size.area(); ++i) {
        rain += world.climateAt(i).humidity;
        const int32_t next = hydro.downstream[i];
        REQUIRE((next == kWaterOutlet) == world.isWater(i));
        if (hydro.isRiver(i)) {
            ++channels;
            if (hydro.isInlandSink(i)) { ++sinks; }
        }
        if (next < 0) {
            discharge += hydro.flow[i];
        } else {
            REQUIRE(next < world.size.area());
            REQUIRE(hydro.flow[next] >= hydro.flow[i]);
        }
    }
    CHECK(discharge == doctest::Approx(rain).epsilon(1e-10));
    CHECK(sinks > 0);
    CHECK(channels == hydro.rivers.size() + sinks);
    for (const auto& segment : hydro.rivers) {
        const auto [from, to, width] = segment;
        REQUIRE(hydro.isRiver(from));
        REQUIRE_FALSE(world.isWater(from));
        CHECK(to == hydro.downstream[from]);
        CHECK((to < 0 || world.isWater(to) || hydro.isRiver(to)));
        if (to >= 0) {
            const auto nextHeight = world.isWater(to) ? *world.water.level() : world.terrain.elevation[to];
            CHECK(world.terrain.elevation[from] > nextHeight);
        }
        const auto tributary = [&](int32_t cell) {
            return hydro.isRiver(cell) && hydro.downstream[cell] == from;
        };
        const bool source = std::ranges::none_of(neighbors8(world.size, from), tributary);
        if (source) { CHECK(world.climateAt(from).humidity >= .40f); }
        const auto expected = source ? .5 : std::clamp(std::sqrt(hydro.flow[from] / 30.), .5, 3.4);
        CHECK(width == static_cast<float>(expected));
    }
}

TEST_CASE("На исходных картах в среднем от пяти до восьми истоков с учётом притоков") {
    constexpr int maps = 32;
    int sources = 0;
    for (uint64_t seed = 0; seed < maps; ++seed) {
        const auto world = generatedWorld({}, seed);
        const auto& hydro = world.hydro;
        for (const auto& segment : hydro.rivers) {
            const auto cell = segment.from;
            const auto tributary = [&](int32_t n) { return hydro.isRiver(n) && hydro.downstream[n] == cell; };
            if (std::ranges::none_of(neighbors8(world.size, cell), tributary)) { ++sources; }
            if (world.biomeAt(cell) == Biome::Desert) { CHECK(hydro.flow[cell] >= 220.); }
        }
    }
    CHECK(sources >= maps * 5);
    CHECK(sources <= maps * 8);
}

TEST_CASE("Без расчёта или на полностью затопленной карте нет русел") {
    CHECK_FALSE(Hydrology{}.isRiver(0));
    CHECK_FALSE(Hydrology{}.isInlandSink(0));
    const auto world = drain({5, 5}, std::vector<float>(25, 0.f));
    CHECK(world.hydro.rivers.empty());
    CHECK(world.hydro.downstream == std::vector<int32_t>(25, kWaterOutlet));
    CHECK(world.hydro.flow == std::vector<double>(25, .5));
}

} // namespace genesis
