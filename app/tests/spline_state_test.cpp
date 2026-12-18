#include <limits>

#include "doctest.h"
#include "genesis/generation.hpp"
#include "spline_state.hpp"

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
            SplineDrag drag(splines, cursor, axis);
            drag.move(splines, 0.f, .1f);
            CHECK(splines == initial);
            drag.move(splines, .1f, .1f);
            CHECK(splineKnots(splines, axis)[1] > x);
            CHECK(splines.continentalness == initial.continentalness);
            CHECK(splines.heights == initial.heights);
        }
    }
    auto splines = initial;
    SplineCursor coast{initial.coastIndex, 1, 1};
    SplineDrag drag(splines, coast, SplineAxis::Continentalness);
    drag.move(splines, 0.f, -.05f);
    CHECK(splines.coastHeight() == .25f);
}

TEST_CASE("Перетаскивание отсчитывается от захвата узла и отменяется одним шагом") {
    const TerrainSplines initial;
    auto splines = initial;
    SplineCursor point;
    SplineHistory history;
    history.record(splines);

    SplineDrag drag(splines, point, SplineAxis::Erosion);
    drag.move(splines, .05f, -.04f);
    history.record(splines, true);
    CHECK(splines.erosion[point.e] == -.25f);
    drag.move(splines, .08f, -.1f, true);
    history.record(splines, true);
    CHECK(splines.erosion == initial.erosion);
    CHECK(point.height(splines) == doctest::Approx(point.height(initial) - .1f));
    history.record(splines); // Отпускание кнопки.
    const auto first = splines;

    SplineDrag second(splines, point, SplineAxis::Erosion);
    second.move(splines, .1f, 0.f);
    history.record(splines, true);
    history.record(splines);
    const auto last = splines;
    history.undo(splines);
    CHECK(splines == first);
    history.undo(splines);
    CHECK(splines == initial);
    CHECK_FALSE(history.canUndo());
    history.redo(splines);
    history.redo(splines);
    CHECK(splines == last);
    CHECK_FALSE(history.canRedo());
}

TEST_CASE("Сброс извне можно отменить, новая правка после отмены заменяет ветку повтора") {
    TerrainSplines splines;
    SplineHistory history;
    SplineCursor point;
    history.record(splines);
    point.setHeight(splines, .65f);
    history.record(splines, true);
    const auto edited = splines;

    splines = {};
    CHECK_FALSE(history.matches(splines));
    history.record(splines);
    history.undo(splines);
    CHECK(splines == edited);
    history.record(splines); // Кадр без изменений сохраняет возможность повтора.
    REQUIRE(history.canRedo());
    history.redo(splines);
    CHECK(splines == TerrainSplines{});
    history.undo(splines);
    point.setHeight(splines, .73f);
    history.record(splines);
    CHECK_FALSE(history.canRedo());
    history.redo(splines);
    CHECK(point.height(splines) == .73f);
    history.undo(splines);
    CHECK(splines == edited);
}

TEST_CASE("История сплайнов хранит 64 последних состояния") {
    TerrainSplines splines;
    SplineCursor point;
    SplineHistory history;
    for (int i = 0; i < 80; ++i) {
        point.setHeight(splines, (400 + i) / 1000.f);
        history.record(splines);
    }
    for (int i = 79; i >= 16; --i) {
        CHECK(point.height(splines) == (400 + i) / 1000.f);
        CHECK(history.matches(splines));
        history.undo(splines);
    }
    CHECK_FALSE(history.canUndo());
    CHECK(point.height(splines) == .416f);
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
    splines.setHeight(5, 2, 1, .303f);
    SplineCursor cursor{splines.coastIndex, 0, 0};
    cursor.setHeight(splines, 1.f);
    CHECK(splines.coastHeight() == .302f);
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
