#include <algorithm>
#include <cmath>

#include "doctest.h"

#include "generated_world.hpp"
#include "genesis/sea_level.hpp"

namespace genesis {

TEST_CASE("На берегу даже прочный грунт и пик P&V не дают гору") {
    const float inland = std::nextafter(kCoastContinentalness, 1.f);
    const float offshore = std::nextafter(kCoastContinentalness, -1.f);
    for (float erosion : {-1.f, 0.f, 1.f}) {
        for (float pv : {-1.f, 0.f, 1.f}) {
            CHECK(terrainHeight({offshore, erosion, pv}) <= kCoastHeight);
            CHECK(terrainHeight({kCoastContinentalness, erosion, pv}) == kCoastHeight);
            CHECK(terrainHeight({inland, erosion, pv}) > kCoastHeight);
            CHECK(terrainHeight({.18f, erosion, pv}) <= .310f);
        }
    }
}

TEST_CASE("В глубине материка пики растут на прочном грунте, на слабом остаются низкими") {
    const float peak = terrainHeight({.65f, -1.f, 1.f});
    const float valley = terrainHeight({.65f, -1.f, -1.f});
    const float eroded = terrainHeight({.65f, 1.f, 1.f});
    CHECK(peak > .85f);
    CHECK(peak > valley);
    CHECK(valley > kCoastHeight);
    CHECK(eroded < .32f);
}

TEST_CASE("Холмы имеют собственные долины и вершины между равниной и горами") {
    for (float erosion : {-.30f, .05f}) {
        const float valley = terrainHeight({.40f, erosion, -.50f});
        const float crest = terrainHeight({.40f, erosion, .38f});
        CHECK(crest - valley > .06f);
        CHECK(crest > .38f);
        CHECK(crest < .50f);
    }
    CHECK(terrainHeight({.40f, -1.f, 1.f}) < .50f);
    CHECK(terrainHeight({.72f, -.30f, .38f}) > .75f);
}

TEST_CASE("Сильная эрозия оставляет равнины и в глубине материка") {
    for (float c : {.40f, .55f, .72f, 1.f}) {
        const float valley = terrainHeight({c, .42f, -1.f});
        const float crest = terrainHeight({c, .42f, 1.f});
        CHECK(valley > kCoastHeight);
        CHECK(crest - valley < .016f);
        CHECK(crest < .33f);
    }
}

TEST_CASE("Изменённые координаты узлов задают положение профиля по всем трём осям") {
    TerrainSplines s;
    s.continentalness[5] = .5f;
    s.erosion[2] = .2f;
    s.peaksValleys[2] = .125f;
    s.setHeight(5, 2, 2, .93f);
    const TerrainSample point{.5f, .2f, .125f};
    CHECK(terrainHeight(point, s) == .93f);
    CHECK(terrainHeight(point) != .93f);
    CHECK(terrainHeight({.5f, .2f, s.peaksValleys[3]}, s) == s.heights[5][2][3]);
    CHECK(terrainHeight({.5f, .42f, .125f}, s) == s.heights[5][3][2]);
}

TEST_CASE("Внутри трёх интервалов высота интерполируется по восьми соседним узлам") {
    const TerrainSplines s;
    const TerrainSample point{
        std::lerp(s.continentalness[4], s.continentalness[5], .25f),
        std::lerp(s.erosion[1], s.erosion[2], .50f),
        std::lerp(s.peaksValleys[2], s.peaksValleys[3], .75f),
    };
    // Кубические веса при 1/4, 1/2 и 3/4 длины интервала равны 5/32, 1/2 и 27/32.
    const auto section = [](const TerrainSplines::Section& h) {
        return (5. * (h[1][2] + h[2][2]) + 27. * (h[1][3] + h[2][3])) / 64;
    };
    const double expected = (27 * section(s.heights[4]) + 5 * section(s.heights[5])) / 32;
    CHECK(terrainHeight(point, s) == doctest::Approx(expected).epsilon(1e-6));
}

TEST_CASE("Профиль по умолчанию сохраняет водоёмы, равнины и пологий переход через холмы") {
    // Проверяем среднее по нескольким картам. У каждого seed своя доля суши и воды.
    constexpr int maps = 32;
    constexpr float previousCoast = -.18f;
    int total = 0, water = 0, ocean = 0, withLakes = 0, highlands = 0;
    int hills = 0, landEdges = 0, steepEdges = 0;
    float highestNewLand = 0.f;
    for (int seed = 0; seed < maps; ++seed) {
        const auto world = generatedWorld({}, seed);
        total += world.size.area();
        int lakeCells = 0;
        for (int32_t i = 0; i < world.size.area(); ++i) {
            water += world.isWater(i);
            ocean += world.isOcean(i);
            lakeCells += world.water.at(i) == WaterKind::Lake;
            if (world.isWater(i)) { continue; }
            const float h = world.terrain.elevation[i];
            hills += h >= .36f && h < .60f;
            highlands += h >= .60f;
            if (world.terrain.samples[i].continentalness <= previousCoast) {
                highestNewLand = std::max(highestNewLand, h);
            }
            // Считаем каждую пару соседних клеток суши один раз.
            for (int32_t j : neighbors4(world.size, i)) {
                if (j <= i || world.isWater(j)) { continue; }
                ++landEdges;
                steepEdges += std::abs(h - world.terrain.elevation[j]) > .05f;
            }
        }
        withLakes += lakeCells >= 10;
    }
    CHECK(water > .16 * total);
    CHECK(water < .20 * total);
    CHECK(ocean < .17 * total);
    CHECK(withLakes >= maps / 4);
    CHECK(highestNewLand > kCoastHeight);
    CHECK(highestNewLand <= kCoastHeight + .012f);
    CHECK(hills > .12 * (total - water));
    CHECK(steepEdges < .005 * landEdges);
    CHECK(highlands > .01 * total);
    CHECK(highlands < .04 * total);
}

TEST_CASE("На равнине перепад высот мал на всём сухом участке 9 × 9 клеток") {
    constexpr int radius = 4;
    int dry = 0, flat = 0, inland = 0, flatInland = 0;
    for (int seed = 0; seed < 16; ++seed) {
        const auto world = generatedWorld({}, seed);
        const auto [width, height] = world.size;
        const auto& elevation = world.terrain.elevation;
        for (int i = 0; i < world.size.area(); ++i) {
            if (world.isWater(i)) { continue; }
            const bool far = world.terrain.samples[i].continentalness >= .20f;
            ++dry;
            inland += far;
            const int x = cellX(i, width), y = cellY(i, width);
            if (x < radius || x >= width - radius || y < radius || y >= height - radius) { continue; }
            float low = elevation[i], high = elevation[i];
            for (int dy = -radius; dy <= radius; ++dy) {
                for (int dx = -radius; dx <= radius; ++dx) {
                    const float h = elevation[i + dy * width + dx];
                    low = std::min(low, h);
                    high = std::max(high, h);
                }
            }
            if (low > kCoastHeight && high - low <= .01f) {
                ++flat;
                flatInland += far;
            }
        }
    }
    CHECK(flat > .35 * dry);
    CHECK(flatInland > .08 * inland);
}

TEST_CASE("Даже при малом масштабе материков береговые клетки остаются равниной") {
    WorldSpec spec;
    spec.terrain.continentalnessScale = limits::continentalnessScale.min;
    spec.terrain.erosionBias = limits::erosionBias.min;
    for (const int seed : {0, 1, 2, 42}) {
        CAPTURE(seed);
        const auto world = generatedWorld(spec, seed);
        int coastalCells = 0;
        for (int32_t cell = 0; cell < world.size.area(); ++cell) {
            if (world.isWater(cell)) { continue; }
            for (const auto neighbor : neighbors8(world.size, cell)) {
                if (neighbor >= 0 && world.isOcean(neighbor)) {
                    REQUIRE(world.terrain.elevation[cell] <= .325f);
                    ++coastalCells;
                    break;
                }
            }
        }
        CHECK(coastalCells > 0);
    }
}

TEST_CASE("Высота не убывает с ростом C и P&V и не растёт с усилением эрозии") {
    constexpr float tolerance = 1e-6f;
    float previousC = -1.f;
    for (float c : {-1.f, -.74f, -.55f, kCoastContinentalness, -.18f, .18f, .29f, .40f, .51f, .72f, .95f, 1.f}) {
        CAPTURE(c);
        for (int i = 0; i <= 40; ++i) {
            const float e = i / 20.f - 1.f;
            for (int j = 0; j <= 40; ++j) {
                const float pv = j / 20.f - 1.f;
                const float height = terrainHeight({c, e, pv});
                REQUIRE(height >= 0.f);
                REQUIRE(height <= 1.f);
                REQUIRE(height + tolerance >= terrainHeight({previousC, e, pv}));
                if (i > 0) {
                    REQUIRE(height <= terrainHeight({c, (i - 1) / 20.f - 1.f, pv}) + tolerance);
                }
                if (j > 0) {
                    REQUIRE(height + tolerance >= terrainHeight({c, e, (j - 1) / 20.f - 1.f}));
                }
            }
        }
        previousC = c;
    }
}

TEST_CASE("Итоговая высота полностью определяется тремя сохранёнными шумами") {
    const World world = generatedWorld({}, 42);
    for (int32_t cell = 0; cell < world.size.area(); ++cell) {
        const auto& sample = world.terrain.samples[cell];
        for (float value : {sample.continentalness, sample.erosion, sample.peaksValleys}) {
            REQUIRE(std::abs(value) <= 1.f);
        }
        REQUIRE(world.terrain.elevation[cell] == terrainHeight(sample));
    }
}

TEST_CASE("Смена масштаба затрагивает только выбранное поле шума") {
    const World base = generatedWorld({}, 42);
    WorldSpec spec;
    SUBCASE("Континентальность") { spec.terrain.continentalnessScale = 3072; }
    SUBCASE("Эрозия") { spec.terrain.erosionScale = 1536; }
    SUBCASE("Пики и долины") { spec.terrain.peaksValleysScale = 320; }
    const World other = generatedWorld(spec, base.seed);
    const auto unchanged = [&](float TerrainSample::*field) {
        return std::ranges::equal(base.terrain.samples, other.terrain.samples, {}, field, field);
    };
    CHECK(base.terrain.elevation != other.terrain.elevation);
    const TerrainSettings defaults;
    const bool sameCoast = spec.terrain.continentalnessScale == defaults.continentalnessScale;
    CHECK(unchanged(&TerrainSample::continentalness) == sameCoast);
    CHECK(unchanged(&TerrainSample::erosion) == (spec.terrain.erosionScale == defaults.erosionScale));
    CHECK(unchanged(&TerrainSample::peaksValleys) == (spec.terrain.peaksValleysScale == defaults.peaksValleysScale));
    if (sameCoast) {
        for (int32_t cell = 0; cell < base.size.area(); ++cell) {
            REQUIRE(base.water.at(cell) == other.water.at(cell));
        }
    }
}

TEST_CASE("При утроении масштаба шум повторяется в центральной клетке каждого квадрата 3 × 3") {
    const auto small = generatedWorld({.width = 32, .height = 32, .terrain = {1024, 512, 256}}, 42);
    const auto large = generatedWorld({.width = 96, .height = 96, .terrain = {3072, 1536, 768}}, 42);
    for (int y = 0; y < small.size.height; ++y) {
        for (int x = 0; x < small.size.width; ++x) {
            const auto& a = small.terrain.samples[idx(x, y, small.size.width)];
            const auto& b = large.terrain.samples[idx(3 * x + 1, 3 * y + 1, large.size.width)];
            REQUIRE(std::abs(a.continentalness - b.continentalness) < 1e-5f);
            REQUIRE(std::abs(a.erosion - b.erosion) < 1e-5f);
            REQUIRE(std::abs(a.peaksValleys - b.peaksValleys) < 1e-5f);
        }
    }
}

TEST_CASE("Смещение эрозии ослабляет грунт, сохраняя берега и диапазон шума") {
    WorldSpec spec;
    const auto base = generatedWorld(spec, 42);
    spec.terrain.erosionBias = limits::erosionBias.max;
    const auto weak = generatedWorld(spec, 42);
    CHECK(base.terrain.elevation != weak.terrain.elevation);
    for (int32_t cell = 0; cell < base.size.area(); ++cell) {
        const auto& a = base.terrain.samples[cell];
        const auto& b = weak.terrain.samples[cell];
        REQUIRE(a.continentalness == b.continentalness);
        REQUIRE(a.peaksValleys == b.peaksValleys);
        REQUIRE(b.erosion == doctest::Approx(std::min(1.f, a.erosion + spec.terrain.erosionBias)));
        REQUIRE(weak.terrain.elevation[cell] <= base.terrain.elevation[cell] + 1e-6f);
        REQUIRE(base.water.at(cell) == weak.water.at(cell));
    }
}

} // namespace genesis
