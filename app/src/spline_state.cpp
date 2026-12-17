#include "spline_state.hpp"

#include <algorithm>
#include <cmath>

namespace genesis {
namespace {

template<class Splines>
auto knots(Splines& splines, SplineAxis axis) {
    using Span = decltype(std::span(splines.continentalness.data(), splines.continentalness.size()));
    if (axis == SplineAxis::Continentalness) { return Span(splines.continentalness); }
    if (axis == SplineAxis::Erosion) { return Span(splines.erosion); }
    return Span(splines.peaksValleys);
}

// Точность совпадает с полями ввода, в том числе у границ соседних узлов.
float rounded(float value) {
    return std::round(value * 1000.f) / 1000.f;
}

} // namespace

std::span<const float> splineKnots(const TerrainSplines& splines, SplineAxis axis) {
    return knots(splines, axis);
}

std::size_t& SplineCursor::index(SplineAxis axis) {
    if (axis == SplineAxis::Continentalness) { return c; }
    if (axis == SplineAxis::Erosion) { return e; }
    return p;
}

float SplineCursor::height(const TerrainSplines& splines) const {
    return splines.heights[c][e][p];
}

TerrainSample SplineCursor::sample(const TerrainSplines& splines, SplineAxis axis, float x) const {
    return {
        axis == SplineAxis::Continentalness ? x : splines.continentalness[c],
        axis == SplineAxis::Erosion ? x : splines.erosion[e],
        axis == SplineAxis::PeaksValleys ? x : splines.peaksValleys[p],
    };
}

bool SplineCursor::canDragHeight(SplineAxis axis) const {
    // У дна и берега нет отдельных высот для разных E и P&V.
    return axis == SplineAxis::Continentalness || c > TerrainSplines::coastIndex;
}

void SplineCursor::setCoordinate(TerrainSplines& splines, SplineAxis axis, float x) {
    auto values = knots(splines, axis);
    const auto i = index(axis);
    if (!std::isfinite(x) || i == 0 || i >= values.size() - 1) { return; }
    const float lower = rounded(values[i - 1] + .010f);
    const float upper = rounded(values[i + 1] - .010f);
    if (lower <= upper) {
        values[i] = std::clamp(rounded(x), lower, upper);
    }
}

std::pair<float, float> SplineCursor::heightRange(const TerrainSplines& splines) const {
    if (c < splines.coastIndex) {
        return {0.f, splines.coastHeight()};
    }
    if (c > splines.coastIndex) {
        return {rounded(splines.coastHeight() + .001f), 1.f};
    }
    // Берег — единый порог. Его перемещение не должно затопить соседний профиль.
    float lower = 0.f, upper = 1.f;
    for (std::size_t i = 0; i < c; ++i) {
        lower = std::max(lower, splines.heights[i][0][0]);
    }
    for (std::size_t i = c + 1; i < splines.heights.size(); ++i) {
        for (const auto& profile : splines.heights[i]) {
            upper = std::min(upper, *std::min_element(profile.begin(), profile.end()));
        }
    }
    return {lower, rounded(upper - .001f)};
}

void SplineCursor::setHeight(TerrainSplines& splines, float h) const {
    if (!std::isfinite(h)) { return; }
    const auto [lower, upper] = heightRange(splines);
    if (lower <= upper) {
        splines.setHeight(c, e, p, std::clamp(rounded(h), lower, upper));
    }
}

SplineDrag::SplineDrag(const TerrainSplines& splines, SplineCursor point, SplineAxis axis)
    : point_(point), axis_(axis), x_(splineKnots(splines, axis)[point.index(axis)]),
      height_(point.height(splines)) {}

void SplineDrag::move(TerrainSplines& splines, float dx, float dh, bool lockX) {
    point_.setCoordinate(splines, axis_, lockX ? x_ : x_ + dx);
    if (point_.canDragHeight(axis_)) {
        point_.setHeight(splines, height_ + dh);
    }
}

bool SplineHistory::matches(const TerrainSplines& splines) const {
    return !states_.empty() && states_[position_] == splines;
}

void SplineHistory::record(const TerrainSplines& splines, bool dragging) {
    constexpr std::size_t maxStates = 64;
    if (!dragging) { mergingDrag_ = false; }
    if (matches(splines)) { return; }

    // Первое смещение добавляет шаг, остальные обновляют его до отпускания кнопки.
    if (mergingDrag_) {
        states_.back() = splines;
        return;
    }
    if (canRedo()) { states_.resize(position_ + 1); }
    if (states_.size() == maxStates) { states_.pop_front(); }
    states_.push_back(splines);
    position_ = states_.size() - 1;
    mergingDrag_ = dragging;
}

void SplineHistory::undo(TerrainSplines& splines) {
    mergingDrag_ = false;
    if (canUndo()) { splines = states_[--position_]; }
}

void SplineHistory::redo(TerrainSplines& splines) {
    mergingDrag_ = false;
    if (canRedo()) { splines = states_[++position_]; }
}

} // namespace genesis
