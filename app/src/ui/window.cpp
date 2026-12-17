#include "ui/window.hpp"

#include <array>
#include <filesystem>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

namespace genesis {

namespace {

constexpr float kFontSize = 16.0f;

// Встроенный шрифт ImGui без кириллицы, поэтому берём системный.
// Если ни одного нет, подписи на русском превратятся в знаки вопроса, но приложение работает
constexpr std::array kFontCandidates{
    "C:/Windows/Fonts/segoeui.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
    "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
    "/usr/share/fonts/liberation-sans-fonts/LiberationSans-Regular.ttf",
    "/System/Library/Fonts/Supplemental/Arial.ttf",
};

void loadFont() {
    ImGuiIO& io = ImGui::GetIO();
    for (const char* path : kFontCandidates) {
        std::error_code error;
        if (std::filesystem::exists(path, error) && io.Fonts->AddFontFromFileTTF(path, kFontSize) != nullptr) {
            return;
        }
    }
    SDL_Log("no font with Cyrillic found, using the built-in one");
}

bool isMouseEvent(Uint32 type) {
    return type == SDL_EVENT_MOUSE_MOTION || type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
           type == SDL_EVENT_MOUSE_BUTTON_UP || type == SDL_EVENT_MOUSE_WHEEL;
}

bool isKeyboardEvent(Uint32 type) {
    return type == SDL_EVENT_KEY_DOWN || type == SDL_EVENT_KEY_UP || type == SDL_EVENT_TEXT_INPUT;
}

bool initBackends(SDL_Window* window, SDL_Renderer* renderer) {
    if (!ImGui_ImplSDL3_InitForSDLRenderer(window, renderer)) {
        return false;
    }
    if (!ImGui_ImplSDLRenderer3_Init(renderer)) {
        ImGui_ImplSDL3_Shutdown();
        return false;
    }
    // Захват мыши общий для всех окон. Иначе второй NewFrame сбросит захват
    // первого при перетаскивании точки за пределы редактора.
    ImGui_ImplSDL3_SetMouseCaptureMode(ImGui_ImplSDL3_MouseCaptureMode_Disabled);
    SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "1");
    return true;
}

} // namespace

UiWindow::~UiWindow() {
    if (!context_) {
        return;
    }
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::SetCurrentContext(previous);
    ImGui::DestroyContext(context_);
}

bool UiWindow::init(const char* title, SDL_DisplayID display, SDL_Point size, SDL_Point minimum) {
    const auto pixels = [scale = SDL_GetDisplayContentScale(display)](int units) {
        return static_cast<int>(units * scale);
    };
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer(title, pixels(size.x), pixels(size.y),
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
                                     &window, &renderer)) {
        SDL_Log("SDL_CreateWindowAndRenderer: %s", SDL_GetError());
        return false;
    }
    window_.reset(window);
    renderer_.reset(renderer);
    if (minimum.x && minimum.y) {
        SDL_SetWindowMinimumSize(window, pixels(minimum.x), pixels(minimum.y));
    }

    IMGUI_CHECKVERSION();
    auto* context = ImGui::CreateContext();
    // При создании второго контекста ImGui оставляет активным первый.
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    ImGui::GetIO().IniFilename = nullptr;
    // В ожидании событий курсор остаётся видимым без перерисовки всего окна.
    ImGui::GetIO().ConfigInputTextCursorBlink = false;
    ImGui::StyleColorsDark();
    const float scale = SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window));
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
    loadFont();

    const bool ready = initBackends(window, renderer);
    ImGui::SetCurrentContext(previous);
    if (!ready) {
        SDL_Log("ImGui backend init failed: %s", title);
        ImGui::DestroyContext(context);
        return false;
    }
    context_ = context;
    return true;
}

void UiWindow::raise() {
    if (SDL_GetWindowFlags(window()) & SDL_WINDOW_MINIMIZED) {
        SDL_RestoreWindow(window());
    }
    SDL_RaiseWindow(window());
}

InputCapture UiWindow::handleEvent(const SDL_Event& event) {
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        redraw_.pointerMoved(SDL_GetTicks());
    } else {
        redraw_.request();
    }
    ImGui_ImplSDL3_ProcessEvent(&event);
    const ImGuiIO& io = ImGui::GetIO();
    const bool consumed = (isMouseEvent(event.type) && io.WantCaptureMouse) ||
                          (isKeyboardEvent(event.type) && io.WantCaptureKeyboard);
    ImGui::SetCurrentContext(previous);
    return {consumed, io.WantTextInput};
}

void UiWindow::beginFrame() {
    previous_ = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    SDL_SetRenderDrawColor(renderer(), 20, 24, 28, SDL_ALPHA_OPAQUE);
    SDL_RenderClear(renderer());
}

void UiWindow::present() {
    auto* renderer = renderer_.get();
    ImGui::Render();
    // ImGui рисует в координатах окна. Масштаб возвращается к 1, потому что карта
    // и перевод событий мыши работают в пикселях рендерера
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    SDL_SetRenderScale(renderer, scale.x, scale.y);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_SetRenderScale(renderer, 1.0f, 1.0f);
    SDL_RenderPresent(renderer);
    redraw_.presented(SDL_GetTicks());
    ImGui::SetCurrentContext(previous_);
}

} // namespace genesis
