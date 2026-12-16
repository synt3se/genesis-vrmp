#include "pipeline.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <queue>
#include <tuple>
#include <utility>
#include <vector>

namespace genesis {

int32_t oppositeBank(const World& world, int32_t cell, int32_t river) {
    if (river < 0 || !world.hydro.isRiver(river)) {
        return -1;
    }
    const auto size = world.size;
    const int32_t rx = cellX(river, size.width), ry = cellY(river, size.width);
    const int32_t dx = rx - cellX(cell, size.width), dy = ry - cellY(cell, size.width);
    if (std::abs(dx) + std::abs(dy) != 1 || !inBounds(rx + dx, ry + dy, size.width, size.height)) {
        return -1;
    }
    const int32_t bank = idx(rx + dx, ry + dy, size.width);
    return world.isWater(bank) || world.hydro.isRiver(bank) ? -1 : bank;
}

namespace {

struct RoadTile {
    double price = 0.0;
    int32_t city = -1;
    bool built = false;
};

bool surplus(const Settlement& village, Resource goods) {
    return goods != Resource::None && village.stock[static_cast<std::size_t>(goods)] >= 2;
}

void supply(World& world, Trade& order, int32_t supplier, std::vector<EventId> causes) {
    order.supplier = supplier;
    causes.push_back(order.event);
    causes.push_back(world.settlements[supplier].event);
    order.event = world.log.append(SupplyArranged{order.buyer, supplier, order.goods}, std::move(causes));
}

// Дороги соединяются и посреди пути. Сохраняем, по какой трассе дошли до каждой развилки,
// чтобы объяснить поставку по уже готовой сети без новой стройки.
void supplyByRoad(World& world, Trade& order) {
    struct Visit {
        EventId road = kNoEvent;
        int32_t previous = -1;
    };
    std::vector<Visit> reached(world.size.area());
    reached[world.cities[order.buyer]].road = order.event;
    bool changed = true;
    while (changed) {
        changed = false;
        for (const auto& road : world.roads) {
            const auto entrance = std::find_if(road.cells.begin(), road.cells.end(),
                [&](int32_t c) { return reached[c].road != kNoEvent; });
            if (entrance == road.cells.end()) {
                continue;
            }
            for (const int32_t c : road.cells) {
                if (reached[c].road == kNoEvent && !world.hydro.isRiver(c)) {
                    reached[c] = {road.event, *entrance};
                    changed = true;
                }
            }
        }
    }

    for (int32_t i = 0; i < static_cast<int32_t>(world.cities.size()); ++i) {
        const int32_t cell = world.cities[i];
        if (reached[cell].road == kNoEvent || !surplus(world.settlements[i], order.goods)) {
            continue;
        }
        std::vector<EventId> causes;
        for (int32_t c = cell; reached[c].previous >= 0; c = reached[c].previous) {
            causes.push_back(reached[c].road);
        }
        supply(world, order, i, std::move(causes));
        return;
    }
}

auto rank(const World& world, const RoadPath& road) {
    const auto& buyer = world.settlements[road.from];
    const bool mutual = std::any_of(world.trades.begin(), world.trades.end(), [&](const Trade& trade) {
        return trade.buyer == road.to && trade.supplier < 0 && surplus(buyer, trade.goods);
    });
    return std::tuple{road.cost, !mutual, road.from, road.to};
}

// Одна волна Дейкстры проверяет всех поставщиков. За пределами лучшей цены искать незачем.
void considerRoad(const World& world, const Trade& order, const std::vector<RoadTile>& tiles,
                  RoadPath& best) {
    const auto size = world.size;
    const auto supplies = [&](const Settlement& village) { return surplus(village, order.goods); };
    if (std::none_of(world.settlements.begin(), world.settlements.end(), supplies)) {
        return;
    }

    const auto dry = [&](int32_t c) { return !world.isWater(c) && !world.hydro.isRiver(c); };
    using Entry = std::pair<double, int32_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> queue;
    std::vector<double> distance(size.area(), std::numeric_limits<double>::infinity());
    std::vector<int32_t> previous(size.area(), -1);
    std::vector<int32_t> bridge(size.area(), -1);
    const int32_t start = world.cities[order.buyer];
    distance[start] = 0.0;
    queue.emplace(0.0, start);
    while (!queue.empty()) {
        const auto [cost, cell] = queue.top();
        queue.pop();
        if (cost > best.cost) {
            break;
        }
        if (cost > distance[cell]) {
            continue;
        }
        const int32_t city = tiles[cell].city;
        if (city >= 0 && supplies(world.settlements[city])) {
            RoadPath road{{}, order.buyer, city, cost};
            if (best.to < 0 || rank(world, road) < rank(world, best)) {
                for (int32_t c = cell; c >= 0; c = previous[c]) {
                    road.cells.push_back(c);
                    if (bridge[c] >= 0) {
                        road.cells.push_back(bridge[c]);
                    }
                }
                std::reverse(road.cells.begin(), road.cells.end());
                best = std::move(road);
            }
            continue;
        }

        const int32_t x = cellX(cell, size.width), y = cellY(cell, size.width);
        for (const int32_t next : neighbors8(size, cell)) {
            if (next < 0 || world.isWater(next)) {
                continue;
            }
            const int32_t nx = cellX(next, size.width), ny = cellY(next, size.width);
            const bool diagonal = nx != x && ny != y;
            if (diagonal && (!dry(idx(x, ny, size.width)) || !dry(idx(nx, y, size.width)))) {
                continue;
            }

            // Мост - один переход между берегами. В русле нельзя повернуть или пройти вдоль реки.
            const int32_t end = world.hydro.isRiver(next) ? oppositeBank(world, cell, next) : next;
            if (end < 0) {
                continue;
            }
            const double mean = (tiles[cell].price + tiles[end].price) * 0.5;
            const double step = end == next ? mean : mean + tiles[next].price;
            const double total = cost + (diagonal ? step * std::sqrt(2.0) : step);
            if (total < distance[end] && total <= best.cost) {
                distance[end] = total;
                previous[end] = cell;
                bridge[end] = end == next ? -1 : next;
                queue.emplace(total, end);
            }
        }
    }
}

} // namespace

void TradeStage::apply(World& world, GenContext&) const {
    for (int32_t i = 0; i < static_cast<int32_t>(world.settlements.size()); ++i) {
        auto& village = world.settlements[i];
        const auto stock = [&](Resource r) { return village.stock[static_cast<std::size_t>(r)]; };
        // При равенстве выигрывает первый промысел. Камень в обмене не участвует.
        for (const auto goods : {Resource::Timber, Resource::Ore, Resource::Fish}) {
            if (stock(goods) > stock(village.specialty)) {
                village.specialty = goods;
            }
        }
        const auto need = village.specialty == Resource::Timber ? Resource::Ore : Resource::Timber;
        if (village.specialty != Resource::None && stock(need) == 0) {
            village.demand = need;
            const auto event = world.log.append(TradeRequested{i, need}, {village.event});
            world.trades.push_back({i, -1, need, event});
        }
    }
}

void RoadStage::apply(World& world, GenContext&) const {
    if (world.trades.empty()) {
        return;
    }
    // В порядке Biome. Море и озеро исключаются при выборе шага.
    constexpr std::array<double, kBiomeCount> kBase{0, 0, 1.5, 1, 2, 4, 1.8, 3, 7, 10};
    std::vector<RoadTile> tiles(world.size.area());
    for (int32_t c = 0; c < world.size.area(); ++c) {
        const double base = kBase[static_cast<std::size_t>(world.biomeAt(c))];
        tiles[c].price = base + 40.0 * world.land.slope[c] + (world.hydro.isRiver(c) ? 6.0 : 0.0);
    }
    for (int32_t i = 0; i < static_cast<int32_t>(world.cities.size()); ++i) {
        tiles[world.cities[i]].city = i;
    }
    while (true) {
        // Сначала закрываем все доступные поставки. Иначе приоритет обмена зависел бы от порядка заявок.
        for (auto& trade : world.trades) {
            if (trade.supplier < 0 && !world.roads.empty()) {
                supplyByRoad(world, trade);
            }
        }
        RoadPath best;
        best.cost = std::numeric_limits<double>::infinity();
        Trade* request = nullptr;
        for (auto& trade : world.trades) {
            if (trade.supplier < 0) {
                considerRoad(world, trade, tiles, best);
                if (best.from == trade.buyer) {
                    request = &trade;
                }
            }
        }
        if (!request) {
            return;
        }
        best.event = world.log.append(RoadBuilt{best.from, best.to, request->goods, best.cost},
                                      {request->event, world.settlements[best.to].event});
        // Поставщик уже выбран поиском пути. В объединённой сети их может быть несколько.
        supply(world, *request, best.to, {best.event});
        for (const int32_t c : best.cells) {
            if (!tiles[c].built) {
                tiles[c].price *= 0.4;
                tiles[c].built = true;
            }
        }
        world.roads.push_back(std::move(best));
    }
}

} // namespace genesis
