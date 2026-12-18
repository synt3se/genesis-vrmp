#include "settings_file.hpp"

#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace genesis {
namespace fs = std::filesystem;

fs::path settingsPath(std::string_view utf8) {
    fs::path path{std::u8string(utf8.begin(), utf8.end())};
    if (!path.has_filename() || path.filename() == "." || path.filename() == "..") { return {}; }
    if (!path.has_extension()) { path += ".txt"; }
    auto ext = path.extension().u8string();
    for (auto& ch : ext) { ch = static_cast<char8_t>(std::tolower(ch)); }
    return ext == u8".txt" ? path : fs::path{};
}

std::optional<InputError> loadSettingsFile(const fs::path& path, Settings& target) {
    std::error_code error;
    if (!fs::is_regular_file(path, error)) { return InputError{"Файл", "Укажите существующий файл настроек."}; }
    std::ifstream input(path);
    if (!input) { return InputError{"Файл", "Не удалось открыть файл для чтения."}; }
    return readSettings(input, target);
}

std::optional<InputError> saveSettingsFile(const fs::path& path, const Settings& settings) {
    std::ostringstream output;
    if (auto error = writeSettings(output, settings)) { return error; }
    const auto data = output.view();

    // Заменяем предыдущий файл только после успешной записи и закрытия нового.
    auto temp = path;
    temp += ".tmp";
#ifdef _WIN32
    auto* file = _wfopen(temp.c_str(), L"wbx");
#else
    auto* file = std::fopen(temp.c_str(), "wbx");
#endif
    if (!file) { return InputError{"Файл", "Не удалось создать временный файл .tmp рядом с выбранным файлом."}; }
    const bool written = std::fwrite(data.data(), 1, data.size(), file) == data.size();
    const bool closed = std::fclose(file) == 0;
    std::error_code error;
    if (written && closed) {
        fs::rename(temp, path, error);
        if (!error) { return {}; }
    }
    fs::remove(temp, error);
    return InputError{"Файл", "Не удалось сохранить настройки."};
}

} // namespace genesis
