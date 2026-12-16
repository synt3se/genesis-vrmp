#include "app.hpp"

#include <utility>

#include "cartography/climate_map.hpp"
#include "cartography/elevation_map.hpp"
#include "render/load_terrain_atlas.hpp"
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
    if (const auto atlas = loadTerrainAtlas()) {
        terrainPainter_ = TerrainPainter{*atlas};
    }
    resources_.loadSymbols(renderer);
    mapView_.loadCitySymbol(renderer);
    if (snapshotPath != nullptr) {
        Snapshot snapshot;
        if (!loadDemoMap(snapshotPath, snapshot)) {
            SDL_Log("Cannot read Genesis map snapshot: %s", snapshotPath);
            return false;
        }
        source_ = std::move(snapshot);
        return showMap(true);
    }
    // У процедурной карты более крутые перепады. Сохраняем детали затенённых склонов.
    display_.style = {.reliefExaggeration = 13.0f, .ambient = 0.48f};
    return regenerate({.seed = seed});
}

SDL_AppResult App::handleEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }
    if (imgui_.handleEvent(event)) {
        if (event.type == SDL_EVENT_MOUSE_MOTION) {
            mapView_.clearHover();
        }
        return SDL_APP_CONTINUE;
    }
    if (event.type == SDL_EVENT_KEY_DOWN) {
        if (event.key.key == SDLK_ESCAPE) {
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
    const auto map = viewOf(source_);
    mapView_.handleEvent(renderer_.get(), event, visibleTransport(map));
    return SDL_APP_CONTINUE;
}

void App::iterate() {
    imgui_.beginFrame();
    drawUi();

    SDL_Renderer* renderer = renderer_.get();
    SDL_SetRenderDrawColor(renderer, kBackground.r, kBackground.g, kBackground.b, kBackground.a);
    SDL_RenderClear(renderer);
    const auto map = viewOf(source_);
    mapView_.draw(renderer, visibleTransport(map), roadNumber_, display_.showDecor);
    imgui_.render(renderer);
    SDL_RenderPresent(renderer);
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
    if ((!generator || displayChanged || backgroundChanged(display_.layer, *generator)) &&
        !paintBackground(map)) {
        error_ = "Не удалось показать карту.";
        return false;
    }
    if (display_.layer == MapLayer::Resources && map.resource.empty()) {
        display_.layer = MapLayer::Terrain;
    }
    if (!generator || generator->changed(GenerationStage::Resources)) {
        resources_.setMap(map);
    }
    if (!generator || generator->changed(GenerationStage::Biomes) ||
        generator->changed(GenerationStage::Villages)) {
        mapView_.setFeatures(renderer_.get(), map);
        roadNumber_ = 0;
    }
    error_.clear();
    return true;
}

bool App::paintBackground(const VisualMap& map) {
    PixelImage image;
    BiomeLegend legend;
    switch (display_.layer) {
    case MapLayer::Resources:
    case MapLayer::Terrain:
    case MapLayer::Ground: {
        const auto surface = display_.layer == MapLayer::Ground ? map.withoutSnow() : map;
        image = terrainPainter_.paint(surface, display_.style);
        // Образцы биомов берём с грунта до нанесения речных линий.
        legend.update(surface, image);
        paintRivers(image, map, false);
        break;
    }
    case MapLayer::Temperature:
    case MapLayer::Moisture:
    case MapLayer::Relief:
        image = paintClimateMap(map, display_.layer);
        break;
    case MapLayer::Elevation:
        image = paintElevation(map);
        break;
    case MapLayer::Water:
        image = paintWaterMap(map);
        paintRivers(image, map, display_.flowArrows);
        break;
    }

    if (!mapView_.setBackground(renderer_.get(), image, map.width, map.height)) {
        return false;
    }
    if (backgroundLayer(display_.layer) == MapLayer::Terrain || display_.layer == MapLayer::Ground) {
        biomeLegend_ = legend;
    }
    return true;
}

const VisualMap* App::visibleTransport(const VisualMap& map) const {
    return display_.layer == MapLayer::Terrain ? &map : nullptr;
}

void App::drawControls() {
    const MapDisplay previousDisplay = display_;
    bool worldChanged = false;
    GenerationRequest request;
    if (const auto* shown = std::get_if<WorldGenerator>(&source_)) {
        request = shown->request();
        worldChanged = generationSection(request);
    } else {
        snapshotInfo(viewOf(source_));
    }
    const bool displayChanged = viewSection(display_, viewOf(source_), mapView_.hasDecor());
    if (worldChanged) {
        if (!regenerate(request, displayChanged)) {
            display_ = previousDisplay;
        }
    } else if (displayChanged) {
        if (paintBackground(viewOf(source_))) {
            error_.clear();
        } else {
            display_ = previousDisplay;
            error_ = "Не удалось показать слой.";
        }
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
    const auto* transport = visibleTransport(map);
    if (sidebarOpen) {
        if (transport) {
            const auto* shown = std::get_if<WorldGenerator>(&source_);
            const int32_t requested = shown && shown->request().features.villages
                ? shown->request().spec.cityCount : 0;
            transportSection(map, roadNumber_, requested);
        }
        if (display_.layer == MapLayer::Resources) {
            resources_.drawLegend(mapView_.camera());
        }
        mapView_.drawMinimap(map);
        inspectorSection(map, mapView_.selectedCell());
        if (display_.layer == MapLayer::Terrain || display_.layer == MapLayer::Ground) {
            biomeLegend_.draw();
        } else if (display_.layer == MapLayer::Elevation) {
            elevationLegend(map.level);
        } else if (display_.layer == MapLayer::Water) {
            waterLegend(map.rivers.size());
        }
    }
    endSidebar();
    if (display_.layer == MapLayer::Resources) {
        resources_.drawMap(mapView_.camera(), viewport);
    }
    mapView_.drawCityLabels(transport, roadNumber_);
    cellTooltip(map, mapView_.hoveredCell(transport));
}

} // namespace genesis
