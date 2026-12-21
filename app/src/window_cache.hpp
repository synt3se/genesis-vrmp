#pragma once

#include <algorithm>
#include <cstddef>
#include <list>
#include <optional>
#include <utility>
#include <vector>

#include "genesis/world.hpp"

namespace genesis {

// Готовые окна одной конфигурации генератора. При изменении настроек
// владелец очищает кэш. Текущее окно в бюджет не входит.
class WindowCache {
public:
    static constexpr std::size_t defaultBudget = 128 * 1024 * 1024;

    explicit WindowCache(std::size_t budget = defaultBudget) : budget_(budget) {}

    void store(World&& world, int padding) {
        if (world.size.width <= 0 || world.size.height <= 0 || padding < 0) { return; }
        const auto bytes = estimate(world);
        // Слишком большое окно можно перезаполнить на месте при следующей сборке.
        if (bytes > budget_) { return; }
        auto previous = find(world.origin, world.size, padding);
        if (previous != entries_.end()) { discard(previous); }
        while (used_ > budget_ - bytes) { discard(entries_.begin()); }
        entries_.push_back({std::move(world), padding, bytes});
        used_ += bytes;
    }

    [[nodiscard]] std::optional<World> take(GridOrigin origin, GridSize size, int padding) {
        auto entry = find(origin, size, padding);
        if (entry == entries_.end()) { return std::nullopt; }
        World result = std::move(entry->world);
        discard(entry);
        return result;
    }

    void clear() {
        entries_.clear();
        used_ = 0;
    }

private:
    struct Entry {
        World world;
        int padding;
        std::size_t bytes;
    };

    std::list<Entry>::iterator find(GridOrigin origin, GridSize size, int padding) {
        return std::ranges::find_if(entries_, [&](const Entry& entry) {
            const auto& w = entry.world;
            return w.origin == origin && w.size.width == size.width && w.size.height == size.height &&
                   entry.padding == padding;
        });
    }

    void discard(std::list<Entry>::iterator entry) {
        used_ -= entry->bytes;
        entries_.erase(entry);
    }

    template<class T>
    static std::size_t storage(const std::vector<T>& values) {
        return values.capacity() * sizeof(T);
    }

    static std::size_t estimate(const World& world) {
        const auto& t = world.terrain;
        const auto& h = world.hydro;
        std::size_t bytes = sizeof(Entry) + 2 * sizeof(void*) +
            storage(t.elevation) + storage(t.samples) + storage(t.phenomena) + storage(t.climate) +
            storage(t.biomes) + storage(t.potentialResources) + storage(h.downstream) + storage(h.flow) +
            storage(h.channel) + storage(h.rivers) + storage(h.order) +
            storage(world.settlements) + storage(world.settlementSites) + storage(world.roads);
        // WaterBodies хранит один тип воды на клетку. Для std::map учитываем и узлы дерева.
        bytes += std::size_t(world.size.width) * world.size.height * sizeof(WaterKind);
        bytes += world.supplies.size() * (sizeof(decltype(world.supplies)::value_type) + 4 * sizeof(void*));
        for (const auto& village : world.settlements) { bytes += storage(village.cells); }
        for (const auto& site : world.settlementSites) { bytes += storage(site.village.cells); }
        for (const auto& road : world.roads) { bytes += storage(road.cells); }
        return bytes;
    }

    std::size_t budget_;
    std::size_t used_ = 0;
    std::list<Entry> entries_;
};

} // namespace genesis
