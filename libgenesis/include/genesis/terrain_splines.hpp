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

    std::array<float, 8> continentalness{-1.f, -.74f, -.55f, kCoastContinentalness, .18f, .40f, .72f, 1.f};
    std::array<float, 5> erosion{-1.f, -.30f, .05f, .42f, 1.f};
    std::array<float, 5> peaksValleys{-1.f, -.50f, -.08f, .38f, 1.f};
    std::array<Section, 8> heights{{
        uniform(.025f), uniform(.070f), uniform(.215f), uniform(kCoastHeight),
        // Прибрежная равнина. Даже высокие P&V дают лишь небольшой перепад.
        {{
            {.306f, .307f, .308f, .309f, .310f},
            {.306f, .307f, .308f, .309f, .310f},
            {.306f, .307f, .308f, .309f, .309f},
            {.306f, .307f, .307f, .308f, .308f},
            {.306f, .306f, .307f, .307f, .308f},
        }},
        // Холмы на прочном грунте, пологая равнина при сильной эрозии.
        {{
            {.316f, .340f, .395f, .450f, .485f},
            {.314f, .334f, .384f, .438f, .469f},
            {.312f, .320f, .347f, .390f, .425f},
            {.309f, .310f, .311f, .312f, .314f},
            {.308f, .309f, .310f, .311f, .312f},
        }},
        // В глубине материка рядом с хребтами сохраняются низкие долины.
        {{
            {.330f, .438f, .638f, .785f, .910f},
            {.325f, .422f, .607f, .754f, .870f},
            {.316f, .348f, .433f, .540f, .650f},
            {.311f, .312f, .314f, .317f, .320f},
            {.310f, .311f, .312f, .313f, .314f},
        }},
        {{
            {.338f, .515f, .724f, .865f, 1.00f},
            {.332f, .487f, .690f, .835f, .955f},
            {.319f, .376f, .498f, .630f, .749f},
            {.313f, .314f, .317f, .322f, .328f},
            {.312f, .313f, .314f, .315f, .316f},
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
