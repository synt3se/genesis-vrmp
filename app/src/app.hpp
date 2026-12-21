#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "genesis/generation.hpp"
#include "map_display.hpp"
#include "render/map_view.hpp"
#include "ui/settings_dialog.hpp"
#include "ui/spline_editor.hpp"
#include "ui/window.hpp"
#include "visual_map.hpp"

namespace genesis {

class App {
public:
    bool init(uint64_t seed, const char* snapshotPath = nullptr);
    SDL_AppResult handleEvent(const SDL_Event& event);
    // true, пока одному из окон нужны кадры без новых событий.
    bool iterate();

private:
    VisualMap map() const;
    bool refreshMap();
    bool regenerate(const GenerationRequest& request, bool displayChanged = false);

    void openSplineWindow();
    bool drawEditor();
    void drawControls();
    void drawMap();

    // Текстуры карты должны освобождаться до рендерера главного окна.
    UiWindow mainWindow_;
    std::optional<UiWindow> splineWindow_;
    SplineEditor splineEditor_;
    SettingsDialog settingsDialog_;
    std::optional<float> pendingDensity_;
    std::variant<WorldGenerator, Snapshot> source_;
    MapDisplay display_;
    MapView mapView_;
    std::string error_;
};

} // namespace genesis
