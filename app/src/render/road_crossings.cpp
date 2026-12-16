#include "render/road_crossings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <compare>
#include <cstdint>
#include <map>
#include <numbers>
#include <numeric>
#include <utility>

#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

// Клетки снимка соединены с одним из восьми соседей. Направления считаем по часовой стрелке от востока.
int ray(int from, int to, int width) {
    constexpr std::array<int, 9> compass{5, 6, 7, 4, -1, 0, 3, 2, 1};
    const int dx = cellX(to, width) - cellX(from, width);
    const int dy = cellY(to, width) - cellY(from, width);
    return compass[(dy + 1) * 3 + dx + 1];
}

bool crossesAtCell(uint8_t river, int enter, int leave) {
    if (enter == leave || (river & ((1 << enter) | (1 << leave)))) { return false; }
    // Лучи дороги делят окружность на две открытые дуги. Русло должно выходить на обе стороны.
    const auto [low, high] = std::minmax(enter, leave);
    bool inside = false, outside = false;
    for (int direction = 0; direction < 8; ++direction) {
        if ((river & (1 << direction)) == 0) { continue; }
        if (low < direction && direction < high) { inside = true; }
        else { outside = true; }
    }
    return inside && outside;
}

struct CrossingKey {
    int twiceX, twiceY;
    int dx, dy;
    auto operator<=>(const CrossingKey&) const = default;
};

} // namespace

bool RoadCrossing::onRoad(int roadNumber) const {
    return roadNumber == 0 || std::binary_search(roads.begin(), roads.end(), roadNumber);
}

std::vector<RoadCrossing> findRoadCrossings(const VisualMap& map) {
    const int width = map.width;
    const int height = map.height;
    if (width <= 0 || height <= 0 || map.roads.empty()) { return {}; }
    const World* world = map.generatedWorld();

    std::vector<uint8_t> riverRays;
    if (!world) {
        riverRays.resize(static_cast<std::size_t>(width) * height);
        for (const auto& river : map.rivers) {
            riverRays[river.from] |= 1 << ray(river.from, river.to, width);
            riverRays[river.to] |= 1 << ray(river.to, river.from, width);
        }
    }

    std::map<CrossingKey, std::vector<int>> routes;
    const auto add = [&](int x2, int y2, int a, int b, int roadNumber) {
        // Один и тот же настил узнаётся и при проезде по общему участку в обратную сторону.
        const auto [from, to] = std::minmax(a, b);
        const int dx = cellX(to, width) - cellX(from, width);
        const int dy = cellY(to, width) - cellY(from, width);
        const int divisor = std::gcd(dx, dy);
        auto& numbers = routes[{x2, y2, dx / divisor, dy / divisor}];
        if (numbers.empty() || numbers.back() != roadNumber) { numbers.push_back(roadNumber); }
    };

    for (std::size_t i = 0; i < map.roads.size(); ++i) {
        const auto& road = map.roads[i].cells;
        const int number = static_cast<int>(i + 1);
        for (std::size_t j = 1; j < road.size(); ++j) {
            const int a = road[j - 1], b = road[j];
            const int ax = cellX(a, width), ay = cellY(a, width);
            const int bx = cellX(b, width), by = cellY(b, width);
            // У сгенерированной дороги каждый шаг через русло уже проверен при прокладке.
            // Снимку без модели стока остаётся геометрическая проверка.
            if (world) {
                if (j + 1 < road.size() && world->hydro.isRiver(b)) {
                    add(2 * bx + 1, 2 * by + 1, a, road[j + 1], number);
                }
                continue;
            }
            if (ax != bx && ay != by) {
                // Проверяем вторую диагональ квадрата. У двух пересекающихся рёбер нет общей клетки.
                const int c = idx(bx, ay, width), d = idx(ax, by, width);
                if (riverRays[c] & (1 << ray(c, d, width))) {
                    add(ax + bx + 1, ay + by + 1, a, b, number);
                }
            }
            if (j + 1 < road.size() && riverRays[b] &&
                crossesAtCell(riverRays[b], ray(b, a, width), ray(b, road[j + 1], width))) {
                add(2 * bx + 1, 2 * by + 1, a, road[j + 1], number);
            }
        }
    }

    std::vector<RoadCrossing> crossings;
    crossings.reserve(routes.size());
    for (auto& [key, numbers] : routes) {
        const double degrees = std::atan2(key.dy, key.dx) * 180.0 / std::numbers::pi;
        crossings.push_back({key.twiceX * 0.5f, key.twiceY * 0.5f, degrees, std::move(numbers)});
    }
    return crossings;
}

} // namespace genesis
