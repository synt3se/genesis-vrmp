#include <sstream>
#include <string>
#include <variant>

#include "doctest.h"

#include "cartography/map_image.hpp"
#include "genesis/generation.hpp"
#include "genesis/sea_level.hpp"
#include "visual_map.hpp"

namespace genesis {

TEST_CASE("Отметка берега в легенде остаётся общей при смене карты") {
    WorldGenerator generator;
    for (uint64_t seed : {2, 42, 77}) {
        REQUIRE_FALSE(generator.generateTerrain({.seed = seed}));
        const VisualMap map{generator};
        REQUIRE(map.level.has_value());
        CHECK(*map.level == kCoastHeight);
    }
}

TEST_CASE("Снимок сохраняет высоты и водоёмы, но не содержит климата для окраски биомов") {
    GenerationRequest request;
    request.spec.width = 42;
    request.spec.height = 65;
    request.seed = 7;
    const auto result = generateWorld(request);
    REQUIRE(std::holds_alternative<GenerationOutcome>(result));
    const auto& world = std::get<GenerationOutcome>(result).world;
    Snapshot snapshot;
    snapshot.width = world.size.width;
    snapshot.height = world.size.height;
    snapshot.elevation = world.terrain.elevation;
    snapshot.rivers = world.hydro.rivers;
    snapshot.seaLevel = world.water.level().value_or(0.0f);
    for (int32_t i = 0; i < snapshot.width * snapshot.height; ++i) {
        snapshot.water.push_back(world.water.at(i));
        snapshot.depths.push_back(world.waterDepthAt(i));
    }
    for (auto layer : {MapLayer::Elevation, MapLayer::Water}) {
        const auto generated = paintMap(VisualMap{world}, {.layer = layer});
        const auto loaded = paintMap(VisualMap{snapshot}, {.layer = layer});
        REQUIRE_FALSE(generated.pixels.empty());
        CHECK(generated.pixels == loaded.pixels);
    }
    const VisualMap legacy{snapshot};
    const auto relief = paintMap(legacy, {});
    REQUIRE(relief.valid());
    CHECK(relief.pixels != paintMap(VisualMap{world}, {}).pixels);
    for (auto mode : {MapMode::Temperature, MapMode::Humidity}) {
        CHECK_FALSE(paintMap(legacy, {.mode2D = mode}).valid());
    }
}

TEST_CASE("Снимок v2 передаёт глубину озера и отрезки рек без затопления суши") {
    std::istringstream input{
        "GENESIS_VISUAL_MAP 2 world 3 1 77 0.4 0.1 "
        "cells 3 0.6 1 0.2 0.7 3 0 0.8 9 0 "
        "rivers 1 1 0 0.9 end"};
    Snapshot snapshot;
    REQUIRE(readSnapshot(input, snapshot));
    const VisualMap map{snapshot};
    CHECK(map.generatedWorld() == nullptr);
    CHECK(map.seed == 77);
    REQUIRE(map.level.has_value());
    CHECK(*map.level == doctest::Approx(0.1));
    CHECK(map.elevation.data() == snapshot.elevation.data());
    CHECK(map.isWater(0));
    CHECK_FALSE(map.isSea(0));
    CHECK(map.waterDepthAt(0) == doctest::Approx(0.2));
    REQUIRE(map.rivers.size() == 1);
    CHECK(map.rivers.data() == snapshot.rivers.data());
    CHECK(map.rivers[0].from == 1);
    CHECK(map.rivers[0].to == 0);
    CHECK(map.rivers[0].width == doctest::Approx(0.9));
    CHECK_FALSE(map.isWater(1));
    CHECK_FALSE(map.isWater(2));
}

TEST_CASE("Ошибочные отрезки рек в снимке v2 не заменяют открытую карту") {
    Snapshot shown;
    shown.seed = 123;
    for (const char* segment : {"0 2 1", "1 1 1", "0 -1 1", "3 2 1", "0 1 0", "0 1 -1", "0 1 nan"}) {
        CAPTURE(segment);
        std::istringstream input{std::string{"GENESIS_VISUAL_MAP 2 world 3 1 77 0.4 0.1 "
                                             "cells 3 0.6 1 0.2 0.7 3 0 0.8 9 0 rivers 1 "} + segment + " end"};
        CHECK_FALSE(readSnapshot(input, shown));
        CHECK(shown.seed == 123);
        CHECK(shown.rivers.empty());
    }
}

TEST_CASE("Устаревшая доля воды из снимка v2 проверяется при чтении") {
    Snapshot snapshot;
    std::istringstream input{"GENESIS_VISUAL_MAP 2 world 1 1 77 1.5 0.1 cells 1 0.6 3 0 rivers 0 end"};
    CHECK_FALSE(readSnapshot(input, snapshot));
}

TEST_CASE("Обрыв снимка не заменяет открытую карту") {
    Snapshot shown;
    shown.seed = 123;
    std::istringstream input{"GENESIS_VISUAL_MAP 2 world 1 1 99 0.3 0.4 cells 1 0.1 0 0.3"};
    CHECK_FALSE(readSnapshot(input, shown));
    CHECK(shown.seed == 123);
}

TEST_CASE("Карта использует высоты и уровень воды прямо из мира") {
    WorldGenerator generator;
    REQUIRE_FALSE(generator.generateTerrain({.seed = 2}));
    const auto& world = generator.world();
    const VisualMap map{generator};
    CHECK(map.elevation.data() == world.terrain.elevation.data());
    CHECK(map.rivers.data() == world.hydro.rivers.data());
    CHECK(map.rivers.size() == world.hydro.rivers.size());
    CHECK(map.level == world.water.level());
}

} // namespace genesis
