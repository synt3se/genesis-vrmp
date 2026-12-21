#include "genesis/generation.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <span>
#include <sstream>
#include <utility>

#include "terrain.hpp"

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
        for (float height : section | std::views::join) {
            if (c <= TerrainSplines::coastIndex) {
                if (!(height >= 0.f && height <= shore && height == section[0][0])) {
                    return InputError{field, "В каждом узле дна и берега нужна общая высота от 0 до уровня воды."};
                }
            } else if (!(height > shore && height <= 1.f)) {
                return InputError{field, "Высота суши должна быть выше берега и не превышать 1."};
            }
        }
    }
    return {};
}

std::optional<InputError> validateRequest(const GenerationRequest& request) {
    const auto& spec = request.spec;
    if (auto error = validateWorldSpec(spec)) { return error; }
    const auto fits = [](int32_t origin, int32_t count) {
        return origin >= limits::cellCoordinate.min && origin <= limits::cellCoordinate.max - (count - 1);
    };
    if (!fits(request.origin.x, spec.width)) {
        return InputError{"origin.x", "Область выходит за границы мира по оси X."};
    }
    if (!fits(request.origin.y, spec.height)) {
        return InputError{"origin.y", "Область выходит за границы мира по оси Y."};
    }
    return {};
}

} // namespace

// Проверяем до выделения массивов. При нескольких ошибках показываем первую по порядку полей.
std::optional<InputError> validateWorldSpec(const WorldSpec& spec) {
    std::optional<InputError> error;
    const auto check = [&](const char* field, auto value, auto range) {
        if (!error && !range.contains(value)) {
            std::ostringstream message;
            message << "Допустимый диапазон от " << range.min << " до " << range.max;
            error = InputError{field, message.str()};
        }
    };

    const auto& terrain = spec.terrain;
    check("width", spec.width, limits::side);
    check("height", spec.height, limits::side);
    check("terrain.continentalnessScale", terrain.continentalnessScale, limits::continentalnessScale);
    check("terrain.erosionScale", terrain.erosionScale, limits::erosionScale);
    check("terrain.peaksValleysScale", terrain.peaksValleysScale, limits::peaksValleysScale);
    check("terrain.erosionBias", terrain.erosionBias, limits::erosionBias);
    check("terrain.temperatureScale", terrain.temperatureScale, limits::temperatureScale);
    check("terrain.humidityScale", terrain.humidityScale, limits::humidityScale);
    check("terrain.baseTemperature", terrain.baseTemperature, limits::baseTemperature);
    check("terrain.seasonalOffset", terrain.seasonalOffset, limits::seasonalOffset);
    if (error) { return error; }
    return validateSplines(terrain.splines);
}

GenerationResult generateWorld(const GenerationRequest& request) {
    WorldGenerator generator;
    if (auto error = generator.generate(request)) {
        return std::move(*error);
    }
    return std::move(generator.result_);
}

std::optional<InputError> generateTerrainRegion(const GenerationRequest& request, Terrain& terrain) {
    if (auto error = validateRequest(request)) { return error; }
    buildTerrain(request, terrain);
    return {};
}

std::optional<InputError> WorldGenerator::run(const GenerationRequest& request, bool restart) {
    const auto& spec = request.spec;
    if (auto error = validateRequest(request)) {
        return error;
    }

    auto& world = result_.world;
    const auto& previous = result_.request.spec;
    const bool noiseChanged = restart || world.terrain.samples.empty() || request.seed != result_.request.seed ||
                              request.origin != result_.request.origin ||
                              spec.width != previous.width || spec.height != previous.height ||
                              !spec.terrain.sameNoise(previous.terrain);
    const bool heightsChanged = noiseChanged || spec.terrain.splines != previous.terrain.splines;
    const bool baseChanged = spec.terrain.baseTemperature != previous.terrain.baseTemperature;
    const bool seasonChanged = spec.terrain.seasonalOffset != previous.terrain.seasonalOffset;
    changes_ = {};
    if (noiseChanged) {
        world.size = {spec.width, spec.height};
        world.seed = request.seed;
        world.origin = request.origin;
        buildTerrain(request, world.terrain);
    } else if (heightsChanged) {
        // При перетаскивании узлов повторно используем уже рассчитанные поля шума.
        world.terrain.baseTemperature = spec.terrain.baseTemperature;
        world.terrain.seasonalOffset = spec.terrain.seasonalOffset;
        applyTerrainSplines(world.terrain, spec.terrain.splines);
    }
    if (heightsChanged) {
        static constexpr std::array stages{GenerationStage::Terrain, GenerationStage::Water, GenerationStage::Hydrology,
                                           GenerationStage::Settlements, GenerationStage::Roads};
        world.water = WaterBodies(world.size, world.terrain.elevation, spec.terrain.splines);
        changes_ = stages;
    } else if (baseChanged || seasonChanged) {
        static constexpr std::array baseStages{GenerationStage::Terrain, GenerationStage::Hydrology,
                                               GenerationStage::Settlements, GenerationStage::Roads};
        static constexpr std::array seasonStages{GenerationStage::Terrain};
        applyTemperatures(world.terrain, spec.terrain.baseTemperature, spec.terrain.seasonalOffset, *world.water.level());
        if (baseChanged) { changes_ = baseStages; }
        else { changes_ = seasonStages; }
    }
    // Сезонная поправка меняет доступность зерна, но не расположение полей и дорог.
    if (heightsChanged || baseChanged) {
        buildHydrology(world);
        placeSettlements(world);
        buildRoads(world, false);
    }
    result_.request = request;
    return {};
}

bool WorldGenerator::changed(GenerationStage stage) const {
    return std::ranges::find(changes_, stage) != changes_.end();
}

} // namespace genesis
