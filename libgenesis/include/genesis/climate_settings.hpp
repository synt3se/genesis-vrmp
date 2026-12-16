#pragma once

#include <cstdint>

namespace genesis {

struct ClimateSettings {
    // Ползунок меняет масштаб поля осадков. Берега и форма гор остаются прежними.
    int32_t biomeScale = 110;
    float temperature = 16.0f;  // Температура на высоте 0.25, в градусах Цельсия.
    int32_t wind = 0;           // -1 на запад, 0 без переноса, 1 на восток.
};

} // namespace genesis
