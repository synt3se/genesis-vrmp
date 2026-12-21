#pragma once

#include <future>
#include <optional>

#include "terrain_cache.hpp"
#include "window_cache.hpp"

namespace genesis {

// В каждый момент блоками владеет либо основной поток, либо одна фоновая
// сборка. Карта на экране остаётся доступной до готовности следующей.
class ScrollingWindow {
public:
    // Границы выровнены по районам. В отличие от произвольного окна,
    // достаточно одного полного соседнего района с каждой стороны.
    static constexpr int padding = kMapPadding - kDistrictSide;

    void configure(const GenerationRequest& request);
    // Для неподвижного кадра 3D сразу нужен полный запас для дорог.
    bool prepare(GridOrigin origin, GridSize size, bool scrolling = true);
    [[nodiscard]] const World& world() const { return current_; }
    [[nodiscard]] bool pending() const { return next_.valid(); }
    [[nodiscard]] bool ready() const;
    [[nodiscard]] const World* minimap(GridSize size);

private:
    TerrainCache tiles_;
    WindowCache recent_;
    World current_;
    std::optional<GenerationRequest> settings_;
    GridOrigin lastView_{};
    // Уничтожается первой, до кэша, которым пользуется задача.
    std::future<World> next_;
};

} // namespace genesis
