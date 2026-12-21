#pragma once

#include <cstdint>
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

void placeSettlements(World& world);
// Выбор по готовым площадкам без нового поиска полей и леса.
bool selectSettlements(World& world);
// В прокручиваемом окне padding исключает невидимые районы из расчёта дорог.
void buildRoads(World& world, bool scrolling, int32_t padding = 0);

} // namespace genesis
