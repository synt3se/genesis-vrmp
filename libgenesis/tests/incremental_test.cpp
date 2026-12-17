#include <algorithm>
#include <initializer_list>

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
    const auto expected = generatedWorld(request.spec, request.seed);
    const auto& world = generator.world();
    REQUIRE(world.size.width == expected.size.width);
    REQUIRE(world.size.height == expected.size.height);
    CHECK(world.seed == expected.seed);
    CHECK(world.terrain.elevation == expected.terrain.elevation);
    CHECK(world.terrain.samples == expected.terrain.samples);
    CHECK(world.water.level() == expected.water.level());
    for (int32_t cell = 0; cell < world.size.area(); ++cell) {
        REQUIRE(world.water.at(cell) == expected.water.at(cell));
    }
}

} // namespace

TEST_CASE("Смена параметра шума обновляет рельеф и водоёмы, повторный запрос сохраняет расчёты") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    REQUIRE_FALSE(generator.generateTerrain(request));
    checkChanges(generator, {S::Terrain, S::Water});

    auto& terrain = request.spec.terrain;
    SUBCASE("Континентальность") { terrain.continentalnessScale = limits::continentalnessScale.min; }
    SUBCASE("Эрозия") { terrain.erosionScale = limits::erosionScale.max; }
    SUBCASE("Пики и долины") { terrain.peaksValleysScale = limits::peaksValleysScale.min; }
    SUBCASE("Смещение эрозии") { terrain.erosionBias = limits::erosionBias.max; }
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Terrain, S::Water});
    checkFresh(generator);

    const auto* heights = generator.world().terrain.elevation.data();
    REQUIRE_FALSE(generator.generateTerrain(request));
    CHECK(generator.changes().empty());
    CHECK(generator.world().terrain.elevation.data() == heights);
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
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Terrain, S::Water});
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
