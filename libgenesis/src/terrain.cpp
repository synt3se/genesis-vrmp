#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "FastNoiseLite.h"
#include "genesis/cell_workers.hpp"

namespace genesis {
namespace {

enum class Field : uint32_t {
    Continentalness = 0, Erosion = 1000, PeaksValleys = 2000, Temperature = 3000, Humidity = 4000,
    Grain = 5000, Iron = 6000
};

FastNoiseLite noise(uint64_t seed, Field field, float scaleMeters, int octaves, float gain) {
    const auto base = static_cast<uint32_t>(seed ^ (seed >> 32));
    FastNoiseLite result(static_cast<int32_t>(base + static_cast<uint32_t>(field)));
    result.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    result.SetFractalType(FastNoiseLite::FractalType_FBm);
    result.SetFrequency(1.f / scaleMeters);
    result.SetFractalOctaves(octaves);
    result.SetFractalLacunarity(2.f);
    result.SetFractalGain(gain);
    return result;
}

// Кубический сплайн Эрмита с нулевыми производными на узлах.
// Интерполяция не выходит за пределы соседних профилей.
struct Segment {
    std::size_t left;
    float weight;

    template<class Value>
    float interpolate(Value value) const {
        return std::lerp(value(left), value(left + 1), weight);
    }
};

template<std::size_t N>
Segment segment(const std::array<float, N>& knots, float x) {
    std::size_t i = 0;
    while (i + 2 < N && x > knots[i + 1]) {
        ++i;
    }
    const float t = std::clamp((x - knots[i]) / (knots[i + 1] - knots[i]), 0.f, 1.f);
    return {i, t * t * (3.f - 2.f * t)};
}

void updateCell(Terrain& terrain, std::size_t i, const TerrainSplines& splines) {
    const auto& sample = terrain.samples[i];
    const float height = terrainHeight(sample, splines);
    terrain.elevation[i] = height;
    terrain.phenomena[i] = terrainPhenomena(sample, height, splines.coastHeight(),
                                           terrain.baseTemperature, terrain.seasonalOffset);
}

} // namespace

Resource World::potentialResourceAt(int32_t cell) const {
    // Вне подходящего биома шум не нужен. При этом пороге участки
    // занимают в среднем пятую часть площади биома.
    const auto inPatch = [&](Field field, float scaleMeters) {
        const double x = cellCenterMeters(origin.x + cellX(cell, size.width));
        const double y = cellCenterMeters(origin.y + cellY(cell, size.width));
        return noise(seed, field, scaleMeters, 2, .18f).GetNoise(x, y) > .48f;
    };
    switch (biomeAt(cell)) {
    case Biome::Forest:
    case Biome::Taiga: return Resource::Timber;
    case Biome::Meadow: return inPatch(Field::Grain, 448.f) ? Resource::Grain : Resource::None;
    case Biome::Mountain: return inPatch(Field::Iron, 240.f) ? Resource::Iron : Resource::Stone;
    default: return Resource::None;
    }
}

Resource World::resourceAt(int32_t cell) const {
    const auto kind = potentialResourceAt(cell);
    return kind == Resource::Grain && hasSnow(cell) ? Resource::None : kind;
}

void buildTerrain(const GenerationRequest& request, Terrain& terrain) {
    const auto& settings = request.spec.terrain;
    const GridSize size{request.spec.width, request.spec.height};
    const auto continents = noise(request.seed, Field::Continentalness, settings.continentalnessScale, 3, .32f);
    const auto erosion = noise(request.seed, Field::Erosion, settings.erosionScale, 3, .38f);
    const auto peaks = noise(request.seed, Field::PeaksValleys, settings.peaksValleysScale, 4, .45f);
    const auto temperature = noise(request.seed, Field::Temperature, settings.temperatureScale, 3, .34f);
    const auto humidity = noise(request.seed, Field::Humidity, settings.humidityScale, 3, .40f);

    const auto sample = [&](auto x, auto y) {
        return TerrainSample{
            .continentalness = std::clamp(continents.GetNoise(x, y), -1.f, 1.f),
            .erosion = std::clamp(erosion.GetNoise(x, y) + settings.erosionBias, -1.f, 1.f),
            .peaksValleys = std::clamp(peaks.GetNoise(x, y), -1.f, 1.f),
            .temperatureNoise = std::clamp(temperature.GetNoise(x, y), -1.f, 1.f),
            .humidityNoise = std::clamp(humidity.GetNoise(x, y), -1.f, 1.f),
        };
    };

    terrain.baseTemperature = settings.baseTemperature;
    terrain.seasonalOffset = settings.seasonalOffset;
    terrain.samples.resize(size.area());
    terrain.elevation.resize(size.area());
    terrain.phenomena.resize(size.area());
    forCellRanges(terrain.samples.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            const auto x = request.origin.x + cellX(i, size.width);
            const auto y = request.origin.y + cellY(i, size.width);
            const auto mx = cellCenterMeters(x);
            const auto my = cellCenterMeters(y);
            // Сохраняем прежние значения float на исходной карте. Точность определяется
            // мировой клеткой, чтобы перекрывающиеся участки совпадали до бита.
            terrain.samples[i] = inBounds(x, y, limits::side.max, limits::side.max)
                ? sample(static_cast<float>(mx), static_cast<float>(my))
                : sample(static_cast<double>(mx), static_cast<double>(my));
            updateCell(terrain, i, settings.splines);
        }
    });
}

float terrainHeight(TerrainSample sample) {
    static constexpr TerrainSplines defaults;
    return terrainHeight(sample, defaults);
}

float terrainHeight(TerrainSample sample, const TerrainSplines& splines) {
    const auto c = segment(splines.continentalness, sample.continentalness);
    const auto e = segment(splines.erosion, sample.erosion);
    const auto p = segment(splines.peaksValleys, sample.peaksValleys);
    const float height = c.interpolate([&](std::size_t i) {
        return e.interpolate([&](std::size_t j) {
            return p.interpolate([&](std::size_t k) { return splines.heights[i][j][k]; });
        });
    });
    // Рядом с береговым узлом округление float может затопить первую сухую клетку.
    return sample.continentalness > splines.coastContinentalness()
        ? std::max(height, std::nextafter(splines.coastHeight(), 1.f)) : height;
}

void applyTerrainSplines(Terrain& terrain, const TerrainSplines& splines) {
    terrain.elevation.resize(terrain.samples.size());
    terrain.phenomena.resize(terrain.samples.size());
    forCellRanges(terrain.samples.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            updateCell(terrain, i, splines);
        }
    });
}

void applyTemperatures(Terrain& terrain, float baseTemperature, float seasonalOffset, float seaLevel) {
    terrain.baseTemperature = baseTemperature;
    terrain.seasonalOffset = seasonalOffset;
    terrain.phenomena.resize(terrain.samples.size());
    forCellRanges(terrain.samples.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            terrain.phenomena[i] = terrainPhenomena(terrain.samples[i], terrain.elevation[i], seaLevel,
                                                   baseTemperature, seasonalOffset);
        }
    });
}

void applyBaseTemperature(Terrain& terrain, float baseTemperature, float seaLevel) {
    applyTemperatures(terrain, baseTemperature, terrain.seasonalOffset, seaLevel);
}

} // namespace genesis
