#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "genesis/settlements.hpp"

namespace genesis {

// В сотых долях шага по готовой дороге. Мост проезжают целиком.
constexpr int roadLength(bool diagonal, bool bridge) {
    return bridge ? 200 : diagonal ? 141 : 100;
}

// В конечном мире вся карта образует один район. При прокрутке храним
// местные пути даже там, где они не попадут в изображение.
struct SupplyDistrict {
    std::vector<const Settlement*> villages;
    std::vector<int> deposits;
    std::vector<std::vector<int>> paths;
    std::vector<std::pair<const SupplyDistrict*, std::size_t>> links;
};

void resolveSupplies(World& world, const SupplyDistrict& district);

} // namespace genesis
