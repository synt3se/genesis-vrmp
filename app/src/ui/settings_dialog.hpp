#pragma once

#include <string>

namespace genesis {

struct Settings;

class SettingsDialog {
public:
    // Возвращает true только после успешного импорта.
    bool draw(Settings& settings);

private:
    bool submit(Settings& settings);

    char path_[4096] = "terrain-settings.txt";
    bool exporting_ = false;
    bool overwrite_ = false;
    std::string error_;
    std::string status_;
};

} // namespace genesis
