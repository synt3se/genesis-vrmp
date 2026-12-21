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

TEST_CASE("При сильном морозе замерзает даже самая тёплая часть озера") {
    World world;
    world.size = {3, 1};
    world.terrain.elevation = {.1f, .1f, .1f};
    world.terrain.samples = {{.temperatureNoise = -1.f}, {}, {.temperatureNoise = 1.f}};
    world.water = WaterBodies(world.size, world.terrain.elevation, {}, 128);
    const auto setBase = [&](float base) {
        applyBaseTemperature(world.terrain, base, *world.water.level());
    };

    setBase(-10.f);
    CHECK(world.hasIce(0));
    CHECK(world.hasIce(1));
    CHECK_FALSE(world.hasIce(2));
    setBase(Climate::minTemperature);
    CHECK(world.climateAt(2).temperature == -4.f);
    for (int i = 0; i < world.size.area(); ++i) {
        CHECK(world.biomeAt(i) == Biome::Lake);
        CHECK(world.hasIce(i));
    }
    setBase(-10.f);
    CHECK_FALSE(world.hasIce(2));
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
    world.terrain.samples[17] = {.temperatureNoise = -.6f, .humidityNoise = .2f};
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

TEST_CASE("Граница пустыни определяется местной температурой с учётом высоты и шума") {
    World world;
    world.size = {3, 1};
    world.terrain.elevation.assign(3, .425f); // Поправка за высоту −4 °C.
    world.terrain.samples = {{.humidityNoise = -.6f}, {.temperatureNoise = .75f, .humidityNoise = -.6f}, {}};
    world.water = WaterBodies(world.size, world.terrain.elevation);
    const auto setBase = [&](float base) {
        applyBaseTemperature(world.terrain, base, *world.water.level());
    };

    setBase(6.f);
    CHECK(world.biomeAt(0) == Biome::Meadow);
    CHECK(world.climateAt(1).temperature == 21.5f);
    CHECK(world.biomeAt(1) == Biome::Desert);
    setBase(10.f);
    CHECK(world.climateAt(0).temperature == 6.f);
    CHECK(world.biomeAt(0) == Biome::Meadow);
    setBase(21.9f);
    CHECK(world.biomeAt(0) == Biome::Meadow);
    setBase(22.f);
    CHECK(world.climateAt(0).temperature == 18.f);
    CHECK(world.biomeAt(0) == Biome::Desert);
    CHECK(world.biomeAt(2) == Biome::Meadow);
    setBase(-20.f);
    for (int i = 0; i < world.size.area(); ++i) {
        CHECK(world.hasSnow(i));
        CHECK(world.biomeAt(i) == Biome::Meadow);
        CHECK(world.resourceAt(i) != Resource::Timber);
    }
}

TEST_CASE("Древесина покрывает лес и тайгу, зерно и железо занимают часть своего биома") {
    const auto world = generatedWorld({}, 42);
    int meadows = 0, grain = 0, mountains = 0, iron = 0;
    for (int i = 0; i < world.size.area(); ++i) {
        const auto resource = world.resourceAt(i);
        switch (world.biomeAt(i)) {
        case Biome::Forest:
        case Biome::Taiga: REQUIRE(resource == Resource::Timber); break;
        case Biome::Meadow:
            REQUIRE((resource == Resource::Grain || resource == Resource::None));
            if (world.hasSnow(i)) { REQUIRE(resource == Resource::None); }
            ++meadows;
            grain += resource == Resource::Grain;
            break;
        case Biome::Mountain:
            REQUIRE((resource == Resource::Stone || resource == Resource::Iron));
            ++mountains;
            iron += resource == Resource::Iron;
            break;
        default: REQUIRE(resource == Resource::None); break;
        }
    }
    CHECK(grain > .10 * meadows);
    CHECK(grain < .35 * meadows);
    CHECK(iron > .05 * mountains);
    CHECK(iron < .35 * mountains);
}

TEST_CASE("Участки ресурсов совпадают в перекрывающихся окнах у границ мира и зависят от seed") {
    World world;
    world.size = {64, 64};
    world.origin = {limits::cellCoordinate.min, limits::cellCoordinate.max - 63};
    SUBCASE("Луг") { world.terrain.elevation.assign(world.size.area(), .4f); }
    SUBCASE("Горы") { world.terrain.elevation.assign(world.size.area(), .8f); }
    world.terrain.samples.resize(world.size.area());
    world.water = WaterBodies(world.size, world.terrain.elevation);
    World shifted = world, other = world;
    shifted.origin.x += 7;
    shifted.origin.y -= 9;
    ++other.seed;
    int changed = 0, transitions = 0;
    for (int y = 0; y < world.size.height - 9; ++y) {
        for (int x = 7; x < world.size.width; ++x) {
            const int i = idx(x, y, world.size.width);
            const auto resource = world.resourceAt(i);
            REQUIRE(resource == shifted.resourceAt(idx(x - 7, y + 9, shifted.size.width)));
            changed += resource != other.resourceAt(i);
            transitions += resource != world.resourceAt(i - 1);
        }
    }
    CHECK(changed > 0);
    CHECK(transitions > 0);
    CHECK(transitions < changed);
}

TEST_CASE("Явления хранятся независимо друг от друга и от биома") {
    auto world = generatedWorld({}, 42);
    const auto snowy = std::ranges::find_if(world.terrain.phenomena, [](CellPhenomena cell) {
        return cell.has(CellPhenomenon::Snow);
    });
    REQUIRE(snowy != world.terrain.phenomena.end());
    const auto cell = static_cast<int32_t>(snowy - world.terrain.phenomena.begin());
    const auto biome = world.biomeAt(cell);
    CHECK(world.hasSnow(cell));
    snowy->set(CellPhenomenon::Ice);
    CHECK(world.hasIce(cell));
    CHECK(world.hasSnow(cell));
    snowy->set(CellPhenomenon::Snow, false);
    CHECK_FALSE(world.hasSnow(cell));
    CHECK(world.phenomenaAt(cell).has(CellPhenomenon::Ice));
    CHECK(world.biomeAt(cell) == biome);
    snowy->set(CellPhenomenon::Ice, false);
    CHECK(world.phenomenaAt(cell).empty());
}

TEST_CASE("Зерно исчезает под снегом и возвращается после таяния даже при наличии льда на реке") {
    auto world = generatedWorld({}, 42);
    const int cell = idx(64, 85, world.size.width);
    REQUIRE(world.hydro.isRiver(cell));
    REQUIRE(world.resourceAt(cell) == Resource::Grain);
    auto& flags = world.terrain.phenomena[cell];
    flags.set(CellPhenomenon::Ice);
    CHECK(world.resourceAt(cell) == Resource::Grain);
    flags.set(CellPhenomenon::Snow);
    CHECK(world.biomeAt(cell) == Biome::Meadow);
    CHECK(world.resourceAt(cell) == Resource::None);
    flags.set(CellPhenomenon::Snow, false);
    CHECK(world.resourceAt(cell) == Resource::Grain);
}

TEST_CASE("Снег на всей суше зависит от местного климата, включая оттепель до +2 °C") {
    for (const float height : {.251f, .375f, .625f, .875f}) {
        CAPTURE(height);
        const auto snow = [height](float temperature, float humidityNoise) {
            const float base = temperature + 32.f * (height - .25f);
            const auto flags = terrainPhenomena({.humidityNoise = humidityNoise}, height, .25f, base);
            CHECK_FALSE(flags.has(CellPhenomenon::Ice));
            return flags.has(CellPhenomenon::Snow);
        };
        CHECK_FALSE(snow(2.1f, 1.f));
        CHECK(snow(2.f, .5f));       // 80 %
        CHECK_FALSE(snow(1.f, 0.f)); // 50 %
        CHECK(snow(-2.f, 0.f));
        CHECK_FALSE(snow(-2.f, -.4f));
        CHECK(snow(-5.f, -.4f));    // 26 %
        CHECK(snow(-8.f, -1.f));    // 0 %
    }
}

TEST_CASE("Водоёмы замерзают при нуле, русло при −3 °C, а пойма может оставаться заснеженной") {
    World world;
    world.size = {3, 3};
    world.terrain.elevation.assign(9, .425f);
    world.terrain.elevation[0] = .30f;
    world.terrain.elevation[4] = .05f;
    world.terrain.samples.assign(9, {.humidityNoise = .8f});
    world.terrain.samples[4].humidityNoise = -1.f;
    world.water = WaterBodies(world.size, world.terrain.elevation);
    world.hydro.channel.assign(9, 0);
    world.hydro.channel[1] = 1;
    for (float base : {1.1f, 1.f, 0.f, -8.f, 2.f}) {
        applyBaseTemperature(world.terrain, base, *world.water.level());
        CHECK(world.biomeAt(0) == Biome::Sea);
        CHECK(world.biomeAt(4) == Biome::Lake);
        for (int i : {0, 4}) {
            CHECK(world.hasIce(i) == (base <= 0.f));
            CHECK_FALSE(world.hasSnow(i));
            CHECK(world.climateAt(i).temperature == base);
        }
        CHECK(world.waterDepthAt(4) == doctest::Approx(.25));
        CHECK(world.climateAt(1).temperature == doctest::Approx(base - 4.f));
        CHECK(world.hasIce(1) == (base <= 1.f));
        CHECK(world.hasSnow(1));
        CHECK_FALSE(world.hasIce(2));
        CHECK(world.hasSnow(2));
    }
}

TEST_CASE("В генерации встречаются все девять биомов и горы с разным снежным покровом") {
    std::array<int, 9> counts{};
    int snowyPeaks = 0, snowyLowlands = 0;
    for (int seed = 0; seed < 8; ++seed) {
        const auto world = generatedWorld({}, seed);
        for (int i = 0; i < world.size.area(); ++i) {
            const auto biome = world.biomeAt(i);
            ++counts.at(static_cast<std::size_t>(biome));
            REQUIRE((biome == Biome::Sea) == world.isSea(i));
            REQUIRE((biome == Biome::Lake) == (world.water.at(i) == WaterKind::Lake));
            if (world.hasSnow(i)) {
                REQUIRE_FALSE(world.isWater(i));
                if (biome == Biome::Mountain) { ++snowyPeaks; }
                else { ++snowyLowlands; }
            }
        }
    }
    for (int count : counts) { CHECK(count > 0); }
    CHECK(snowyLowlands > 0);
    CHECK(snowyPeaks > 0);
    CHECK(snowyPeaks < counts[static_cast<std::size_t>(Biome::Mountain)]);
}

} // namespace genesis
