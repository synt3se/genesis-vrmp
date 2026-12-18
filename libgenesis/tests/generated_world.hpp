#pragma once

#include <cstdint>
#include <utility>
#include <variant>

#include "doctest.h"

#include "genesis/generation.hpp"

namespace genesis {

inline World generatedWorld(const WorldSpec& spec, uint64_t seed, GridOrigin origin = {}) {
    auto result = generateWorld({spec, seed, origin});
    if (const auto* error = std::get_if<InputError>(&result)) {
        FAIL("Ошибка поля " << error->field << " - " << error->message);
    }
    return std::get<GenerationOutcome>(std::move(result)).world;
}

} // namespace genesis
