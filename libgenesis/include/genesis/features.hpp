#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace genesis {

using EventId = int32_t;
inline constexpr EventId kNoEvent = -1;

enum class Resource : uint8_t { None, Ore, Fish, Timber, Stone };

inline constexpr int32_t kResourceCount = static_cast<int32_t>(Resource::Stone) + 1;

struct RiverSegment {
    int32_t from = 0;
    int32_t to = -1;  // На границе русло выходит за карту.
    float width = 0.0f;
};

struct RoadPath {
    std::vector<int32_t> cells;
    int32_t from = -1;
    int32_t to = -1;
    double cost = 0.0;
    EventId event = kNoEvent;
};

inline constexpr int32_t kWaterOutlet = -2;

struct Hydrology {
    // -1 обозначает выход с суши за край карты, -2 — приёмник в море или озере.
    std::vector<int32_t> downstream;
    std::vector<double> flow;
    std::vector<uint8_t> channel;  // Русло продолжается и ниже порога, нужного для истока.
    std::vector<RiverSegment> rivers;

    [[nodiscard]] bool isRiver(int32_t cell) const {
        return channel[cell] != 0;
    }
};

struct Settlement {
    std::string name;
    std::array<int32_t, kResourceCount> stock{};
    Resource specialty = Resource::None;
    Resource demand = Resource::None;
    EventId event = kNoEvent;
};

struct Trade {
    int32_t buyer = -1;
    int32_t supplier = -1;  // Спрос сохраняется и при отсутствии доступного пути.
    Resource goods = Resource::None;
    EventId event = kNoEvent;
};

} // namespace genesis
