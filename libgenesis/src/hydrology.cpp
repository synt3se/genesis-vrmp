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

// За два шага виден спуск со склона, а одиночная неровность влияет меньше.
double sourceThreshold(const Terrain& terrain, const Hydrology& hydro, int32_t cell) {
    const int32_t next = hydro.downstream[cell];
    const int32_t third = next >= 0 ? hydro.downstream[next] : -1;
    // Поток короче трёх клеток суши остаётся частью стока без отдельного русла.
    if (third < 0 || hydro.downstream[third] == kWaterOutlet) {
        return std::numeric_limits<double>::infinity();
    }
    const double drop = terrain.elevation[cell] - terrain.elevation[third];
    const double steepness = std::clamp((drop - .04) / .06, 0.0, 1.0);
    constexpr double kPlainFlow = 45.0;
    const double steepFlow = terrain.isMassif(cell) ? 5.5 : 6.0;
    return kPlainFlow - (kPlainFlow - steepFlow) * steepness;
}

void formRivers(Hydrology& hydro, const Terrain& terrain, const std::vector<int32_t>& order) {
    hydro.channel.assign(hydro.flow.size(), 0);
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const int32_t cell = *it;
        const int32_t next = hydro.downstream[cell];
        const bool source = !hydro.isRiver(cell);
        if (source && hydro.flow[cell] < sourceThreshold(terrain, hydro, cell)) {
            continue;
        }
        // Выйдя на равнину, горный ручей сохраняет русло до устья.
        hydro.channel[cell] = 1;
        if (next >= 0 && hydro.downstream[next] != kWaterOutlet) {
            hydro.channel[next] = 1;
        }
        const double width = source ? .5 : std::clamp(std::sqrt(hydro.flow[cell] / 30.0), .5, 3.4);
        hydro.rivers.push_back({cell, next, static_cast<float>(width)});
    }
}

} // namespace

void routeDrainage(GridSize size, const Terrain& terrain, const WaterBodies& water,
                   Hydrology& hydro, std::vector<int32_t>& order) {
    hydro.downstream.assign(size.area(), 0);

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

    order.clear();
    order.reserve(size.area());
    while (!front.empty()) {
        const auto [height, cell] = front.top();
        front.pop();
        if (hydro.downstream[cell] != kWaterOutlet) {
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

    for (const auto cell : order) {
        if (hydro.downstream[cell] >= 0) {
            hydro.downstream[cell] = steepestNeighbor(size, cell, surface);
        }
    }
}

void accumulateFlow(const Terrain& terrain, const std::vector<float>& precipitation,
                    const std::vector<int32_t>& order, Hydrology& hydro) {
    hydro.flow.assign(precipitation.begin(), precipitation.end());
    hydro.rivers.clear();
    // Сохраняем порядок Priority-Flood и при смене осадков. Притоки приходят первыми.
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const int32_t cell = *it;
        const int32_t next = hydro.downstream[cell];
        if (next >= 0) {
            hydro.flow[next] += hydro.flow[cell];
        }
    }
    formRivers(hydro, terrain, order);
}

Hydrology drain(GridSize size, const Terrain& terrain, const WaterBodies& water,
                const Atmosphere& atmosphere) {
    Hydrology hydro;
    std::vector<int32_t> order;
    routeDrainage(size, terrain, water, hydro, order);
    accumulateFlow(terrain, atmosphere.precipitation, order, hydro);
    return hydro;
}

void recordRivers(World& world, GenContext& context) {
    context.hydrology = world.log.append(DrainageCalculated{},
                                         {context.terrain, context.water, context.atmosphere});
    // Притоки уже записаны, поэтому по причинам можно дойти от устья до каждого истока.
    for (const auto& segment : world.hydro.rivers) {
        const int32_t cell = segment.from;
        RiverFormed river{cell, segment.to, world.hydro.flow[cell]};
        std::vector<EventId> causes;
        for (const int32_t neighbor : neighbors8(world.size, cell)) {
            if (neighbor >= 0 && world.hydro.isRiver(neighbor) && world.hydro.downstream[neighbor] == cell) {
                causes.push_back(world.log.riverEventAt(neighbor));
            }
        }
        if (causes.empty()) {
            river.sourceThreshold = sourceThreshold(world.terrain, world.hydro, cell);
            causes.push_back(context.hydrology);
        }
        world.log.append(river, std::move(causes));
    }
}

} // namespace genesis
