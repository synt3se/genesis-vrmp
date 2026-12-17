#include "ui/imgui_layer.hpp"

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

ImGuiLayer::~ImGuiLayer() {
    if (!context_) {
        return;
    }
    auto* previous = ImGui::GetCurrentContext();
    makeCurrent();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::SetCurrentContext(previous);
    ImGui::DestroyContext(context_);
}

void ImGuiLayer::makeCurrent() const {
    ImGui::SetCurrentContext(context_);
}

bool ImGuiLayer::init(SDL_Window* window, SDL_Renderer* renderer) {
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
        ImGui::DestroyContext(context);
        return false;
    }
    context_ = context;
    return true;
}

bool ImGuiLayer::handleEvent(const SDL_Event& event) {
    makeCurrent();
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        redraw_.pointerMoved(SDL_GetTicks());
    } else {
        redraw_.request();
    }
    ImGui_ImplSDL3_ProcessEvent(&event);
    const ImGuiIO& io = ImGui::GetIO();
    return (isMouseEvent(event.type) && io.WantCaptureMouse) ||
           (isKeyboardEvent(event.type) && io.WantCaptureKeyboard);
}

void ImGuiLayer::beginFrame() {
    makeCurrent();
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::render(SDL_Renderer* renderer) {
    ImGui::Render();
    // ImGui рисует в координатах окна. Масштаб возвращается к 1, потому что карта
    // и перевод событий мыши работают в пикселях рендерера
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    SDL_SetRenderScale(renderer, scale.x, scale.y);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_SetRenderScale(renderer, 1.0f, 1.0f);
    redraw_.presented(SDL_GetTicks());
}

} // namespace genesis
