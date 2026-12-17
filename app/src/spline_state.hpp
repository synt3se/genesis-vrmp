#pragma once

#include <cstddef>
#include <deque>
#include <span>
#include <utility>

#include "genesis/terrain_splines.hpp"
#include "genesis/world.hpp"

namespace genesis {

enum class SplineAxis { Continentalness, Erosion, PeaksValleys };

// Три графика проходят через один и тот же узел таблицы высот.
struct SplineCursor {
    std::size_t c = 6, e = 1, p = 3;

    std::size_t& index(SplineAxis axis);
    [[nodiscard]] float height(const TerrainSplines& splines) const;
    [[nodiscard]] std::pair<float, float> heightRange(const TerrainSplines& splines) const;
    [[nodiscard]] TerrainSample sample(const TerrainSplines& splines, SplineAxis axis, float x) const;
    [[nodiscard]] bool canDragHeight(SplineAxis axis) const;
    void setCoordinate(TerrainSplines& splines, SplineAxis axis, float x);
    void setHeight(TerrainSplines& splines, float h) const;
};

std::span<const float> splineKnots(const TerrainSplines& splines, SplineAxis axis);

// Смещения считаются от захвата узла, чтобы округление не накапливалось.
class SplineDrag {
public:
    SplineDrag(const TerrainSplines& splines, SplineCursor point, SplineAxis axis);
    [[nodiscard]] SplineAxis axis() const { return axis_; }
    void move(TerrainSplines& splines, float dx, float dh, bool lockX = false);

private:
    SplineCursor point_;
    SplineAxis axis_;
    float x_, height_;
};

class SplineHistory {
public:
    [[nodiscard]] bool matches(const TerrainSplines& splines) const;
    [[nodiscard]] bool canUndo() const { return position_ > 0; }
    [[nodiscard]] bool canRedo() const { return position_ + 1 < states_.size(); }

    void record(const TerrainSplines& splines, bool dragging = false);
    void undo(TerrainSplines& splines);
    void redo(TerrainSplines& splines);

private:
    std::deque<TerrainSplines> states_;
    std::size_t position_ = 0;
    bool mergingDrag_ = false;
};

} // namespace genesis
