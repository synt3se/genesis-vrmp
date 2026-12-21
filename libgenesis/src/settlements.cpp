#include "genesis/settlements.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

#include "genesis/cell_workers.hpp"
#include "genesis/world.hpp"

namespace genesis {
namespace {

constexpr int kMargin = 9;
constexpr int kRadius = 3; // Средняя деревня шириной 7 клеток (112 м).
constexpr int kFieldReach = 10;
constexpr int kTimberReach = 20;
constexpr int kWaterReach = 4;
constexpr uint8_t kUnvisited = 255;
constexpr uint8_t kBlocked = 254;

struct Access {
    uint8_t field = kUnvisited;
    uint8_t timber = kUnvisited;
    uint8_t water = kUnvisited;
    bool vacant = false;
};

using Distance = uint8_t Access::*;

// Один обход в ширину от всех источников каждого вида. Для восстановления
// пути достаточно расстояний, отдельные массивы предшественников не нужны.
void spread(GridSize size, std::vector<Access>& access, Distance distance, int limit, std::vector<int>& queue) {
    queue.clear();
    for (int i = 0; i < size.area(); ++i) {
        if (access[i].*distance == 0) { queue.push_back(i); }
    }
    for (std::size_t p = 0; p < queue.size(); ++p) {
        const int i = queue[p];
        const int steps = access[i].*distance + 1;
        if (steps > limit) { break; }
        for (int next : neighbors4(size, i)) {
            if (next < 0 || access[next].*distance != kUnvisited) { continue; }
            access[next].*distance = static_cast<uint8_t>(steps);
            queue.push_back(next);
        }
    }
}

std::vector<Access> measureAccess(const World& world) {
    std::vector<Access> access(world.size.area());
    forCellRanges(access.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            auto& cell = access[i];
            if (world.isWater(i) || world.hydro.isRiver(i)) {
                cell.field = cell.timber = kBlocked;
                cell.water = world.isSea(i) ? kBlocked : 0;
                continue;
            }
            const auto biome = world.biomeAt(i);
            if (biome == Biome::Forest || biome == Biome::Taiga) {
                cell.timber = 0;
            } else if (biome == Biome::Meadow) {
                // Снег временно скрывает зерно, но границы полей не меняются.
                if (world.potentialResourceAt(i) == Resource::Grain) { cell.field = 0; }
                else { cell.vacant = true; }
            }
        }
    });
    std::vector<int> queue;
    queue.reserve(access.size());
    spread(world.size, access, &Access::field, kFieldReach, queue);
    spread(world.size, access, &Access::timber, kTimberReach, queue);
    spread(world.size, access, &Access::water, kWaterReach, queue);
    return access;
}

int source(GridSize size, const std::vector<Access>& access, int cell, Distance distance) {
    for (int steps = access[cell].*distance; steps > 0; --steps) {
        for (int next : neighbors4(size, cell)) {
            if (next >= 0 && access[next].*distance == steps - 1) {
                cell = next;
                break;
            }
        }
    }
    return cell;
}

uint64_t siteHash(uint64_t seed, uint32_t x, uint32_t y) {
    uint64_t h = seed + ((uint64_t{y} << 32) | x) * 0x9e3779b97f4a7c15ULL;
    h = (h ^ (h >> 30)) * 0xbf58476d1ce4e5b9ULL;
    h = (h ^ (h >> 27)) * 0x94d049bb133111ebULL;
    return h ^ (h >> 31);
}

struct Site {
    std::pair<int, uint64_t> cost{std::numeric_limits<int>::max(), 0};
    Settlement village;
};

void consider(const World& world, const std::vector<Access>& access, int x, int y, Site& best) {
    const int center = idx(x, y, world.size.width);
    if (!access[center].vacant) { return; }
    const auto rank = siteHash(world.seed, world.origin.x + x, world.origin.y + y);
    auto fringe = rank;
    constexpr int width = 2 * kRadius + 1;
    std::array<int32_t, width * width> cells;
    int count = 0, field = center, timber = center, water = kWaterReach + 1;
    float low = world.terrain.elevation[center], high = low;
    for (int dy = -kRadius; dy <= kRadius; ++dy) {
        for (int dx = -kRadius; dx <= kRadius; ++dx) {
            // Участок состоит из круга и части внешнего ряда. Каждая
            // добавочная клетка соприкасается с кругом общей стороной.
            const int d2 = dx * dx + dy * dy;
            if (d2 > kRadius * kRadius + kRadius) { continue; }
            if (d2 > kRadius * kRadius) {
                const bool keep = (fringe & 1) != 0;
                fringe >>= 1;
                if (!keep) { continue; }
            }
            const int i = idx(x + dx, y + dy, world.size.width);
            if (!access[i].vacant) { return; }
            low = std::min(low, world.terrain.elevation[i]);
            high = std::max(high, world.terrain.elevation[i]);
            if (high - low > .010f) { return; }
            if (access[i].field < access[field].field) { field = i; }
            if (access[i].timber < access[timber].timber) { timber = i; }
            water = std::min<int>(water, access[i].water);
            cells[count++] = i;
        }
    }
    const int fieldSteps = access[field].field, timberSteps = access[timber].timber;
    if (fieldSteps > kFieldReach || timberSteps > kTimberReach) { return; }
    const int cost = 3 * fieldSteps + timberSteps + 2 * water + static_cast<int>(2000.f * (high - low));
    if (std::pair{cost, rank} >= best.cost) { return; }
    best.cost = {cost, rank};
    best.village.center = center;
    best.village.cells.assign(cells.begin(), cells.begin() + count);
    best.village.field = source(world.size, access, field, &Access::field);
    best.village.timber = source(world.size, access, timber, &Access::timber);
    best.village.fieldSteps = fieldSteps;
    best.village.timberSteps = timberSteps;
}

} // namespace

void placeSettlements(World& world) {
    world.settlements.clear();
    const auto access = measureAccess(world);
    // Левый верхний угол первого мирового района в координатах окна.
    const auto start = [](int origin) { return -((origin % kDistrictSide + kDistrictSide) % kDistrictSide); };
    for (int top = start(world.origin.y); top < world.size.height; top += kDistrictSide) {
        for (int left = start(world.origin.x); left < world.size.width; left += kDistrictSide) {
            // Примерно четверть районов остаётся незаселённой даже на плодородной равнине.
            if (siteHash(world.seed, world.origin.x + left, world.origin.y + top) % 4 == 0) { continue; }
            const int right = std::min(left + kDistrictSide, world.size.width) - kMargin;
            const int bottom = std::min(top + kDistrictSide, world.size.height) - kMargin;
            Site best;
            for (int y = std::max(top, 0) + kMargin; y < bottom; ++y) {
                for (int x = std::max(left, 0) + kMargin; x < right; ++x) {
                    consider(world, access, x, y, best);
                }
            }
            if (best.village.center >= 0) { world.settlements.push_back(std::move(best.village)); }
        }
    }
}

} // namespace genesis
