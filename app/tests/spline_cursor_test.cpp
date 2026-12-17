#include <limits>

#include "doctest.h"
#include "genesis/generation.hpp"
#include "ui/spline_cursor.hpp"

namespace genesis {

TEST_CASE("Выбор эрозии меняет высоту на графике C при той же континентальности") {
    const TerrainSplines splines;
    SplineCursor cursor{6, 1, 3};
    const auto c = splines.continentalness[cursor.c];
    const auto first = cursor.sample(splines, SplineAxis::Continentalness, c);
    cursor.index(SplineAxis::Erosion) = 3;
    const auto second = cursor.sample(splines, SplineAxis::Continentalness, c);
    CHECK(first.continentalness == second.continentalness);
    CHECK(first.peaksValleys == second.peaksValleys);
    CHECK(first.erosion < second.erosion);
    CHECK(terrainHeight(first, splines) > terrainHeight(second, splines));
}

TEST_CASE("Перетаскивание E и P&V не меняет дно и берег") {
    const TerrainSplines initial;
    for (auto axis : {SplineAxis::Erosion, SplineAxis::PeaksValleys}) {
        for (std::size_t c = 0; c <= initial.coastIndex; ++c) {
            SplineCursor cursor{c, 1, 1};
            auto splines = initial;
            const auto x = splineKnots(initial, axis)[1];
            cursor.dragPoint(splines, axis, x, .1f);
            CHECK(splines == initial);
            cursor.dragPoint(splines, axis, x + .1f, .1f);
            CHECK(splineKnots(splines, axis)[1] > x);
            CHECK(splines.continentalness == initial.continentalness);
            CHECK(splines.heights == initial.heights);
        }
    }
    auto splines = initial;
    SplineCursor coast{initial.coastIndex, 1, 1};
    coast.dragPoint(splines, SplineAxis::Continentalness, initial.coastContinentalness(), .25f);
    CHECK(splines.coastHeight() == .25f);
}

TEST_CASE("Три сечения рельефа проходят через выбранный узел") {
    TerrainSplines splines;
    SplineCursor cursor;
    const auto original = splines;
    cursor.setHeight(splines, .736f);
    CHECK(cursor.height(splines) == .736f);
    for (auto axis : {SplineAxis::Continentalness, SplineAxis::Erosion, SplineAxis::PeaksValleys}) {
        const auto values = splineKnots(splines, axis);
        for (std::size_t i = 0; i < values.size(); ++i) {
            const auto sample = cursor.sample(splines, axis, values[i]);
            const float expected = i == cursor.index(axis) ? .736f : terrainHeight(sample, original);
            CHECK(terrainHeight(sample, splines) == expected);
        }
    }
}

TEST_CASE("Перетаскивание не меняет концы оси и не переставляет узлы") {
    TerrainSplines splines;
    SplineCursor cursor;
    for (auto axis : {SplineAxis::Continentalness, SplineAxis::Erosion, SplineAxis::PeaksValleys}) {
        auto values = splineKnots(splines, axis);
        cursor.index(axis) = 0;
        cursor.setCoordinate(splines, axis, 0.f);
        CHECK(values.front() == -1.f);
        cursor.index(axis) = values.size() - 1;
        cursor.setCoordinate(splines, axis, 0.f);
        CHECK(values.back() == 1.f);
        cursor.index(axis) = 1;
        cursor.setCoordinate(splines, axis, -2.f);
        CHECK(values[1] == -.99f);
        cursor.setCoordinate(splines, axis, 2.f);
        CHECK(values[1] == doctest::Approx(values[2] - .01f));
    }
}

TEST_CASE("На графиках берег остаётся между дном и сушей") {
    GenerationRequest request;
    auto& splines = request.spec.terrain.splines;
    SplineCursor cursor{splines.coastIndex, 0, 0};
    cursor.setHeight(splines, 1.f);
    CHECK(splines.coastHeight() == .314f);
    cursor.setHeight(splines, 0.f);
    CHECK(splines.coastHeight() == .215f);
    cursor.c = 1;
    cursor.setHeight(splines, 1.f);
    CHECK(splines.heights[1][4][3] == splines.coastHeight());
    cursor.c = 5;
    cursor.setHeight(splines, -1.f);
    CHECK(cursor.height(splines) == .216f);
    const auto valid = splines;
    cursor.setHeight(splines, std::numeric_limits<float>::quiet_NaN());
    cursor.setCoordinate(splines, SplineAxis::Continentalness, std::numeric_limits<float>::infinity());
    CHECK(splines == valid);
    CHECK(std::holds_alternative<GenerationOutcome>(generateWorld(request)));
}

} // namespace genesis
