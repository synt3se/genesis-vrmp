#include "cartography/terrain_color.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstddef>
#include <span>

#include "genesis/grid.hpp"
#include "genesis/world.hpp"

namespace genesis {
namespace {

struct ColorStop {
    float position;
    Rgb color;
};

// Обе шкалы начинаются у береговой линии. В воде растёт глубина, на суше - высота.
constexpr ColorStop kWater[] = {
    {0.00f, {104, 178, 204}},
    {0.35f, {56, 128, 178}},
    {1.00f, {22, 54, 104}}
};

constexpr ColorStop kLand[] = {
    {0.00f, {226, 212, 164}},
    {0.05f, {148, 184, 104}},
    {0.30f, {92, 146, 76}},
    {0.55f, {156, 150, 98}},
    {0.75f, {136, 116, 96}},
    {0.90f, {176, 172, 166}},
    {1.00f, {246, 246, 246}}
};

uint8_t channel(float value) {
    return static_cast<uint8_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
}

Rgb sampleGradient(std::span<const ColorStop> stops, float position) {
    if (position <= stops.front().position) {
        return stops.front().color;
    }

    for (std::size_t i = 1; i < stops.size(); ++i) {
        const auto& left = stops[i - 1];
        const auto& right = stops[i];
        if (position <= right.position) {
            const float t = (position - left.position) / (right.position - left.position);
            const auto mix = [t](float a, float b) { return channel(std::lerp(a, b, t)); };
            return {
                mix(left.color.r, right.color.r),
                mix(left.color.g, right.color.g),
                mix(left.color.b, right.color.b)
            };
        }
    }
    return stops.back().color;
}

float elevationAt(const World& world, int32_t x, int32_t y) {
    // Продлеваем край карты. Подстановка нуля создала бы ложный обрыв вдоль рамки.
    x = std::clamp(x, 0, world.spec.width - 1);
    y = std::clamp(y, 0, world.spec.height - 1);
    return world.elevation[idx(x, y, world.spec.width)];
}

} // namespace

Rgb oceanColor(float relativeDepth) {
    return sampleGradient(kWater, relativeDepth);
}

float waterShade(const World& world, int32_t cell, const MapStyle& style) {
    const auto x = cellX(cell, world.spec.width);
    const auto y = cellY(cell, world.spec.width);
    const float maxRise = (1.0f - world.seaLevel) * style.reliefExaggeration;

    // Идём от поверхности воды к солнцу. При угле 45 градусов за диагональный
    // шаг луч поднимается на sqrt(2) в тех же единицах, что и высота берега.
    for (int32_t step = 1; step <= std::min(x, y); ++step) {
        const float rayRise = step * std::numbers::sqrt2_v<float>;
        if (rayRise >= maxRise) { break; }

        const auto shore = idx(x - step, y - step, world.spec.width);
        const float rise = (world.elevation[shore] - world.seaLevel) * style.reliefExaggeration;
        if (rise > rayRise) {
            // Ограничиваем контраст, чтобы на затенённом участке всё ещё читалась глубина.
            constexpr float kShadowStrength = 0.4f;
            const float ambient = std::clamp(style.ambient, 0.0f, 1.0f);
            return 1.0f - kShadowStrength * (1.0f - ambient);
        }
    }
    return 1.0f;
}

float terrainShade(const World& world, int32_t cell, const MapStyle& style) {
    const auto x = cellX(cell, world.spec.width);
    const auto y = cellY(cell, world.spec.width);

    // Между левым и правым соседом две клетки, отсюда множитель 0.5.
    const float scale = 0.5f * style.reliefExaggeration;
    const float dx = (elevationAt(world, x + 1, y) - elevationAt(world, x - 1, y)) * scale;
    const float dy = (elevationAt(world, x, y + 1) - elevationAt(world, x, y - 1)) * scale;

    // Y растёт к югу. Направление к источнику на северо-западе равно
    // (-0.5, -0.5, kLightZ), а нормаль к склону пропорциональна (-dx, -dy, 1).
    constexpr float kLightZ = 0.70710678f; // sin(45)
    const float normalLength = std::sqrt(dx * dx + dy * dy + 1.0f);
    const float direct = std::max(0.0f, (0.5f * dx + 0.5f * dy + kLightZ) / normalLength);
    const float ambient = std::clamp(style.ambient, 0.0f, 1.0f);

    // Равнина должна сохранять исходную палитру при любой настройке рассеянного света.
    const float flatLight = ambient + (1.0f - ambient) * kLightZ;
    return (ambient + (1.0f - ambient) * direct) / flatLight;
}

Rgb terrainColor(const World& world, int32_t cell, const MapStyle& style) {
    const float height = world.elevation[cell];
    const float sea = world.seaLevel;

    Rgb base{};
    float shade = 1.0f;
    if (world.isWater(cell)) {
        const float depth = sea > 0.0f ? std::max(0.0f, sea - height) / sea : 0.0f;
        base = oceanColor(depth);
        shade = waterShade(world, cell, style);
    } else {
        const float altitude = sea < 1.0f ? (height - sea) / (1.0f - sea) : 0.0f;
        base = sampleGradient(kLand, altitude);
        shade = terrainShade(world, cell, style);
    }
    return {channel(base.r * shade), channel(base.g * shade), channel(base.b * shade)};
}

} // namespace genesis
