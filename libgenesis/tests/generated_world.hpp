#pragma once

#include <cstdint>
#include <utility>
#include <variant>

#include "doctest.h"

#include "genesis/generation.hpp"

namespace genesis {

inline World generatedWorld(const WorldSpec& spec, uint64_t seed, GenerationFeatures features = {}) {
    auto result = generateWorld({spec, seed, features});
    if (const auto* error = std::get_if<InputError>(&result)) {
        FAIL("Ошибка поля " << error->field << " - " << error->message);
    }
    return std::get<GenerationOutcome>(std::move(result)).world;
}

} // namespace genesis
