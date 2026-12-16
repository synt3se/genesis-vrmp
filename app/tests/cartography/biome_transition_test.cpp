#include "doctest.h"

#include <cmath>
#include <vector>

#include "cartography/terrain_painter.hpp"
#include "genesis/grid.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

TerrainAtlas testAtlas(bool striped = false) {
    std::vector<uint8_t> bytes(128 * 96 * 4, 255);
    for (int y = 0; y < 96; ++y) {
        for (int x = 0; x < 128; ++x) {
            const int tile = (y / 32) * 4 + x / 32;
            const int base = tile == static_cast<int>(TerrainTile::Forest) ? 192 : 64;
            const int detail = striped ? (x % 2 == 0 ? 8 : -8) : 0;
            const int offset = 4 * idx(x, y, 128);
            for (int c = 0; c < 3; ++c) { bytes[offset + c] = static_cast<uint8_t>(base + detail); }
        }
    }
    return TerrainAtlas::fromRgba(128, 96, 128 * 4, bytes).value();
}

Snapshot edge(Biome left, Biome right) {
    Snapshot snapshot;
    snapshot.width = 4;
    snapshot.height = 3;
    snapshot.seaLevel = 0.1f;
    snapshot.elevation.assign(12, 0.5f);
    snapshot.biome.assign(12, left);
    for (int y = 0; y < 3; ++y) {
        for (int x = 2; x < 4; ++x) { snapshot.biome[idx(x, y, 4)] = right; }
    }
    return snapshot;
}

int red(const PixelImage& image, int x, int y = 12) {
    return image.pixels[idx(x, y, image.width)][0];
}

} // namespace

TEST_CASE("Переход между двумя сухими биомами занимает четыре пикселя") {
    const auto snapshot = edge(Biome::Grassland, Biome::Forest);
    const auto image = TerrainPainter(testAtlas()).paint(VisualMap{snapshot}, {});
    for (int y : {0, 12, 23}) {
        CHECK(red(image, 13, y) == 64);
        CHECK(red(image, 14, y) == 80);
        CHECK(red(image, 15, y) == 112);
        CHECK(red(image, 16, y) == 144);
        CHECK(red(image, 17, y) == 176);
        CHECK(red(image, 18, y) == 192);
    }
}

TEST_CASE("Переход сохраняет пиксельный рисунок относительно среднего цвета тайла") {
    const auto snapshot = edge(Biome::Grassland, Biome::Forest);
    const auto plain = TerrainPainter(testAtlas()).paint(VisualMap{snapshot}, {});
    const auto striped = TerrainPainter(testAtlas(true)).paint(VisualMap{snapshot}, {});
    for (int x = 12; x < 20; ++x) {
        CHECK(red(striped, x) - red(plain, x) == (x % 2 == 0 ? 8 : -8));
    }
}

TEST_CASE("У озера выше уровня моря лесная текстура заканчивается у берега") {
    const auto snapshot = edge(Biome::Lake, Biome::Forest);
    const auto image = TerrainPainter(testAtlas()).paint(VisualMap{snapshot}, {});
    CHECK(red(image, 15) == 64);
    CHECK(red(image, 16) == 192);
}

TEST_CASE("На стыке четырёх клеток учитывается и диагональный сосед") {
    auto snapshot = edge(Biome::Grassland, Biome::Grassland);
    snapshot.biome[idx(2, 1, 4)] = Biome::Forest;
    const auto image = TerrainPainter(testAtlas()).paint(VisualMap{snapshot}, {});
    CHECK(red(image, 15, 7) == 82);
    CHECK(red(image, 19, 11) == 192);
}

TEST_CASE("Второй рисунок леса используется в соседнем блоке атласа") {
    Snapshot snapshot;
    snapshot.width = 12;
    snapshot.height = 1;
    snapshot.elevation.assign(12, 0.5f);
    snapshot.biome.assign(12, Biome::Forest);
    const auto image = TerrainPainter(testAtlas()).paint(VisualMap{snapshot}, {});
    CHECK(red(image, 4, 4) == 192);
    CHECK(red(image, 36, 4) == 64);
    CHECK(red(image, 68, 4) == 192);
}

TEST_CASE("Освещение внутри одного тайла меняется между центрами клеток") {
    Snapshot snapshot;
    snapshot.width = 3;
    snapshot.height = 1;
    snapshot.seaLevel = 0.1f;
    snapshot.elevation = {0.2f, 0.2f, 0.9f};
    snapshot.biome.assign(3, Biome::Grassland);
    const MapStyle style{};
    const float left = terrainShade(VisualMap{snapshot}, 0, style);
    const float right = terrainShade(VisualMap{snapshot}, 1, style);
    REQUIRE(std::abs(left - right) > 0.1f);
    const auto image = TerrainPainter(testAtlas()).paint(VisualMap{snapshot}, style);
    for (int x = 4; x < 12; ++x) {
        const float fraction = (x - 3.5f) / 8.0f;
        const int expected = static_cast<int>(64 * std::lerp(left, right, fraction) + 0.5f);
        CHECK(red(image, x, 3) == expected);
    }
    CHECK(red(image, 0, 3) == red(image, 3, 3));
}

TEST_CASE("Глубина моря интерполируется по обеим осям до выбора цвета") {
    Snapshot snapshot;
    snapshot.width = 2;
    snapshot.height = 2;
    snapshot.seaLevel = 0.5f;
    snapshot.elevation.assign(4, 0.45f);
    snapshot.biome.assign(4, Biome::Ocean);
    snapshot.depths = {0, 0, 0, 0.5f};
    const TerrainPainter painter(testAtlas());
    const auto image = painter.paint(VisualMap{snapshot}, {});
    for (int y = 4; y < 12; ++y) {
        for (int x = 4; x < 12; ++x) {
            const float depth = (x - 3.5f) * (y - 3.5f) / 64;
            CHECK(red(image, x, y) == oceanColor(depth).r);
        }
    }
    snapshot.depths.clear();
    CHECK(red(painter.paint(VisualMap{snapshot}, {}), 8, 8) == oceanColor(0.1f).r);
}

TEST_CASE("Тень от берега плавно ослабевает внутри морского тайла") {
    Snapshot snapshot;
    snapshot.width = 3;
    snapshot.height = 3;
    snapshot.seaLevel = 0.2f;
    snapshot.elevation.assign(9, 0.1f);
    snapshot.biome.assign(9, Biome::Ocean);
    snapshot.elevation[0] = 0.9f;
    snapshot.biome[0] = Biome::Hills;
    const auto image = TerrainPainter(testAtlas()).paint(VisualMap{snapshot}, {});
    CHECK(red(image, 12, 12) < red(image, 15, 12));
    CHECK(red(image, 15, 12) < red(image, 19, 12));
}

TEST_CASE("Озёрный тайл получает глубину снимка независимо от высоты дна") {
    Snapshot snapshot;
    snapshot.width = 1;
    snapshot.height = 3;
    snapshot.seaLevel = 0.1f;
    snapshot.elevation = {0.05f, 0.6f, 0.6f};
    snapshot.biome.assign(3, Biome::Lake);
    snapshot.depths = {0, 0.05f, 0.18f};
    const TerrainPainter painter(testAtlas());
    const auto image = painter.paint(VisualMap{snapshot}, {});
    CHECK(red(image, 3, 5) > red(image, 3, 8));
    CHECK(red(image, 3, 8) > red(image, 3, 12));
    CHECK(red(image, 3, 12) > red(image, 3, 19));
    snapshot.depths.clear();
    CHECK(red(painter.paint(VisualMap{snapshot}, {}), 3, 2) == 64);
}

} // namespace genesis
