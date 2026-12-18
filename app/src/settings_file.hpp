#pragma once

#include <filesystem>
#include <string_view>

#include "settings.hpp"

namespace genesis {

// Путь из поля ввода ImGui. Пустой результат означает недопустимое имя файла.
[[nodiscard]] std::filesystem::path settingsPath(std::string_view utf8);
[[nodiscard]] std::optional<InputError> loadSettingsFile(const std::filesystem::path& path, Settings& target);
[[nodiscard]] std::optional<InputError> saveSettingsFile(const std::filesystem::path& path, const Settings& settings);

} // namespace genesis
