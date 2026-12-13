#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>

namespace genesis {

// Ищем самую высокую отметку рельефа, на которой вода ещё укладывается в лимит.
// Нулевая высота тоже может быть затоплена, поэтому сухая карта даёт nullopt.
[[nodiscard]] inline std::optional<float> findSeaLevel(std::span<const float> elevation,
                                                       double waterFraction) {
    std::map<float, int32_t> cellsAtHeight;
    for (float height : elevation) {
        ++cellsAtHeight[height];
    }

    const double area = static_cast<double>(elevation.size());
    int32_t flooded = 0;
    std::optional<float> level;
    for (const auto& [height, count] : cellsAtHeight) {
        // Плато затапливается целиком. Сравнение долей не теряет клетку
        // из-за округления произведения, например 0.29 * 100.
        if ((flooded + count) / area > waterFraction) {
            break;
        }
        flooded += count;
        level = height;
    }
    return level;
}

} // namespace genesis
