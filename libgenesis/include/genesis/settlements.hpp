#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <tuple>
#include <vector>

namespace genesis {

struct World;
enum class Resource : uint8_t { None, Timber, Grain, Stone, Iron };

inline constexpr int kDistrictSide = 128;
inline constexpr int kMaxVillagesPerDistrict = 4;
inline constexpr float kDefaultPopulationDensity = .75f;

// Все индексы относятся к массивам текущего мира. Доступ к ресурсам
// измеряется от границы поселения шагами по сторонам клеток.
struct Settlement {
    int32_t center = -1;
    std::vector<int32_t> cells;
    int32_t field = -1;
    int32_t timber = -1;
    int32_t fieldSteps = 0;
    int32_t timberSteps = 0;

    bool operator==(const Settlement&) const = default;
};

// Подходящее место и порог плотности, при превышении которого оно заселяется.
struct SettlementSite {
    Settlement village;
    float threshold;
};

struct Road {
    std::vector<int32_t> cells;
    Resource destination = Resource::None; // Между поселениями либо к камню или руде.

    bool operator==(const Road&) const = default;
};

struct SupplyRoute {
    int32_t deposit = -1; // Клетка месторождения или -1, если дороги нет.
    int32_t via = -1;     // Центр первой деревни по пути или -1 при прямом доступе.

    bool operator==(const SupplyRoute&) const = default;
};

struct VillageSupply {
    SupplyRoute stone;
    SupplyRoute iron;

    bool operator==(const VillageSupply&) const = default;
};

// Один кэш на мир. При изменении зерна, настроек или плотности его очищают.
class RoadCache {
public:
    void clear();
    [[nodiscard]] std::size_t hits() const { return hits_; }

private:
    friend void buildRoads(World&, bool, int32_t, RoadCache*);
    using Key = std::tuple<int32_t, int32_t, int, int>; // Начало района в мире и направление.
    struct Entry {
        int offset, stride;
        std::vector<Road> roads;
        std::vector<int> deposits;
    };
    std::map<Key, Entry> entries_;
    std::deque<Key> order_;
    std::size_t hits_ = 0;
};

void placeSettlements(World& world);
// Выбор по готовым площадкам без нового поиска полей и леса.
bool selectSettlements(World& world);
// В прокручиваемом окне padding исключает невидимые районы из расчёта дорог.
void buildRoads(World& world, bool scrolling, int32_t padding = 0, RoadCache* cache = nullptr);

} // namespace genesis
