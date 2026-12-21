#pragma once

#include <cstdint>

namespace genesis {

// Температура воздуха в °C, влажность в долях от 0 до 1.
struct Climate {
    static constexpr float minTemperature = -20.f;
    static constexpr float maxTemperature = 40.f;
    static constexpr float defaultBaseTemperature = 14.f;

    float temperature;
    float humidity;

    bool operator==(const Climate&) const = default;
};

enum class Biome : uint8_t { Lake, Sea, Meadow, Forest, Beach, Swamp, Desert, Taiga, Mountain };

} // namespace genesis
