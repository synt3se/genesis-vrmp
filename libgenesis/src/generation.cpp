#include "genesis/generation.hpp"

#include <optional>
#include <sstream>

#include "pipeline.hpp"

namespace genesis {
namespace {

// Проверяем до выделения массивов. При нескольких ошибках показываем первую по порядку полей.
std::optional<InputError> validate(const WorldSpec& spec) {
    std::optional<InputError> error;
    const auto check = [&](const char* field, auto value, auto range) {
        if (!error && !range.contains(value)) {
            std::ostringstream message;
            message << "Допустимый диапазон от " << range.min << " до " << range.max;
            error = InputError{field, message.str()};
        }
    };

    check("width", spec.width, limits::side);
    check("height", spec.height, limits::side);
    check("waterFraction", spec.waterFraction, limits::waterFraction);
    check("cityCount", spec.cityCount, limits::cityCount);
    check("terrain.lowlandFrequency", spec.terrain.lowlandFrequency, limits::lowlandFrequency);
    check("terrain.ridgeFrequency", spec.terrain.ridgeFrequency, limits::ridgeFrequency);
    check("terrain.erosionFrequency", spec.terrain.erosionFrequency, limits::erosionFrequency);
    check("terrain.erosion", spec.terrain.erosion, limits::erosion);
    check("terrain.mountainLift", spec.terrain.mountainLift, limits::mountainLift);
    check("terrain.baseAmplitude", spec.terrain.baseAmplitude, limits::baseAmplitude);
    check("terrain.foothillHeight", spec.terrain.foothillHeight, limits::foothillHeight);
    check("terrain.valleyDepth", spec.terrain.valleyDepth, limits::valleyDepth);
    check("climate.biomeScale", spec.climate.biomeScale, limits::biomeScale);
    check("climate.temperature", spec.climate.temperature, limits::temperature);
    check("climate.wind", spec.climate.wind, limits::wind);
    return error;
}

} // namespace

GenerationResult generateWorld(const GenerationRequest& request) {
    if (const auto error = validate(request.spec)) {
        return *error;
    }
    const Pipeline pipeline(request.spec);
    return GenerationOutcome{request, pipeline.run(request.seed)};
}

} // namespace genesis
