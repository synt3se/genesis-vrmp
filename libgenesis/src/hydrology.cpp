#include "hydrology.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <queue>
#include <utility>

#include "genesis/cell_workers.hpp"

namespace genesis {
namespace {

enum class Course : uint8_t { Blocked, Descending, ThroughDesert };

// Priority-Flood направляет сток через впадины. Видимое русло допускаем
// только при строгом спуске по исходному рельефу на всём пути до выхода.
std::vector<Course> riverCourses(const World& world) {
    std::vector<Course> courses(world.size.area(), Course::Blocked);
    const auto& hydro = world.hydro;
    const auto& height = world.terrain.elevation;
    // Уклон отдельного шага и биом клетки не зависят от соседних вычислений.
    forCellRanges(hydro.order.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            const int32_t cell = hydro.order[i];
            const int32_t next = hydro.downstream[cell];
            if (next >= 0 && height[cell] <= (world.isWater(next) ? *world.water.level() : height[next])) {
                continue;
            }
            courses[cell] = world.biomeAt(cell) == Biome::Desert ? Course::ThroughDesert : Course::Descending;
        }
    });
    // От выхода к истокам передаём ограничения всего пути ниже по течению.
    for (const int32_t cell : hydro.order) {
        const int32_t next = hydro.downstream[cell];
        if (next < 0 || world.isWater(next) || courses[cell] == Course::Blocked) { continue; }
        if (courses[next] != Course::Descending) { courses[cell] = courses[next]; }
    }
    return courses;
}

bool drainsIntoGround(const World& world, int32_t cell) {
    const auto& height = world.terrain.elevation;
    for (auto neighbor : neighbors8(world.size, cell)) {
        if (neighbor < 0 || height[neighbor] <= height[cell]) {
            return false;
        }
    }
    return world.generationClimateAt(cell).humidity <= .40f;
}

bool startsRiver(const World& world, int32_t cell, Course course) {
    constexpr double kPlainFlow = 120.;
    constexpr double kDesertFlow = 220.;
    constexpr float kSourceHumidity = .40f;
    constexpr int kMinChannelCells = 8;
    const auto& hydro = world.hydro;
    const double flow = hydro.flow[cell];
    if (course == Course::Blocked || flow < 5.5) { return false; }
    // В пустыню может войти уже полноводная река с истоком во влажной местности.
    if (course == Course::ThroughDesert && flow < kDesertFlow) { return false; }
    if (world.generationClimateAt(cell).humidity < kSourceHumidity) { return false; }
    // У самого устья не открываем новое короткое русло. Уже начавшаяся
    // река доходит до выхода независимо от оставшегося расстояния.
    auto end = cell;
    for (int step = 1; step < kMinChannelCells; ++step) {
        end = hydro.downstream[end];
        if (end < 0 || world.isWater(end)) { return false; }
    }

    // Спуск измеряем по исходным высотам до заполнения впадин.
    const auto& height = world.terrain.elevation;
    const auto third = hydro.downstream[hydro.downstream[cell]];
    const double drop = height[cell] - height[third];
    const double steepness = std::clamp((drop - .04) / .06, 0.0, 1.0);
    const double minimum = height[cell] >= .60f ? 5.5 : 6.0;
    return flow >= kPlainFlow - (kPlainFlow - minimum) * steepness;
}

} // namespace

void initializeFlood(World& world, bool scrolling) {
    const auto size = world.size;
    auto& hydro = world.hydro;
    hydro.order.clear();
    hydro.order.reserve(size.area());
    hydro.downstream.resize(size.area());
    hydro.channel.resize(size.area());
    // До накопления стока буфер потока временно хранит поверхность обхода.
    auto& surface = hydro.flow;
    surface.resize(size.area());
    forCellRanges(surface.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            const auto cell = static_cast<int32_t>(i);
            if (world.isWater(cell)) {
                hydro.downstream[cell] = kWaterOutlet;
                surface[cell] = *world.water.level();
                // В глубине водоёма нет соседей, которым нужен выход на воду.
                hydro.channel[cell] = std::ranges::any_of(neighbors8(size, cell), [&](int32_t next) {
                    return next >= 0 && !world.isWater(next);
                });
                continue;
            }
            const int32_t x = cellX(cell, size.width), y = cellY(cell, size.width);
            const bool edge = !scrolling && (x == 0 || y == 0 || x + 1 == size.width || y + 1 == size.height);
            if (edge || drainsIntoGround(world, cell)) {
                hydro.downstream[cell] = edge ? -1 : kInlandSink;
                surface[cell] = world.terrain.elevation[cell];
                hydro.channel[cell] = 1;
            } else {
                hydro.downstream[cell] = scrolling ? -1 : 0;
                surface[cell] = scrolling ? std::numeric_limits<double>::infinity() : -1.;
                hydro.channel[cell] = 0;
            }
        }
    });
}

int32_t steepestNeighbor(GridSize size, int32_t cell, std::span<const double> surface) {
    int32_t best = -1;
    double steepest = 0.0;
    const auto neighbors = neighbors8(size, cell);
    // Сначала соседи по стороне, затем по диагонали.
    for (std::size_t i = 0; i < neighbors.size(); ++i) {
        const int32_t next = neighbors[i];
        if (next < 0) { continue; }
        const double slope = (surface[cell] - surface[next]) / (i < 4 ? 1.0 : std::numbers::sqrt2);
        if (slope > steepest || (slope == steepest && next < best)) {
            steepest = slope;
            best = next;
        }
    }
    return best;
}

void accumulateFlow(World& world) {
    auto& hydro = world.hydro;
    forCellRanges(hydro.flow.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) { hydro.flow[i] = world.generationClimateAt(i).humidity; }
    });
    // Суммируем притоки в прежнем порядке, включая впадины и устья.
    for (auto it = hydro.order.rbegin(); it != hydro.order.rend(); ++it) {
        const int32_t next = hydro.downstream[*it];
        if (next >= 0) { hydro.flow[next] += hydro.flow[*it]; }
    }
    refreshRiverChannels(world);
}

void refreshRiverChannels(World& world) {
    auto& hydro = world.hydro;
    hydro.rivers.clear();
    hydro.channel.assign(world.size.area(), 0);
    const auto courses = riverCourses(world);
    // Русло продолжается до выхода даже при спуске с гор на равнину
    // с более высоким порогом истока.
    for (auto it = hydro.order.rbegin(); it != hydro.order.rend(); ++it) {
        const int32_t cell = *it;
        const int32_t next = hydro.downstream[cell];
        // Входящий отрезок доходит до центра впадины. Дальше сток не передаётся.
        if (next == kInlandSink) { continue; }
        const bool source = !hydro.isRiver(cell);
        if (source && !startsRiver(world, cell, courses[cell])) { continue; }
        hydro.channel[cell] = 1;
        if (next >= 0 && hydro.downstream[next] != kWaterOutlet) { hydro.channel[next] = 1; }
        const double width = source ? .5 : std::clamp(std::sqrt(hydro.flow[cell] / 30.), .5, 3.4);
        hydro.rivers.push_back({cell, next, static_cast<float>(width)});
    }
}

void buildHydrology(World& world) {
    const GridSize size = world.size;
    auto& hydro = world.hydro;
    initializeFlood(world, false);
    auto& surface = hydro.flow;
    using Entry = std::pair<double, int32_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> front;
    for (int32_t cell = 0; cell < size.area(); ++cell) {
        if (hydro.channel[cell]) { front.emplace(surface[cell], cell); }
    }

    while (!front.empty()) {
        const auto [height, cell] = front.top();
        front.pop();
        if (hydro.downstream[cell] != kWaterOutlet) { hydro.order.push_back(cell); }
        for (int32_t next : neighbors8(size, cell)) {
            if (next < 0 || surface[next] >= 0.) { continue; }
            // Минимальный подъём обеспечивает строгий спуск даже на плато.
            surface[next] = std::max<double>(world.terrain.elevation[next],
                                             height + std::numeric_limits<double>::epsilon());
            front.emplace(surface[next], next);
        }
    }

    forCellRanges(surface.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            if (hydro.downstream[i] >= 0) { hydro.downstream[i] = steepestNeighbor(size, i, surface); }
        }
    });
    accumulateFlow(world);
}

} // namespace genesis
