#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

#include "generated_world.hpp"
#include "genesis/settlements.hpp"

namespace genesis {
namespace {

// Независимый обход от всей деревни до ближайших полей и леса.
void checkAccess(const World& world, const Settlement& village) {
    std::vector<int> distance(world.size.area(), -1);
    auto queue = village.cells;
    for (int i : queue) { distance[i] = 0; }
    int field = 21, timber = 21;
    for (std::size_t p = 0; p < queue.size(); ++p) {
        const int i = queue[p];
        const auto resource = world.potentialResourceAt(i);
        if (resource == Resource::Grain) { field = std::min(field, distance[i]); }
        if (resource == Resource::Timber) { timber = std::min(timber, distance[i]); }
        if (distance[i] == 20) { continue; }
        for (int next : neighbors4(world.size, i)) {
            if (next < 0 || distance[next] >= 0 || world.isWater(next) || world.hydro.isRiver(next)) { continue; }
            distance[next] = distance[i] + 1;
            queue.push_back(next);
        }
    }
    REQUIRE(field <= 10);
    REQUIRE(timber <= 20);
    REQUIRE(village.field >= 0);
    REQUIRE(village.field < world.size.area());
    REQUIRE(village.timber >= 0);
    REQUIRE(village.timber < world.size.area());
    CHECK(world.potentialResourceAt(village.field) == Resource::Grain);
    CHECK(world.potentialResourceAt(village.timber) == Resource::Timber);
    CHECK(distance[village.field] == field);
    CHECK(distance[village.timber] == timber);
    CHECK(village.fieldSteps == field);
    CHECK(village.timberSteps == timber);
}

} // namespace

TEST_CASE("Деревни занимают связные ровные луга вблизи полей и леса") {
    auto world = generatedWorld({}, 42);
    const auto original = world.settlements;
    REQUIRE(original.size() == 1);
    placeSettlements(world);
    CHECK(world.settlements == original);
    for (const auto& village : original) {
        REQUIRE(village.center >= 0);
        REQUIRE(village.center < world.size.area());
        const int x = cellX(village.center, world.size.width);
        const int y = cellY(village.center, world.size.width);
        for (int axis : {x, y}) {
            CHECK(axis >= 9);
            CHECK(axis < kDistrictSide - 9);
        }
        std::set<int> remaining(village.cells.begin(), village.cells.end());
        REQUIRE(remaining.size() == village.cells.size());
        REQUIRE(remaining.erase(village.center) == 1);
        std::vector<int> queue{village.center};
        float low = 1.f, high = 0.f;
        int radius = 0;
        for (std::size_t p = 0; p < queue.size(); ++p) {
            const int i = queue[p];
            REQUIRE(world.biomeAt(i) == Biome::Meadow);
            REQUIRE_FALSE(world.hydro.isRiver(i));
            REQUIRE(world.potentialResourceAt(i) == Resource::None);
            low = std::min(low, world.terrain.elevation[i]);
            high = std::max(high, world.terrain.elevation[i]);
            radius = std::max({radius, std::abs(cellX(i, world.size.width) - x),
                               std::abs(cellY(i, world.size.width) - y)});
            for (int next : neighbors4(world.size, i)) {
                if (next >= 0 && remaining.erase(next)) { queue.push_back(next); }
            }
        }
        REQUIRE(remaining.empty());
        CHECK(high - low <= .010f);
        CHECK(radius == 3);
        CHECK(village.cells.size() < static_cast<std::size_t>((2 * radius + 1) * (2 * radius + 1)));
        checkAccess(world, village);
    }
}

TEST_CASE("В стартовом районе 128 на 128 возможны и пустая карта, и одна деревня") {
    bool empty = false, inhabited = false;
    for (uint64_t seed = 0; seed < 16; ++seed) {
        const auto world = generatedWorld({}, seed);
        REQUIRE(world.settlements.size() <= 1);
        if (world.settlements.empty()) {
            empty = true;
            CHECK(world.roads.empty());
        } else {
            inhabited = true;
            checkAccess(world, world.settlements.front());
        }
    }
    CHECK(empty);
    CHECK(inhabited);
}

TEST_CASE("Рост плотности сохраняет старые деревни и доступ к ресурсам") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    auto& density = request.spec.populationDensity;
    const auto& world = generator.world();
    for (int n = 0; n <= kMaxVillagesPerDistrict; ++n) {
        const auto previous = world.settlements;
        density = static_cast<float>(n);
        REQUIRE_FALSE(generator.update(request));
        REQUIRE(world.settlements.size() == static_cast<std::size_t>(n));
        CHECK(std::equal(previous.begin(), previous.end(), world.settlements.begin()));
        std::set<int> occupied;
        for (const auto& village : world.settlements) {
            checkAccess(world, village);
            for (int cell : village.cells) {
                CHECK(occupied.insert(cell).second);
                CHECK(world.biomeAt(cell) == Biome::Meadow);
                CHECK(world.potentialResourceAt(cell) == Resource::None);
                CHECK_FALSE(world.hydro.isRiver(cell));
            }
        }
    }
    CHECK(std::ranges::count(world.roads, Resource::None, &Road::destination) == 3);
}

TEST_CASE("Без сухого пути к обоим ресурсам или без ровной площадки деревня не возникает") {
    World world;
    world.size = {64, 64};
    world.seed = 42;
    world.terrain.elevation.assign(world.size.area(), .35f);
    world.terrain.samples.resize(world.size.area());
    for (int i = 0; i < world.size.area(); ++i) {
        if (cellX(i, world.size.width) >= 32) { world.terrain.samples[i].humidityNoise = .5f; }
    }
    world.water = WaterBodies(world.size, world.terrain.elevation);
    placeSettlements(world);
    REQUIRE(world.settlements.size() == 1);

    SUBCASE("Река отрезает лес") {
        world.hydro.channel.resize(world.size.area());
        for (int y = 0; y < world.size.height; ++y) { world.hydro.channel[idx(31, y, world.size.width)] = 1; }
    }
    SUBCASE("Водоём отрезает лес") {
        for (int y = 0; y < world.size.height; ++y) { world.terrain.elevation[idx(31, y, world.size.width)] = .2f; }
        world.water = WaterBodies(world.size, world.terrain.elevation);
    }
    SUBCASE("На месте полей пустыня") {
        for (int i = 0; i < world.size.area(); ++i) {
            if (world.potentialResourceAt(i) == Resource::Grain) {
                world.terrain.samples[i] = {.temperatureNoise = .5f, .humidityNoise = -.5f};
            }
        }
    }
    SUBCASE("Между соседними клетками перепад 0,02") {
        for (int i = 1; i < world.size.area(); i += 2) { world.terrain.elevation[i] += .02f; }
    }
    placeSettlements(world);
    CHECK(world.settlements.empty());
}

} // namespace genesis
