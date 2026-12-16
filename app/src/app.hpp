#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <variant>

#include "cartography/terrain_painter.hpp"
#include "genesis/generation.hpp"
#include "map_display.hpp"
#include "render/map_view.hpp"
#include "render/resource_layer.hpp"
#include "sdl_ptr.hpp"
#include "ui/biome_legend.hpp"
#include "ui/imgui_layer.hpp"
#include "visual_map.hpp"

namespace genesis {

class App {
public:
    bool init(uint64_t seed, const char* snapshotPath = nullptr);
    SDL_AppResult handleEvent(const SDL_Event& event);
    void iterate();

private:
    using MapSource = std::variant<WorldGenerator, Snapshot>;

    static VisualMap viewOf(const MapSource& source);
    bool regenerate(const GenerationRequest& request, bool displayChanged = false);
    bool showMap(bool displayChanged);
    bool paintBackground(const VisualMap& map);
    const VisualMap* visibleTransport(const VisualMap& map) const;
    void drawControls();
    void drawUi();

    // Поля уничтожаются в обратном порядке: карта и ImGui раньше рендерера, рендерер раньше окна
    WindowPtr window_;
    RendererPtr renderer_;
    ImGuiLayer imgui_;

    MapSource source_;
    MapDisplay display_;
    int roadNumber_ = 0;  // 0 показывает всю сеть
    std::string error_;
    TerrainPainter terrainPainter_;
    MapView mapView_;
    BiomeLegend biomeLegend_;
    ResourceLayer resources_;
};

} // namespace genesis
