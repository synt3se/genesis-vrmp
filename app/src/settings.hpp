#pragma once

#include <iosfwd>
#include <optional>

#include "genesis/generation.hpp"
#include "map_display.hpp"

namespace genesis {

struct Settings {
    GenerationRequest generation{};
    MapDisplay display{};
};

[[nodiscard]] std::optional<InputError> readSettings(std::istream& in, Settings& target);
[[nodiscard]] std::optional<InputError> writeSettings(std::ostream& out, const Settings& settings);

} // namespace genesis
