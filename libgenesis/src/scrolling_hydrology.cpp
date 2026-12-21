#include "genesis/scrolling_hydrology.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "genesis/cell_workers.hpp"
#include "hydrology.hpp"

namespace genesis {
namespace {

// Граница окна не принимает сток. Ищем путь к воде или сухой впадине.
// Каждый шаг использует только результаты предыдущего шага.
constexpr int kFloodSteps = 60;
constexpr int kFlowSteps = 64;
// По одному шагу для проверки впадины и D8, ещё два для отрезков на краю.
static_assert(1 + kFloodSteps + 1 + kFlowSteps + 2 <= kRiverPadding);

void floodFromOutlets(World& world) {
    const auto size = world.size;
    auto& hydro = world.hydro;
    auto& surface = hydro.flow;
    hydro.downstream.assign(size.area(), -1);
    surface.assign(size.area(), std::numeric_limits<double>::infinity());
    auto& pending = hydro.channel;
    pending.assign(size.area(), 0);
    std::vector<int32_t> front, next;
    for (int32_t cell = 0; cell < size.area(); ++cell) {
        if (world.isWater(cell)) {
            hydro.downstream[cell] = kWaterOutlet;
            surface[cell] = *world.water.level();
            if (std::ranges::any_of(neighbors8(size, cell), [&](int32_t n) {
                return n >= 0 && !world.isWater(n);
            })) { front.push_back(cell); }
        } else if (drainsIntoGround(world, cell)) {
            hydro.downstream[cell] = kInlandSink;
            surface[cell] = world.terrain.elevation[cell];
            front.push_back(cell);
        }
    }

    // Улучшение пути через более низкий перевал может прийти позже первой волны.
    // Отложенное чтение новых высот сохраняет радиус поиска при любом порядке обхода.
    std::vector<double> heights;
    for (int step = 0; step < kFloodSteps && !front.empty(); ++step) {
        heights.clear();
        for (auto cell : front) {
            heights.push_back(surface[cell]);
            pending[cell] = 0;
        }
        next.clear();
        for (std::size_t i = 0; i < front.size(); ++i) {
            const double rise = heights[i] + std::numeric_limits<double>::epsilon();
            for (auto n : neighbors8(size, front[i])) {
                if (n < 0 || surface[n] <= rise) { continue; }
                const double candidate = std::max<double>(world.terrain.elevation[n], rise);
                if (candidate >= surface[n]) { continue; }
                surface[n] = candidate;
                if (!pending[n]) {
                    pending[n] = 1;
                    next.push_back(n);
                }
            }
        }
        front.swap(next);
    }
}

} // namespace

void buildScrollingHydrology(World& world) {
    floodFromOutlets(world);
    auto& hydro = world.hydro;
    const auto size = world.size;
    auto& downstream = hydro.downstream;
    auto& included = hydro.channel; // До выделения русел отмечаем клетки с полным путём к выходу.
    forCellRanges(downstream.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            included[i] = 0;
            if (downstream[i] == -1 && std::isfinite(hydro.flow[i])) {
                downstream[i] = steepestNeighbor(size, i, hydro.flow);
            }
        }
    });

    // От устьев идём вверх по притокам. У каждой клетки ровно один выход,
    // поэтому она попадает в очередь единожды. Ограничение относится ко всему
    // пути до водоёма или до впадины.
    std::vector<int32_t> order;
    for (int32_t i = 0; i < size.area(); ++i) {
        if (downstream[i] == kInlandSink) { order.push_back(i); }
    }
    std::size_t begin = order.size();
    for (int32_t i = 0; i < size.area(); ++i) {
        const auto next = downstream[i];
        if (next >= 0 && (downstream[next] == kWaterOutlet || downstream[next] == kInlandSink)) {
            order.push_back(i);
        }
    }
    for (int step = 1; step < kFlowSteps && begin < order.size(); ++step) {
        const auto end = order.size();
        for (; begin < end; ++begin) {
            const auto cell = order[begin];
            for (auto n : neighbors8(size, cell)) {
                if (n >= 0 && downstream[n] == cell) { order.push_back(n); }
            }
        }
    }
    // Удаляем направления вне водосбора, по которым поток не передаётся.
    for (auto cell : order) { included[cell] = 1; }
    for (int32_t i = 0; i < size.area(); ++i) {
        if (!included[i] && downstream[i] >= 0) { downstream[i] = -1; }
    }
    accumulateFlow(world, order);
}

} // namespace genesis
