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

    std::array<float, 8> continentalness{-1.f, -.60f, -.34f, kCoastContinentalness, .08f, .40f, .75f, 1.f};
    std::array<float, 5> erosion{-1.f, -.30f, .05f, .42f, 1.f};
    std::array<float, 5> peaksValleys{-1.f, -.40f, -.08f, .32f, 1.f};
    std::array<Section, 8> heights{{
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
