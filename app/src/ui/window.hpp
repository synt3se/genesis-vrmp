#pragma once

#include "sdl_ptr.hpp"
#include "ui/redraw.hpp"

struct ImGuiContext;

namespace genesis {

struct InputCapture {
    bool consumed;
    bool editingText;
};

// Окно владеет рендерером и отдельным контекстом ImGui.
class UiWindow {
public:
    UiWindow() = default;
    UiWindow(const UiWindow&) = delete;
    UiWindow& operator=(const UiWindow&) = delete;
    ~UiWindow();

    bool init(const char* title, SDL_DisplayID display, SDL_Point size, SDL_Point minimum = {});
    void raise();
    [[nodiscard]] SDL_Window* window() const { return window_.get(); }
    [[nodiscard]] SDL_Renderer* renderer() const { return renderer_.get(); }
    [[nodiscard]] Redraw& redraw() { return redraw_; }

    InputCapture handleEvent(const SDL_Event& event);
    void beginFrame();
    void present();

private:
    WindowPtr window_;
    RendererPtr renderer_;
    ImGuiContext* context_ = nullptr;
    ImGuiContext* previous_ = nullptr;
    Redraw redraw_;
};

} // namespace genesis
