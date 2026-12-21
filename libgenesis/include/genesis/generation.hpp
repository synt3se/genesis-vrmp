#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "genesis/world.hpp"
#include "genesis/world_spec.hpp"

namespace genesis {

struct GenerationRequest {
    WorldSpec spec{};
    uint64_t seed = 0;
    GridOrigin origin{};
};

struct InputError {
    std::string field;
    std::string message;
};

struct GenerationOutcome {
    GenerationRequest request;
    World world;
};

using GenerationResult = std::variant<InputError, GenerationOutcome>;

[[nodiscard]] std::optional<InputError> validateWorldSpec(const WorldSpec& spec);
[[nodiscard]] GenerationResult generateWorld(const GenerationRequest& request);

// Водоёмы классифицируются после сборки области из соседних фрагментов.
[[nodiscard]] std::optional<InputError> generateTerrainRegion(const GenerationRequest& request, Terrain& terrain);
// Уже проверенные настройки, тот же seed и участок. Обновляются только изменённые поля и их зависимости.
void updateTerrainRegion(Terrain& terrain, GridOrigin origin, GridSize size, uint64_t seed,
                         const TerrainSettings& before, const TerrainSettings& after);
// Кэш биомов и ресурсов после классификации воды.
void cacheLandCover(World& world);
// Пересчитывает высоты и явления по сохранённым шумам и уже проверенным сплайнам.
void applyTerrainSplines(Terrain& terrain, const TerrainSplines& splines);
// Обновляет климат и явления по готовым высотам и шумам.
void applyTemperatures(Terrain& terrain, float baseTemperature, float seasonalOffset, float seaLevel);
void applyBaseTemperature(Terrain& terrain, float baseTemperature, float seaLevel);

enum class GenerationStage {
    Terrain, Climate, Surface, Water, Drainage, Hydrology, Settlements, Roads
};

// Только для изменений климата готового мира. У миниатюры нет дорожной сети.
std::vector<GenerationStage> updateClimate(World& world, const TerrainSettings& before, const TerrainSettings& after,
                                           std::optional<int32_t> roadPadding);

// Изменение климата или плотности при неизменных высотах и границах участка.
std::vector<GenerationStage> updateWorldLayers(World& world, const TerrainSettings& before,
                                               const WorldSpec& after, int32_t roadPadding);

// Один генератор хранит один мир. Заимствованные данные действительны до его обновления.
class WorldGenerator {
public:
    WorldGenerator() = default;
    WorldGenerator(WorldGenerator&&) noexcept = default;
    WorldGenerator& operator=(WorldGenerator&&) noexcept = default;

    // generate начинает заново, update повторно использует готовые расчёты.
    // При ошибке исходный запрос и мир сохраняются.
    [[nodiscard]] std::optional<InputError> generate(const GenerationRequest& request) {
        return run(request, true);
    }
    [[nodiscard]] std::optional<InputError> update(const GenerationRequest& request) {
        return run(request, false);
    }

    // Генерирует рельеф, водоёмы и реки, повторно используя готовые расчёты.
    [[nodiscard]] std::optional<InputError> generateTerrain(const GenerationRequest& request = {}) {
        return update(request);
    }

    [[nodiscard]] const GenerationRequest& request() const { return result_.request; }
    [[nodiscard]] const World& world() const { return result_.world; }
    // Обновлённые поля последнего успешного вызова.
    [[nodiscard]] std::span<const GenerationStage> changes() const { return changes_; }
    [[nodiscard]] bool changed(GenerationStage stage) const;

private:
    friend GenerationResult generateWorld(const GenerationRequest& request);
    [[nodiscard]] std::optional<InputError> run(const GenerationRequest& request, bool restart);

    GenerationOutcome result_;
    std::vector<GenerationStage> changes_;
};

} // namespace genesis
