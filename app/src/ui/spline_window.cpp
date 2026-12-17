#include "ui/spline_window.hpp"

#include "imgui.h"
#include "ui/spline_editor.hpp"

namespace genesis {

bool SplineWindow::init(SDL_Window* mainWindow) {
    const float scale = SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(mainWindow));
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("Сплайны рельефа", static_cast<int>(780 * scale),
                                     static_cast<int>(760 * scale),
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
                                     &window, &renderer)) {
        SDL_Log("SDL_CreateWindowAndRenderer: %s", SDL_GetError());
        return false;
    }
    window_.reset(window);
    renderer_.reset(renderer);
    SDL_SetWindowMinimumSize(window, static_cast<int>(590 * scale), static_cast<int>(520 * scale));
    if (!imgui_.init(window, renderer)) {
        SDL_Log("Spline editor ImGui backend init failed");
        return false;
    }
    return true;
}

void SplineWindow::raise() {
    if (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_MINIMIZED) {
        SDL_RestoreWindow(window_.get());
    }
    SDL_RaiseWindow(window_.get());
}

bool SplineWindow::handleEvent(const SDL_Event& event) {
    imgui_.handleEvent(event);
    return event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
           (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE &&
            !event.key.repeat && !ImGui::GetIO().WantTextInput);
}

bool SplineWindow::draw(SplineEditor& editor, TerrainSplines& splines) {
    imgui_.beginFrame();
    const bool changed = editor.draw(splines);
    auto* renderer = renderer_.get();
    SDL_SetRenderDrawColor(renderer, 20, 24, 28, SDL_ALPHA_OPAQUE);
    SDL_RenderClear(renderer);
    imgui_.render(renderer);
    SDL_RenderPresent(renderer);
    return changed;
}

} // namespace genesis
