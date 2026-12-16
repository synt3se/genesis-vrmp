#include "nature.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "genesis/grid.hpp"
#include "noise.hpp"

namespace genesis {
namespace {

void applyWind(GridSize size, int32_t wind, const Terrain& terrain, const WaterBodies& water,
               std::vector<float>& precipitation) {
    const int32_t w = size.width;
    const int32_t h = size.height;
    std::vector<float> barrier(size.area());
    // На каждом шаге читаем только предыдущий столбец по направлению ветра.
    // За хребтом осадков меньше, над водой его влияние прекращается.
    for (int32_t step = 0; step < w; ++step) {
        const int32_t x = wind > 0 ? step : w - step - 1;
        for (int32_t y = 0; y < h; ++y) {
            const int32_t i = idx(x, y, w);
            const bool wet = water.at(i) != WaterKind::Dry;
            const double z = wet ? *water.level() : terrain.elevation[i];
            double previous = z;
            if (step > 0) {
                const int32_t upwind = x - wind;
                const double north = barrier[idx(upwind, std::max(y - 1, 0), w)];
                const double south = barrier[idx(upwind, std::min(y + 1, h - 1), w)];
                previous = .5 * barrier[idx(upwind, y, w)] + .25 * (north + south);
            }
            barrier[i] = static_cast<float>(wet ? z : std::max(z, previous - .013));
            const double rain = .68 + .5 * (precipitation[i] - .58)
                              - .95 * std::max(previous - z, 0.0) + 1.4 * std::max(z - previous, 0.0);
            precipitation[i] = static_cast<float>(std::clamp(rain, 0.0, 1.0));
        }
    }
}

} // namespace

std::vector<float> buildTemperature(const Terrain& terrain, float temperature) {
    std::vector<float> values;
    values.reserve(terrain.elevation.size());
    for (const float elevation : terrain.elevation) {
        values.push_back(temperature - 32.0f * (elevation - .25f));
    }
    return values;
}

std::vector<float> buildPrecipitation(GridSize size, uint64_t seed, const ClimateSettings& settings,
                                      const Terrain& terrain, const WaterBodies& water) {
    // Округление частоты до тысячных оставляет масштаб 110% на частоте 0.021.
    const int32_t frequency = (2300 + settings.biomeScale / 2) / settings.biomeScale;
    auto precipitation = rainNoise(size, seed, frequency / 1000.0f);
    for (auto& value : precipitation) {
        value = std::clamp(.58f + .53f * value, 0.0f, 1.0f);
    }
    if (settings.wind != 0) {
        applyWind(size, settings.wind, terrain, water, precipitation);
    }
    return precipitation;
}

std::optional<SnowFormed> snowAt(const Atmosphere& atmosphere, int32_t cell) {
    constexpr float kSnowThreshold = -2.0f;
    const float temperature = atmosphere.temperature[cell];
    const float precipitation = atmosphere.precipitation[cell];

    // Чем холоднее участок, тем легче сохраняется покров. Без осадков снега нет даже в мороз.
    const float cold = kSnowThreshold - temperature;
    const float required = std::max(0.10f, 0.45f - 0.08f * cold);
    if (cold >= 0.0f && precipitation >= required) {
        return SnowFormed{cell, temperature, precipitation, kSnowThreshold, required};
    }
    return std::nullopt;
}

} // namespace genesis
