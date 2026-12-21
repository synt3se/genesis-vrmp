#include "genesis/world.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <set>
#include <span>
#include <tuple>
#include <utility>

#include "genesis/scrolling_hydrology.hpp"
#include "supply.hpp"

namespace genesis {
namespace {

// Цены в сотых долях стоимости шага по лугу. Смена сезона не влияет на дороги.
int price(Biome biome) {
    switch (biome) {
    case Biome::Meadow: return 100;
    case Biome::Beach: return 150;
    case Biome::Desert: return 180;
    case Biome::Forest:
    case Biome::Taiga: return 200;
    case Biome::Swamp: return 400;
    case Biome::Mountain: return 700;
    case Biome::Lake:
    case Biome::Sea: return 0;
    }
    return 0;
}

using RoadEdges = std::set<std::pair<int, int>>;
// Стоимость строительства в единицах проезда по ровному лугу.
constexpr int kBuildFactor = 3; // 1 - weak, 10 - use only built roads

struct Tile {
    int32_t worldCell;
    int price;
    int height;
    bool river;
    Resource deposit = Resource::None;

    [[nodiscard]] bool dry() const { return price != 0 && !river; }
};

struct Trace {
    int cost = std::numeric_limits<int>::max();
    int previous = -1;
    int bridge = -1;
};

// Поиск видит только конечную карту или группу до 2 × 2 соседних районов.
// Нумерация клеток и разрешение ничьих не зависят от границ окна камеры.
class Planner {
public:
    Planner(World& world, int offset, GridSize size) : world_(world), size_(size), trace_(size.area()) {
        tiles_.reserve(size.area());
        for (int y = 0; y < size.height; ++y) {
            for (int x = 0; x < size.width; ++x) {
                const int cell = offset + idx(x, y, world.size.width);
                // 40 × уклон × длина шага = 40 × перепад высот.
                const int height = static_cast<int>(std::lround(4000.f * world.terrain.elevation[cell]));
                tiles_.push_back({cell, price(world.biomeAt(cell)), height, world.hydro.isRiver(cell)});
            }
        }
    }

    void build(std::vector<int> villages, SupplyDistrict& district) {
        const auto first = world_.roads.size();
        bool stone = false, iron = false;
        for (int i = 0; i < size_.area(); ++i) {
            auto& tile = tiles_[i];
            if (tile.price != price(Biome::Mountain) || tile.river) { continue; }
            const auto nearby = [&](int village) {
                const int dx = cellX(i, size_.width) - cellX(village, size_.width);
                const int dy = cellY(i, size_.width) - cellY(village, size_.width);
                return dx * dx + dy * dy <= 10 * 10;
            };
            if (std::any_of(villages.begin(), villages.end(), nearby)) { continue; }
            tile.deposit = world_.potentialResourceAt(tile.worldCell);
            stone |= tile.deposit == Resource::Stone;
            iron |= tile.deposit == Resource::Iron;
        }

        // Растим дерево до ближайшей ещё не подключённой деревни. Каждая
        // сухая клетка готового пути может стать началом новой ветви.
        std::sort(villages.begin(), villages.end(), std::greater<>());
        while (!villages.empty()) {
            std::vector<int> network{villages.back()};
            villages.pop_back();
            while (!villages.empty()) {
                const int end = connect(network, villages);
                if (end < 0) { break; } // Для остальных островов начнём свои деревья.
                std::erase(villages, end);
            }
            // Если месторождение уже на дороге, connect вернёт клетку,
            // но не добавит отдельную ветку в список дорог.
            const auto supply = [&](Resource resource) {
                const int end = connect(network, {}, resource);
                if (end >= 0) { district.deposits.push_back(tiles_[end].worldCell); }
            };
            if (stone) { supply(Resource::Stone); }
            if (iron) { supply(Resource::Iron); }
        }
        for (auto r = first; r < world_.roads.size(); ++r) {
            district.paths.push_back(world_.roads[r].cells);
        }
    }

    int connect(std::vector<int>& network, std::span<const int> targets,
                Resource deposit = Resource::None, const RoadEdges* built = nullptr) {
        // A* с нижней оценкой по ровному лугу. Для месторождений неизвестно,
        // какая клетка выгоднее, поэтому используем Дейкстру (оценка 0).
        const auto estimate = [&](int cell) {
            if (targets.empty()) { return 0; }
            int best = std::numeric_limits<int>::max();
            for (int target : targets) {
                const int dx = std::abs(cellX(cell, size_.width) - cellX(target, size_.width));
                const int dy = std::abs(cellY(cell, size_.width) - cellY(target, size_.width));
                best = std::min(best, 100 * std::max(dx, dy) + 41 * std::min(dx, dy));
            }
            return best;
        };
        using Entry = std::tuple<int, int, int>; // Полная оценка, остаток, индекс.
        std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
        std::fill(trace_.begin(), trace_.end(), Trace{});
        for (int cell : network) {
            trace_[cell].cost = 0;
            const int h = estimate(cell);
            queue.emplace(h, h, cell);
        }
        while (!queue.empty()) {
            const auto [total, remaining, cell] = queue.top();
            queue.pop();
            const int cost = total - remaining;
            if (cost != trace_[cell].cost) { continue; }
            if (deposit == Resource::None ? remaining == 0 : tiles_[cell].deposit == deposit) {
                record(network, cell, deposit);
                return cell;
            }
            const int x = cellX(cell, size_.width), y = cellY(cell, size_.width);
            for (const int next : neighbors8(size_, cell)) {
                if (next < 0 || !tiles_[next].price) { continue; }
                const int dx = cellX(next, size_.width) - x, dy = cellY(next, size_.width) - y;
                const bool diagonal = dx && dy;
                int end = next, bridge = -1;
                if (tiles_[next].river) {
                    // Мост — единый переход. В русле нельзя повернуть или продолжить путь по воде.
                    if (diagonal || !inBounds(x + 2 * dx, y + 2 * dy, size_.width, size_.height)) { continue; }
                    end = cell + 2 * (next - cell);
                    if (!tiles_[end].dry()) { continue; }
                    bridge = next;
                } else if (diagonal && (!tiles_[cell + dx].dry() || !tiles_[cell + dy * size_.width].dry())) {
                    continue;
                }

                int step = stepCost(cell, next, diagonal);
                if (bridge >= 0) { step += 600 + stepCost(bridge, end, false); }
                // По готовому участку платим только за проезд. Мост должен совпасть целиком.
                if (built) {
                    const auto paved = [&](int a, int b) {
                        return built->contains(std::minmax(tiles_[a].worldCell, tiles_[b].worldCell));
                    };
                    const bool reuse = paved(cell, next) && (bridge < 0 || paved(next, end));
                    if (reuse) {
                        step = roadLength(diagonal, bridge >= 0);
                    } else {
                        step *= kBuildFactor;
                    }
                }
                const int newCost = cost + step;
                if (newCost >= trace_[end].cost) { continue; }
                trace_[end] = {newCost, cell, bridge};
                const int h = estimate(end);
                queue.emplace(newCost + h, h, end);
            }
        }
        return -1;
    }

private:
    int stepCost(int from, int to, bool diagonal) const {
        const auto& a = tiles_[from];
        const auto& b = tiles_[to];
        const int mean = (a.price + b.price) / 2;
        return (diagonal ? mean * 141 / 100 : mean) + std::abs(a.height - b.height);
    }

    void record(std::vector<int>& network, int end, Resource deposit) {
        if (trace_[end].previous < 0) { return; } // Месторождение уже на пути.
        Road road;
        road.destination = deposit;
        for (int c = end; c >= 0; c = trace_[c].previous) {
            road.cells.push_back(tiles_[c].worldCell);
            if (trace_[c].previous >= 0) { network.push_back(c); }
            const int bridge = trace_[c].bridge;
            if (bridge >= 0) { road.cells.push_back(tiles_[bridge].worldCell); }
        }
        std::reverse(road.cells.begin(), road.cells.end());
        world_.roads.push_back(std::move(road));
    }

    World& world_;
    GridSize size_;
    std::vector<Tile> tiles_;
    std::vector<Trace> trace_;
};

} // namespace

void RoadCache::clear() {
    entries_.clear();
    order_.clear();
    hits_ = 0;
}

void buildRoads(World& world, bool scrolling, int32_t padding, RoadCache* cache) {
    world.roads.clear();
    world.supplies.clear();
    if (world.settlements.empty()) { return; }
    if (!scrolling) {
        SupplyDistrict district;
        std::vector<int> villages;
        for (const auto& village : world.settlements) {
            villages.push_back(village.center);
            district.villages.push_back(&village);
        }
        Planner(world, 0, world.size).build(std::move(villages), district);
        resolveSupplies(world, district);
        return;
    }

    // Первый полностью загруженный район, в том числе к западу и северу от нуля.
    constexpr int side = kDistrictSide;
    const int left = (side - world.origin.x % side) % side;
    const int top = (side - world.origin.y % side) % side;
    const GridSize count{(world.size.width - left) / side, (world.size.height - top) / side};
    const auto visible = [&](int x, int y, int extra = 0) {
        const int x0 = left + x * side, y0 = top + y * side;
        const int inset = padding - extra;
        return x0 + side > inset && x0 < world.size.width - inset &&
               y0 + side > inset && y0 < world.size.height - inset;
    };
    std::vector<std::vector<int>> districts(count.area());
    std::vector<SupplyDistrict> supplies(count.area());
    for (const auto& village : world.settlements) {
        const int x = cellX(village.center, world.size.width) - left;
        const int y = cellY(village.center, world.size.width) - top;
        if (inBounds(x, y, count.width * side, count.height * side)) {
            // Даже для диагонали, подъезда с востока к южной дороге и
            // снабжения достаточно одного кольца соседей вокруг экрана.
            if (!visible(x / side, y / side, side)) { continue; }
            const int i = idx(x / side, y / side, count.width);
            districts[i].push_back(idx(x % side, y % side, side));
            supplies[i].villages.push_back(&village);
        }
    }
    // У границы окна ещё могут измениться русла, берег и доступ к древесине.
    // Южный путь опирается на широтные дороги в обеих строках, поэтому
    // ему нужны ещё по одному полному району слева и справа.
    const int margin = std::max(kRiverPadding, world.water.seaSpan()) + 20;
    const auto cached = [&](int offset, GridSize size, int dx, int dy, SupplyDistrict* local, auto&& build) {
        const int stride = world.size.width;
        const int x = cellX(offset, stride), y = cellY(offset, stride);
        const int horizontal = margin + (dx == 0 && dy == 1 ? side : 0);
        if (!cache || x < horizontal || x + size.width > stride - horizontal ||
            y < margin || y + size.height > world.size.height - margin) {
            build();
            return;
        }

        const RoadCache::Key key{world.origin.x + x, world.origin.y + y, dx, dy};
        const auto first = world.roads.size();
        if (const auto found = cache->entries_.find(key); found != cache->entries_.end()) {
            ++cache->hits_;
            const auto& entry = found->second;
            // При прокрутке меняется начало окна, при масштабировании — и его ширина.
            const auto rebase = [&](int c) {
                const int relative = c - entry.offset;
                return offset + idx(cellX(relative, entry.stride), cellY(relative, entry.stride), stride);
            };
            for (const auto& road : entry.roads) {
                auto& cells = world.roads.emplace_back(road).cells;
                for (auto& c : cells) { c = rebase(c); }
                if (local) { local->paths.push_back(cells); }
            }
            if (local) {
                for (int c : entry.deposits) { local->deposits.push_back(rebase(c)); }
            }
            return;
        }

        build();
        // Хватает и для максимального окна с межрайонными дорогами.
        constexpr std::size_t capacity = 2048;
        if (cache->entries_.size() == capacity) {
            cache->entries_.erase(cache->order_.front());
            cache->order_.pop_front();
        }
        auto& entry = cache->entries_[key];
        cache->order_.push_back(key);
        entry.offset = offset;
        entry.stride = stride;
        entry.roads.assign(world.roads.begin() + first, world.roads.end());
        if (local) { entry.deposits = local->deposits; }
    };

    RoadEdges built, eastWest;
    const auto remember = [&](RoadEdges& edges, std::size_t first, bool show) {
        for (auto r = first; r < world.roads.size(); ++r) {
            const auto& cells = world.roads[r].cells;
            for (std::size_t j = 1; j < cells.size(); ++j) {
                edges.insert(std::minmax(cells[j - 1], cells[j]));
            }
        }
        // Скрытые дороги влияют на соседей, но не попадают в отрисовку.
        if (!show) { world.roads.resize(first); }
    };

    enum class Pass { Local, Across, South };
    const auto plan = [&](int i, Pass pass) {
        if (districts[i].empty()) { return; }
        const int x = cellX(i, count.width), y = cellY(i, count.width);
        const int offset = idx(left + x * side, top + y * side, world.size.width);
        const bool onScreen = visible(x, y);
        if (pass == Pass::Local) {
            const auto first = world.roads.size();
            cached(offset, {side, side}, 0, 0, &supplies[i], [&] {
                Planner(world, offset, {side, side}).build(districts[i], supplies[i]);
            });
            remember(built, first, onScreen);
            return;
        }

        // На восток и в следующую строку — каждую пару проверяем ровно раз.
        const auto join = [&](int dx, int dy) {
            if (!inBounds(x + dx, y + dy, count.width, count.height)) { return; }
            const int j = idx(x + dx, y + dy, count.width);
            const auto& neighbor = districts[j];
            if (neighbor.empty()) { return; }
            bool inView = onScreen || visible(x + dx, y + dy);
            if (dx && dy) {
                // Диагональ нужна, только когда оба промежуточных района пусты.
                // Дорога может пройти через любой из них за пределами районов с деревнями.
                if (!districts[idx(x + dx, y, count.width)].empty() ||
                    !districts[idx(x, y + dy, count.width)].empty()) { return; }
                inView |= visible(x + dx, y) || visible(x, y + dy);
            }
            if (!inView && dy != 0) { return; }
            const int startX = dx < 0 ? side : 0;
            const int targetX = dx > 0 ? side : 0;
            const GridSize size{side * (1 + std::abs(dx)), side * (1 + dy)};
            std::vector<int> starts, targets;
            for (int c : districts[i]) {
                starts.push_back(idx(startX + cellX(c, side), cellY(c, side), size.width));
            }
            for (int c : neighbor) {
                targets.push_back(idx(targetX + cellX(c, side), dy * side + cellY(c, side), size.width));
            }
            const auto first = world.roads.size();
            cached(offset - startX, size, dx, dy, nullptr, [&] {
                Planner(world, offset - startX, size).connect(starts, targets, Resource::None, &built);
            });
            if (inView && world.roads.size() > first) {
                supplies[i].links.emplace_back(&supplies[j], first);
                supplies[j].links.emplace_back(&supplies[i], first);
            }
            if (dy == 0) { remember(eastWest, first, inView); }
        };

        if (pass == Pass::Across) {
            join(1, 0);
            join(1, 1);
            join(-1, 1);
        } else {
            join(0, 1);
        }
    };

    // Внутри прохода все маршруты видят одну и ту же сеть. Иначе при
    // прокрутке состав уже построенных дорог зависел бы от границ окна.
    for (Pass pass : {Pass::Local, Pass::Across, Pass::South}) {
        if (pass == Pass::South) { built.merge(eastWest); }
        for (int i = 0; i < count.area(); ++i) { plan(i, pass); }
    }
    for (int i = 0; i < count.area(); ++i) {
        if (!districts[i].empty() && visible(cellX(i, count.width), cellY(i, count.width))) {
            resolveSupplies(world, supplies[i]);
        }
    }
}

} // namespace genesis
