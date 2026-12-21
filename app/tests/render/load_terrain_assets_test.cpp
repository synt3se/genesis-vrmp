#include <algorithm>

#include "doctest.h"

#include "render/load_terrain_assets.hpp"

namespace genesis {

TEST_CASE("Загружаются атлас биомов и все листы декора с прозрачностью") {
    const auto assets = loadTerrainAssets();
    REQUIRE(assets.atlas.valid());
    CHECK(assets.atlas.width == 128);
    CHECK(assets.atlas.height == 96);
    const auto sea = assets.atlas.pixels.front();
    CHECK(sea[2] > sea[0]);
    CHECK(sea[3] == 255);

    for (const auto& sheet : assets.decor) {
        REQUIRE(sheet.valid());
        CHECK(sheet.width == 96);
        CHECK(sheet.height == 64);
        CHECK(std::ranges::any_of(sheet.pixels, [](Pixel pixel) { return pixel[3] == 0; }));
        CHECK(std::ranges::any_of(sheet.pixels, [](Pixel pixel) { return pixel[3] == 255; }));
    }
}

} // namespace genesis
