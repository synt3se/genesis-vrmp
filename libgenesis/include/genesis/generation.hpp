#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <variant>

#include "genesis/world.hpp"
#include "genesis/world_spec.hpp"

namespace genesis {

struct GenerationFeatures {
    bool resources = true;
    bool villages = true;
};

struct GenerationRequest {
    WorldSpec spec{};
    uint64_t seed = 0;
    GenerationFeatures features{};
};

struct InputError {
    std::string field;
    std::string message;
};

// В запросе остаётся исходный seed прогона. Мир хранит seed конкретной попытки.
struct GenerationOutcome {
    GenerationRequest request;
    World world;
};

using GenerationResult = std::variant<InputError, GenerationOutcome>;

[[nodiscard]] GenerationResult generateWorld(const GenerationRequest& request);

enum class GenerationStage {
    Terrain, Water, Temperature, Precipitation, Drainage, Rivers, Relief,
    Freshwater, Moisture, Biomes, Resources, Villages, Trade, Roads
};

class Pipeline;

// Один генератор хранит один мир. Заимствованные данные действительны до его обновления.
class WorldGenerator {
public:
    WorldGenerator();
    ~WorldGenerator();
    WorldGenerator(WorldGenerator&&) noexcept;
    WorldGenerator& operator=(WorldGenerator&&) noexcept;

    // generate начинает заново, update повторно использует готовые расчёты.
    // При ошибке исходный запрос и мир сохраняются.
    [[nodiscard]] std::optional<InputError> generate(const GenerationRequest& request);
    [[nodiscard]] std::optional<InputError> update(const GenerationRequest& request);

    // Природные слои до биомов включительно. Затем можно добавлять промыслы
    // и деревни в любом порядке, сохраняя уже включённые возможности.
    [[nodiscard]] std::optional<InputError> generateTerrain(GenerationRequest request = {});
    [[nodiscard]] std::optional<InputError> generateResources();
    [[nodiscard]] std::optional<InputError> generateVillages();

    [[nodiscard]] const GenerationRequest& request() const;
    [[nodiscard]] const World& world() const;
    // Обновлённые поля последнего успешного вызова, включая очистку отключённых слоёв.
    [[nodiscard]] std::span<const GenerationStage> changes() const;
    [[nodiscard]] bool changed(GenerationStage stage) const;

private:
    std::unique_ptr<Pipeline> pipeline_;
};

} // namespace genesis
