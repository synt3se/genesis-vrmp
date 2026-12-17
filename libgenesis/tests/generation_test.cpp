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
    SUBCASE("Масштабы задаются в метрах и должны быть конечными") {
        spec.terrain.continentalnessScale = std::numeric_limits<float>::quiet_NaN();
        checkInvalid(spec, "terrain.continentalnessScale");
        spec.terrain.continentalnessScale = limits::continentalnessScale.min - 1;
        checkInvalid(spec, "terrain.continentalnessScale");
    }
    SUBCASE("У каждого поля свой диапазон масштаба") {
        spec.terrain.erosionScale = limits::erosionScale.max + 1;
        checkInvalid(spec, "terrain.erosionScale");
        spec.terrain.erosionScale = limits::erosionScale.min;
        spec.terrain.peaksValleysScale = 0;
        checkInvalid(spec, "terrain.peaksValleysScale");
    }
    SUBCASE("Смещение эрозии") {
        spec.terrain.erosionBias = std::numeric_limits<float>::infinity();
        checkInvalid(spec, "terrain.erosionBias");
        spec.terrain.erosionBias = limits::erosionBias.min - .01f;
        checkInvalid(spec, "terrain.erosionBias");
    }
    SUBCASE("При нескольких ошибках сохраняется первое поле") {
        spec.width = 31;
        spec.terrain.peaksValleysScale = -1;
        checkInvalid(spec, "width");
        spec.width = 32;
        checkInvalid(spec, "terrain.peaksValleysScale");
    }
}

TEST_CASE("Сплайны требуют упорядоченных узлов и однозначной границы воды") {
    WorldSpec spec;
    auto& s = spec.terrain.splines;
    SUBCASE("Неподвижные концы осей") {
        s.continentalness.front() = -.99f;
        checkInvalid(spec, "terrain.splines.continentalness");
        s.continentalness.front() = -1.f;
        s.erosion.back() = .99f;
        checkInvalid(spec, "terrain.splines.erosion");
    }
    SUBCASE("Конечные возрастающие координаты") {
        for (const float x : {s.peaksValleys[1], -.8f, std::numeric_limits<float>::quiet_NaN(),
                              std::numeric_limits<float>::infinity()}) {
            s.peaksValleys[2] = x;
            checkInvalid(spec, "terrain.splines.peaksValleys");
        }
    }
    SUBCASE("Дно и берег не зависят от эрозии и P&V") {
        for (std::size_t c = 0; c <= s.coastIndex; ++c) {
            s.heights[c][4][4] = .1f;
            checkInvalid(spec, "terrain.splines.heights");
            s.setHeight(c, 0, 0, s.heights[c][0][0]);
        }
    }
    SUBCASE("Высота дна от нуля до уровня воды") {
        for (const float h : {-.01f, s.coastHeight() + .01f}) {
            s.setHeight(2, 0, 0, h);
            checkInvalid(spec, "terrain.splines.heights");
        }
    }
    SUBCASE("Высота берега ниже единицы") {
        s.setHeight(s.coastIndex, 0, 0, 1.f);
        checkInvalid(spec, "terrain.splines.heights");
    }
    SUBCASE("Суша строго выше берега и не выше единицы") {
        for (const float h : {s.coastHeight(), 1.01f, std::numeric_limits<float>::quiet_NaN()}) {
            s.setHeight(7, 4, 4, h);
            checkInvalid(spec, "terrain.splines.heights");
        }
    }
}

TEST_CASE("Результат хранит исходный запрос, фактический seed и версию правил") {
    GenerationRequest request;
    request.spec.width = 32;
    request.spec.height = 256;
    request.spec.terrain.continentalnessScale = limits::continentalnessScale.max;
    request.spec.terrain.erosionScale = limits::erosionScale.min;
    request.spec.terrain.peaksValleysScale = limits::peaksValleysScale.max;
    request.spec.terrain.erosionBias = limits::erosionBias.min;
    request.seed = (uint64_t{1} << 32) + 42;
    const auto result = generateWorld(request);
    const auto* outcome = std::get_if<GenerationOutcome>(&result);
    REQUIRE(outcome != nullptr);
    const auto& world = outcome->world;
    CHECK(outcome->request.seed == request.seed);
    CHECK(outcome->request.spec.width == request.spec.width);
    CHECK(outcome->request.spec.height == request.spec.height);
    CHECK(outcome->request.spec.terrain == request.spec.terrain);
    CHECK(world.seed == request.seed);
    CHECK_FALSE(world.version.empty());
    CHECK(world.version == GEN_VERSION);
    REQUIRE(world.size.width == request.spec.width);
    REQUIRE(world.size.height == request.spec.height);
    CHECK(kCellSizeMeters == 16);
    CHECK(cellCenterMeters(0) == 8);
    CHECK(cellCenterMeters(1) == 24);
    CHECK(world.size.widthMeters() == 512);
    CHECK(world.size.heightMeters() == 4096);
    CHECK(cellCenterMeters(world.size.height - 1) == 4088);
    constexpr std::size_t area = 32 * 256;
    CHECK(world.terrain.elevation.size() == area);
    CHECK(world.terrain.samples.size() == area);
}

TEST_CASE("Повторная попытка с тем же seed воспроизводит поля и использует старшие биты") {
    WorldSpec spec{.width = 256, .height = 32};
    constexpr uint64_t seed = (uint64_t{1} << 32) + 42;
    const auto a = generatedWorld(spec, seed);
    const auto b = generatedWorld(spec, seed);
    const auto& elevation = a.terrain.elevation;
    REQUIRE(elevation.size() == 256 * 32);
    CHECK(elevation == b.terrain.elevation);
    CHECK(a.terrain.samples == b.terrain.samples);
    CHECK(a.water.level() == b.water.level());
    CHECK(elevation != generatedWorld(spec, 42).terrain.elevation);
}

TEST_CASE("Расширение карты сохраняет значения шумов, рельеф и границы воды в общей области") {
    const auto small = generatedWorld({.width = 53, .height = 40}, 42);
    const auto large = generatedWorld({.width = 103, .height = 65}, 42);
    for (int32_t i = 0; i < small.size.area(); ++i) {
        const auto j = idx(cellX(i, small.size.width), cellY(i, small.size.width), large.size.width);
        REQUIRE(small.terrain.samples[i] == large.terrain.samples[j]);
        REQUIRE(small.terrain.elevation[i] == large.terrain.elevation[j]);
        // Вода у старого края может оказаться замкнутым озером на большой карте.
        REQUIRE(small.isWater(i) == large.isWater(j));
        REQUIRE(small.waterDepthAt(i) == large.waterDepthAt(j));
    }
}

} // namespace genesis
