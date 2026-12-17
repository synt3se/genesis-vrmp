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

struct GenerationRequest {
    WorldSpec spec{};
    uint64_t seed = 0;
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

[[nodiscard]] GenerationResult generateWorld(const GenerationRequest& request);

enum class GenerationStage {
    Terrain, Water, Temperature, Precipitation, Drainage, Rivers, Relief,
    Freshwater, Moisture, Biomes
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

    // Генерирует природные слои до биомов включительно, повторно используя готовые расчёты.
    [[nodiscard]] std::optional<InputError> generateTerrain(const GenerationRequest& request = {});

    [[nodiscard]] const GenerationRequest& request() const;
    [[nodiscard]] const World& world() const;
    // Обновлённые поля последнего успешного вызова.
    [[nodiscard]] std::span<const GenerationStage> changes() const;
    [[nodiscard]] bool changed(GenerationStage stage) const;

private:
    std::unique_ptr<Pipeline> pipeline_;
};

} // namespace genesis
