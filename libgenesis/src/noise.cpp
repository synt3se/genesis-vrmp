#include "noise.hpp"

#include "FastNoiseLite.h"

namespace genesis {
namespace {

// Номер поля не зависит от порядка вычисления. Частота осадков не меняет форму хребтов.
enum class Field : uint32_t {
    Lowlands = 0, Erosion = 1000, Ridges = 2000, Detail = 3000, Rain = 4000, Hills = 5000, Ore = 6000
};

FastNoiseLite noise(uint64_t seed, Field field, float frequency, int32_t octaves, float gain) {
    const auto base = static_cast<uint32_t>(seed ^ (seed >> 32));
    FastNoiseLite result(static_cast<int32_t>(base + static_cast<uint32_t>(field)));
    result.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    result.SetFractalType(FastNoiseLite::FractalType_FBm);
    result.SetFrequency(frequency);
    result.SetFractalOctaves(octaves);
    result.SetFractalGain(gain);
    return result;
}

std::vector<float> sampleField(GridSize size, const FastNoiseLite& field) {
    std::vector<float> samples(size.area());
    for (int32_t i = 0; i < size.area(); ++i) {
        const float x = static_cast<float>(cellX(i, size.width));
        const float y = static_cast<float>(cellY(i, size.width));
        samples[i] = field.GetNoise(x, y);
    }
    return samples;
}

} // namespace

std::vector<TerrainSample> terrainNoise(GridSize size, uint64_t seed, const TerrainSettings& settings) {
    const auto lowlands = noise(seed, Field::Lowlands, settings.lowlandFrequency, 3, .30f);
    const auto erosion = noise(seed, Field::Erosion, settings.erosionFrequency, 2, .28f);
    const auto ridges = noise(seed, Field::Ridges, settings.ridgeFrequency, 3, .33f);
    const auto detail = noise(seed, Field::Detail, .077f, 3, .38f);
    const auto hills = noise(seed, Field::Hills, .048f, 2, .34f);

    std::vector<TerrainSample> samples(size.area());
    for (int32_t i = 0; i < size.area(); ++i) {
        const float x = static_cast<float>(cellX(i, size.width));
        const float y = static_cast<float>(cellY(i, size.width));
        samples[i] = {
            .lowlands = lowlands.GetNoise(x, y),
            .erosion = erosion.GetNoise(x, y),
            .ridges = ridges.GetNoise(x, y),
            .detail = detail.GetNoise(x, y),
            .hills = hills.GetNoise(x, y),
        };
    }
    return samples;
}

std::vector<float> rainNoise(GridSize size, uint64_t seed, float frequency) {
    return sampleField(size, noise(seed, Field::Rain, frequency, 3, .30f));
}

std::vector<float> oreNoise(GridSize size, uint64_t seed) {
    auto field = sampleField(size, noise(seed, Field::Ore, .08f, 2, .5f));
    for (auto& sample : field) {
        sample = .5f + .5f * sample;
    }
    return field;
}

} // namespace genesis
