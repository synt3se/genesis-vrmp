#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "genesis/grid.hpp"
#include "genesis/terrain_splines.hpp"

namespace genesis {

enum class WaterKind : uint8_t { Dry, Lake, Ocean };

// Связность меняет только тип водоёма. Уровень воды задаёт береговой узел рельефа.
class WaterBodies {
public:
    WaterBodies() = default;
    // При oceanSpan = 0 море соединено с краем карты. Для окна бескрайнего мира
    // достаточно ширины или высоты связного водоёма не меньше oceanSpan клеток.
    WaterBodies(GridSize size, std::span<const float> elevation, const TerrainSplines& splines = {},
                int32_t oceanSpan = 0);

    [[nodiscard]] std::optional<float> level() const { return level_; }
    [[nodiscard]] int32_t oceanSpan() const { return oceanSpan_; }
    [[nodiscard]] WaterKind at(int32_t cell) const { return cells_[cell]; }
    // Первый сосед указанного типа или -1, если таких нет.
    [[nodiscard]] int32_t neighbor(int32_t cell, WaterKind kind) const;

private:
    GridSize size_{};
    std::optional<float> level_;
    int32_t oceanSpan_ = 0;
    std::vector<WaterKind> cells_;
};

} // namespace genesis
