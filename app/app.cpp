#include "app.hpp"

#include <utility>

#include "cartography/elevation_map.hpp"
#include "render/water_layer.hpp"
#include "test_world.hpp"
#include "ui/sidebar.hpp"
#include "render/load_terrain_atlas.hpp"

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
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window, &renderer)) {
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
    if (snapshotPath != nullptr) {
        VisualMap snapshot;
        if (!loadDemoMap(snapshotPath, snapshot)) {
            SDL_Log("Cannot read Genesis map snapshot: %s", snapshotPath);
            return false;
        }
        if (!snapshot.resource.empty()) {
            resources_.loadSymbols(renderer);
        }
        if (!snapshot.cities.empty()) {
            mapView_.loadCitySymbol(renderer);
        }
        isSnapshot_ = true;
        display_.layer = MapLayer::Water;
        return showMap(std::move(snapshot));
    }
    seed_ = seed;
    return regenerate();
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
        if (event.key.key == SDLK_SPACE && !isSnapshot_) {
            ++seed_;
            return regenerate() ? SDL_APP_CONTINUE : SDL_APP_FAILURE;
        }
    }
    mapView_.handleEvent(renderer_.get(), event, visibleTransport());
    return SDL_APP_CONTINUE;
}

void App::iterate() {
    imgui_.beginFrame();
    drawUi();

    SDL_Renderer* renderer = renderer_.get();
    SDL_SetRenderDrawColor(renderer, kBackground.r, kBackground.g, kBackground.b, kBackground.a);
    SDL_RenderClear(renderer);
    mapView_.draw(renderer, visibleTransport(), roadNumber_);
    imgui_.render(renderer);
    SDL_RenderPresent(renderer);
}

bool App::regenerate() {
    VisualMap next;
    next.terrain = makeTestWorld(spec_, seed_);
    return showMap(std::move(next));
}

bool App::showMap(VisualMap next) {
    if (!paintBackground(next)) { return false; }
    // Снимок и процедурная карта публикуются только после успешной загрузки фона.
    map_ = std::move(next);
    resources_.setMap(map_);
    mapView_.updateCrossings(renderer_.get(), map_);
    roadNumber_ = 0;
    mapView_.clearSelection();
    return true;
}

bool App::paintBackground(const VisualMap& map) {
    const World& world = map.terrain;
    PixelImage image;
    BiomeLegend legend;
    switch (display_.layer) {
    case MapLayer::Resources:
    case MapLayer::Terrain:
        image = terrainPainter_.paint(world, display_.style);
        // Образцы биомов берём с грунта до нанесения речных линий.
        legend.update(world, image);
        paintRivers(image, map, false);
        break;
    case MapLayer::Elevation:
        image = paintElevation(world);
        break;
    case MapLayer::Water:
        image = paintWaterMap(map);
        paintRivers(image, map, display_.flowArrows);
        break;
    }

    if (!mapView_.setBackground(renderer_.get(), image, world.spec.width, world.spec.height)) {
        return false;
    }
    if (backgroundLayer(display_.layer) == MapLayer::Terrain) {
        biomeLegend_ = legend;
    }
    return true;
}

const VisualMap* App::visibleTransport() const {
    return display_.layer == MapLayer::Terrain ? &map_ : nullptr;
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
        const MapDisplay previousDisplay = display_;
        if (isSnapshot_) {
            snapshotInfo(map_.terrain);
        }
        const bool worldChanged = !isSnapshot_ && generationSection(seed_, spec_);
        const bool displayChanged = viewSection(display_, showDemo_, !map_.rivers.empty(), !map_.resource.empty());
        if (worldChanged) {
            if (!regenerate()) {
                seed_ = map_.terrain.seed;
                spec_ = map_.terrain.spec;
                display_ = previousDisplay;
            }
        } else if (displayChanged && !paintBackground(map_)) {
            display_ = previousDisplay;
        }
        if (visibleTransport()) {
            transportSection(map_, roadNumber_);
        }
        if (display_.layer == MapLayer::Resources) {
            resources_.drawLegend(mapView_.camera());
        }
        mapView_.drawMinimap(map_);
        inspectorSection(map_, mapView_.selectedCell());
        if (display_.layer == MapLayer::Terrain) {
            biomeLegend_.draw();
        } else if (display_.layer == MapLayer::Elevation) {
            elevationLegend(map_.terrain.seaLevel);
        } else if (display_.layer == MapLayer::Water) {
            waterLegend(map_.rivers.size(), isSnapshot_);
        }
    }
    endSidebar();
    if (display_.layer == MapLayer::Resources) {
        resources_.drawMap(mapView_.camera(), viewport);
    }
    mapView_.drawCityLabels(visibleTransport(), roadNumber_);
    cellTooltip(map_, mapView_.hoveredCell(visibleTransport()));
}

} // namespace genesis
