#pragma once

#include <cstdint>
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

// В запросе остаётся исходный seed прогона. Мир хранит seed конкретной попытки.
struct GenerationOutcome {
    GenerationRequest request;
    World world;
};

using GenerationResult = std::variant<InputError, GenerationOutcome>;

[[nodiscard]] GenerationResult generateWorld(const GenerationRequest& request);

} // namespace genesis
