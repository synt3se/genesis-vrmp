#include "genesis/generation.hpp"

#include <optional>
#include <span>
#include <sstream>
#include <utility>

#include "pipeline.hpp"

namespace genesis {
namespace {

bool validKnots(std::span<const float> knots) {
    if (knots.front() != -1.f || knots.back() != 1.f) { return false; }
    for (std::size_t i = 1; i < knots.size(); ++i) {
        // Строгий порядок и фиксированные концы исключают также NaN и бесконечности.
        if (!(knots[i - 1] < knots[i])) { return false; }
    }
    return true;
}

std::optional<InputError> validateSplines(const TerrainSplines& splines) {
    constexpr auto order = "Узлы должны строго возрастать от −1 до 1 с фиксированными концами.";
    if (!validKnots(splines.continentalness)) { return InputError{"terrain.splines.continentalness", order}; }
    if (!validKnots(splines.erosion)) { return InputError{"terrain.splines.erosion", order}; }
    if (!validKnots(splines.peaksValleys)) { return InputError{"terrain.splines.peaksValleys", order}; }

    constexpr auto field = "terrain.splines.heights";
    const float shore = splines.coastHeight();
    if (!(shore >= 0.f && shore < 1.f)) {
        return InputError{field, "Высота берега должна быть от 0 включительно до 1 исключительно."};
    }
    for (std::size_t c = 0; c < splines.heights.size(); ++c) {
        const auto& section = splines.heights[c];
        for (const auto& profile : section) {
            for (float height : profile) {
                if (c <= TerrainSplines::coastIndex) {
                    if (!(height >= 0.f && height <= shore && height == section[0][0])) {
                        return InputError{field, "В каждом узле дна и берега нужна общая высота от 0 до уровня воды."};
                    }
                } else if (!(height > shore && height <= 1.f)) {
                    return InputError{field, "Высота суши должна быть выше берега и не превышать 1."};
                }
            }
        }
    }
    return {};
}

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
    check("terrain.continentalnessScale", spec.terrain.continentalnessScale, limits::continentalnessScale);
    check("terrain.erosionScale", spec.terrain.erosionScale, limits::erosionScale);
    check("terrain.peaksValleysScale", spec.terrain.peaksValleysScale, limits::peaksValleysScale);
    check("terrain.erosionBias", spec.terrain.erosionBias, limits::erosionBias);
    if (error) { return error; }
    return validateSplines(spec.terrain.splines);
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

std::optional<InputError> WorldGenerator::generateTerrain(const GenerationRequest& request) {
    return update(request);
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
