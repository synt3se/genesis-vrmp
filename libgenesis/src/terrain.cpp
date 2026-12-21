#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <atomic>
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

// Для всех клеток одного участка используем по одному источнику шума на вид ресурса.
struct Patches {
    FastNoiseLite grain, iron;

    explicit Patches(uint64_t seed) : grain(noise(seed, Field::Grain, 448.f, 2, .18f)),
                                      iron(noise(seed, Field::Iron, 240.f, 2, .18f)) {}

    Resource at(const World& world, int cell, Biome biome) const {
        const auto inside = [&](const FastNoiseLite& field) {
            const double x = cellCenterMeters(world.origin.x + cellX(cell, world.size.width));
            const double y = cellCenterMeters(world.origin.y + cellY(cell, world.size.width));
            return field.GetNoise(x, y) > .48f;
        };
        switch (biome) {
        case Biome::Forest:
        case Biome::Taiga: return Resource::Timber;
        case Biome::Meadow: return inside(grain) ? Resource::Grain : Resource::None;
        case Biome::Mountain: return inside(iron) ? Resource::Iron : Resource::Stone;
        default: return Resource::None;
        }
    }
};

void updateSurface(Terrain& terrain, std::size_t i, float seaLevel, bool newClimate) {
    const auto height = terrain.elevation[i];
    if (newClimate) {
        terrain.climate[i] = climateFor(terrain.samples[i], height, seaLevel, terrain.baseTemperature);
    } else if (!terrain.biomes.empty()) {
        auto& biome = terrain.biomes[i];
        if (biome == Biome::Forest || biome == Biome::Taiga) {
            biome = woodlandBiome(terrain.climate[i], terrain.seasonalOffset);
        }
    }
    terrain.phenomena[i] = surfaceFor(terrain.climate[i], height <= seaLevel, terrain.seasonalOffset);
}

// Первый проход и последующие правки используют один порядок вычислений и одну точность координат.
void calculate(Terrain& terrain, GridOrigin origin, GridSize size, uint64_t seed,
               const TerrainSettings* before, const TerrainSettings& settings) {
    const bool continentsChanged = !before || before->continentalnessScale != settings.continentalnessScale;
    const bool erosionChanged = !before || before->erosionScale != settings.erosionScale ||
                                before->erosionBias != settings.erosionBias;
    const bool peaksChanged = !before || before->peaksValleysScale != settings.peaksValleysScale;
    const bool temperatureChanged = !before || before->temperatureScale != settings.temperatureScale;
    const bool humidityChanged = !before || before->humidityScale != settings.humidityScale;
    const bool reliefNoise = continentsChanged || erosionChanged || peaksChanged;
    const bool resample = reliefNoise || temperatureChanged || humidityChanged;
    const bool heights = !before || reliefNoise || before->splines != settings.splines;
    const bool climate = heights || temperatureChanged || humidityChanged ||
                         before->baseTemperature != settings.baseTemperature;
    if (!climate && before->seasonalOffset == settings.seasonalOffset) { return; }

    const auto continents = noise(seed, Field::Continentalness, settings.continentalnessScale, 3, .32f);
    const auto erosion = noise(seed, Field::Erosion, settings.erosionScale, 3, .38f);
    const auto peaks = noise(seed, Field::PeaksValleys, settings.peaksValleysScale, 4, .45f);
    const auto temperature = noise(seed, Field::Temperature, settings.temperatureScale, 3, .34f);
    const auto humidity = noise(seed, Field::Humidity, settings.humidityScale, 3, .40f);
    const auto sample = [&](TerrainSample& s, auto x, auto y) {
        if (continentsChanged) { s.continentalness = std::clamp(continents.GetNoise(x, y), -1.f, 1.f); }
        if (erosionChanged) { s.erosion = std::clamp(erosion.GetNoise(x, y) + settings.erosionBias, -1.f, 1.f); }
        if (peaksChanged) { s.peaksValleys = std::clamp(peaks.GetNoise(x, y), -1.f, 1.f); }
        if (temperatureChanged) { s.temperatureNoise = std::clamp(temperature.GetNoise(x, y), -1.f, 1.f); }
        if (humidityChanged) { s.humidityNoise = std::clamp(humidity.GetNoise(x, y), -1.f, 1.f); }
    };

    terrain.baseTemperature = settings.baseTemperature;
    terrain.seasonalOffset = settings.seasonalOffset;
    if (!before) {
        terrain.samples.resize(size.area());
        terrain.elevation.resize(size.area());
        terrain.climate.resize(size.area());
        terrain.phenomena.resize(size.area());
    }
    const float seaLevel = settings.splines.coastHeight();
    forCellRanges(terrain.samples.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            if (resample) {
                const auto x = origin.x + cellX(i, size.width);
                const auto y = origin.y + cellY(i, size.width);
                const auto mx = cellCenterMeters(x);
                const auto my = cellCenterMeters(y);
                if (inBounds(x, y, limits::side.max, limits::side.max)) {
                    sample(terrain.samples[i], static_cast<float>(mx), static_cast<float>(my));
                } else {
                    sample(terrain.samples[i], static_cast<double>(mx), static_cast<double>(my));
                }
            }
            if (heights) { terrain.elevation[i] = terrainHeight(terrain.samples[i], settings.splines); }
            updateSurface(terrain, i, seaLevel, climate);
        }
    });
}

} // namespace

Resource World::potentialResourceAt(int32_t cell) const {
    if (!terrain.potentialResources.empty()) { return terrain.potentialResources[cell]; }
    return Patches(seed).at(*this, cell, biomeAt(cell));
}

Resource World::resourceAt(int32_t cell) const {
    const auto kind = potentialResourceAt(cell);
    return kind == Resource::Grain && hasSnow(cell) ? Resource::None : kind;
}

LandCoverChanges refreshLandCover(World& world, bool reuse) {
    auto& terrain = world.terrain;
    const auto count = terrain.samples.size();
    reuse = reuse && terrain.biomes.size() == count && terrain.potentialResources.size() == count;
    terrain.biomes.resize(count);
    terrain.potentialResources.resize(count);
    const Patches patches(world.seed);
    std::atomic<bool> access{!reuse}, deserts{!reuse};
    forCellRanges(count, [&](std::size_t begin, std::size_t end) {
        bool changedAccess = false, changedDeserts = false;
        for (auto i = begin; i < end; ++i) {
            const auto biome = classifyBiome(world, i);
            const auto previous = terrain.biomes[i];
            if (reuse && previous == biome) { continue; }
            terrain.biomes[i] = biome;
            if (reuse) {
                // Лес и тайга дают одну древесину и имеют одинаковую стоимость прохода.
                const auto wooded = [](Biome b) { return b == Biome::Forest || b == Biome::Taiga; };
                if (wooded(previous) && wooded(biome)) { continue; }
                changedAccess = true;
                changedDeserts |= previous == Biome::Desert || biome == Biome::Desert;
            }
            terrain.potentialResources[i] = patches.at(world, i, biome);
        }
        if (changedAccess) { access = true; }
        if (changedDeserts) { deserts = true; }
    });
    return {access, deserts};
}

void cacheLandCover(World& world) {
    refreshLandCover(world, false);
}

void buildTerrain(const GenerationRequest& request, Terrain& terrain) {
    terrain.biomes.clear();
    terrain.potentialResources.clear();
    calculate(terrain, request.origin, {request.spec.width, request.spec.height}, request.seed, nullptr,
              request.spec.terrain);
}

void updateTerrainRegion(Terrain& terrain, GridOrigin origin, GridSize size, uint64_t seed,
                         const TerrainSettings& before, const TerrainSettings& after) {
    if (before == after) { return; }
    // У отдельного блока нет сведений о берегах соседних блоков.
    terrain.biomes.clear();
    terrain.potentialResources.clear();
    calculate(terrain, origin, size, seed, &before, after);
}

void updateWorldTerrain(World& world, const TerrainSettings& before, const TerrainSettings& after) {
    // Сохраняем прежние биомы для сравнения в refreshLandCover.
    calculate(world.terrain, world.origin, world.size, world.seed, &before, after);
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
    terrain.biomes.clear();
    terrain.potentialResources.clear();
    terrain.climate.resize(terrain.samples.size());
    terrain.phenomena.resize(terrain.samples.size());
    forCellRanges(terrain.samples.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            terrain.elevation[i] = terrainHeight(terrain.samples[i], splines);
            updateSurface(terrain, i, splines.coastHeight(), true);
        }
    });
}

void applyTemperatures(Terrain& terrain, float baseTemperature, float seasonalOffset, float seaLevel) {
    terrain.baseTemperature = baseTemperature;
    terrain.seasonalOffset = seasonalOffset;
    terrain.biomes.clear();
    terrain.potentialResources.clear();
    terrain.climate.resize(terrain.samples.size());
    terrain.phenomena.resize(terrain.samples.size());
    forCellRanges(terrain.samples.size(), [&](std::size_t begin, std::size_t end) {
        for (auto i = begin; i < end; ++i) {
            updateSurface(terrain, i, seaLevel, true);
        }
    });
}

void applyBaseTemperature(Terrain& terrain, float baseTemperature, float seaLevel) {
    applyTemperatures(terrain, baseTemperature, terrain.seasonalOffset, seaLevel);
}

} // namespace genesis
