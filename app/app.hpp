#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

#include "genesis/world.hpp"
#include "map_display.hpp"
#include "visual_map.hpp"
#include "render/map_view.hpp"
#include "render/resource_layer.hpp"
#include "cartography/terrain_painter.hpp"
#include "sdl_ptr.hpp"
#include "ui/biome_legend.hpp"
#include "ui/imgui_layer.hpp"

namespace genesis {

class App {
public:
    bool init(uint64_t seed, const char* snapshotPath = nullptr);
    SDL_AppResult handleEvent(const SDL_Event& event);
    void iterate();

private:
    bool regenerate();
    bool showMap(VisualMap next);
    bool paintBackground(const VisualMap& map);
    const VisualMap* visibleTransport() const;
    void drawUi();

    // Поля уничтожаются в обратном порядке: карта и ImGui раньше рендерера, рендерер раньше окна
    WindowPtr window_;
    RendererPtr renderer_;
    ImGuiLayer imgui_;

    // Параметры правит интерфейс; мир пересоздаётся из них в regenerate
    uint64_t seed_ = 0;
    WorldSpec spec_;
    MapDisplay display_;
    int roadNumber_ = 0;  // 0 показывает всю сеть
    bool showDemo_ = false;

    bool isSnapshot_ = false;
    VisualMap map_;
    TerrainPainter terrainPainter_;
    MapView mapView_;
    BiomeLegend biomeLegend_;
    ResourceLayer resources_;
};

} // namespace genesis
