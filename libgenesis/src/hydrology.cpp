#include "nature.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <queue>
#include <utility>
#include <vector>

#include "pipeline.hpp"

namespace genesis {
namespace {

// D8 применяется только внутри карты. При равном уклоне выбираем меньший индекс.
int32_t steepestNeighbor(GridSize size, int32_t cell, const std::vector<double>& surface) {
    int32_t best = -1;
    double steepest = 0.0;
    for (const int32_t next : neighbors8(size, cell)) {
        const int32_t step = std::abs(next - cell);
        const bool diagonal = step != 1 && step != size.width;
        const double slope = (surface[cell] - surface[next]) / (diagonal ? std::numbers::sqrt2 : 1.0);
        if (slope > steepest || (slope == steepest && next < best)) {
            steepest = slope;
            best = next;
        }
    }
    assert(best >= 0);
    return best;
}

} // namespace

Hydrology drain(GridSize size, const Terrain& terrain, const WaterBodies& water,
                const Atmosphere& atmosphere) {
    Hydrology hydro;
    hydro.downstream.assign(size.area(), 0);
    hydro.flow.assign(atmosphere.precipitation.begin(), atmosphere.precipitation.end());

    // Priority-Flood от выходов. Поднимаем только служебную поверхность, сохраняя площадь озёр.
    using Entry = std::pair<double, int32_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> front;
    std::vector<double> surface(size.area(), -1.0);
    for (int32_t i = 0; i < size.area(); ++i) {
        const int32_t x = cellX(i, size.width);
        const int32_t y = cellY(i, size.width);
        const bool wet = water.at(i) != WaterKind::Dry;
        if (wet || x == 0 || y == 0 || x == size.width - 1 || y == size.height - 1) {
            surface[i] = wet ? *water.level() : terrain.elevation[i];
            hydro.downstream[i] = wet ? kWaterOutlet : -1;
            front.emplace(surface[i], i);
        }
    }

    std::vector<int32_t> order;
    order.reserve(size.area());
    while (!front.empty()) {
        const auto [height, cell] = front.top();
        front.pop();
        if (hydro.downstream[cell] >= 0) {
            order.push_back(cell);
        }
        for (const int32_t next : neighbors8(size, cell)) {
            if (next < 0 || surface[next] >= 0.0) {
                continue;
            }
            // На плато даём каждой клетке строгий спуск. Для высот [0, 1] хватает шага double.
            const double rise = height + std::numeric_limits<double>::epsilon();
            surface[next] = std::max<double>(terrain.elevation[next], rise);
            front.emplace(surface[next], next);
        }
    }

    // Очередь уже выдала клетки по возрастанию высоты. В обратном порядке притоки приходят первыми.
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const int32_t cell = *it;
        const int32_t next = steepestNeighbor(size, cell, surface);
        hydro.downstream[cell] = next;
        hydro.flow[next] += hydro.flow[cell];
    }
    // На самой границе два ручья тоже могут впервые преодолеть порог русла.
    for (int32_t cell = 0; cell < size.area(); ++cell) {
        if (hydro.isRiver(cell)) {
            const double width = std::min(3.4, std::sqrt(hydro.flow[cell] / kRiverFlow));
            hydro.rivers.push_back({cell, hydro.downstream[cell], static_cast<float>(width)});
        }
    }
    return hydro;
}

void HydrologyStage::apply(World& world, GenContext& context) const {
    world.hydro = drain(world.size, world.terrain, world.water, world.atmosphere);
    context.hydrology = world.log.append(DrainageCalculated{kRiverFlow},
                                         {context.terrain, context.water, context.atmosphere});
    for (const auto& segment : world.hydro.rivers) {
        const RiverFormed river{segment.from, segment.to, world.hydro.flow[segment.from]};
        world.log.append(river, {context.hydrology});
    }
}

} // namespace genesis
