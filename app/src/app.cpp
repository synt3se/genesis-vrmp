#include "app.hpp"

#include <utility>

#include "cartography/elevation_map.hpp"
#include "render/water_layer.hpp"
#include "ui/sidebar.hpp"

namespace genesis {

namespace {

constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 800;
constexpr SDL_Color kBackground{20, 24, 28, SDL_ALPHA_OPAQUE};

} // namespace

bool App::init(uint64_t seed, const char* snapshotPath) {
    // Окно задаётся в логических единицах, поэтому размер домножается на масштаб экрана
    const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("Genesis", static_cast<int>(kWindowWidth * scale),
                                     static_cast<int>(kWindowHeight * scale),
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
                                     &window, &renderer)) {
        SDL_Log("SDL_CreateWindowAndRenderer: %s", SDL_GetError());
        return false;
    }
    window_.reset(window);
    renderer_.reset(renderer);
    SDL_SetRenderVSync(renderer, 1);

    if (!imgui_.init(window, renderer)) {
        SDL_Log("ImGui backend init failed");
        return false;
    }
    if (snapshotPath != nullptr) {
        Snapshot snapshot;
        if (!loadDemoMap(snapshotPath, snapshot)) {
            SDL_Log("Cannot read Genesis map snapshot: %s", snapshotPath);
            return false;
        }
        source_ = std::move(snapshot);
        return showMap(true);
    }
    return regenerate({.seed = seed});
}

SDL_AppResult App::handleEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }
    const auto* target = SDL_GetWindowFromEvent(&event);
    if (target != window_.get()) {
        if (target && splineWindow_ && target == splineWindow_->window()) {
            const bool close = splineWindow_->handleEvent(event);
            imgui_.makeCurrent();
            if (close) {
                splineWindow_.reset();
            }
        }
        return SDL_APP_CONTINUE;
    }
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        return SDL_APP_SUCCESS;
    }
    if (imgui_.handleEvent(event)) {
        if (event.type == SDL_EVENT_MOUSE_MOTION) {
            mapView_.clearHover();
        }
        return SDL_APP_CONTINUE;
    }
    if (event.type == SDL_EVENT_KEY_DOWN) {
        if (event.key.key == SDLK_ESCAPE && !event.key.repeat) {
            return SDL_APP_SUCCESS;
        }
        if (event.key.key == SDLK_SPACE) {
            if (const auto* shown = std::get_if<WorldGenerator>(&source_)) {
                auto request = shown->request();
                ++request.seed;
                regenerate(request);
            }
            return SDL_APP_CONTINUE;
        }
    }
    mapView_.handleEvent(renderer_.get(), event);
    return SDL_APP_CONTINUE;
}

bool App::iterate() {
    const auto now = SDL_GetTicks();
    const bool drawEditor = splineWindow_ && splineWindow_->redraw().due(now);
    bool drawMap = imgui_.redraw().due(now);
    if (drawEditor) {
        auto request = std::get<WorldGenerator>(source_).request();
        if (splineWindow_->draw(splineEditor_, request.spec.terrain.splines)) {
            if (!regenerate(request)) { splineWindow_->redraw().request(); }
            drawMap = true;
        }
        imgui_.makeCurrent();
    }

    if (drawMap) {
        imgui_.beginFrame();
        drawUi();
        SDL_Renderer* renderer = renderer_.get();
        SDL_SetRenderDrawColor(renderer, kBackground.r, kBackground.g, kBackground.b, kBackground.a);
        SDL_RenderClear(renderer);
        mapView_.draw(renderer);
        imgui_.render(renderer);
        SDL_RenderPresent(renderer);
    } else if (!drawEditor) {
        // На платформах без поддержки SDL_HINT_MAIN_CALLBACK_RATE вызовы продолжаются и в покое.
        SDL_Delay(8);
    }
    return imgui_.redraw().pending() || (splineWindow_ && splineWindow_->redraw().pending());
}

VisualMap App::viewOf(const MapSource& source) {
    return std::visit([](const auto& map) { return VisualMap{map}; }, source);
}

bool App::regenerate(const GenerationRequest& request, bool displayChanged) {
    auto& generator = std::get<WorldGenerator>(source_);
    const auto previous = generator.request();
    const bool hadMap = generator.world().size.width > 0;
    if (const auto error = generator.update(request)) {
        error_ = error->field + " — " + error->message;
        SDL_Log("%s", error_.c_str());
        return false;
    }
    if (!showMap(displayChanged)) {
        // Если загрузка текстуры не удалась, возвращаем модель к видимой карте.
        if (hadMap) {
            (void)generator.update(previous);
        }
        return false;
    }
    if (previous.seed != request.seed) {
        mapView_.clearSelection();
    }
    return true;
}

bool App::showMap(bool displayChanged) {
    const auto* generator = std::get_if<WorldGenerator>(&source_);
    const auto map = viewOf(source_);
    if ((!generator || displayChanged || !generator->changes().empty()) &&
        !paintBackground(map)) {
        error_ = "Не удалось показать карту.";
        return false;
    }
    error_.clear();
    return true;
}

bool App::paintBackground(const VisualMap& map) {
    PixelImage image;
    switch (display_.layer) {
    case MapLayer::Terrain:
        image.width = map.width;
        image.height = map.height;
        image.pixels.reserve(map.elevation.size());
        for (int32_t cell = 0; cell < map.width * map.height; ++cell) {
            const auto c = terrainColor(map, cell, display_.style);
            image.pixels.push_back({c.r, c.g, c.b, 255});
        }
        break;
    case MapLayer::Elevation:
        image = paintElevation(map);
        break;
    case MapLayer::Water:
        image = paintWaterMap(map);
        break;
    case MapLayer::Continentalness:
    case MapLayer::Erosion:
    case MapLayer::PeaksValleys:
        image = paintNoiseMap(map, display_.layer);
        break;
    }

    return mapView_.setBackground(renderer_.get(), std::move(image));
}

void App::openSplineWindow() {
    if (splineWindow_) {
        splineWindow_->raise();
    } else if (!splineWindow_.emplace().init(window_.get())) {
        splineWindow_.reset();
        error_ = "Не удалось открыть окно редактора сплайнов.";
    }
}

void App::drawControls() {
    const MapDisplay previousDisplay = display_;
    const auto* shown = std::get_if<WorldGenerator>(&source_);
    const bool displayChanged = viewSection(display_, shown ? &shown->request().spec.terrain.splines : nullptr);
    bool worldChanged = false;
    bool openSplines = false;
    GenerationRequest request;
    if (shown) {
        request = shown->request();
        worldChanged = generationSection(request, openSplines, imgui_.redraw());
    } else {
        snapshotInfo(viewOf(source_));
    }
    if (worldChanged) {
        const bool resetSplines = splineWindow_ && shown->request().spec.terrain.splines != request.spec.terrain.splines;
        if (!regenerate(request, displayChanged)) {
            display_ = previousDisplay;
        } else if (resetSplines) {
            splineWindow_->redraw().request();
        }
    } else if (displayChanged) {
        if (paintBackground(viewOf(source_))) {
            error_.clear();
        } else {
            display_ = previousDisplay;
            error_ = "Не удалось показать слой.";
        }
    }
    if (openSplines) {
        openSplineWindow();
    }
    if (!error_.empty()) {
        showMapError(error_);
    }
}

void App::drawUi() {
    const bool sidebarOpen = beginSidebar();
    const float sidebarWidth = sidebarWidthInPixels();

    int outputWidth = 0;
    int outputHeight = 0;
    SDL_GetRenderOutputSize(renderer_.get(), &outputWidth, &outputHeight);
    const SDL_FRect viewport{sidebarWidth, 0.0f, static_cast<float>(outputWidth) - sidebarWidth,
                             static_cast<float>(outputHeight)};
    mapView_.setViewport(viewport);
    if (sidebarOpen) {
        drawControls();
    }
    // Ползунок мог заменить владельца карты. Ссылки нужны только до конца кадра.
    const auto map = viewOf(source_);
    if (!mapView_.prepareView(renderer_.get(), map, display_)) {
        display_.threeD = false;
        error_ = "Не удалось показать 3D.";
    }
    if (sidebarOpen) {
        if (!display_.threeD) { mapView_.drawMinimap(map); }
        inspectorSection(map, mapView_.selectedCell());
        if (display_.layer == MapLayer::Elevation) {
            elevationLegend(map.level);
        } else if (display_.layer == MapLayer::Water) {
            waterLegend();
        }
    }
    endSidebar();
    cellTooltip(map, mapView_.hoveredCell());
}

} // namespace genesis
