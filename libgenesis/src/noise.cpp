#include "noise.hpp"

#include <algorithm>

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

} // namespace

std::vector<TerrainSample> terrainNoise(GridSize size, uint64_t seed, const TerrainSettings& settings) {
    const auto continents = noise(seed, Field::Continentalness, settings.continentalnessScale, 3, .32f);
    const auto erosion = noise(seed, Field::Erosion, settings.erosionScale, 3, .38f);
    const auto peaks = noise(seed, Field::PeaksValleys, settings.peaksValleysScale, 4, .45f);

    std::vector<TerrainSample> samples(size.area());
    for (int32_t i = 0; i < size.area(); ++i) {
        const float x = static_cast<float>(cellCenterMeters(cellX(i, size.width)));
        const float y = static_cast<float>(cellCenterMeters(cellY(i, size.width)));
        samples[i] = {
            .continentalness = std::clamp(continents.GetNoise(x, y), -1.f, 1.f),
            .erosion = std::clamp(erosion.GetNoise(x, y) + settings.erosionBias, -1.f, 1.f),
            .peaksValleys = std::clamp(peaks.GetNoise(x, y), -1.f, 1.f),
        };
    }
    return samples;
}

} // namespace genesis
