#pragma once

#include <cstdint>
#include <vector>

namespace genesis {

struct RiverSegment {
    int32_t from = 0;
    int32_t to = -1;  // На границе русло выходит за карту.
    float width = 0.0f;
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

} // namespace genesis
