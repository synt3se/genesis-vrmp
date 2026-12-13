#pragma once

#include <cstdint>

namespace genesis {

    struct TerrainSettings {
        float frequency = 0.035f;   // Частота первой октавы на клетку.
        int32_t octaves = 5;
        float gain = 0.5f;          // Множитель амплитуды следующей октавы.
        float lacunarity = 2.0f;    // Множитель частоты следующей октавы.
    };

} // namespace genesis
