#include "pipeline.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "genesis/grid.hpp"
#include "genesis/rng.hpp"

namespace genesis {
namespace {

constexpr int32_t kSpacing = 6;
constexpr int32_t kReach = 4;
// В порядке Biome. Нулевой балл запрещает строительство независимо от ресурсов.
constexpr std::array<float, kBiomeCount> kSuitability{0, 0, .60f, 1, .70f, .15f, .25f, .50f, 0, 0};

// На целочисленной карте достаточно заранее закрывать диск вокруг принятой точки.
std::vector<int32_t> bridsonSites(const World& world) {
    const auto size = world.size;
    std::vector<uint8_t> available(size.area());
    for (int32_t i = 0; i < size.area(); ++i) {
        const auto biome = static_cast<std::size_t>(world.biomeAt(i));
        available[i] = kSuitability[biome] > 0 && !world.hydro.isRiver(i);
    }

    std::vector<std::pair<int32_t, int32_t>> disk, ring;
    constexpr int32_t radius = 2 * kSpacing;
    for (int32_t y = -radius; y <= radius; ++y) {
        for (int32_t x = -radius; x <= radius; ++x) {
            const int32_t d2 = x * x + y * y;
            if (d2 <= radius * radius) {
                (d2 < kSpacing * kSpacing ? disk : ring).emplace_back(x, y);
            }
        }
    }

    std::vector<int32_t> active, sites;
    const auto offset = [size](int32_t cell, int32_t dx, int32_t dy) {
        const int32_t x = cellX(cell, size.width) + dx;
        const int32_t y = cellY(cell, size.width) + dy;
        return inBounds(x, y, size.width, size.height) ? idx(x, y, size.width) : -1;
    };
    const auto add = [&](int32_t cell) {
        active.push_back(cell);
        sites.push_back(cell);
        for (const auto& [dx, dy] : disk) {
            const int32_t other = offset(cell, dx, dy);
            if (other >= 0) {
                available[other] = 0;
            }
        }
    };

    auto rng = stream(world.seed, "settlements");
    const auto first = static_cast<int32_t>(rng.below(size.area()));
    // После исчерпания активных точек возобновляем поиск на оставшихся островах.
    for (int32_t i = 0; i < size.area(); ++i) {
        const int32_t start = (first + i) % size.area();
        if (!available[start]) {
            continue;
        }
        add(start);
        while (!active.empty()) {
            const auto pick = rng.below(active.size());
            bool placed = false;
            for (int32_t attempt = 0; attempt < 30 && !placed; ++attempt) {
                const auto [dx, dy] = ring[rng.below(ring.size())];
                const int32_t cell = offset(active[pick], dx, dy);
                if (cell >= 0 && available[cell]) {
                    add(cell);
                    placed = true;
                }
            }
            if (!placed) {
                active[pick] = active.back();
                active.pop_back();
            }
        }
    }
    return sites;
}

struct Candidate {
    SettlementFounded rule{};
    Settlement village{};
    std::vector<EventId> causes;
};

Candidate assess(const World& world, int32_t cell, const GenContext& context, std::vector<int32_t>& visited) {
    Candidate result;
    auto& rule = result.rule;
    rule.cell = cell;
    rule.land = kSuitability[static_cast<std::size_t>(world.biomeAt(cell))]
              * std::max(0.0f, 1.0f - 5.0f * world.land.slope[cell]);
    result.causes = {world.log.groundEventAt(cell), context.land};

    std::vector<int32_t> patches;
    const auto claim = [&](int32_t site) {
        const int32_t patch = world.patch[site];
        if (patch >= 0 && std::find(patches.begin(), patches.end(), patch) == patches.end()) {
            patches.push_back(patch);
            ++result.village.stock[static_cast<std::size_t>(world.resource[site])];
            result.causes.push_back(world.log.resourceEventAt(site));
        }
    };

    // Метка центра позволяет использовать одну карту посещений для всех обходов.
    std::vector<std::pair<int32_t, int32_t>> queue{{cell, 0}};
    visited[cell] = cell;
    EventId water = kNoEvent, crossing = kNoEvent;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto [here, distance] = queue[i];
        claim(here);
        for (const int32_t next : neighbors4(world.size, here)) {
            if (next < 0 || visited[next] == cell) {
                continue;
            }
            const bool river = world.hydro.isRiver(next);
            if (distance == 0 && crossing == kNoEvent && oppositeBank(world, cell, next) >= 0) {
                crossing = world.log.riverEventAt(next);
            }
            const bool fresh = river || world.water.at(next) == WaterKind::Lake;
            if (distance < kReach && water == kNoEvent && fresh) {
                water = river ? world.log.riverEventAt(next) : context.water;
                rule.water = 1.0f - static_cast<float>(distance) / kReach;
            }
            // Рыбный участок доступен с берега даже на последнем сухопутном шаге.
            if (world.resource[next] == Resource::Fish) {
                claim(next);
            }
            if (distance < kReach && !river && !world.isWater(next)) {
                visited[next] = cell;
                queue.emplace_back(next, distance + 1);
            }
        }
    }
    if (water != kNoEvent) {
        result.causes.push_back(water);
    }
    if (crossing != kNoEvent && crossing != water) {
        result.causes.push_back(crossing);
    }
    rule.resources = std::min(1.0f, static_cast<float>(patches.size()) / 3.0f);
    rule.crossing = crossing == kNoEvent ? 0.0f : 1.0f;
    rule.score = .35f * rule.water + .25f * rule.resources + .30f * rule.land + .10f * rule.crossing;
    return result;
}

} // namespace

void SettlementStage::apply(World& world, GenContext& context) const {
    std::vector<int32_t> visited(world.size.area(), -1);
    std::vector<Candidate> candidates;
    for (const auto cell : bridsonSites(world)) {
        candidates.push_back(assess(world, cell, context, visited));
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        return a.rule.score != b.rule.score ? a.rule.score > b.rule.score : a.rule.cell < b.rule.cell;
    });

    auto rng = stream(world.seed, "names");
    std::array names{"Яр", "Ключи", "Луга", "Борки", "Заречье", "Липки", "Вязь", "Мыс",
                     "Зори", "Старица", "Полесье", "Ольха", "Дубки", "Ручьи", "Затон", "Сосны"};
    static_assert(names.size() >= limits::cityCount.max);
    const auto count = std::min(candidates.size(), static_cast<std::size_t>(context.spec.cityCount));
    for (std::size_t i = 0; i < count; ++i) {
        auto& [rule, village, causes] = candidates[i];
        std::swap(names[i], names[i + rng.below(names.size() - i)]);
        village.name = names[i];
        village.event = world.log.append(rule, std::move(causes));
        world.cities.push_back(rule.cell);
        world.settlements.push_back(std::move(village));
    }
}

} // namespace genesis
