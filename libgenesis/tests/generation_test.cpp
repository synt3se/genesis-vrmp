#include <algorithm>
#include <array>
#include <cstdint>
#include <future>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <variant>

#include "doctest.h"

#include "generated_world.hpp"
#include "genesis/cell_workers.hpp"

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
    CHECK(world.terrain.phenomena.size() == area);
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
    CHECK(a.terrain.phenomena == b.terrain.phenomena);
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
        REQUIRE(small.terrain.phenomena[i] == large.terrain.phenomena[j]);
        // Вода у старого края может оказаться замкнутым озером на большой карте.
        REQUIRE(small.isWater(i) == large.isWater(j));
        REQUIRE(small.waterDepthAt(i) == large.waterDepthAt(j));
    }
}

TEST_CASE("Перекрывающиеся фрагменты совпадают в мировых координатах по обе стороны от нуля") {
    CHECK(cellCenterMeters(-1) == -8);
    CHECK(cellCenterMeters(-2) == -24);
    for (GridOrigin origin : {GridOrigin{-850, -340}, {-23, -11}, {231, 228}}) {
        const auto whole = generatedWorld({.width = 95, .height = 73}, 43, origin);
        const GridOrigin offset{origin.x + 23, origin.y + 11};
        const auto part = generatedWorld({.width = 61, .height = 57}, 43, offset);
        REQUIRE(whole.origin == origin);
        REQUIRE(part.origin == offset);
        for (int32_t i = 0; i < part.size.area(); ++i) {
            const auto j = idx(cellX(i, part.size.width) + 23, cellY(i, part.size.width) + 11, whole.size.width);
            REQUIRE(part.terrain.samples[i] == whole.terrain.samples[j]);
            REQUIRE(part.terrain.elevation[i] == whole.terrain.elevation[j]);
            REQUIRE(part.terrain.phenomena[i] == whole.terrain.phenomena[j]);
            REQUIRE(part.isWater(i) == whole.isWater(j));
            REQUIRE(part.waterDepthAt(i) == whole.waterDepthAt(j));
        }
    }
}

TEST_CASE("Границы фрагмента проверяются до замены данных, дальние клетки остаются различимы") {
    constexpr auto range = limits::cellCoordinate;
    CHECK(cellCenterMeters(range.max) > std::numeric_limits<int32_t>::max());
    CHECK(cellCenterMeters(range.min) < std::numeric_limits<int32_t>::min());
    GenerationRequest request{{.width = 32, .height = 35, .terrain = {1024, 512, 160}}, 42,
                              {range.max - 31, range.min}};
    Terrain tile;
    REQUIRE_FALSE(generateTerrainRegion(request, tile));
    REQUIRE(tile.samples.size() == 32 * 35);
    CHECK(tile.samples[0] != tile.samples[1]);
    CHECK(tile.samples[0] != tile.samples[32]);
    const auto before = tile;
    SUBCASE("Последняя клетка за границей") { ++request.origin.x; }
    SUBCASE("Первая клетка за границей") { --request.origin.y; }
    SUBCASE("Координата вызвала бы переполнение") { request.origin.y = std::numeric_limits<int32_t>::max(); }
    SUBCASE("Проверяется и сам запрос") { request.spec.terrain.erosionScale = 0; }
    const auto error = generateTerrainRegion(request, tile);
    REQUIRE(error);
    const auto result = generateWorld(request);
    REQUIRE(std::holds_alternative<InputError>(result));
    CHECK(error->field == std::get<InputError>(result).field);
    CHECK(tile.samples == before.samples);
    CHECK(tile.elevation == before.elevation);
    CHECK(tile.phenomena == before.phenomena);
}

TEST_CASE("Одновременная генерация фрагментов и правка сплайнов совпадают с независимым расчётом") {
    std::array<GenerationRequest, 4> requests{};
    std::array<Terrain, 4> tiles;
    std::array<std::future<std::optional<InputError>>, 4> jobs;
    for (int i = 0; i < 4; ++i) {
        auto& request = requests[i];
        request.seed = 42 + i;
        request.spec.width = 93 + i;
        request.origin = {-400 + i * 95, i * 17};
        jobs[i] = std::async(std::launch::async, [&, i] {
            return generateTerrainRegion(requests[i], tiles[i]);
        });
    }
    for (int i = 0; i < 4; ++i) {
        REQUIRE_FALSE(jobs[i].get());
        auto& request = requests[i];
        auto& splines = request.spec.terrain.splines;
        splines.setHeight(5, 2, 2, .91f);
        applyTerrainSplines(tiles[i], splines);
        const auto world = generatedWorld(request.spec, request.seed, request.origin);
        CHECK(tiles[i].samples == world.terrain.samples);
        CHECK(tiles[i].elevation == world.terrain.elevation);
        CHECK(tiles[i].phenomena == world.terrain.phenomena);
    }
}

TEST_CASE("Исключение из диапазона передаётся после общей работы и не мешает следующему запуску") {
    std::array<int, 4099> visits{};
    const auto run = [&](std::size_t failAt) {
        forCellRanges(visits.size(), [&](std::size_t begin, std::size_t end) {
            for (auto i = begin; i < end; ++i) { ++visits[i]; }
            if (begin <= failAt && failAt < end) { throw std::runtime_error("test"); }
        });
    };
    CHECK_THROWS_AS(run(0), std::runtime_error);
    CHECK_THROWS_AS(run(visits.size() - 1), std::runtime_error);
    CHECK_NOTHROW(run(visits.size()));
    CHECK(std::ranges::all_of(visits, [](int n) { return n == 3; }));
}

} // namespace genesis
