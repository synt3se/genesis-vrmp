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
    WaterBodies(GridSize size, std::span<const float> elevation, const TerrainSplines& splines = {});

    [[nodiscard]] std::optional<float> level() const { return level_; }
    [[nodiscard]] WaterKind at(int32_t cell) const { return cells_[cell]; }
    // Первый сосед указанного типа или -1, если таких нет.
    [[nodiscard]] int32_t neighbor(int32_t cell, WaterKind kind) const;

private:
    GridSize size_{};
    std::optional<float> level_;
    std::vector<WaterKind> cells_;
};

} // namespace genesis
