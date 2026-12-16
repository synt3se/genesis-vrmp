#include "doctest.h"

#include "cartography/climate_map.hpp"
#include "genesis/generation.hpp"
#include "visual_map.hpp"

namespace genesis {

TEST_CASE("На слоях климата море и озёра не маскируют друг друга") {
    const auto result = generateWorld({.seed = 42});
    REQUIRE(std::holds_alternative<GenerationOutcome>(result));
    const VisualMap map{std::get<GenerationOutcome>(result).world};
    const auto heat = paintClimateMap(map, MapLayer::Temperature);
    const auto wet = paintClimateMap(map, MapLayer::Moisture);
    const auto relief = paintClimateMap(map, MapLayer::Relief);
    REQUIRE(heat.pixels.size() == map.elevation.size());
    REQUIRE(wet.pixels.size() == heat.pixels.size());
    REQUIRE(relief.pixels.size() == heat.pixels.size());
    for (int32_t i = 0; i < map.width * map.height; ++i) {
        if (map.isWater(i)) {
            CHECK(heat.pixels[i] == wet.pixels[i]);
            CHECK(heat.pixels[i] == relief.pixels[i]);
            CHECK(heat.pixels[i][0] == (map.isOcean(i) ? 47 : 54));
        }
    }
}

TEST_CASE("Снимок без полей климата не получает фиктивную температуру") {
    Snapshot snapshot;
    snapshot.width = 1;
    snapshot.height = 1;
    snapshot.elevation = {0.5f};
    snapshot.biome = {Biome::Grassland};
    const VisualMap map{snapshot};
    CHECK(paintClimateMap(map, MapLayer::Temperature).pixels.empty());
}

} // namespace genesis
