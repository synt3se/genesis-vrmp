#include "ui/settings_dialog.hpp"

#include <algorithm>

#include "imgui.h"
#include "settings_file.hpp"

namespace genesis {
namespace fs = std::filesystem;
namespace {

std::string pathText(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

} // namespace

bool SettingsDialog::submit(Settings& settings) {
    const auto path = settingsPath(path_);
    if (path.empty()) {
        error_ = "Укажите имя файла с расширением .txt.";
        return false;
    }
    if (exporting_) {
        std::error_code ec;
        const auto status = fs::symlink_status(path, ec);
        if (status.type() != fs::file_type::not_found && !fs::is_regular_file(status)) {
            error_ = "Укажите путь к обычному файлу.";
            return false;
        }
        if (fs::exists(status) && !overwrite_) {
            overwrite_ = true;
            return false;
        }
    }
    const auto error = exporting_ ? saveSettingsFile(path, settings) : loadSettingsFile(path, settings);
    if (error) {
        error_ = error->field + " — " + error->message;
        return false;
    }
    status_ = (exporting_ ? "Сохранено в " : "Прочитано из ") + pathText(path.filename());
    return true;
}

bool SettingsDialog::draw(Settings& settings) {
    ImGui::SeparatorText("Настройки (.txt)");
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * .5f;
    const bool save = ImGui::Button("Экспорт...", {half, 0});
    ImGui::SameLine();
    const bool load = ImGui::Button("Импорт...", {-1, 0});
    if (save || load) {
        exporting_ = save;
        overwrite_ = false;
        error_.clear();
        status_.clear();
    }
    const char* title = exporting_ ? "Экспорт настроек" : "Импорт настроек";
    if (save || load) { ImGui::OpenPopup(title); }
    if (!status_.empty()) { ImGui::TextWrapped("%s", status_.c_str()); }

    const float width = std::min(ImGui::GetFontSize() * 32.f, ImGui::GetMainViewport()->WorkSize.x * .95f);
    ImGui::SetNextWindowSize({width, 0});
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return false; }

    ImGui::TextUnformatted("Имя файла или путь (.txt)");
    if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(); }
    ImGui::SetNextItemWidth(-1);
    const bool enter = ImGui::InputText("##path", path_, sizeof(path_),
                                        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    if (ImGui::IsItemEdited()) {
        overwrite_ = false;
        error_.clear();
    }
    std::error_code ec;
    const auto folder = fs::current_path(ec);
    if (!ec) { ImGui::TextWrapped("Рабочая папка — %s", pathText(folder).c_str()); }
    if (overwrite_) { ImGui::TextWrapped("Файл уже существует. Заменить его?"); }
    if (!error_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 170, 140, 255));
        ImGui::TextWrapped("%s", error_.c_str());
        ImGui::PopStyleColor();
    }

    const char* action = exporting_ ? (overwrite_ ? "Заменить" : "Сохранить") : "Загрузить";
    const bool confirm = ImGui::Button(action) || enter || ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    ImGui::SameLine();
    const bool cancel = ImGui::Button("Отмена") || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    const bool done = !cancel && confirm && submit(settings);
    if (cancel || done) { ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup();
    return done && !exporting_;
}

} // namespace genesis
