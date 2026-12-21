#include "cartography/map_image.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>

#include "genesis/cell_workers.hpp"
#include "genesis/grid.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

struct ColorStop {
    float position;
    Pixel color;
};

// Шкалы глубины начинаются у береговой линии.
constexpr ColorStop kWater[] = {
    {0.00f, {104, 178, 204, 255}},
    {0.35f, {56, 128, 178, 255}},
    {1.00f, {22, 54, 104, 255}}
};

constexpr ColorStop kLake[] = {
    {0.00f, {116, 210, 199, 255}},
    {0.35f, {48, 159, 174, 255}},
    {1.00f, {23, 91, 126, 255}}
};

constexpr ColorStop kTemperature[] = {
    {0.00f, {43, 42, 116, 255}},
    {0.20f, {51, 112, 193, 255}},
    {1.f / 3, {125, 199, 231, 255}},
    {0.50f, {238, 245, 220, 255}},
    {2.f / 3, {255, 207, 102, 255}},
    {5.f / 6, {237, 98, 53, 255}},
    {1.00f, {148, 24, 55, 255}}
};

constexpr ColorStop kHumidity[] = {
    {0.00f, {152, 74, 35, 255}},
    {0.25f, {231, 172, 92, 255}},
    {0.50f, {242, 240, 197, 255}},
    {0.70f, {97, 199, 190, 255}},
    {0.85f, {34, 128, 167, 255}},
    {1.00f, {31, 57, 118, 255}}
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

// Голая порода остаётся серой даже на самых высоких тёплых вершинах.
constexpr ColorStop kRock[] = {
    {.60f, {155, 134, 108, 255}},
    {.75f, {133, 122, 114, 255}},
    {1.f,  {160, 161, 167, 255}}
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

int32_t shadowReach(const MapStyle& style, float seaLevel) {
    if (style.ambient >= 1.f) { return 0; }
    // За один шаг на северо-запад луч к солнцу поднимается на sqrt(2).
    const float maxRise = (1.f - seaLevel) * style.reliefExaggeration;
    return static_cast<int32_t>(maxRise / std::numbers::sqrt2_v<float>);
}

float waterShade(const VisualMap& map, int32_t cell, const MapStyle& style, int32_t reach) {
    const auto x = cellX(cell, map.width);
    const auto y = cellY(cell, map.width);
    const int32_t steps = std::min({x, y, reach});
    for (int32_t step = 1; step <= steps; ++step) {
        const float rayRise = step * std::numbers::sqrt2_v<float>;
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

Pixel shaded(Pixel base, float light) {
    return {channel(base[0] * light), channel(base[1] * light), channel(base[2] * light), 255};
}

Pixel terrainColor(const VisualMap& map, int32_t cell, const MapStyle& style, int32_t reach) {
    const auto* world = map.generatedWorld();
    const float height = map.elevation[cell];
    const float sea = map.level.value_or(0.0f);

    if (map.isWater(cell)) {
        const float depth = sea > 0.0f ? map.waterDepthAt(cell) / sea : 0.0f;
        auto water = world && !map.isSea(cell) ? sampleGradient(kLake, depth) : sampleGradient(kWater, depth);
        if (world && world->hasIce(cell)) { water = mixRgb(kIceColor, water, .22f * depth); }
        return shaded(water, waterShade(map, cell, style, reach));
    }

    const float shade = terrainShade(map, cell, style);
    const float altitude = sea < 1.f ? (height - sea) / (1.f - sea) : 0.f;
    if (!world) { return shaded(sampleGradient(kLand, altitude), shade); }

    if (world->hasSnow(cell)) {
        // Снег остаётся светлым и на теневом склоне.
        return shaded(kSnowColor, std::lerp(1.f, shade, .55f));
    }
    const auto biome = world->biomeAt(cell);
    if (biome == Biome::Mountain) {
        return shaded(sampleGradient(kRock, height), shade);
    }

    // На равнинах преобладает цвет биома. Более влажные участки темнее.
    const float relief = .18f + .82f * altitude * altitude;
    const auto base = mixRgb(biomeColor(biome), sampleGradient(kLand, altitude), relief);
    return shaded(base, shade * (1.f - .12f * world->terrain.samples[cell].humidityNoise));
}

Pixel waterColor(const VisualMap& map, int32_t cell) {
    constexpr Pixel ground{86, 90, 77, 255};
    constexpr Pixel coast{91, 158, 190, 255}, deepSea{27, 55, 100, 255};
    constexpr Pixel shallowLake{101, 202, 180, 255}, deepLake{29, 122, 129, 255};
    if (!map.isWater(cell)) { return ground; }

    const float depth = map.waterDepthAt(cell);
    const float weight = depth / (depth + 0.045f);
    const auto water = map.isSea(cell) ? mixRgb(coast, deepSea, weight) : mixRgb(shallowLake, deepLake, weight);
    const auto* world = map.generatedWorld();
    return world && world->hasIce(cell) ? mixRgb(kIceColor, water, .22f * weight) : water;
}

Pixel grayscale(float value) {
    const auto gray = channel(value * 255.f);
    return {gray, gray, gray, 255};
}

template<class ColorAt>
PixelImage paintCells(const VisualMap& map, MapRegion region, PreviousImage previous, ColorAt colorAt) {
    PixelImage image{region.width, region.height, {}};
    image.pixels.resize(static_cast<std::size_t>(region.width) * region.height);
    forCellRanges(image.pixels.size(), [&](std::size_t begin, std::size_t end) {
        // При сдвиге окна заново красим только появившиеся полосы.
        const auto* old = previous.image;
        for (auto i = begin; i < end; ++i) {
            const auto x = cellX(i, region.width), y = cellY(i, region.width);
            const auto u = int64_t{x} + previous.dx, v = int64_t{y} + previous.dy;
            image.pixels[i] = old && u >= 0 && v >= 0 && u < old->width && v < old->height
                ? old->pixels[idx(u, v, old->width)]
                : colorAt(idx(region.x + x, region.y + y, map.width));
        }
    });
    return image;
}

PixelImage paintNoise(const VisualMap& map, MapRegion region, PreviousImage previous, float TerrainSample::*field) {
    const auto* world = map.generatedWorld();
    if (!world || world->terrain.samples.size() != map.elevation.size()) { return {}; }
    return paintCells(map, region, previous, [&](int32_t cell) {
        return grayscale((world->terrain.samples[cell].*field + 1.f) * .5f);
    });
}

} // namespace

Pixel biomeColor(Biome biome) {
    switch (biome) {
    case Biome::Lake: return kLake[1].color;
    case Biome::Sea: return kWater[1].color;
    case Biome::Meadow: return {163, 196, 106, 255};
    case Biome::Forest: return {61, 133, 77, 255};
    case Biome::Beach: return {249, 226, 161, 255};
    case Biome::Swamp: return {112, 133, 67, 255};
    case Biome::Desert: return {222, 164, 87, 255};
    case Biome::Taiga: return {58, 103, 105, 255};
    case Biome::Mountain: return kRock[1].color;
    }
    return {};
}

Pixel heatmapColor(MapMode mode, float fraction) {
    switch (mode) {
    case MapMode::Temperature: return sampleGradient(kTemperature, fraction);
    case MapMode::Humidity: return sampleGradient(kHumidity, fraction);
    case MapMode::Normal: return {};
    }
    return {};
}

Pixel climateColor(MapMode mode, Climate climate) {
    const float fraction = mode == MapMode::Humidity ? climate.humidity :
        (climate.temperature - Climate::minTemperature) / (Climate::maxTemperature - Climate::minTemperature);
    return heatmapColor(mode, fraction);
}

int32_t mapPadding(const MapDisplay& display, float seaLevel) {
    if (display.activeLayer() != MapLayer::Terrain) { return 0; }
    return std::max<int32_t>(1, shadowReach(display.style, seaLevel));
}

PixelImage paintMap(const VisualMap& map, const MapDisplay& display) {
    return paintMap(map, display, {0, 0, map.width, map.height});
}

PixelImage paintMap(const VisualMap& map, const MapDisplay& display, MapRegion region, PreviousImage previous) {
    if (!map.hasElevation() || map.elevation.size() > std::numeric_limits<int32_t>::max() ||
        region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 ||
        region.x > map.width - region.width || region.y > map.height - region.height) {
        return {};
    }
    if (previous.image && !previous.image->valid()) { previous = {}; }
    switch (display.activeLayer()) {
    case MapLayer::Terrain: {
        const auto mode = display.activeMode();
        const auto* world = map.generatedWorld();
        if (!world && mode != MapMode::Normal) { return {}; }
        if (world && (!map.level || world->terrain.samples.size() != map.elevation.size())) { return {}; }
        const int32_t reach = shadowReach(display.style, map.level.value_or(0.f));
        return paintCells(map, region, previous, [&](int32_t cell) {
            const auto base = terrainColor(map, cell, display.style, reach);
            if (mode == MapMode::Normal || display.climateOpacity <= 0.f) { return base; }
            return mixRgb(base, climateColor(mode, world->climateAt(cell)), display.climateOpacity);
        });
    }
    case MapLayer::Water:
        return paintCells(map, region, previous, [&](int32_t cell) { return waterColor(map, cell); });
    case MapLayer::Elevation:
        return paintCells(map, region, previous, [&](int32_t cell) { return grayscale(map.elevation[cell]); });
    case MapLayer::Continentalness:
        return paintNoise(map, region, previous, &TerrainSample::continentalness);
    case MapLayer::Erosion:
        return paintNoise(map, region, previous, &TerrainSample::erosion);
    case MapLayer::PeaksValleys:
        return paintNoise(map, region, previous, &TerrainSample::peaksValleys);
    }
    return {};
}

} // namespace genesis
