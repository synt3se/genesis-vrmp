#pragma once

#include <optional>

#include "spline_state.hpp"

namespace genesis {

class SplineEditor {
public:
    // Вызывается в контексте окна редактора. true означает, что карту нужно обновить.
    bool draw(TerrainSplines& splines);

private:
    void graph(TerrainSplines& splines, SplineAxis axis, float height);
    void coordinates(TerrainSplines& splines);
    void toolbar(TerrainSplines& splines);

    SplineCursor cursor_;
    SplineHistory history_;
    std::optional<SplineDrag> drag_;
};

} // namespace genesis
