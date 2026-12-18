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

    std::array<float, 8> continentalness{-1.f, -.74f, -.55f, kCoastContinentalness, .10f, .34f, .68f, 1.f};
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
        // Холмы. P&V формирует гребни и долины до начала горного подъёма.
        {{
            {.340f, .368f, .438f, .514f, .552f},
            {.338f, .365f, .430f, .503f, .540f},
            {.335f, .359f, .418f, .489f, .523f},
            {.330f, .347f, .391f, .458f, .497f},
            {.326f, .334f, .352f, .385f, .407f},
        }},
        // Внутри материка при сильной эрозии сохраняются холмы даже на высоких P&V.
        {{
            {.396f, .527f, .715f, .846f, .928f},
            {.390f, .515f, .700f, .822f, .910f},
            {.371f, .472f, .642f, .755f, .836f},
            {.355f, .391f, .456f, .524f, .567f},
            {.338f, .355f, .377f, .413f, .442f},
        }},
        {{
            {.428f, .591f, .794f, .920f, 1.00f},
            {.417f, .574f, .768f, .895f, .979f},
            {.391f, .532f, .704f, .831f, .910f},
            {.369f, .412f, .480f, .555f, .593f},
            {.348f, .363f, .391f, .434f, .470f},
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
