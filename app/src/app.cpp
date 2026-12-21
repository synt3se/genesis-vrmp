#include "app.hpp"

#include "settings.hpp"
#include "ui/sidebar.hpp"

namespace genesis {

bool App::init(uint64_t seed, const char* snapshotPath) {
    if (!mainWindow_.init("Genesis", SDL_GetPrimaryDisplay(), {1280, 800})) { return false; }
    SDL_SetRenderVSync(mainWindow_.renderer(), 1);
    if (!snapshotPath) { return regenerate({.seed = seed}); }

    if (!loadDemoMap(snapshotPath, source_.emplace<Snapshot>())) {
        SDL_Log("Cannot read Genesis map snapshot: %s", snapshotPath);
        return false;
    }
    return refreshMap();
}

SDL_AppResult App::handleEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_QUIT) { return SDL_APP_SUCCESS; }

    const auto* target = SDL_GetWindowFromEvent(&event);
    if (!target) { return SDL_APP_CONTINUE; }
    const bool escape = event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && !event.key.repeat;
    if (splineWindow_ && target == splineWindow_->window()) {
        const auto input = splineWindow_->handleEvent(event);
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED || (escape && !input.editingText)) {
            splineWindow_.reset();
        }
        return SDL_APP_CONTINUE;
    }
    if (target != mainWindow_.window()) { return SDL_APP_CONTINUE; }
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) { return SDL_APP_SUCCESS; }
    if (mainWindow_.handleEvent(event).consumed) {
        if (event.type == SDL_EVENT_MOUSE_MOTION) { mapView_.clearHover(); }
        return SDL_APP_CONTINUE;
    }
    if (escape) { return SDL_APP_SUCCESS; }
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_SPACE) {
        if (const auto* generator = std::get_if<WorldGenerator>(&source_)) {
            auto request = generator->request();
            ++request.seed;
            regenerate(request);
        }
    } else {
        mapView_.handleEvent(mainWindow_.renderer(), event);
    }
    return SDL_APP_CONTINUE;
}

bool App::iterate() {
    const auto now = SDL_GetTicks();
    if (mapView_.loaded()) { mainWindow_.redraw().request(); }
    const bool editorDue = splineWindow_ && splineWindow_->redraw().due(now);
    const bool edited = editorDue && drawEditor();
    if (edited || mainWindow_.redraw().due(now)) {
        drawMap();
    } else if (!editorDue) {
        // На платформах без поддержки SDL_HINT_MAIN_CALLBACK_RATE вызовы продолжаются и в покое.
        SDL_Delay(8);
    }
    return mapView_.loading() || mainWindow_.redraw().pending() || (splineWindow_ && splineWindow_->redraw().pending());
}

VisualMap App::map() const {
    return std::visit([](const auto& source) { return VisualMap{source}; }, source_);
}

bool App::refreshMap() {
    const auto* generator = std::get_if<WorldGenerator>(&source_);
    if (!mapView_.setBackground(mainWindow_.renderer(), map(), display_,
                                generator ? &generator->request() : nullptr)) {
        error_ = "Не удалось показать карту.";
        return false;
    }
    error_.clear();
    return true;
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
    if ((displayChanged || !generator.changes().empty()) && !refreshMap()) {
        // При ошибке загрузки текстуры возвращаем модель к видимой карте.
        if (hadMap) { (void)generator.update(previous); }
        return false;
    }
    if (previous.seed != request.seed) { mapView_.clearSelection(); }
    return true;
}

void App::openSplineWindow() {
    if (splineWindow_) {
        splineWindow_->raise();
        return;
    }
    const auto display = SDL_GetDisplayForWindow(mainWindow_.window());
    if (!splineWindow_.emplace().init("Сплайны рельефа", display, {780, 760}, {590, 520})) {
        splineWindow_.reset();
        error_ = "Не удалось открыть окно редактора сплайнов.";
    }
}

bool App::drawEditor() {
    auto request = std::get<WorldGenerator>(source_).request();
    splineWindow_->beginFrame();
    const bool edited = splineEditor_.draw(request.spec.terrain.splines);
    splineWindow_->present();
    if (edited && !regenerate(request)) { splineWindow_->redraw().request(); }
    return edited;
}

void App::drawControls() {
    const auto* generator = std::get_if<WorldGenerator>(&source_);
    Settings settings{.display = display_};
    viewSection(settings.display, generator ? &generator->request().spec.terrain.splines : nullptr);

    GenerationActions actions;
    auto& request = settings.generation;
    if (generator) {
        request = generator->request();
        actions = generationSection(request, pendingDensity_);
        actions.changed |= settingsDialog_.draw(settings);
    } else {
        snapshotInfo(map());
    }

    const auto previous = display_;
    display_ = settings.display;
    const bool displayChanged = previous.activeLayer() != display_.activeLayer() || previous.style != display_.style ||
                                previous.activeMode() != display_.activeMode() ||
                                previous.climateOpacity != display_.climateOpacity ||
                                previous.flowArrows != display_.flowArrows;
    if (actions.changed) {
        const bool splinesChanged = generator->request().spec.terrain.splines != request.spec.terrain.splines;
        if (!regenerate(request, displayChanged)) {
            display_ = previous;
        } else if (splineWindow_ && splinesChanged) {
            splineWindow_->redraw().request();
        }
    } else if (displayChanged && !refreshMap()) {
        display_ = previous;
    }
    if (actions.repeatSeed) { mainWindow_.redraw().request(); }
    if (actions.openSplines) { openSplineWindow(); }
    if (!error_.empty()) { showMapError(error_); }
}

void App::drawMap() {
    mainWindow_.beginFrame();
    const bool sidebarOpen = beginSidebar();
    auto* renderer = mainWindow_.renderer();
    const float left = sidebarWidthInPixels();
    int width = 0, height = 0;
    SDL_GetRenderOutputSize(renderer, &width, &height);
    mapView_.setViewport({left, 0.f, width - left, static_cast<float>(height)});
    if (sidebarOpen) { drawControls(); }

    // Заимствуем данные после всех изменений генератора в этом кадре.
    const auto base = map();
    if (sidebarOpen && !display_.threeD) { mapView_.drawMinimap(renderer, display_, base); }
    if (!mapView_.prepareView(renderer, base, display_)) {
        error_ = display_.threeD ? "Не удалось показать 3D." : "Не удалось загрузить участок карты.";
        display_.threeD = false;
        endSidebar();
        mainWindow_.present();
        return;
    }
    const auto current = mapView_.activeMap(base);
    if (sidebarOpen) {
        inspectorSection(current, mapView_.selectedCell());
        if (display_.activeLayer() == MapLayer::Elevation) {
            elevationLegend(current.level);
        } else if (display_.activeLayer() == MapLayer::Water) {
            waterLegend(current.generatedWorld() != nullptr);
        }
    }
    endSidebar();
    cellTooltip(current, mapView_.hoveredCell());
    mapView_.draw(renderer);
    mainWindow_.present();
}

} // namespace genesis
