#include "genesis/generation.hpp"

#include <optional>
#include <sstream>
#include <utility>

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

std::optional<InputError> Pipeline::run(const GenerationRequest& request, bool restart) {
    if (auto error = validate(request.spec)) {
        return error;
    }
    evaluate(request, restart);
    return {};
}

GenerationResult generateWorld(const GenerationRequest& request) {
    Pipeline pipeline;
    if (const auto error = pipeline.run(request, true)) {
        return *error;
    }
    return std::move(pipeline.result);
}

WorldGenerator::WorldGenerator() : pipeline_(std::make_unique<Pipeline>()) {}
WorldGenerator::~WorldGenerator() = default;
WorldGenerator::WorldGenerator(WorldGenerator&&) noexcept = default;
WorldGenerator& WorldGenerator::operator=(WorldGenerator&&) noexcept = default;

std::optional<InputError> WorldGenerator::generate(const GenerationRequest& request) {
    return pipeline_->run(request, true);
}

std::optional<InputError> WorldGenerator::update(const GenerationRequest& request) {
    return pipeline_->run(request, false);
}

std::optional<InputError> WorldGenerator::generateTerrain(GenerationRequest request) {
    request.features = {false, false};
    return update(request);
}

std::optional<InputError> WorldGenerator::generateResources() {
    auto next = request();
    next.features.resources = true;
    return update(next);
}

std::optional<InputError> WorldGenerator::generateVillages() {
    auto next = request();
    next.features.villages = true;
    return update(next);
}

const GenerationRequest& WorldGenerator::request() const {
    return pipeline_->result.request;
}

const World& WorldGenerator::world() const {
    return pipeline_->result.world;
}

std::span<const GenerationStage> WorldGenerator::changes() const {
    return pipeline_->changes;
}

bool WorldGenerator::changed(GenerationStage stage) const {
    return pipeline_->changed(stage);
}

} // namespace genesis
