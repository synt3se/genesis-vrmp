#pragma once

#include <cstdint>

namespace genesis {

    struct World;

    struct Rgb {
        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;
    };

    struct MapStyle {
        // Усиливает уклон при расчёте света. Высоты клеток остаются прежними.
        float reliefExaggeration = 30.0f;

        // Доля рассеянного света. При 1.0 оба склона освещены одинаково.
        float ambient = 0.35f;

        bool operator==(const MapStyle&) const = default;
    };

    Rgb oceanColor(float relativeDepth);
    float waterShade(const World& world, int32_t cell, const MapStyle& style);

    // Итоговый цвет клетки для режима цветной карты.
    Rgb terrainColor(const World& world, int32_t cell, const MapStyle& style);

    // Множитель яркости для суши. На равнине равен 1, чтобы сохранить цвет исходного тайла.
    float terrainShade(const World& world, int32_t cell, const MapStyle& style);

} // namespace genesis
