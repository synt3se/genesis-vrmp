#include "cartography/map_image.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

#include "genesis/grid.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

struct ColorStop {
    float position;
    Pixel color;
};

// Обе шкалы начинаются у береговой линии. В воде растёт глубина, на суше - высота.
constexpr ColorStop kWater[] = {
    {0.00f, {104, 178, 204, 255}},
    {0.35f, {56, 128, 178, 255}},
    {1.00f, {22, 54, 104, 255}}
};

constexpr ColorStop kLand[] = {
    // Уровень равнин близок к воде. Песчаный оттенок оставляем у самой кромки.
    {0.00f, {226, 212, 164, 255}},
    {0.0007f, {177, 200, 125, 255}},
    {0.014f, {147, 186, 101, 255}},
    {0.15f, {98, 157, 89, 255}},
    {0.32f, {76, 132, 79, 255}},
    {0.55f, {156, 150, 98, 255}},
    {0.75f, {136, 116, 96, 255}},
    {0.90f, {176, 172, 166, 255}},
    {1.00f, {246, 246, 246, 255}}
};

uint8_t channel(float value) {
    return static_cast<uint8_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
}

Pixel sampleGradient(std::span<const ColorStop> stops, float position) {
    if (position <= stops.front().position) {
        return stops.front().color;
    }

    for (std::size_t i = 1; i < stops.size(); ++i) {
        const auto& left = stops[i - 1];
        const auto& right = stops[i];
        if (position <= right.position) {
            const float t = (position - left.position) / (right.position - left.position);
            return mixRgb(left.color, right.color, t);
        }
    }
    return stops.back().color;
}

float surfaceAt(const VisualMap& map, int32_t x, int32_t y) {
    // Продлеваем край карты. Подстановка нуля создала бы ложный обрыв вдоль рамки.
    x = std::clamp(x, 0, map.width - 1);
    y = std::clamp(y, 0, map.height - 1);
    // При расчёте уклона берега учитываем поверхность воды, как в 3D.
    const auto cell = idx(x, y, map.width);
    return map.elevation[cell] + map.waterDepthAt(cell);
}

float waterShade(const VisualMap& map, int32_t cell, const MapStyle& style) {
    const auto x = cellX(cell, map.width);
    const auto y = cellY(cell, map.width);
    const float maxRise = (1.0f - map.level.value_or(0.0f)) * style.reliefExaggeration;

    // Идём от поверхности воды к солнцу. При угле 45 градусов за диагональный
    // шаг луч поднимается на sqrt(2) в тех же единицах, что и высота берега.
    for (int32_t step = 1; step <= std::min(x, y); ++step) {
        const float rayRise = step * std::numbers::sqrt2_v<float>;
        if (rayRise >= maxRise) { break; }

        const auto shore = idx(x - step, y - step, map.width);
        const float rise = (map.elevation[shore] - map.level.value_or(0.0f)) * style.reliefExaggeration;
        if (rise > rayRise) {
            // Ограничиваем контраст, чтобы на затенённом участке всё ещё читалась глубина.
            constexpr float kShadowStrength = 0.4f;
            const float ambient = std::clamp(style.ambient, 0.0f, 1.0f);
            return 1.0f - kShadowStrength * (1.0f - ambient);
        }
    }
    return 1.0f;
}

float terrainShade(const VisualMap& map, int32_t cell, const MapStyle& style) {
    const auto x = cellX(cell, map.width);
    const auto y = cellY(cell, map.width);

    // Между левым и правым соседом две клетки, отсюда множитель 0.5.
    const float scale = 0.5f * style.reliefExaggeration;
    const float dx = (surfaceAt(map, x + 1, y) - surfaceAt(map, x - 1, y)) * scale;
    const float dy = (surfaceAt(map, x, y + 1) - surfaceAt(map, x, y - 1)) * scale;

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

Pixel terrainColor(const VisualMap& map, int32_t cell, const MapStyle& style) {
    const float height = map.elevation[cell];
    const float sea = map.level.value_or(0.0f);

    Pixel base{};
    float shade = 1.0f;
    if (map.isWater(cell)) {
        const float depth = sea > 0.0f ? map.waterDepthAt(cell) / sea : 0.0f;
        base = sampleGradient(kWater, depth);
        shade = waterShade(map, cell, style);
    } else {
        const float altitude = sea < 1.0f ? (height - sea) / (1.0f - sea) : 0.0f;
        base = sampleGradient(kLand, altitude);
        shade = terrainShade(map, cell, style);
    }
    return {channel(base[0] * shade), channel(base[1] * shade), channel(base[2] * shade), 255};
}

Pixel waterColor(const VisualMap& map, int32_t cell) {
    constexpr Pixel ground{86, 90, 77, 255};
    constexpr Pixel coast{91, 158, 190, 255}, deepSea{27, 55, 100, 255};
    constexpr Pixel shallowLake{101, 202, 180, 255}, deepLake{29, 122, 129, 255};
    if (!map.isWater(cell)) { return ground; }

    const float depth = map.waterDepthAt(cell);
    const float weight = depth / (depth + 0.045f);
    return map.isOcean(cell) ? mixRgb(coast, deepSea, weight) : mixRgb(shallowLake, deepLake, weight);
}

Pixel grayscale(float value) {
    const auto gray = channel(value * 255.f);
    return {gray, gray, gray, 255};
}

template<class ColorAt>
PixelImage paintCells(const VisualMap& map, ColorAt colorAt) {
    PixelImage image{map.width, map.height, {}};
    image.pixels.reserve(map.elevation.size());
    for (int32_t cell = 0; cell < map.width * map.height; ++cell) {
        image.pixels.push_back(colorAt(cell));
    }
    return image;
}

PixelImage paintNoise(const VisualMap& map, float TerrainSample::*field) {
    const auto* world = map.generatedWorld();
    if (!world || world->terrain.samples.size() != map.elevation.size()) { return {}; }
    return paintCells(map, [&](int32_t cell) {
        return grayscale((world->terrain.samples[cell].*field + 1.f) * .5f);
    });
}

} // namespace

PixelImage paintMap(const VisualMap& map, const MapDisplay& display) {
    if (!map.hasElevation()) { return {}; }
    switch (display.layer) {
    case MapLayer::Terrain:
        return paintCells(map, [&](int32_t cell) { return terrainColor(map, cell, display.style); });
    case MapLayer::Water:
        return paintCells(map, [&](int32_t cell) { return waterColor(map, cell); });
    case MapLayer::Elevation:
        return paintCells(map, [&](int32_t cell) { return grayscale(map.elevation[cell]); });
    case MapLayer::Continentalness:
        return paintNoise(map, &TerrainSample::continentalness);
    case MapLayer::Erosion:
        return paintNoise(map, &TerrainSample::erosion);
    case MapLayer::PeaksValleys:
        return paintNoise(map, &TerrainSample::peaksValleys);
    }
    return {};
}

} // namespace genesis
