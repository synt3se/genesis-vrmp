#pragma once

namespace genesis {

struct TerrainSettings {
    // Масштабы низин и гребней независимы: мелкие озёра не требуют мелких гор.
    float lowlandFrequency = 0.047f;
    float ridgeFrequency = 0.020f;
    float erosionFrequency = 0.019f;
    double erosion = 0.0;
    double mountainLift = 1.0;
    double baseAmplitude = 0.44;
    double foothillHeight = 0.030;
    double valleyDepth = 0.58;
    bool normalize = false;

    bool operator==(const TerrainSettings&) const = default;
};

} // namespace genesis
