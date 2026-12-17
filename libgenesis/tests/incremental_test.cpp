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
    CHECK(world.terrain.uplift == expected.terrain.uplift);
    CHECK(world.water.level() == expected.water.level());
    for (int32_t cell = 0; cell < world.size.area(); ++cell) {
        REQUIRE(world.water.at(cell) == expected.water.at(cell));
    }
}

} // namespace

TEST_CASE("Смена доли воды пересчитывает только водоёмы") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 42};
    REQUIRE_FALSE(generator.generateTerrain(request));
    checkChanges(generator, {S::Terrain, S::Water});
    const auto* heights = generator.world().terrain.elevation.data();
    for (double limit : {1.0, 0.0, 0.23}) {
        request.spec.waterFraction = limit;
        REQUIRE_FALSE(generator.update(request));
        checkChanges(generator, {S::Water});
        CHECK(generator.world().terrain.elevation.data() == heights);
        checkFresh(generator);
        REQUIRE_FALSE(generator.generateTerrain(request));
        CHECK(generator.changes().empty());
    }
}

TEST_CASE("Смена размеров, несколько правок сразу и неверный запрос не оставляют устаревшие данные") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 2};
    REQUIRE_FALSE(generator.update(request));
    request.spec.terrain.erosion = 0.3;
    request.spec.waterFraction = 0.4;
    REQUIRE_FALSE(generator.update(request));
    checkFresh(generator);

    request.spec.width = 64;
    request.spec.height = 37;
    REQUIRE_FALSE(generator.update(request));
    CHECK(generator.changed(S::Terrain));
    checkFresh(generator);
    request.spec.terrain.normalize = true;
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
