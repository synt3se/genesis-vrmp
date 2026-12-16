#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>
#include <variant>
#include <vector>

#include "doctest.h"

#include "generated_world.hpp"
#include "genesis/grid.hpp"
#include "genesis/rng.hpp"

namespace genesis {
namespace {

void checkInvalid(const WorldSpec& spec, std::string_view field) {
    const auto result = generateWorld({spec, 42});
    const auto* error = std::get_if<InputError>(&result);
    REQUIRE(error != nullptr);
    CHECK(std::string_view{error->field}.ends_with(field));
    CHECK_FALSE(error->message.empty());
}

} // namespace

TEST_CASE("Ошибка запроса сообщает поле с недопустимым значением") {
    WorldSpec spec;
    SUBCASE("Размеры проверяются до выделения массивов") {
        spec.width = std::numeric_limits<int32_t>::max();
        checkInvalid(spec, "width");
        spec.width = 32;
        spec.height = 31;
        checkInvalid(spec, "height");
    }
    SUBCASE("Доля воды должна быть конечной и попадать в единичный отрезок") {
        spec.waterFraction = std::numeric_limits<double>::quiet_NaN();
        checkInvalid(spec, "waterFraction");
        spec.waterFraction = 1.01;
        checkInvalid(spec, "waterFraction");
        spec.waterFraction = -0.01;
        checkInvalid(spec, "waterFraction");
    }
    SUBCASE("Число поселений") {
        for (const int32_t count : {4, 11}) {
            spec.cityCount = count;
            checkInvalid(spec, "cityCount");
        }
    }
    SUBCASE("Рельеф") {
        spec.terrain.erosion = std::numeric_limits<double>::infinity();
        checkInvalid(spec, "erosion");
    }
    SUBCASE("Климат") {
        spec.climate.biomeScale = 0;
        checkInvalid(spec, "biomeScale");
        spec.climate.biomeScale = 110;
        spec.climate.temperature = std::numeric_limits<float>::quiet_NaN();
        checkInvalid(spec, "temperature");
    }
    SUBCASE("При нескольких ошибках сохраняется первое поле") {
        spec.width = 31;
        spec.climate.wind = 2;
        checkInvalid(spec, "width");
        spec.width = 32;
        checkInvalid(spec, "climate.wind");
    }
}

TEST_CASE("Результат хранит исходный запрос, фактический seed и версию правил") {
    GenerationRequest request;
    request.spec.width = 32;
    request.spec.height = 256;
    request.spec.waterFraction = 0.29;
    request.spec.terrain.normalize = true;
    request.spec.climate.wind = -1;
    request.spec.climate.biomeScale = 125;
    request.seed = (uint64_t{1} << 32) + 42;
    const auto result = generateWorld(request);
    const auto* outcome = std::get_if<GenerationOutcome>(&result);
    REQUIRE(outcome != nullptr);
    const auto& world = outcome->world;
    CHECK(outcome->request.seed == request.seed);
    CHECK(outcome->request.spec.width == request.spec.width);
    CHECK(outcome->request.spec.height == request.spec.height);
    CHECK(outcome->request.spec.waterFraction == request.spec.waterFraction);
    CHECK(outcome->request.spec.terrain.normalize);
    CHECK(outcome->request.spec.climate.wind == -1);
    CHECK(outcome->request.spec.climate.biomeScale == 125);
    CHECK(world.seed == request.seed);
    CHECK_FALSE(world.version.empty());
    CHECK(world.version == GEN_VERSION);
    REQUIRE(world.size.width == request.spec.width);
    REQUIRE(world.size.height == request.spec.height);
    constexpr std::size_t area = 32 * 256;
    CHECK(world.terrain.elevation.size() == area);
    CHECK(world.terrain.uplift.size() == area);
    CHECK(world.atmosphere.temperature.size() == area);
    CHECK(world.atmosphere.precipitation.size() == area);
    CHECK(world.land.slope.size() == area);
    CHECK(world.land.relief.size() == area);
    CHECK(world.land.moisture.size() == area);
    CHECK(world.land.freshwaterInfluence.size() == area);
    CHECK(world.land.freshwaterSource.size() == area);
    CHECK(world.biomes.ground.size() == area);
    CHECK(world.biomes.snow.size() == area);
}

TEST_CASE("Повторная попытка с тем же seed воспроизводит поля и использует старшие биты") {
    WorldSpec spec{.width = 256, .height = 32};
    spec.terrain.normalize = true;
    spec.climate.wind = -1;
    constexpr uint64_t seed = (uint64_t{1} << 32) + 42;
    const auto a = generatedWorld(spec, seed);
    const auto b = generatedWorld(spec, seed);
    const auto& elevation = a.terrain.elevation;
    REQUIRE(elevation.size() == 256 * 32);
    CHECK(elevation == b.terrain.elevation);
    CHECK(a.terrain.uplift == b.terrain.uplift);
    CHECK(a.water.level() == b.water.level());
    CHECK(a.atmosphere.temperature == b.atmosphere.temperature);
    CHECK(a.atmosphere.precipitation == b.atmosphere.precipitation);
    CHECK(a.land.moisture == b.land.moisture);
    CHECK(a.land.freshwaterSource == b.land.freshwaterSource);
    CHECK(a.biomes.ground == b.biomes.ground);
    CHECK(a.biomes.snow == b.biomes.snow);
    CHECK(elevation != generatedWorld(spec, 42).terrain.elevation);
    CHECK(*std::min_element(elevation.begin(), elevation.end()) == 0.0f);
    CHECK(*std::max_element(elevation.begin(), elevation.end()) == 1.0f);
}

TEST_CASE("Влагу даёт река или озеро не дальше двух клеток") {
    const auto world = generatedWorld({}, 42);
    const int32_t w = world.size.width;
    const int32_t area = w * world.size.height;
    int32_t near = 0;
    int32_t far = 0;
    for (int32_t i = 0; i < area; ++i) {
        const float influence = world.land.freshwaterInfluence[i];
        const int32_t source = world.land.freshwaterSource[i];
        if (influence == 0.0f) {
            REQUIRE(source == -1);
            continue;
        }
        REQUIRE_FALSE(world.isWater(i));
        REQUIRE(source >= 0);
        REQUIRE(source < area);
        const bool fresh = world.water.at(source) == WaterKind::Lake || world.hydro.isRiver(source);
        REQUIRE(fresh);
        const int32_t distance = std::abs(cellX(source, w) - cellX(i, w))
                               + std::abs(cellY(source, w) - cellY(i, w));
        if (distance <= 1) {
            REQUIRE(influence == 1.0f);
            ++near;
        } else {
            REQUIRE(distance == 2);
            REQUIRE(influence == 0.5f);
            ++far;
        }
    }
    CHECK(near > 0);
    CHECK(far > 0);
}

TEST_CASE("События ссылаются только на существующие более ранние основания") {
    const auto world = generatedWorld({}, 42);
    const auto events = world.log.events();
    REQUIRE_FALSE(events.empty());
    int32_t links = 0;
    for (std::size_t i = 0; i < events.size(); ++i) {
        for (const int32_t parent : events[i].because) {
            REQUIRE(parent >= 0);
            REQUIRE(static_cast<std::size_t>(parent) < i);
            ++links;
        }
    }
    CHECK(links > 0);
}

TEST_CASE("События вершины хранят разные основания для гор и снега") {
    const auto world = generatedWorld({}, 42);
    const int32_t peak = idx(52, 83, world.size.width);
    const auto events = world.log.events();
    const auto groundId = world.log.groundEventAt(peak);
    const auto snowId = world.log.snowEventAt(peak);
    REQUIRE(static_cast<std::size_t>(groundId) < events.size());
    REQUIRE(static_cast<std::size_t>(snowId) < events.size());

    const auto* ground = std::get_if<GroundChosen>(&events[groundId].data);
    REQUIRE(ground != nullptr);
    CHECK(ground->cell == peak);
    CHECK(ground->rule == GroundRule::Massif);
    CHECK(ground->elevation == world.terrain.elevation[peak]);
    CHECK(ground->uplift == world.terrain.uplift[peak]);
    bool hasRelief = false;
    bool hasLand = false;
    for (const EventId parent : events[groundId].because) {
        REQUIRE(static_cast<std::size_t>(parent) < events.size());
        const auto& data = events[parent].data;
        // Пологая вершина считается частью хребта даже при нулевых осадках.
        hasRelief |= std::holds_alternative<ReliefFormed>(data);
        hasLand |= std::holds_alternative<WaterClassified>(data);
        CHECK_FALSE(std::holds_alternative<LandAssessed>(data));
        CHECK_FALSE(std::holds_alternative<AtmosphereCalculated>(data));
    }
    CHECK(hasRelief);
    CHECK(hasLand);

    const auto* snow = std::get_if<SnowFormed>(&events[snowId].data);
    REQUIRE(snow != nullptr);
    CHECK(snow->cell == peak);
    CHECK(snow->threshold == -2.0f);
    CHECK(snow->requiredPrecipitation == doctest::Approx(0.34261).epsilon(0.0001));
    CHECK(snow->temperature == world.atmosphere.temperature[peak]);
    CHECK(snow->precipitation == world.atmosphere.precipitation[peak]);
    bool usesAtmosphere = false;
    bool usesWater = false;
    for (const EventId parent : events[snowId].because) {
        REQUIRE(static_cast<std::size_t>(parent) < events.size());
        const auto& data = events[parent].data;
        REQUIRE_FALSE(std::holds_alternative<GroundChosen>(data));
        usesAtmosphere |= std::holds_alternative<AtmosphereCalculated>(data);
        usesWater |= std::holds_alternative<WaterClassified>(data);
    }
    CHECK(usesAtmosphere);
    CHECK(usesWater);
}

TEST_CASE("Чтение основания под снегом сохраняет покров и журнал") {
    const auto world = generatedWorld({}, 42);
    const auto events = world.log.events();
    const auto snowBefore = world.biomes.snow;
    for (int32_t i = 0; i < world.size.width * world.size.height; ++i) {
        const auto rule = world.log.groundRuleAt(i);
        const auto visible = world.biomeAt(i);
        const auto ground = world.groundAt(i);
        REQUIRE((rule == GroundRule::None) == world.isWater(i));
        REQUIRE((world.log.groundEventAt(i) == kNoEvent) == world.isWater(i));
        REQUIRE((world.log.snowEventAt(i) != kNoEvent) == (visible == Biome::Snow));
        REQUIRE((visible == Biome::Snow) == (world.biomes.snow[i] == 1));
        if (visible == Biome::Snow) {
            REQUIRE_FALSE(world.isWater(i));
            REQUIRE(ground != Biome::Snow);
        } else {
            REQUIRE(visible == ground);
        }
        REQUIRE(world.log.groundRuleAt(i) == rule);
        REQUIRE(world.biomeAt(i) == visible);
    }
    CHECK(world.biomes.snow == snowBefore);
    CHECK(events.size() == world.log.events().size());
}

TEST_CASE("Названия и ресурсы используют независимые потоки случайности") {
    auto names = stream(42, "names");
    auto timber = stream(42, "timber");
    auto again = stream(42, "timber");
    CHECK(names.next() != timber.next());
    again.next();
    for (int32_t i = 0; i < 100; ++i) {
        CHECK(names.below(7) < 7);
        CHECK(timber.unit() == again.unit());
    }
}

TEST_CASE("Поселения и ресурсы можно отключать независимо, сохраняя местность") {
    WorldSpec spec;
    const auto full = generatedWorld(spec, 2);
    REQUIRE_FALSE(full.roads.empty());

    for (const bool settlements : {false, true}) {
        for (const bool resources : {false, true}) {
            CAPTURE(settlements);
            CAPTURE(resources);
            const auto world = generatedWorld(spec, 2, {.resources = resources, .villages = settlements});
            CHECK(world.terrain.elevation == full.terrain.elevation);
            CHECK(world.hydro.channel == full.hydro.channel);
            CHECK(world.biomes.ground == full.biomes.ground);
            CHECK(world.cities.size() == (settlements ? full.cities.size() : 0));
            CHECK(world.settlements.size() == world.cities.size());
            if (resources) {
                CHECK(world.resource == full.resource);
                CHECK(world.patch == full.patch);
            } else {
                CHECK(world.resource == std::vector<Resource>(world.size.area(), Resource::None));
                CHECK(world.patch == std::vector<int32_t>(world.size.area(), -1));
                for (const auto& village : world.settlements) {
                    CHECK(village.specialty == Resource::None);
                    CHECK(village.demand == Resource::None);
                    const auto& event = world.log.events()[village.event];
                    CHECK(std::get<SettlementFounded>(event.data).resources == 0.0f);
                }
            }
            if (settlements && resources) {
                CHECK(world.cities == full.cities);
                CHECK(world.roads.size() == full.roads.size());
            } else {
                CHECK(world.trades.empty());
                CHECK(world.roads.empty());
            }
        }
    }
}

TEST_CASE("Изменение числа деревень сохраняет местность, а повтор запроса воспроизводит дороги") {
    WorldSpec spec;
    spec.cityCount = 5;
    const auto small = generatedWorld(spec, 2);
    spec.cityCount = 10;
    const auto a = generatedWorld(spec, 2);
    const auto b = generatedWorld(spec, 2);
    CHECK(small.hydro.flow == a.hydro.flow);
    CHECK(small.hydro.downstream == a.hydro.downstream);
    CHECK(small.patch == a.patch);
    CHECK(small.resource == a.resource);
    REQUIRE(a.cities == b.cities);
    REQUIRE(a.roads.size() == b.roads.size());
    REQUIRE_FALSE(a.roads.empty());
    for (std::size_t i = 0; i < a.roads.size(); ++i) {
        CHECK(a.roads[i].cells == b.roads[i].cells);
        CHECK(a.roads[i].cost == b.roads[i].cost);
    }
    for (std::size_t i = 0; i < a.cities.size(); ++i) {
        CHECK(a.settlements[i].name == b.settlements[i].name);
    }
}

} // namespace genesis
