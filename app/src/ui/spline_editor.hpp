#pragma once

#include <optional>
#include <vector>

#include "ui/spline_cursor.hpp"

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
    std::vector<TerrainSplines> history_;
    std::size_t position_ = 0;
    std::optional<SplineAxis> dragAxis_;
    float dragX_ = 0.f;
    float dragHeight_ = 0.f;
    bool continuingDrag_ = false;
};

} // namespace genesis
