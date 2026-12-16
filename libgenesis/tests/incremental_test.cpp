#include <algorithm>
#include <initializer_list>
#include <variant>

#include "generated_world.hpp"

namespace genesis {
namespace {

using S = GenerationStage;

void checkChanges(const WorldGenerator& generator, std::initializer_list<S> expected) {
    const auto changes = generator.changes();
    CHECK(std::equal(changes.begin(), changes.end(), expected.begin(), expected.end()));
}

// Независимый запуск с тем же запросом не содержит данных от предыдущих карт.
void checkFresh(const WorldGenerator& generator) {
    const auto& request = generator.request();
    const auto expected = generatedWorld(request.spec, request.seed, request.features);
    const auto& world = generator.world();
    REQUIRE(world.size.width == expected.size.width);
    REQUIRE(world.size.height == expected.size.height);
    CHECK(world.seed == expected.seed);
    CHECK(world.terrain.elevation == expected.terrain.elevation);
    CHECK(world.terrain.uplift == expected.terrain.uplift);
    CHECK(world.water.level() == expected.water.level());
    CHECK(world.atmosphere.temperature == expected.atmosphere.temperature);
    CHECK(world.atmosphere.precipitation == expected.atmosphere.precipitation);
    CHECK(world.hydro.downstream == expected.hydro.downstream);
    CHECK(world.hydro.flow == expected.hydro.flow);
    CHECK(world.hydro.channel == expected.hydro.channel);
    REQUIRE(world.hydro.rivers.size() == expected.hydro.rivers.size());
    for (std::size_t i = 0; i < world.hydro.rivers.size(); ++i) {
        const auto& a = world.hydro.rivers[i];
        const auto& b = expected.hydro.rivers[i];
        CHECK(a.from == b.from);
        CHECK(a.to == b.to);
        CHECK(a.width == b.width);
    }
    CHECK(world.land.slope == expected.land.slope);
    CHECK(world.land.relief == expected.land.relief);
    CHECK(world.land.moisture == expected.land.moisture);
    CHECK(world.land.freshwaterInfluence == expected.land.freshwaterInfluence);
    CHECK(world.land.freshwaterSource == expected.land.freshwaterSource);
    CHECK(world.biomes.ground == expected.biomes.ground);
    CHECK(world.biomes.snow == expected.biomes.snow);
    CHECK(world.resource == expected.resource);
    CHECK(world.patch == expected.patch);
    CHECK(world.cities == expected.cities);
    REQUIRE(world.settlements.size() == expected.settlements.size());
    for (std::size_t i = 0; i < world.settlements.size(); ++i) {
        const auto& a = world.settlements[i];
        const auto& b = expected.settlements[i];
        CHECK(a.name == b.name);
        CHECK(a.stock == b.stock);
        CHECK(a.specialty == b.specialty);
        CHECK(a.demand == b.demand);
        CHECK(a.event == b.event);
    }
    REQUIRE(world.trades.size() == expected.trades.size());
    for (std::size_t i = 0; i < world.trades.size(); ++i) {
        const auto& a = world.trades[i];
        const auto& b = expected.trades[i];
        CHECK(a.buyer == b.buyer);
        CHECK(a.supplier == b.supplier);
        CHECK(a.goods == b.goods);
        CHECK(a.event == b.event);
    }
    REQUIRE(world.roads.size() == expected.roads.size());
    for (std::size_t i = 0; i < world.roads.size(); ++i) {
        const auto& a = world.roads[i];
        const auto& b = expected.roads[i];
        CHECK(a.cells == b.cells);
        CHECK(a.from == b.from);
        CHECK(a.to == b.to);
        CHECK(a.cost == b.cost);
        CHECK(a.event == b.event);
    }

    const auto events = world.log.events();
    const auto fresh = expected.log.events();
    REQUIRE(events.size() == fresh.size());
    for (std::size_t i = 0; i < events.size(); ++i) {
        REQUIRE(events[i].data.index() == fresh[i].data.index());
        REQUIRE(events[i].because == fresh[i].because);
    }
    for (int32_t cell = 0; cell < world.size.area(); ++cell) {
        REQUIRE(world.water.at(cell) == expected.water.at(cell));
        REQUIRE(world.log.groundEventAt(cell) == expected.log.groundEventAt(cell));
        REQUIRE(world.log.groundRuleAt(cell) == expected.log.groundRuleAt(cell));
        REQUIRE(world.log.snowEventAt(cell) == expected.log.snowEventAt(cell));
        REQUIRE(world.log.riverEventAt(cell) == expected.log.riverEventAt(cell));
        REQUIRE(world.log.resourceEventAt(cell) == expected.log.resourceEventAt(cell));
    }
}

} // namespace

TEST_CASE("Температура сохраняет реки, а новые осадки используют готовые направления стока") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 2};
    REQUIRE_FALSE(generator.generate(request));
    const auto& world = generator.world();
    const auto* heights = world.terrain.elevation.data();
    const auto* flow = world.hydro.flow.data();
    const auto* rain = world.atmosphere.precipitation.data();
    const auto* drainage = world.hydro.downstream.data();

    request.spec.climate.temperature = -10;
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Temperature, S::Moisture, S::Biomes, S::Resources,
                             S::Villages, S::Trade, S::Roads});
    CHECK(world.terrain.elevation.data() == heights);
    CHECK(world.atmosphere.precipitation.data() == rain);
    CHECK(world.hydro.flow.data() == flow);
    checkFresh(generator);

    for (int step = 0; step < 2; ++step) {
        if (step == 0) {
            request.spec.climate.biomeScale = 55;
        } else {
            request.spec.climate.wind = -1;
        }
        REQUIRE_FALSE(generator.update(request));
        checkChanges(generator, {S::Precipitation, S::Rivers, S::Freshwater, S::Moisture,
                                 S::Biomes, S::Resources, S::Villages, S::Trade, S::Roads});
        CHECK(world.terrain.elevation.data() == heights);
        CHECK(world.hydro.downstream.data() == drainage);
        checkFresh(generator);
    }
}

TEST_CASE("При изменении доли воды пересчёт осадков зависит от ветра") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    REQUIRE_FALSE(generator.update(request));
    request.spec.waterFraction = 1.0;
    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changed(S::Water));
    CHECK(generator.changed(S::Drainage));
    CHECK_FALSE(generator.changed(S::Precipitation));
    CHECK_FALSE(generator.changed(S::Temperature));
    CHECK_FALSE(generator.changed(S::Terrain));
    checkFresh(generator);

    request.spec.climate.wind = 1;
    REQUIRE_FALSE(generator.update(request));
    request.spec.waterFraction = 0.0;
    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changed(S::Precipitation));
    CHECK_FALSE(generator.changed(S::Temperature));
    CHECK_FALSE(generator.changed(S::Terrain));
    checkFresh(generator);
}

TEST_CASE("Природа, деревни и ресурсы доступны по отдельности и в обоих порядках") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 2};
    REQUIRE_FALSE(generator.generateTerrain(request));
    CHECK_FALSE(generator.changed(S::Resources));
    CHECK_FALSE(generator.changed(S::Villages));
    CHECK(generator.world().cities.empty());
    checkFresh(generator);

    SUBCASE("Сначала деревни") {
        REQUIRE_FALSE(generator.generateVillages());
        checkChanges(generator, {S::Villages});
        CHECK_FALSE(generator.world().cities.empty());
        CHECK(generator.world().trades.empty());
        checkFresh(generator);
        REQUIRE_FALSE(generator.generateResources());
        checkChanges(generator, {S::Resources, S::Villages, S::Trade, S::Roads});
    }
    SUBCASE("Сначала ресурсы") {
        REQUIRE_FALSE(generator.generateResources());
        checkChanges(generator, {S::Resources});
        CHECK(generator.world().cities.empty());
        checkFresh(generator);
        REQUIRE_FALSE(generator.generateVillages());
        checkChanges(generator, {S::Villages, S::Trade, S::Roads});
    }
    REQUIRE_FALSE(generator.world().roads.empty());
    checkFresh(generator);
    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changes().empty());

    request.spec.cityCount = 10;
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Villages, S::Trade, S::Roads});
    checkFresh(generator);
    request.features.villages = false;
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Villages, S::Trade, S::Roads});
    checkFresh(generator);
    request.spec.cityCount = 6;
    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changes().empty());
    request.features.resources = false;
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Resources});
    checkFresh(generator);
    REQUIRE_FALSE(generator.generateVillages());
    CHECK(generator.world().cities.size() == 6);
    checkFresh(generator);
}

TEST_CASE("Смена размеров, несколько правок сразу и неверный запрос не оставляют устаревшие данные") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 2};
    REQUIRE_FALSE(generator.update(request));
    request.features.resources = false;
    request.spec.climate.temperature = 10;
    request.spec.climate.wind = 1;
    REQUIRE_FALSE(generator.update(request));
    checkFresh(generator);

    request.spec.width = 64;
    request.spec.height = 37;
    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changed(S::Terrain));
    checkFresh(generator);
    request.spec.terrain.normalize = true;
    request.features.resources = true;
    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changed(S::Terrain));
    checkFresh(generator);
    request.seed = (uint64_t{1} << 32) + 2;
    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changed(S::Terrain));
    checkFresh(generator);

    auto invalid = request;
    invalid.spec.width = 0;
    invalid.seed = 123;
    const auto error = generator.update(invalid);
    REQUIRE(error);
    CHECK(error->field == "width");
    CHECK(generator.request().seed == request.seed);
    CHECK(generator.request().spec.width == 64);
    checkFresh(generator);
    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changes().empty());
    REQUIRE_FALSE(generator.generate(request));
    CHECK(generator.changed(S::Terrain));
    checkFresh(generator);
}

} // namespace genesis
