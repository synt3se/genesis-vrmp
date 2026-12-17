#pragma once

#include <cstddef>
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
    void dragPoint(TerrainSplines& splines, SplineAxis axis, float x, float h);
    void setCoordinate(TerrainSplines& splines, SplineAxis axis, float x);
    void setHeight(TerrainSplines& splines, float h) const;
};

std::span<const float> splineKnots(const TerrainSplines& splines, SplineAxis axis);

} // namespace genesis
