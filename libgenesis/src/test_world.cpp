#include "genesis/test_world.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <vector>

#include "FastNoiseLite.h"

#include "genesis/grid.hpp"
#include "genesis/sea_level.hpp"

namespace genesis {
namespace {

void normalize(std::vector<float>& heights) {
    const auto [low, high] = std::minmax_element(heights.begin(), heights.end());
    const float minimum = *low;
    const float range = *high - minimum;
    if (range == 0.0f) {
        std::fill(heights.begin(), heights.end(), 0.5f);
        return;
    }

    for (float& height : heights) {
        height = (height - minimum) / range;
    }
}

std::vector<float> generateElevation(const WorldSpec& spec, uint64_t seed) {
    // FastNoiseLite принимает 32 бита. Учитываем обе половины входного seed.
    FastNoiseLite noise(static_cast<int32_t>(seed ^ (seed >> 32)));
    noise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    noise.SetFractalType(FastNoiseLite::FractalType_FBm);
    noise.SetFrequency(spec.terrain.frequency);
    noise.SetFractalOctaves(spec.terrain.octaves);
    noise.SetFractalGain(spec.terrain.gain);
    noise.SetFractalLacunarity(spec.terrain.lacunarity);

    std::vector<float> heights(spec.width * spec.height);
    for (int32_t y = 0; y < spec.height; ++y) {
        for (int32_t x = 0; x < spec.width; ++x) {
            heights[idx(x, y, spec.width)] = noise.GetNoise(static_cast<float>(x), static_cast<float>(y));
        }
    }
    normalize(heights);
    return heights;
}

Biome previewBiome(float elevation, std::optional<float> seaLevel) {
    if (seaLevel && elevation <= *seaLevel) {
        return Biome::Ocean;
    }
    // При уровне 1 все клетки уже под водой. На сухой карте нет пляжей.
    const float altitude = seaLevel ? (elevation - *seaLevel) / (1.0f - *seaLevel) : elevation;
    if (seaLevel && altitude < 0.04f) { return Biome::Beach; }
    if (altitude >= 0.85f) { return Biome::Snow; }
    if (altitude >= 0.68f) { return Biome::Mountain; }
    if (altitude >= 0.50f) { return Biome::Hills; }
    return Biome::Grassland;
}

} // namespace

World makeTestWorld(const WorldSpec& spec, uint64_t seed) {
    if (spec.width < 32 || spec.width > 256 || spec.height < 32 || spec.height > 256) {
        throw std::invalid_argument("Размер каждой стороны карты должен быть от 32 до 256");
    }
    if (!std::isfinite(spec.waterFraction) || spec.waterFraction < 0.0 || spec.waterFraction > 1.0) {
        throw std::invalid_argument("Доля воды должна быть от 0 до 1");
    }

    World world;
    world.spec = spec;
    world.seed = seed;
    world.elevation = generateElevation(spec, seed);
    const auto seaLevel = findSeaLevel(world.elevation, spec.waterFraction);
    world.seaLevel = seaLevel.value_or(0.0f);
    world.biome.reserve(world.elevation.size());
    for (float height : world.elevation) {
        world.biome.push_back(previewBiome(height, seaLevel));
    }
    return world;
}

} // namespace genesis
