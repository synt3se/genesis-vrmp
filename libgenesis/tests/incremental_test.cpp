#include <algorithm>
#include <array>
#include <future>
#include <initializer_list>
#include <utility>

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
    const auto expected = generatedWorld(request.spec, request.seed, request.origin);
    const auto& world = generator.world();
    REQUIRE(world.size.width == expected.size.width);
    REQUIRE(world.size.height == expected.size.height);
    CHECK(world.seed == expected.seed);
    CHECK(world.origin == expected.origin);
    CHECK(world.populationDensity == expected.populationDensity);
    CHECK(world.terrain.baseTemperature == request.spec.terrain.baseTemperature);
    CHECK(world.terrain.baseTemperature == expected.terrain.baseTemperature);
    CHECK(world.terrain.seasonalOffset == request.spec.terrain.seasonalOffset);
    CHECK(world.terrain.seasonalOffset == expected.terrain.seasonalOffset);
    CHECK(world.terrain.elevation == expected.terrain.elevation);
    CHECK(world.terrain.samples == expected.terrain.samples);
    CHECK(world.terrain.phenomena == expected.terrain.phenomena);
    CHECK(world.terrain.climate == expected.terrain.climate);
    CHECK(world.terrain.biomes == expected.terrain.biomes);
    CHECK(world.terrain.potentialResources == expected.terrain.potentialResources);
    CHECK(world.hydro.order == expected.hydro.order);
    CHECK(world.water.level() == expected.water.level());
    CHECK(world.hydro.downstream == expected.hydro.downstream);
    CHECK(world.hydro.flow == expected.hydro.flow);
    CHECK(world.hydro.channel == expected.hydro.channel);
    CHECK(world.hydro.rivers == expected.hydro.rivers);
    CHECK(world.settlements == expected.settlements);
    CHECK(world.roads == expected.roads);
    CHECK(world.supplies == expected.supplies);
    for (int32_t cell = 0; cell < world.size.area(); ++cell) {
        REQUIRE(world.water.at(cell) == expected.water.at(cell));
    }
}

} // namespace

TEST_CASE("Первый запрос, перенос генератора и ошибка сохраняют сведения о пересчёте") {
    WorldGenerator generator;
    CHECK(generator.changes().empty());
    REQUIRE_FALSE(generator.generateTerrain());
    checkChanges(generator, {S::Terrain, S::Climate, S::Surface, S::Water, S::Drainage, S::Hydrology, S::Settlements, S::Roads});
    const auto* samples = generator.world().terrain.samples.data();

    WorldGenerator moved = std::move(generator);
    CHECK(moved.world().terrain.samples.data() == samples);
    auto invalid = moved.request();
    invalid.spec.width = 0;
    REQUIRE(moved.generate(invalid));
    checkChanges(moved, {S::Terrain, S::Climate, S::Surface, S::Water, S::Drainage, S::Hydrology, S::Settlements, S::Roads});
    CHECK(moved.changed(S::Water));
    checkFresh(moved);

    REQUIRE_FALSE(moved.update(moved.request()));
    CHECK_FALSE(moved.changed(S::Terrain));
    CHECK_FALSE(moved.changed(S::Water));
    CHECK_FALSE(moved.changed(S::Hydrology));
    REQUIRE_FALSE(generator.update(moved.request()));
    checkFresh(generator);
}

TEST_CASE("Смена параметра шума обновляет рельеф и водоёмы, повторный запрос сохраняет расчёты") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    REQUIRE_FALSE(generator.generateTerrain(request));
    checkChanges(generator, {S::Terrain, S::Climate, S::Surface, S::Water, S::Drainage, S::Hydrology, S::Settlements, S::Roads});

    auto& terrain = request.spec.terrain;
    SUBCASE("Континентальность") { terrain.continentalnessScale = limits::continentalnessScale.min; }
    SUBCASE("Эрозия") { terrain.erosionScale = limits::erosionScale.max; }
    SUBCASE("Пики и долины") { terrain.peaksValleysScale = limits::peaksValleysScale.min; }
    SUBCASE("Смещение эрозии") { terrain.erosionBias = limits::erosionBias.max; }
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Terrain, S::Climate, S::Surface, S::Water, S::Drainage, S::Hydrology, S::Settlements, S::Roads});
    checkFresh(generator);

    const auto* heights = generator.world().terrain.elevation.data();
    REQUIRE_FALSE(generator.generateTerrain(request));
    CHECK(generator.changes().empty());
    CHECK(generator.world().terrain.elevation.data() == heights);
}

TEST_CASE("Плотность использует готовые места и обновляет дороги только при смене поселений") {
    GenerationRequest request{.seed = 42};
    WorldGenerator generator;
    REQUIRE_FALSE(generator.update(request));
    const auto& world = generator.world();
    const auto* sites = world.settlementSites.data();
    const auto terrain = world.terrain.elevation;
    const auto flow = world.hydro.flow;
    const auto first = world.settlements;
    const auto roads = world.roads;
    REQUIRE(first.size() == 1);
    auto& density = request.spec.populationDensity;
    density = 1.f;
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Settlements});
    CHECK(world.settlements == first);
    CHECK(world.roads == roads);
    for (float value : {4.f, 0.f, 1.5f, kDefaultPopulationDensity}) {
        density = value;
        REQUIRE_FALSE(generator.update(request));
        checkChanges(generator, {S::Settlements, S::Roads});
        CHECK(world.settlementSites.data() == sites);
        CHECK(world.terrain.elevation == terrain);
        CHECK(world.hydro.flow == flow);
        if (value == 0.f) {
            CHECK(world.settlements.empty());
            CHECK(world.roads.empty());
            CHECK(world.supplies.empty());
        }
        checkFresh(generator);
        REQUIRE_FALSE(generator.update(request));
        CHECK(generator.changes().empty());
    }
    CHECK(world.settlements == first);
    CHECK(world.roads == roads);
    density = 4.f;
    request.spec.terrain.seasonalOffset = -34.f;
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Surface, S::Settlements, S::Roads});
    checkFresh(generator);
    request.spec.terrain.baseTemperature = 40.f;
    density = 2.5f;
    REQUIRE_FALSE(generator.update(request));
    checkFresh(generator);
    density = 4.1f;
    const auto error = generator.update(request);
    REQUIRE(error);
    CHECK(error->field == "populationDensity");
    CHECK(generator.request().spec.populationDensity == 2.5f);
    checkFresh(generator);
}

TEST_CASE("Базовая температура меняет климат без смены шумов, рельефа и водоёмов") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 2}; // При +40 °C пустыня пересекает часть русел.
    REQUIRE_FALSE(generator.update(request));
    const auto original = generator.world();
    const auto& world = generator.world();
    REQUIRE(original.terrain.baseTemperature == 14.f);
    for (auto [base, amplitude] : {std::pair{limits::baseTemperature.min, 16.f}, {-15.f, 21.f},
                                   {-10.f, 26.f}, {6.f, 26.f}, {limits::baseTemperature.max, 26.f}, {14.f, 26.f}}) {
        CAPTURE(base);
        request.spec.terrain.baseTemperature = base;
        REQUIRE_FALSE(generator.update(request));
        CHECK(generator.changed(S::Climate));
        CHECK(generator.changed(S::Surface));
        CHECK_FALSE(generator.changed(S::Terrain));
        CHECK_FALSE(generator.changed(S::Water));
        CHECK_FALSE(generator.changed(S::Drainage));
        if (base == 40.f) { CHECK(generator.changed(S::Hydrology)); }
        checkFresh(generator);
        CHECK(world.terrain.samples == original.terrain.samples);
        CHECK(world.terrain.elevation == original.terrain.elevation);
        CHECK(world.hydro.flow == original.hydro.flow);
        if (base == 40.f) { CHECK(world.hydro.rivers != original.hydro.rivers); }
        if (base == 14.f) { CHECK(world.hydro.rivers == original.hydro.rivers); }
        CHECK((world.terrain.phenomena == original.terrain.phenomena) == (base == 14.f));
        for (int i = 0; i < world.size.area(); ++i) {
            const auto climate = world.climateAt(i);
            const auto altitude = std::max(0.f, world.terrain.elevation[i] - *world.water.level());
            const auto temperature = base + amplitude * world.terrain.samples[i].temperatureNoise - 32.f * altitude;
            REQUIRE(climate.temperature == std::clamp(temperature, Climate::minTemperature, Climate::maxTemperature));
            REQUIRE(climate.humidity == original.climateAt(i).humidity);
            const auto biome = world.biomeAt(i);
            if (biome == Biome::Desert) {
                REQUIRE(climate.temperature >= 18.f);
                REQUIRE(climate.humidity < .32f);
            }
            if (biome == Biome::Swamp) { REQUIRE(climate.temperature > 5.f); }
            if (biome == Biome::Taiga) {
                REQUIRE(climate.temperature <= 5.f);
                REQUIRE(climate.humidity >= .55f);
            }
            if (base == 14.f) {
                REQUIRE(biome == original.biomeAt(i));
                REQUIRE(world.resourceAt(i) == original.resourceAt(i));
            }
        }
        REQUIRE_FALSE(generator.update(request));
        CHECK(generator.changes().empty());
    }

    request.spec.terrain.baseTemperature = 40.1f;
    const auto error = generator.update(request);
    REQUIRE(error);
    CHECK(error->field == "terrain.baseTemperature");
    CHECK(generator.request().spec.terrain.baseTemperature == 14.f);
    checkFresh(generator);
}

TEST_CASE("Масштабы климата сохраняют рельеф, а сток зависит только от влажности") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42, .origin = {207, -72}};
    REQUIRE_FALSE(generator.update(request));
    const auto& world = generator.world();
    const auto* heights = world.terrain.elevation.data();
    const auto* samples = world.terrain.samples.data();
    const auto* climate = world.terrain.climate.data();
    const auto* order = world.hydro.order.data();
    const auto original = world;
    REQUIRE(world.terrain.climate.size() == world.terrain.samples.size());
    REQUIRE(world.terrain.biomes.size() == world.terrain.samples.size());
    REQUIRE(world.terrain.potentialResources.size() == world.terrain.samples.size());

    auto& settings = request.spec.terrain;
    settings.temperatureScale = 1024.f;
    settings.seasonalOffset = -25.f;
    REQUIRE_FALSE(generator.update(request));
    CHECK_FALSE(generator.changed(S::Terrain));
    CHECK_FALSE(generator.changed(S::Water));
    CHECK_FALSE(generator.changed(S::Drainage));
    CHECK(generator.changed(S::Climate));
    CHECK(world.hydro.order.data() == order);
    CHECK(world.hydro.flow == original.hydro.flow);
    CHECK(world.hydro.downstream == original.hydro.downstream);
    CHECK(world.terrain.climate != original.terrain.climate);
    checkFresh(generator);

    settings.humidityScale = 512.f;
    settings.baseTemperature = 8.f;
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Climate, S::Surface, S::Drainage, S::Hydrology, S::Settlements, S::Roads});
    CHECK(world.hydro.flow != original.hydro.flow);
    CHECK(world.terrain.elevation.data() == heights);
    CHECK(world.terrain.samples.data() == samples);
    CHECK(world.terrain.climate.data() == climate);
    CHECK(world.terrain.elevation == original.terrain.elevation);
    checkFresh(generator);
}

TEST_CASE("Если меняется лишь вид леса и снежный покров, связи и русла остаются на месте") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    request.spec.terrain.baseTemperature = -20.f;
    REQUIRE_FALSE(generator.update(request));
    request.spec.terrain.baseTemperature = -19.f;
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Climate, S::Surface});
    checkFresh(generator);
}

TEST_CASE("Параллельные обновления независимых карт не смешивают кэши клеток") {
    std::array<WorldGenerator, 4> generators;
    std::array<std::future<bool>, 4> jobs;
    for (int i = 0; i < 4; ++i) {
        jobs[i] = std::async(std::launch::async, [&, i] {
            auto& generator = generators[i];
            GenerationRequest request{.seed = 42u + i, .origin = {i * 100 - 75, 181}};
            if (generator.update(request)) { return false; }
            auto& settings = request.spec.terrain;
            settings.temperatureScale = 1024.f + 64 * i;
            settings.baseTemperature = -12.f + 10 * i;
            if (generator.update(request)) { return false; }
            settings.humidityScale = 640.f + 128 * i;
            settings.erosionBias = .05f * i;
            if (generator.update(request)) { return false; }
            settings.seasonalOffset = -25.f + 15 * i;
            return !generator.update(request);
        });
    }
    for (auto& job : jobs) { REQUIRE(job.get()); }
    for (const auto& generator : generators) {
        checkChanges(generator, {S::Surface});
        checkFresh(generator);
    }
}

TEST_CASE("Сезон меняет покров и лес, а базовая температура определяет границы пустыни") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    REQUIRE_FALSE(generator.generate(request));
    const auto& world = generator.world();
    const int sand = idx(30, 45, world.size.width);
    const int forest = idx(15, 94, world.size.width);
    const int river = idx(64, 85, world.size.width);
    const auto original = world.generationClimateAt(sand);
    REQUIRE(world.biomeAt(sand) == Biome::Desert);
    REQUIRE(world.biomeAt(forest) == Biome::Forest);
    REQUIRE(world.hydro.isRiver(river));
    const auto rivers = world.hydro.rivers;
    const auto settlements = world.settlements;
    const auto roads = world.roads;
    REQUIRE_FALSE(settlements.empty());
    REQUIRE_FALSE(roads.empty());

    auto& terrain = request.spec.terrain;
    for (float offset : {-16.f, -34.f, 50.f, 0.f}) {
        CAPTURE(offset);
        terrain.seasonalOffset = offset;
        REQUIRE_FALSE(generator.update(request));
        checkChanges(generator, {S::Surface});
        checkFresh(generator);
        CHECK(world.generationClimateAt(sand) == original);
        CHECK(world.climateAt(sand).temperature == std::clamp(original.temperature + offset, -20.f, 40.f));
        CHECK(world.biomeAt(sand) == Biome::Desert);
        CHECK(world.hasSnow(sand) == (offset == -34.f));
        CHECK(world.biomeAt(forest) == (offset == -34.f ? Biome::Taiga : Biome::Forest));
        CHECK(world.hydro.rivers == rivers);
        CHECK(world.settlements == settlements);
        CHECK(world.roads == roads);
        CHECK(world.potentialResourceAt(river) == Resource::Grain);
        CHECK(world.hasIce(river) == (offset == -34.f));
        CHECK(world.hasSnow(river) == (offset == -34.f));
        CHECK(world.resourceAt(river) == (offset == -34.f ? Resource::None : Resource::Grain));
    }

    terrain.baseTemperature = 6.f;
    terrain.seasonalOffset = 20.f;
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Climate, S::Surface, S::Hydrology, S::Settlements, S::Roads});
    checkFresh(generator);
    CHECK(world.generationClimateAt(sand).temperature < 18.f);
    CHECK(world.climateAt(sand).temperature > 18.f);
    CHECK(world.biomeAt(sand) == Biome::Meadow);

    terrain.seasonalOffset = -50.1f;
    const auto error = generator.update(request);
    REQUIRE(error);
    CHECK(error->field == "terrain.seasonalOffset");
    CHECK(world.terrain.seasonalOffset == 20.f);
}

TEST_CASE("Правка сплайна пересчитывает рельеф и воду по сохранённым шумам") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    REQUIRE_FALSE(generator.update(request));
    const auto& terrain = generator.world().terrain;
    const auto* samples = terrain.samples.data();
    const auto before = terrain.elevation;
    auto& s = request.spec.terrain.splines;
    SUBCASE("Немонотонный профиль") { s.setHeight(5, 2, 2, .95f); }
    SUBCASE("Смещение границы воды") { s.continentalness[s.coastIndex] = -.06f; }
    SUBCASE("Смена высоты берега") { s.setHeight(s.coastIndex, 2, 2, .25f); }
    SUBCASE("Смена высоты берега, базовой температуры и сезона вместе") {
        s.setHeight(s.coastIndex, 2, 2, .25f);
        request.spec.terrain.baseTemperature = 24.5f;
        request.spec.terrain.seasonalOffset = -26.f;
    }
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Terrain, S::Climate, S::Surface, S::Water, S::Drainage, S::Hydrology, S::Settlements, S::Roads});
    CHECK(terrain.samples.data() == samples);
    CHECK(terrain.elevation != before);
    CHECK(generator.request().spec.terrain.splines == s);
    checkFresh(generator);

    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changes().empty());
    auto invalid = request;
    invalid.spec.terrain.splines.erosion[2] = s.erosion[1];
    REQUIRE(generator.update(invalid));
    CHECK(generator.changes().empty());
    CHECK(generator.request().spec.terrain.splines == s);
    checkFresh(generator);
}

TEST_CASE("Перемещение области обновляет шумы, недопустимое смещение сохраняет текущую карту") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    REQUIRE_FALSE(generator.update(request));
    const auto before = generator.world().terrain.samples;
    request.origin = {-15, 54};
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Terrain, S::Climate, S::Surface, S::Water, S::Drainage, S::Hydrology, S::Settlements, S::Roads});
    CHECK(generator.request().origin == request.origin);
    CHECK(generator.world().terrain.samples != before);
    checkFresh(generator);

    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changes().empty());
    auto invalid = request;
    invalid.origin.x = limits::cellCoordinate.max;
    const auto error = generator.update(invalid);
    REQUIRE(error);
    CHECK(error->field == "origin.x");
    CHECK(generator.request().origin == request.origin);
    CHECK(generator.changes().empty());
    checkFresh(generator);
}

TEST_CASE("Смена размеров, несколько правок сразу и неверный запрос не оставляют устаревшие данные") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 2};
    REQUIRE_FALSE(generator.update(request));
    request.spec.terrain.erosionBias = .3f;
    request.spec.terrain.continentalnessScale = 4096;
    REQUIRE_FALSE(generator.update(request));
    checkFresh(generator);

    request.spec.width = 64;
    request.spec.height = 37;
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
