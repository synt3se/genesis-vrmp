#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "genesis/generation.hpp"
#include "map_display.hpp"
#include "render/map_view.hpp"
#include "sdl_ptr.hpp"
#include "ui/imgui_layer.hpp"
#include "ui/spline_editor.hpp"
#include "ui/spline_window.hpp"
#include "visual_map.hpp"

namespace genesis {

class App {
public:
    bool init(uint64_t seed, const char* snapshotPath = nullptr);
    SDL_AppResult handleEvent(const SDL_Event& event);
    // true, пока одному из окон нужны кадры без новых событий.
    bool iterate();

private:
    using MapSource = std::variant<WorldGenerator, Snapshot>;

    static VisualMap viewOf(const MapSource& source);
    bool regenerate(const GenerationRequest& request, bool displayChanged = false);
    bool showMap(bool displayChanged);
    bool paintBackground(const VisualMap& map);
    void openSplineWindow();
    void drawControls();
    void drawUi();

    // Поля уничтожаются в обратном порядке: карта и ImGui раньше рендерера, рендерер раньше окна
    WindowPtr window_;
    RendererPtr renderer_;
    ImGuiLayer imgui_;
    SplineEditor splineEditor_;
    std::optional<SplineWindow> splineWindow_;

    MapSource source_;
    MapDisplay display_;
    std::string error_;
    MapView mapView_;
};

} // namespace genesis
