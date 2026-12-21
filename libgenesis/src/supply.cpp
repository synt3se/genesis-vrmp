#include "supply.hpp"

#include <functional>
#include <limits>
#include <queue>
#include <unordered_map>

#include "genesis/world.hpp"

namespace genesis {
namespace {

struct Junction {
    std::vector<std::pair<int, int>> exits; // Следующая клетка и длина проезда.
    int village = -1;
    Resource deposit = Resource::None;
    int distance = std::numeric_limits<int>::max();
    int via = -1;
};

using Graph = std::unordered_map<int, Junction>;

void addPath(Graph& graph, const World& world, const std::vector<int>& cells) {
    for (std::size_t i = 1; i < cells.size(); ++i) {
        const int from = cells[i - 1];
        const bool bridge = world.hydro.isRiver(cells[i]);
        if (bridge) { ++i; } // Через мост можно только на противоположный берег.
        const int to = cells[i];
        const int width = world.size.width;
        const bool diagonal = cellX(from, width) != cellX(to, width) && cellY(from, width) != cellY(to, width);
        const int length = roadLength(diagonal, bridge);
        graph[from].exits.emplace_back(to, length);
        graph[to].exits.emplace_back(from, length);
    }
}

VillageSupply supplyFrom(Graph& graph, int center) {
    for (auto& [cell, node] : graph) {
        node.distance = std::numeric_limits<int>::max();
    }
    // При одинаковой длине пути порядок клеток по строкам разрешает ничьи.
    using Entry = std::pair<int, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
    graph[center].distance = 0;
    graph[center].via = -1;
    queue.emplace(0, center);
    VillageSupply result;
    while (!queue.empty()) {
        const auto [distance, cell] = queue.top();
        queue.pop();
        const auto& node = graph.at(cell);
        if (distance != node.distance) { continue; }
        if (node.deposit != Resource::None) {
            auto& route = node.deposit == Resource::Stone ? result.stone : result.iron;
            if (route.deposit < 0) { route = {cell, node.via}; }
            if (result.stone.deposit >= 0 && result.iron.deposit >= 0) { break; }
        }
        for (const auto& [next, length] : node.exits) {
            auto& neighbor = graph.at(next);
            if (distance + length >= neighbor.distance) { continue; }
            neighbor.distance = distance + length;
            neighbor.via = node.via;
            if (neighbor.via < 0 && neighbor.village != center) { neighbor.via = neighbor.village; }
            queue.emplace(neighbor.distance, next);
        }
    }
    return result;
}

} // namespace

void resolveSupplies(World& world, const SupplyDistrict& district) {
    Graph graph;
    const auto include = [&](const SupplyDistrict& area) {
        for (const auto& path : area.paths) { addPath(graph, world, path); }
        for (int cell : area.deposits) { graph[cell].deposit = world.potentialResourceAt(cell); }
        for (const auto* village : area.villages) {
            for (int cell : village->cells) {
                if (auto it = graph.find(cell); it != graph.end()) { it->second.village = village->center; }
            }
        }
    };
    // Только прямые связи района с соседями. Дальние районы появляются
    // и исчезают при прокрутке и не должны менять поставщика на экране.
    for (const auto& [neighbor, road] : district.links) {
        addPath(graph, world, world.roads[road].cells);
        include(*neighbor);
    }
    include(district);
    for (const auto* village : district.villages) {
        world.supplies.emplace(village->center, supplyFrom(graph, village->center));
    }
}

} // namespace genesis
