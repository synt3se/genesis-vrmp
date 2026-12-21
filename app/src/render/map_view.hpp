#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <future>
#include <optional>

#include "cartography/terrain_assets.hpp"
#include "render/camera.hpp"
#include "render/resource_icons.hpp"
#include "render/terrain_3d.hpp"
#include "sdl_ptr.hpp"
#include "scrolling_window.hpp"

namespace genesis {

class MapView {
public:
    MapView();
    bool setBackground(SDL_Renderer* renderer, const VisualMap& map, const MapDisplay& display,
                       const GenerationRequest* request);
    bool prepareView(SDL_Renderer* renderer, const VisualMap& map, const MapDisplay& display);
    VisualMap activeMap(const VisualMap& base) const;
    void setViewport(const SDL_FRect& area);
    void draw(SDL_Renderer* renderer);
    void drawMinimap(SDL_Renderer* renderer, const MapDisplay& display, const VisualMap& base);

    void handleEvent(SDL_Renderer* renderer, const SDL_Event& event);
    void clearHover() { mouse_.reset(); }
    void clearSelection() { selectCell({}); }
    bool loading() const;
    bool loaded() const;
    int32_t hoveredCell() const;
    int32_t selectedCell() const;

private:
    void moveMouse(SDL_FPoint point, SDL_MouseButtonFlags buttons);
    void handleButton(const SDL_MouseButtonEvent& button);
    void zoom(const SDL_MouseWheelEvent& wheel);
    void fit();
    void clampCamera(std::optional<SDL_FPoint> anchor = {});

    struct Patch {
        SDL_Rect bounds;
        PixelImage ground;
        PixelImage overlay;
        std::vector<ResourceLabel> resources;
        std::vector<SettlementLabel> settlements;
        bool provisional;
    };
    Patch paintPatch(SDL_Rect bounds, const MapDisplay& display, int scale, bool downsampled,
                     PreviousImage previous, bool reuseGround) const;
    bool publish(SDL_Renderer* renderer, Patch&& patch);
    void updateCache();
    bool prepareWindow(SDL_Renderer* renderer, const MapDisplay& display);
    std::optional<SDL_Point> cellAt(SDL_FPoint point) const;
    int32_t localIndex(std::optional<SDL_Point> cell) const;
    void selectCell(std::optional<SDL_Point> cell);
    void drawCellOutline(SDL_Renderer* renderer, std::optional<SDL_Point> cell, Pixel color) const;

    TerrainAssets assets_;
    ResourceIcons icons_;
    std::vector<ResourceLabel> labels2D_, labels3D_;
    std::vector<SettlementLabel> settlementLabels2D_;
    bool resources2D_ = false, resources3D_ = false;
    bool settlements2D_ = false, settlements3D_ = false;
    bool downsampledStreams_ = false;
    PixelImage colors_;
    PixelImage ground_;
    int textureScale_ = 1;
    SDL_FRect viewport_{};
    bool threeD_ = false;

    Camera camera_;
    bool autoFit_ = true;
    TexturePtr texture_;
    TexturePtr minimap_;

    std::optional<ScrollingWindow> cache_;
    std::optional<GenerationRequest> pending2D_;
    bool provisional_ = false;
    SDL_Rect painted_{};
    PixelImage windowColors_;
    bool repaint_ = false;
    std::optional<Patch> ahead_;
    // Задача только читает карту, базовую текстуру и атлас. До их замены
    // результат забирается на основном потоке, в том числе при выходе.
    std::future<Patch> painting_;

    OrbitCamera orbit_;
    TerrainFrame frame_;
    PixelImage previewColors_;
    TexturePtr preview_;
    bool frameDirty_ = true;
    bool frameWireframe_ = false;

    // Позиции мыши и область карты измеряются в пикселях рендерера.
    std::optional<SDL_FPoint> mouse_;
    std::optional<SDL_FPoint> press_;
    std::optional<SDL_Point> selected_;
};

} // namespace genesis
