#include <algorithm>
#include <cstdint>
#include <limits>
#include <string_view>
#include <variant>

#include "doctest.h"

#include "generated_world.hpp"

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
    SUBCASE("Рельеф") {
        spec.terrain.erosion = std::numeric_limits<double>::infinity();
        checkInvalid(spec, "erosion");
    }
    SUBCASE("При нескольких ошибках сохраняется первое поле") {
        spec.width = 31;
        spec.terrain.valleyDepth = 2;
        checkInvalid(spec, "width");
        spec.width = 32;
        checkInvalid(spec, "terrain.valleyDepth");
    }
}

TEST_CASE("Результат хранит исходный запрос, фактический seed и версию правил") {
    GenerationRequest request;
    request.spec.width = 32;
    request.spec.height = 256;
    request.spec.waterFraction = 0.29;
    request.spec.terrain.normalize = true;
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
    CHECK(world.seed == request.seed);
    CHECK_FALSE(world.version.empty());
    CHECK(world.version == GEN_VERSION);
    REQUIRE(world.size.width == request.spec.width);
    REQUIRE(world.size.height == request.spec.height);
    constexpr std::size_t area = 32 * 256;
    CHECK(world.terrain.elevation.size() == area);
    CHECK(world.terrain.uplift.size() == area);
}

TEST_CASE("Повторная попытка с тем же seed воспроизводит поля и использует старшие биты") {
    WorldSpec spec{.width = 256, .height = 32};
    spec.terrain.normalize = true;
    constexpr uint64_t seed = (uint64_t{1} << 32) + 42;
    const auto a = generatedWorld(spec, seed);
    const auto b = generatedWorld(spec, seed);
    const auto& elevation = a.terrain.elevation;
    REQUIRE(elevation.size() == 256 * 32);
    CHECK(elevation == b.terrain.elevation);
    CHECK(a.terrain.uplift == b.terrain.uplift);
    CHECK(a.water.level() == b.water.level());
    CHECK(elevation != generatedWorld(spec, 42).terrain.elevation);
    CHECK(*std::min_element(elevation.begin(), elevation.end()) == 0.0f);
    CHECK(*std::max_element(elevation.begin(), elevation.end()) == 1.0f);
}

} // namespace genesis
