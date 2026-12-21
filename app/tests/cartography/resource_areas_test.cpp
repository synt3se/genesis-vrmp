#include <array>

#include "doctest.h"

#include "cartography/resource_areas.hpp"
#include "terrain_cache.hpp"

namespace genesis {

TEST_CASE("Видимая река пересекает подсветку, сохраняя один участок древесины") {
    constexpr Pixel river{105, 207, 239, 255};
    PixelImage image{7, 5, std::vector<Pixel>(35)};
    std::vector<Resource> mask(35, Resource::Timber);
    std::vector<uint8_t> channel(35);
    for (int i = 3; i < 35; i += 7) {
        channel[i] = 1;
        image.pixels[i] = river;
    }
    const auto labels = paintResources(image, {7, 5}, mask, channel);
    REQUIRE(labels.size() == 1);
    CHECK(labels.front().area == 35);
    for (int i = 3; i < 35; i += 7) {
        CHECK(image.pixels[i] == river);
        CHECK(image.pixels[i - 1] != Pixel{});
    }
}

TEST_CASE("Ресурсы видны сразу и только на обычном рельефе") {
    MapDisplay display;
    CHECK(display.showResources());
    display.resources = false;
    CHECK_FALSE(display.showResources());
    display.resources = true;
    display.mode2D = MapMode::Temperature;
    CHECK_FALSE(display.showResources());
    display.mode2D = MapMode::Humidity;
    CHECK_FALSE(display.showResources());
    display.threeD = true;
    CHECK(display.showResources());
    display.layer = MapLayer::Elevation;
    CHECK_FALSE(display.showResources());
}

TEST_CASE("Один значок на связный участок, внутри него нет границ между клетками") {
    constexpr Pixel ground{50, 90, 110, 255};
    PixelImage image{40, 24, std::vector<Pixel>(40 * 24, ground)};
    using enum Resource;
    constexpr Resource mask[]{
        Timber, Timber, Timber, None, Grain,
        Timber, Timber, Timber, None, None,
        Timber, Timber, Timber, Grain, Iron,
    };
    const auto areas = paintResources(image, {5, 3}, mask);
    REQUIRE(areas.size() == 4);
    CHECK(areas[0].kind == Timber);
    CHECK(areas[0].area == 9);
    CHECK(areas[0].x == 1);
    CHECK(areas[0].y == 1);
    CHECK(areas[0].radius == 2);
    CHECK(areas[1].kind == Grain);
    CHECK(areas[2].kind == Grain);
    CHECK(areas[3].kind == Iron);
    const auto at = [&](int x, int y) { return image.pixels[idx(x, y, image.width)]; };
    CHECK(at(12, 12) != ground);
    CHECK(at(0, 12) != at(12, 12));
    CHECK(at(7, 12) == at(12, 12));
    CHECK(at(8, 12) == at(12, 12));
    CHECK(at(24, 12) == ground);
    CHECK(at(28, 20) != at(36, 20));
    CHECK(at(31, 20) != at(28, 20));
    CHECK(at(32, 20) != at(36, 20));
}

TEST_CASE("Значок не попадает в отверстие и разные участки не объединяются по диагонали") {
    using enum Resource;
    constexpr Resource mask[]{
        Stone, Stone, Stone, None,
        Stone, None,  Stone, None,
        Stone, Stone, Stone, None,
        None,  None,  None,  Stone,
    };
    PixelImage image{4, 4, std::vector<Pixel>(16)};
    const auto areas = paintResources(image, {4, 4}, mask);
    REQUIRE(areas.size() == 2);
    CHECK(areas[0].area == 8);
    CHECK(mask[idx(areas[0].x, areas[0].y, 4)] == Stone);
    CHECK(areas[1].area == 1);
    CHECK(areas[1].x == 3);
    CHECK(areas[1].y == 3);
    CHECK(image.pixels[5] == Pixel{});
    CHECK(paintResources(image, {4, 3}, mask).empty());
}

TEST_CASE("После таяния снега восстанавливаются границы полей и позиции значков зерна") {
    TerrainCache cache;
    World world;
    const auto maskAt = [&](float offset) {
        cache.configure(42, {.seasonalOffset = offset});
        REQUIRE(cache.assemble({}, {128, 128}, world));
        return resourceMask(world, {0, 0, world.size.width, world.size.height});
    };
    const auto fields = [&](const std::vector<Resource>& mask) {
        PixelImage image{world.size.width, world.size.height, std::vector<Pixel>(mask.size())};
        std::vector<std::array<int, 4>> result;
        for (const auto& label : paintResources(image, world.size, mask)) {
            if (label.kind == Resource::Grain) {
                result.push_back({label.x, label.y, label.area, label.radius});
            }
        }
        return result;
    };

    const auto summer = maskAt(50.f);
    REQUIRE(summer.size() == 128 * 128);
    const auto original = fields(summer);
    REQUIRE_FALSE(original.empty());
    const auto autumn = maskAt(-14.f);
    REQUIRE(autumn.size() == summer.size());
    bool hidden = false, visible = false;
    for (int i = 0; i < world.size.area(); ++i) {
        const bool snowedOver = summer[i] == Resource::Grain && world.hasSnow(i);
        REQUIRE(autumn[i] == (snowedOver ? Resource::None : summer[i]));
        hidden |= snowedOver;
        visible |= autumn[i] == Resource::Grain;
    }
    CHECK(hidden);
    CHECK(visible);
    const auto winter = maskAt(-50.f);
    CHECK(fields(winter).empty());
    const auto thaw = maskAt(50.f);
    CHECK(thaw == summer);
    CHECK(fields(thaw) == original);
}

TEST_CASE("Прокрутка через начало координат сохраняет маску ресурсов") {
    TerrainCache cache;
    cache.configure(42, {});
    World a, b;
    REQUIRE(cache.assemble({-80, -70}, {160, 160}, a));
    REQUIRE(cache.assemble({-33, -42}, {128, 128}, b));
    const auto first = resourceMask(a, {56, 38, 96, 96});
    REQUIRE(first.size() == 96 * 96);
    CHECK(first == resourceMask(b, {9, 10, 96, 96}));
    CHECK(resourceMask(b, {9, 10, 120, 96}).empty());
}

} // namespace genesis
