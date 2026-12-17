#pragma once

#include "sdl_ptr.hpp"
#include "ui/imgui_layer.hpp"

namespace genesis {

class SplineEditor;
struct TerrainSplines;

// Окно можно закрывать и открывать заново, сохраняя состояние редактора в App.
class SplineWindow {
public:
    bool init(SDL_Window* mainWindow);
    SDL_Window* window() const { return window_.get(); }
    Redraw& redraw() { return imgui_.redraw(); }
    void raise();

    // true, если пользователь закрыл окно.
    bool handleEvent(const SDL_Event& event);
    bool draw(SplineEditor& editor, TerrainSplines& splines);

private:
    WindowPtr window_;
    RendererPtr renderer_;
    ImGuiLayer imgui_;
};

} // namespace genesis
