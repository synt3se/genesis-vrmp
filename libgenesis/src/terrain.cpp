#include "nature.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace genesis {
namespace {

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
