#include <algorithm>
#include <cstdint>

#include "doctest.h"

#include "generated_world.hpp"
#include "genesis/grid.hpp"

namespace genesis {

TEST_CASE("Высота и подъём контрольной вершины воспроизводятся по seed") {
    const World world = generatedWorld({}, 42);
    const int32_t peak = idx(52, 83, world.size.width);
    CHECK(world.terrain.elevation[peak] == doctest::Approx(0.854).epsilon(0.001));
    CHECK(world.terrain.uplift[peak] == doctest::Approx(0.460).epsilon(0.002));
}

TEST_CASE("Отключение подъёма гор сохраняет базовый рельеф и убирает подъём") {
    WorldSpec spec;
    spec.terrain.mountainLift = 0.0;
    const auto world = generatedWorld(spec, 42);
    CHECK(std::all_of(world.terrain.uplift.begin(), world.terrain.uplift.end(), [](float h) { return h == 0; }));
    const auto bounds = std::minmax_element(world.terrain.elevation.begin(), world.terrain.elevation.end());
    CHECK(*bounds.first < *bounds.second);
}

} // namespace genesis
