#include "genesis/generation.hpp"

#include <algorithm>
#include <optional>
#include <ranges>
#include <span>
#include <sstream>
#include <utility>

#include "genesis/scrolling_hydrology.hpp"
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
    check("populationDensity", spec.populationDensity, limits::populationDensity);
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

std::vector<GenerationStage> updateClimate(World& world, const TerrainSettings& before, const TerrainSettings& after,
                                           std::optional<int32_t> roadPadding) {
    using S = GenerationStage;
    if (before == after) { return {}; }
    updateWorldTerrain(world, before, after);
    const bool rainfallChanged = before.humidityScale != after.humidityScale;
    if (!rainfallChanged && before.baseTemperature == after.baseTemperature &&
        before.temperatureScale == after.temperatureScale) {
        // Сезон влияет на снег, лёд и вид леса. Урожай доступен только на открытом поле.
        return {S::Surface};
    }

    std::vector<S> changes{S::Climate, S::Surface};
    const auto cover = refreshLandCover(world, true);
    const bool scrolling = world.water.seaSpan() > 0;
    if (rainfallChanged) {
        // Влажность определяет и осадки, и открытые сухие впадины.
        if (scrolling) { buildScrollingHydrology(world); }
        else { buildHydrology(world); }
        changes.push_back(S::Drainage);
        changes.push_back(S::Hydrology);
    } else if (cover.deserts) {
        refreshRiverChannels(world);
        changes.push_back(S::Hydrology);
    }
    if (roadPadding && (rainfallChanged || cover.access)) {
        placeSettlements(world);
        buildRoads(world, scrolling, *roadPadding);
        changes.push_back(S::Settlements);
        changes.push_back(S::Roads);
    }
    return changes;
}

std::vector<GenerationStage> updateWorldLayers(World& world, const TerrainSettings& before,
                                               const WorldSpec& after, int32_t roadPadding) {
    using S = GenerationStage;
    const bool densityChanged = world.populationDensity != after.populationDensity;
    world.populationDensity = after.populationDensity;
    auto changes = updateClimate(world, before, after.terrain, roadPadding);
    // При одновременной правке климата площадки уже могли обновиться.
    if (densityChanged && std::ranges::find(changes, S::Settlements) == changes.end()) {
        changes.push_back(S::Settlements);
        if (selectSettlements(world)) {
            buildRoads(world, world.water.seaSpan() > 0, roadPadding);
            changes.push_back(S::Roads);
        }
    }
    return changes;
}

std::optional<InputError> WorldGenerator::run(const GenerationRequest& request, bool restart) {
    const auto& spec = request.spec;
    if (auto error = validateRequest(request)) { return error; }

    auto& world = result_.world;
    const auto& previous = result_.request.spec;
    const auto& before = previous.terrain;
    const auto& after = spec.terrain;
    const bool newRegion = restart || world.terrain.samples.empty() || request.seed != result_.request.seed ||
                           request.origin != result_.request.origin ||
                           spec.width != previous.width || spec.height != previous.height;
    changes_.clear();
    if (!newRegion && before == after && previous.populationDensity == spec.populationDensity) { return {}; }

    using S = GenerationStage;
    if (newRegion || !before.sameReliefNoise(after) || before.splines != after.splines) {
        if (newRegion) {
            world.size = {spec.width, spec.height};
            world.seed = request.seed;
            world.origin = request.origin;
            buildTerrain(request, world.terrain);
        } else {
            updateWorldTerrain(world, before, after);
        }
        world.water = WaterBodies(world.size, world.terrain.elevation, after.splines);
        refreshLandCover(world, !newRegion);
        buildHydrology(world);
        world.populationDensity = spec.populationDensity;
        placeSettlements(world);
        buildRoads(world, false);
        changes_ = {S::Terrain, S::Climate, S::Surface, S::Water, S::Drainage, S::Hydrology, S::Settlements, S::Roads};
    } else {
        changes_ = updateWorldLayers(world, before, spec, 0);
    }
    result_.request = request;
    return {};
}

bool WorldGenerator::changed(GenerationStage stage) const {
    return std::ranges::find(changes_, stage) != changes_.end();
}

} // namespace genesis
