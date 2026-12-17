#include <sstream>
#include <variant>

#include "doctest.h"

#include "genesis/generation.hpp"
#include "genesis/grid.hpp"
#include "map_display.hpp"
#include "render/water_layer.hpp"
#include "visual_map.hpp"

namespace genesis {

TEST_CASE("При обновлении карты меняется только фон зависимых слоёв") {
    WorldGenerator generator;
    GenerationRequest request{.seed = 2};
    REQUIRE_FALSE(generator.update(request));
    CHECK(backgroundChanged(MapLayer::Elevation, generator));

    request.spec.climate.temperature = 10;
    REQUIRE_FALSE(generator.update(request));
    CHECK(backgroundChanged(MapLayer::Temperature, generator));
    CHECK(backgroundChanged(MapLayer::Moisture, generator));
    CHECK(backgroundChanged(MapLayer::Terrain, generator));
    CHECK_FALSE(backgroundChanged(MapLayer::Water, generator));
    CHECK_FALSE(backgroundChanged(MapLayer::Elevation, generator));
    CHECK_FALSE(backgroundChanged(MapLayer::Relief, generator));

    request.spec.waterFraction = 0.3;
    REQUIRE_FALSE(generator.update(request));
    // У слоя температуры меняются границы моря и озёр.
    CHECK(backgroundChanged(MapLayer::Temperature, generator));
    CHECK(backgroundChanged(MapLayer::Water, generator));
    CHECK_FALSE(backgroundChanged(MapLayer::Elevation, generator));

    REQUIRE_FALSE(generator.update(request));
    CHECK_FALSE(backgroundChanged(MapLayer::Terrain, generator));
}

TEST_CASE("Слой основания использует исходные высоты и сохраняет снег в мире") {
    const auto result = generateWorld({.seed = 42});
    REQUIRE(std::holds_alternative<GenerationOutcome>(result));
    const auto& world = std::get<GenerationOutcome>(result).world;
    const VisualMap map{world};
    const VisualMap ground = map.withoutSnow();
    CHECK(ground.elevation.data() == world.terrain.elevation.data());
    CHECK(ground.generatedWorld() == &world);

    const int32_t summit = idx(52, 83, map.width);
    CHECK(ground.biomeAt(summit) == Biome::Mountain);
    CHECK(map.biomeAt(summit) == Biome::Snow);
    CHECK(world.biomeAt(summit) == Biome::Snow);
    CHECK(map.waterDepthAt(summit) == 0.0f);
}

TEST_CASE("На сухой карте в легенде нет отметки уровня воды") {
    GenerationRequest request;
    request.spec.waterFraction = 0.0;
    const auto result = generateWorld(request);
    REQUIRE(std::holds_alternative<GenerationOutcome>(result));
    const VisualMap map{std::get<GenerationOutcome>(result).world};
    CHECK_FALSE(map.level.has_value());
    CHECK_FALSE(map.isWater(0));
}

TEST_CASE("Слой воды одинаков для сгенерированного мира и снимка его поверхности") {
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
    snapshot.seaLevel = world.water.level().value_or(0.0f);
    for (int32_t i = 0; i < snapshot.width * snapshot.height; ++i) {
        snapshot.biome.push_back(world.biomeAt(i));
        snapshot.depths.push_back(world.waterDepthAt(i));
    }
    const auto generated = paintWaterMap(VisualMap{world});
    const auto loaded = paintWaterMap(VisualMap{snapshot});
    REQUIRE_FALSE(generated.pixels.empty());
    CHECK(generated.pixels == loaded.pixels);
}

TEST_CASE("Снимок v2 передаёт глубину озера и реки без восстановления климата") {
    std::istringstream input{
        "GENESIS_VISUAL_MAP 2 world 3 1 77 0.4 0.1 "
        "cells 3 0.6 1 0.2 0.7 3 0 0.8 9 0 "
        "rivers 1 1 0 0.9 end"};
    Snapshot snapshot;
    REQUIRE(readSnapshot(input, snapshot));
    const VisualMap map{snapshot};
    CHECK(map.generatedWorld() == nullptr);
    CHECK(map.seed == 77);
    CHECK(map.elevation.data() == snapshot.elevation.data());
    CHECK(map.biomeAt(0) == Biome::Lake);
    CHECK(map.waterDepthAt(0) == doctest::Approx(0.2));
    CHECK(map.withoutSnow().biomeAt(2) == Biome::Snow);
    REQUIRE(map.rivers.size() == 1);
    CHECK(map.rivers[0].to == 0);
}

TEST_CASE("Обрыв снимка не заменяет открытую карту") {
    Snapshot shown;
    shown.seed = 123;
    std::istringstream input{"GENESIS_VISUAL_MAP 2 world 1 1 99 0.3 0.4 cells 1 0.1 0 0.3"};
    CHECK_FALSE(readSnapshot(input, shown));
    CHECK(shown.seed == 123);
}

TEST_CASE("Карта использует высоты и реки прямо из мира") {
    WorldGenerator generator;
    REQUIRE_FALSE(generator.generateTerrain({.seed = 2}));
    const auto& world = generator.world();
    const VisualMap map{generator};
    CHECK(map.elevation.data() == world.terrain.elevation.data());
    REQUIRE_FALSE(map.rivers.empty());
    CHECK(map.rivers.data() == world.hydro.rivers.data());
}

} // namespace genesis
