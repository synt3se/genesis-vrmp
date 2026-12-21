#include "genesis/settlements.hpp"

#include <algorithm>
#include <tuple>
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
    int cost;
    uint64_t rank;
    int center;
    int field;
    int timber;
};

// Один и тот же контур при оценке и при переносе выбранной площадки на карту.
bool footprint(int center, int width, uint64_t fringe, auto visit) {
    for (int dy = -kRadius; dy <= kRadius; ++dy) {
        for (int dx = -kRadius; dx <= kRadius; ++dx) {
            const int d2 = dx * dx + dy * dy;
            if (d2 > kRadius * kRadius + kRadius) { continue; }
            if (d2 > kRadius * kRadius) {
                const bool keep = (fringe & 1) != 0;
                fringe >>= 1;
                if (!keep) { continue; }
            }
            if (!visit(center + dy * width + dx)) { return false; }
        }
    }
    return true;
}

void consider(const World& world, const std::vector<Access>& access, int x, int y, std::vector<Site>& sites) {
    const int center = idx(x, y, world.size.width);
    if (!access[center].vacant) { return; }
    const auto rank = siteHash(world.seed, world.origin.x + x, world.origin.y + y);
    int field = center, timber = center, water = kWaterReach + 1;
    float low = world.terrain.elevation[center], high = low;
    const bool fits = footprint(center, world.size.width, rank, [&](int i) {
        if (!access[i].vacant) { return false; }
        low = std::min(low, world.terrain.elevation[i]);
        high = std::max(high, world.terrain.elevation[i]);
        if (high - low > .010f) { return false; }
        if (access[i].field < access[field].field) { field = i; }
        if (access[i].timber < access[timber].timber) { timber = i; }
        water = std::min<int>(water, access[i].water);
        return true;
    });
    if (!fits) { return; }
    const int fieldSteps = access[field].field, timberSteps = access[timber].timber;
    if (fieldSteps > kFieldReach || timberSteps > kTimberReach) { return; }
    const int cost = 3 * fieldSteps + timberSteps + 2 * water + static_cast<int>(2000.f * (high - low));
    sites.push_back({cost, rank, center, field, timber});
}

void rankSites(World& world, const std::vector<Access>& access, std::vector<Site>& sites, uint64_t hash) {
    // При 0,75 незаселёнными остаются те же районы, где раньше hash % 4 == 0.
    const float fraction = (3 - hash % 4) * .25f + (hash >> 48) / 262144.f;
    const auto size = world.size;
    for (int n = 0; n < kMaxVillagesPerDistrict && !sites.empty(); ++n) {
        const auto best = *std::min_element(sites.begin(), sites.end(), [](const Site& a, const Site& b) {
            return std::tie(a.cost, a.rank) < std::tie(b.cost, b.rank);
        });
        Settlement village;
        village.center = best.center;
        footprint(best.center, size.width, best.rank, [&](int i) {
            village.cells.push_back(i);
            return true;
        });
        village.field = source(size, access, best.field, &Access::field);
        village.timber = source(size, access, best.timber, &Access::timber);
        village.fieldSteps = access[best.field].field;
        village.timberSteps = access[best.timber].timber;
        world.settlementSites.push_back({std::move(village), n + fraction});

        // Сохраняем лучшие места при росте плотности. В пределах района
        // оставляем между центрами не менее 24 клеток (384 м).
        std::erase_if(sites, [&](const Site& site) {
            const int dx = cellX(site.center, size.width) - cellX(best.center, size.width);
            const int dy = cellY(site.center, size.width) - cellY(best.center, size.width);
            return dx * dx + dy * dy < 24 * 24;
        });
    }
}

} // namespace

bool selectSettlements(World& world) {
    std::vector<Settlement> selected;
    for (const auto& site : world.settlementSites) {
        if (world.populationDensity > site.threshold) { selected.push_back(site.village); }
    }
    if (selected == world.settlements) { return false; }
    world.settlements = std::move(selected);
    return true;
}

void placeSettlements(World& world) {
    world.settlementSites.clear();
    const auto access = measureAccess(world);
    std::vector<Site> sites;
    // Левый верхний угол первого мирового района в координатах окна.
    const auto start = [](int origin) { return -((origin % kDistrictSide + kDistrictSide) % kDistrictSide); };
    for (int top = start(world.origin.y); top < world.size.height; top += kDistrictSide) {
        for (int left = start(world.origin.x); left < world.size.width; left += kDistrictSide) {
            const int right = std::min(left + kDistrictSide, world.size.width) - kMargin;
            const int bottom = std::min(top + kDistrictSide, world.size.height) - kMargin;
            sites.clear();
            for (int y = std::max(top, 0) + kMargin; y < bottom; ++y) {
                for (int x = std::max(left, 0) + kMargin; x < right; ++x) {
                    consider(world, access, x, y, sites);
                }
            }
            rankSites(world, access, sites, siteHash(world.seed, world.origin.x + left, world.origin.y + top));
        }
    }
    selectSettlements(world);
}

} // namespace genesis
