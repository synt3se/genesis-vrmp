#pragma once

#include <array>
#include <cstddef>

#include "genesis/sea_level.hpp"

namespace genesis {

// В каждом узле C задан сплайн E, в каждом узле E — профиль высот по P&V.
struct TerrainSplines {
    static constexpr std::size_t coastIndex = 3;
    using Profile = std::array<float, 5>;
    using Section = std::array<Profile, 5>;

    std::array<float, 8> continentalness{-1.f, -.74f, -.55f, kCoastContinentalness, .10f, .40f, .65f, 1.f};
    std::array<float, 5> erosion{-1.f, -.30f, .05f, .42f, 1.f};
    std::array<float, 5> peaksValleys{-1.f, -.40f, -.08f, .32f, 1.f};
    std::array<Section, 8> heights{{
        uniform(.025f), uniform(.070f), uniform(.215f), uniform(kCoastHeight),
        // Широкая равнина. До C = 0,10 даже на прочном грунте рельеф пологий.
        {{
            {.315f, .317f, .320f, .323f, .324f},
            {.315f, .317f, .320f, .322f, .324f},
            {.315f, .317f, .319f, .321f, .322f},
            {.315f, .316f, .318f, .319f, .321f},
            {.315f, .316f, .317f, .318f, .319f},
        }},
        // За равниной при слабой эрозии уже встречаются горные вершины.
        {{
            {.330f, .386f, .505f, .726f, .840f},
            {.328f, .376f, .485f, .690f, .803f},
            {.325f, .358f, .430f, .580f, .687f},
            {.321f, .328f, .339f, .357f, .382f},
            {.320f, .324f, .329f, .334f, .341f},
        }},
        // Внутренние районы материка.
        {{
            {.352f, .446f, .632f, .884f, .985f},
            {.350f, .423f, .584f, .844f, .966f},
            {.340f, .390f, .511f, .692f, .776f},
            {.330f, .349f, .382f, .422f, .481f},
            {.327f, .333f, .341f, .350f, .358f},
        }},
        {{
            {.370f, .470f, .676f, .936f, 1.00f},
            {.364f, .455f, .648f, .900f, .985f},
            {.360f, .410f, .580f, .772f, .855f},
            {.347f, .370f, .411f, .450f, .523f},
            {.332f, .339f, .348f, .358f, .368f},
        }},
    }};

    [[nodiscard]] constexpr float coastHeight() const { return heights[coastIndex][0][0]; }
    [[nodiscard]] constexpr float coastContinentalness() const { return continentalness[coastIndex]; }

    constexpr void setHeight(std::size_t c, std::size_t e, std::size_t p, float h) {
        // У дна и берега высота не зависит от эрозии и P&V.
        if (c <= coastIndex) {
            heights[c] = uniform(h);
        } else {
            heights.at(c).at(e).at(p) = h;
        }
    }

    bool operator==(const TerrainSplines&) const = default;

private:
    static constexpr Section uniform(float height) {
        Profile profile;
        profile.fill(height);
        Section section;
        section.fill(profile);
        return section;
    }
};

} // namespace genesis
