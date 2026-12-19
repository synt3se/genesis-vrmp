#include <algorithm>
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
    CHECK(world.terrain.elevation == expected.terrain.elevation);
    CHECK(world.terrain.samples == expected.terrain.samples);
    CHECK(world.terrain.phenomena == expected.terrain.phenomena);
    CHECK(world.water.level() == expected.water.level());
    for (int32_t cell = 0; cell < world.size.area(); ++cell) {
        REQUIRE(world.water.at(cell) == expected.water.at(cell));
    }
}

} // namespace

TEST_CASE("Первый запрос, перенос генератора и ошибка сохраняют сведения о пересчёте") {
    WorldGenerator generator;
    CHECK(generator.changes().empty());
    REQUIRE_FALSE(generator.generateTerrain());
    checkChanges(generator, {S::Terrain, S::Water});
    const auto* samples = generator.world().terrain.samples.data();

    WorldGenerator moved = std::move(generator);
    CHECK(moved.world().terrain.samples.data() == samples);
    auto invalid = moved.request();
    invalid.spec.width = 0;
    REQUIRE(moved.generate(invalid));
    checkChanges(moved, {S::Terrain, S::Water});
    CHECK(moved.changed(S::Water));
    checkFresh(moved);

    REQUIRE_FALSE(moved.update(moved.request()));
    CHECK_FALSE(moved.changed(S::Terrain));
    CHECK_FALSE(moved.changed(S::Water));
    REQUIRE_FALSE(generator.update(moved.request()));
    checkFresh(generator);
}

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

TEST_CASE("Перемещение области обновляет шумы, недопустимое смещение сохраняет текущую карту") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    REQUIRE_FALSE(generator.update(request));
    const auto before = generator.world().terrain.samples;
    request.origin = {-15, 54};
    REQUIRE_FALSE(generator.update(request));
    checkChanges(generator, {S::Terrain, S::Water});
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
