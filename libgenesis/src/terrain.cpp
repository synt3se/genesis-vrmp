#include "nature.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "noise.hpp"

namespace genesis {
namespace {

struct Knot {
    double x = 0;
    double y = 0;
    double slope = 0;
};

// Кубическая интерполяция Эрмита с горизонтальной касательной в экстремумах.
// Между заданными отметками не должны появляться дополнительные пики.
class Spline {
public:
    explicit Spline(std::initializer_list<Knot> knots) : knots_(knots) {
        const auto secant = [&](std::size_t i) {
            const auto& a = knots_[i];
            const auto& b = knots_[i + 1];
            return (b.y - a.y) / (b.x - a.x);
        };
        for (std::size_t i = 0; i < knots_.size(); ++i) {
            const double a = secant(i == 0 ? 0 : i - 1);
            const double b = secant(i + 1 == knots_.size() ? i - 1 : i);
            knots_[i].slope = a * b <= 0 ? 0 : 2 * a * b / (a + b);
        }
    }

    double operator()(double x) const {
        if (x <= knots_.front().x) {
            return knots_.front().y;
        }
        for (std::size_t i = 1; i < knots_.size(); ++i) {
            const auto& b = knots_[i];
            if (x > b.x) {
                continue;
            }
            const auto& a = knots_[i - 1];
            const double d = b.x - a.x;
            const double t = (x - a.x) / d;
            return a.y + (b.y - a.y) * t * t * (3 - 2 * t)
                 + d * t * (1 - t) * ((1 - t) * a.slope - t * b.slope);
        }
        return knots_.back().y;
    }

private:
    std::vector<Knot> knots_;
};

const Spline kBase{{-1, .05}, {-.65, .17}, {-.35, .298}, {-.13, .37}, {.26, .427}, {.61, .49}, {1, .62}};
const Spline kMountain{{-1, 1}, {-.51, .97}, {-.26, .73}, {-.05, .32}, {.16, .075}, {.4, .009}, {1, 0}};
const Spline kCrest{{-1, 0}, {-.58, .018}, {-.17, .12}, {.22, .44}, {.67, .82}, {1, 1}};
const Spline kValley{{-1, -.060}, {-.83, -.042}, {-.54, -.007}, {-.28, 0}, {1, 0}};

void normalize(std::vector<float>& heights) {
    const auto bounds = std::minmax_element(heights.begin(), heights.end());
    const double low = *bounds.first;
    const double range = *bounds.second - low;
    for (float& height : heights) {
        height = range == 0 ? 0.0f : static_cast<float>((height - low) / range);
    }
}

} // namespace

Terrain buildTerrain(GridSize size, uint64_t seed, const TerrainSettings& settings) {
    const auto samples = terrainNoise(size, seed, settings);
    Terrain terrain;
    terrain.elevation.resize(size.area());
    terrain.uplift.resize(size.area());
    for (int32_t i = 0; i < size.area(); ++i) {
        const auto& sample = samples[i];
        const double base = kBase(sample.lowlands);
        const double ground = .405 + (base - .405) * settings.baseAmplitude;
        const double strength = kMountain(sample.erosion + settings.erosion);

        // Долины идут вдоль нуля поля, гребни вдоль двух линий со значениями +/-2/3.
        const double profile = 1 - std::abs(3.0 * std::abs(sample.ridges) - 2);
        const double crest = kCrest(profile);
        const double valley = kValley(profile) * (.48 + .52 * strength) * settings.valleyDepth;
        const double rise = (settings.foothillHeight + .47 * crest) * strength;
        const double lift = settings.mountainLift * rise;
        const double roughness = .007 + .135 * strength * (.25 + .75 * crest);
        const double height = ground + valley + .041 * sample.hills
                            + lift + roughness * sample.detail;

        // Подъём сохраняется до мелких деталей и нормализации, даже у пологой вершины.
        terrain.uplift[i] = static_cast<float>(lift);
        terrain.elevation[i] = static_cast<float>(std::clamp(height, 0.0, 1.0));
    }
    if (settings.normalize) {
        normalize(terrain.elevation);
    }
    return terrain;
}

} // namespace genesis
