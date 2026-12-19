#include <algorithm>
#include <array>

#include "generated_world.hpp"

namespace genesis {

TEST_CASE("Климатические шумы независимы от рельефа и друг от друга") {
    GenerationRequest request{.seed = 42, .origin = {-85, 100}};
    WorldGenerator generator;
    REQUIRE_FALSE(generator.generate(request));
    const World before = generator.world();
    SUBCASE("Температура") { request.spec.terrain.temperatureScale = 4096.f; }
    SUBCASE("Влажность") { request.spec.terrain.humidityScale = 640.f; }
    REQUIRE_FALSE(generator.update(request));
    const World& after = generator.world();
    const auto unchanged = [&](float TerrainSample::*field) {
        return std::ranges::equal(before.terrain.samples, after.terrain.samples, {}, field, field);
    };
    CHECK(before.terrain.elevation == after.terrain.elevation);
    CHECK(unchanged(&TerrainSample::continentalness));
    CHECK(unchanged(&TerrainSample::erosion));
    CHECK(unchanged(&TerrainSample::peaksValleys));
    CHECK(unchanged(&TerrainSample::temperatureNoise) == (request.spec.terrain.temperatureScale == 2048.f));
    CHECK(unchanged(&TerrainSample::humidityNoise) == (request.spec.terrain.humidityScale == 1280.f));
    const auto fresh = generatedWorld(request.spec, request.seed, request.origin);
    CHECK(after.terrain.samples == fresh.terrain.samples);
    CHECK(after.terrain.phenomena == fresh.terrain.phenomena);
    int changed = 0;
    for (int i = 0; i < before.size.area(); ++i) {
        REQUIRE(before.water.at(i) == after.water.at(i));
        changed += before.biomeAt(i) != after.biomeAt(i);
    }
    CHECK(changed > 0);
}

TEST_CASE("Высота охлаждает сушу, глубина не меняет температуру над водой") {
    World world;
    world.size = {5, 1};
    world.terrain.elevation = {.01f, .30f, .40f, .50f, 1.f};
    world.terrain.samples.resize(5);
    world.water = WaterBodies(world.size, world.terrain.elevation);
    CHECK(world.climateAt(0) == world.climateAt(1));
    CHECK(world.climateAt(1).temperature == 14.f);
    CHECK(world.climateAt(2).temperature == doctest::Approx(10.8f));
    CHECK(world.climateAt(3).temperature == doctest::Approx(7.6f));
    CHECK(world.climateAt(2).humidity == .5f);
    CHECK(world.biomeAt(2) == Biome::Meadow);
    CHECK(world.biomeAt(4) == Biome::Mountain);
    world.terrain.samples[4] = {.temperatureNoise = -1.f, .humidityNoise = -1.f};
    world.terrain.samples[0] = {.temperatureNoise = 1.f, .humidityNoise = 1.f};
    CHECK(world.climateAt(4) == Climate{Climate::minTemperature, 0.f});
    CHECK(world.climateAt(0) == Climate{Climate::maxTemperature, 1.f});
}

TEST_CASE("Водоёмы определяют биом воды, пляж требует берега, болото требует влажной низины") {
    World world;
    world.size = {7, 3};
    world.terrain.elevation.assign(21, .305f);
    world.terrain.samples.resize(21);
    world.terrain.elevation[0] = .2f;
    world.terrain.elevation[12] = .2f;
    world.terrain.elevation[13] = .4f;
    world.terrain.elevation[16] = .45f;
    world.water = WaterBodies(world.size, world.terrain.elevation);
    for (int i : {0, 12, 4, 16}) { world.terrain.samples[i].humidityNoise = .9f; }
    world.terrain.samples[3] = {.temperatureNoise = .5f, .humidityNoise = -.6f};
    world.terrain.samples[17] = {.temperatureNoise = -.6f};
    CHECK(world.biomeAt(0) == Biome::Sea);
    CHECK(world.biomeAt(12) == Biome::Lake);
    CHECK(world.biomeAt(1) == Biome::Beach);
    CHECK(world.biomeAt(6) == Biome::Beach);
    CHECK(world.biomeAt(2) == Biome::Meadow);
    CHECK(world.biomeAt(13) == Biome::Meadow);
    CHECK(world.biomeAt(3) == Biome::Desert);
    CHECK(world.biomeAt(4) == Biome::Swamp);
    CHECK(world.biomeAt(16) == Biome::Forest);
    CHECK(world.biomeAt(17) == Biome::Taiga);
}

TEST_CASE("Явления хранятся независимо друг от друга и от биома") {
    auto world = generatedWorld({}, 42);
    const auto peak = std::ranges::find_if(world.terrain.phenomena, [](CellPhenomena cell) {
        return cell.has(CellPhenomenon::Snow);
    });
    REQUIRE(peak != world.terrain.phenomena.end());
    const auto cell = static_cast<int32_t>(peak - world.terrain.phenomena.begin());
    CHECK(world.hasSnow(cell));
    peak->set(CellPhenomenon::Ice);
    CHECK(world.phenomenaAt(cell).has(CellPhenomenon::Ice));
    CHECK(world.hasSnow(cell));
    peak->set(CellPhenomenon::Snow, false);
    CHECK_FALSE(world.hasSnow(cell));
    CHECK(world.phenomenaAt(cell).has(CellPhenomenon::Ice));
    CHECK(world.biomeAt(cell) == Biome::Mountain);
    peak->set(CellPhenomenon::Ice, false);
    CHECK(world.phenomenaAt(cell).empty());
}

TEST_CASE("Снежная шапка зависит от высоты, температуры и влажности, сохраняя биом гор") {
    World world;
    world.size = {7, 1};
    world.terrain.elevation = {.59f, .60f, .69f, .70f, .80f, .80f, .80f};
    world.terrain.samples.assign(7, {.temperatureNoise = -.8f, .humidityNoise = .5f});
    world.terrain.samples[4].temperatureNoise = .9f;
    world.terrain.samples[5].humidityNoise = -1.f;
    world.water = WaterBodies(world.size, world.terrain.elevation);
    CHECK(world.biomeAt(0) == Biome::Taiga);
    for (int i = 1; i < world.size.area(); ++i) {
        CHECK(world.biomeAt(i) == Biome::Mountain);
    }
    for (int i = 0; i < world.size.area(); ++i) {
        const auto phenomena = terrainPhenomena(world.terrain.samples[i], world.terrain.elevation[i],
                                                *world.water.level());
        CHECK(phenomena.has(CellPhenomenon::Snow) == (i == 3 || i == 6));
    }

    TerrainSplines highSea;
    highSea.setHeight(TerrainSplines::coastIndex, 0, 0, .85f);
    world.water = WaterBodies(world.size, world.terrain.elevation, highSea);
    CHECK(world.biomeAt(6) == Biome::Sea);
    CHECK(terrainPhenomena(world.terrain.samples[6], world.terrain.elevation[6], *world.water.level()).empty());
}

TEST_CASE("На более холодной вершине снег сохраняется при меньшей влажности") {
    const auto snow = [](float temperatureNoise, float humidityNoise) {
        const TerrainSample sample{.temperatureNoise = temperatureNoise, .humidityNoise = humidityNoise};
        return terrainPhenomena(sample, .80f, .30f).has(CellPhenomenon::Snow);
    };
    CHECK_FALSE(snow(0.f, -.4f));  // −2 °C, 26 %
    CHECK(snow(-.2f, -.4f));       // −7,2 °C, 26 %
    CHECK_FALSE(snow(-.2f, -.7f)); // −7,2 °C, 8 %
}

TEST_CASE("В генерации встречаются все девять биомов и горы с разным снежным покровом") {
    std::array<int, 9> counts{};
    int snowy = 0;
    for (int seed = 0; seed < 8; ++seed) {
        const auto world = generatedWorld({}, seed);
        for (int i = 0; i < world.size.area(); ++i) {
            const auto biome = world.biomeAt(i);
            ++counts.at(static_cast<std::size_t>(biome));
            REQUIRE((biome == Biome::Sea) == world.isSea(i));
            REQUIRE((biome == Biome::Lake) == (world.water.at(i) == WaterKind::Lake));
            if (world.hasSnow(i)) {
                REQUIRE(biome == Biome::Mountain);
                ++snowy;
            }
        }
    }
    for (int count : counts) { CHECK(count > 0); }
    CHECK(snowy > 0);
    CHECK(snowy < counts[static_cast<std::size_t>(Biome::Mountain)]);
}

} // namespace genesis
