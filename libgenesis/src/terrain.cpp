#include "nature.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "genesis/sea_level.hpp"
#include "noise.hpp"

namespace genesis {
namespace {

// На каждом узле C задан сплайн E, в каждом узле E — профиль высот по P&V.
// В таблице абсолютные высоты. Даже предельные значения E и P&V не сдвигают берег.
constexpr std::array kContinentalness{-1.f, -.60f, -.34f, kCoastContinentalness, .08f, .40f, .75f, 1.f};
constexpr std::array kErosion{-1.f, -.30f, .05f, .42f, 1.f};
constexpr std::array kPeaksValleys{-1.f, -.40f, -.08f, .32f, 1.f};

using Profile = std::array<float, kPeaksValleys.size()>;
using Section = std::array<Profile, kErosion.size()>;

constexpr Section uniform(float height) {
    Profile profile;
    profile.fill(height);
    Section section;
    section.fill(profile);
    return section;
}

constexpr std::array<Section, kContinentalness.size()> kHeights{{
    uniform(.025f), uniform(.070f), uniform(.215f), uniform(kCoastHeight),
    // Прибрежная равнина.
    {{
        {.315f, .327f, .340f, .360f, .380f},
        {.315f, .327f, .340f, .359f, .377f},
        {.315f, .326f, .337f, .352f, .365f},
        {.315f, .324f, .333f, .342f, .350f},
        {.315f, .322f, .330f, .336f, .342f},
    }},
    // Предгорья.
    {{
        {.330f, .392f, .493f, .721f, .840f},
        {.326f, .379f, .466f, .657f, .795f},
        {.323f, .363f, .413f, .508f, .600f},
        {.320f, .348f, .375f, .402f, .442f},
        {.318f, .340f, .360f, .374f, .390f},
    }},
    // Внутренние районы материка.
    {{
        {.342f, .435f, .590f, .890f, .980f},
        {.338f, .414f, .542f, .820f, .948f},
        {.334f, .394f, .470f, .610f, .735f},
        {.330f, .380f, .410f, .449f, .473f},
        {.327f, .360f, .380f, .395f, .410f},
    }},
    {{
        {.350f, .455f, .620f, .910f, 1.00f},
        {.346f, .430f, .575f, .850f, .975f},
        {.342f, .410f, .492f, .655f, .780f},
        {.338f, .392f, .426f, .460f, .490f},
        {.335f, .372f, .395f, .414f, .430f},
    }},
}};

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
    const auto c = segment(kContinentalness, sample.continentalness);
    const auto e = segment(kErosion, sample.erosion);
    const auto p = segment(kPeaksValleys, sample.peaksValleys);
    const float height = c.interpolate([&](std::size_t i) {
        return e.interpolate([&](std::size_t j) {
            return p.interpolate([&](std::size_t k) { return kHeights[i][j][k]; });
        });
    });
    // Рядом с береговым узлом округление float может затопить первую сухую клетку.
    return sample.continentalness > kCoastContinentalness
        ? std::max(height, std::nextafter(kCoastHeight, 1.f)) : height;
}

Terrain buildTerrain(GridSize size, uint64_t seed, const TerrainSettings& settings) {
    Terrain terrain;
    terrain.samples = terrainNoise(size, seed, settings);
    terrain.elevation.resize(size.area());
    std::transform(terrain.samples.begin(), terrain.samples.end(), terrain.elevation.begin(), terrainHeight);
    return terrain;
}

} // namespace genesis
