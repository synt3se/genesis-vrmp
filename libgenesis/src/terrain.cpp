#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "FastNoiseLite.h"

namespace genesis {
namespace {

enum class Field : uint32_t { Continentalness = 0, Erosion = 1000, PeaksValleys = 2000 };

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

} // namespace

void sampleTerrainNoise(Terrain& terrain, GridSize size, uint64_t seed, const TerrainSettings& settings) {
    const auto continents = noise(seed, Field::Continentalness, settings.continentalnessScale, 3, .32f);
    const auto erosion = noise(seed, Field::Erosion, settings.erosionScale, 3, .38f);
    const auto peaks = noise(seed, Field::PeaksValleys, settings.peaksValleysScale, 4, .45f);

    terrain.samples.resize(size.area());
    for (int32_t i = 0; i < size.area(); ++i) {
        const float x = static_cast<float>(cellCenterMeters(cellX(i, size.width)));
        const float y = static_cast<float>(cellCenterMeters(cellY(i, size.width)));
        terrain.samples[i] = {
            .continentalness = std::clamp(continents.GetNoise(x, y), -1.f, 1.f),
            .erosion = std::clamp(erosion.GetNoise(x, y) + settings.erosionBias, -1.f, 1.f),
            .peaksValleys = std::clamp(peaks.GetNoise(x, y), -1.f, 1.f),
        };
    }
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
    std::transform(terrain.samples.begin(), terrain.samples.end(), terrain.elevation.begin(),
                   [&](TerrainSample sample) { return terrainHeight(sample, splines); });
}

} // namespace genesis
