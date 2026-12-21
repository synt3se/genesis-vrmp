#include "render/map_view.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <utility>

#include "cartography/map_image.hpp"
#include "cartography/rivers.hpp"
#include "cartography/settlements.hpp"
#include "genesis/grid.hpp"
#include "render/load_terrain_assets.hpp"
#include "ui/minimap.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

constexpr int kBytesPerPixel = sizeof(Pixel);
static_assert(kBytesPerPixel == 4);
constexpr float kZoomStep = 1.15f;
constexpr float kDragThreshold = 4.0f;
// Панорамирование в пределах запаса не требует новой сборки или загрузки текстуры.
constexpr int kMargin = TerrainCache::tileSide / 2;
// Окно с запасом должно умещаться в кэше даже на мониторе 4K.
constexpr int kMaxVisibleSide = 2048;
constexpr Pixel kHoverColor{255, 255, 255, 110};
constexpr Pixel kSelectedColor{255, 210, 60, 255};

// Разрешение зависит только от зума и размера окна. Оставляем место для
// запаса по краям и ограничиваем память при максимальном отдалении.
constexpr int kMarginPixels = 256;
int terrainScale(SDL_Renderer* renderer, float zoom, float viewportSide) {
    const auto limit = SDL_GetNumberProperty(SDL_GetRendererProperties(renderer),
                                             SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0);
    const int maxSide = limit > 0 ? std::min<Sint64>(4096, limit) : 4096;
    const int cells = static_cast<int>(std::ceil(viewportSide / zoom)) + 1;
    int scale = 1;
    while (scale < kTileSize && scale * 1.5f <= zoom && cells * 2 * scale + 2 * kMarginPixels <= maxSide) {
        scale *= 2;
    }
    return scale;
}

// Для русел и стрелок нужна та же детализация, что и у карты биомов.
// На слое водоёмов каждый квадрат сохраняет точный цвет шкалы глубины.
PixelImage waterBackground(const PixelImage& cells, int scale) {
    if (!cells.valid()) { return {}; }
    PixelImage image{cells.width * scale, cells.height * scale, {}};
    image.pixels.resize(static_cast<std::size_t>(image.width) * image.height);
    for (int y = 0; y < image.height; ++y) {
        auto out = image.pixels.begin() + y * image.width;
        for (int x = 0; x < cells.width; ++x) {
            out = std::fill_n(out, scale, cells.pixels[idx(x, y / scale, cells.width)]);
        }
    }
    return image;
}

bool upload(SDL_Renderer* renderer, TexturePtr& texture, const PixelImage& image) {
    // При изменении размера сохраняем старую текстуру до успешной загрузки новой.
    TexturePtr replacement;
    if (!texture || texture->w != image.width || texture->h != image.height) {
        replacement.reset(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                            image.width, image.height));
        if (!replacement) {
            SDL_Log("SDL_CreateTexture: %s", SDL_GetError());
            return false;
        }
        if (!SDL_SetTextureScaleMode(replacement.get(), SDL_SCALEMODE_PIXELART)) {
            SDL_SetTextureScaleMode(replacement.get(), SDL_SCALEMODE_NEAREST);
        }
    }
    auto* target = replacement ? replacement.get() : texture.get();
    if (!SDL_UpdateTexture(target, nullptr, image.pixels.data(), image.width * kBytesPerPixel)) {
        SDL_Log("SDL_UpdateTexture: %s", SDL_GetError());
        return false;
    }
    if (replacement) { texture = std::move(replacement); }
    return true;
}

void highlightCell(TerrainFrame& frame, int32_t cell) {
    if (cell < 0) { return; }
    for (std::size_t i = 0; i < frame.cells.size(); ++i) {
        if (frame.cells[i] != cell) { continue; }
        auto& pixel = frame.image.pixels[i];
        pixel = mixRgb(pixel, kSelectedColor, .8f);
    }
}

float distance(SDL_FPoint a, SDL_FPoint b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

} // namespace

MapView::MapView() : assets_(loadTerrainAssets()) {}

bool MapView::setBackground(SDL_Renderer* renderer, const VisualMap& map, const MapDisplay& display,
                            const GenerationRequest* request) {
    auto image = paintMap(map, display);
    PixelImage ground;
    if (!image.valid() || image.width > std::numeric_limits<int>::max() / kBytesPerPixel) {
        SDL_Log("Invalid map or image dimensions");
        return false;
    }
    if (request) {
        if (!cache_) { cache_.emplace(); }
        previewColors_ = {};
        pending2D_ = *request;
        repaint_ = true;
    } else {
        const MapRegion region{0, 0, map.width, map.height};
        if (display.activeLayer() == MapLayer::Terrain && (assets_.hasAtlas() || !map.rivers.empty())) {
            ground = paintTerrain(map, display, region, assets_, kGroundScale);
        } else if (display.activeLayer() == MapLayer::Water && !map.rivers.empty()) {
            ground = waterBackground(image, kGroundScale);
        }
        if (ground.valid() && !map.rivers.empty()) {
            // Снимок v2. Для 3D оставляем текстуру земли без русел.
            auto view = ground;
            auto flat = display;
            flat.threeD = false;
            paintRivers(view, map, flat, region);
            if (!upload(renderer, texture_, view)) { return false; }
        } else if (!upload(renderer, texture_, ground.valid() ? ground : image)) {
            return false;
        }
        textureScale_ = ground.valid() ? kGroundScale : 1;
    }
    ground_ = std::move(ground);

    const bool resized = image.width != colors_.width || image.height != colors_.height;
    minimap_.reset();
    colors_ = std::move(image);
    frameDirty_ = true;
    if (resized) {
        clearSelection();
        fit();
    }
    return true;
}

void MapView::updateCache() {
    if (!pending2D_) { return; }
    if (painting_.valid()) { (void)painting_.get(); }
    ahead_.reset();
    cache_->configure(*pending2D_);
    if (!cache_->world().size.width) { painted_ = {}; }
    pending2D_.reset();
}

bool MapView::loading() const {
    return cache_ && !threeD_ && (cache_->pending() || painting_.valid());
}

bool MapView::loaded() const {
    if (!loading()) { return false; }
    if (painting_.valid()) { return painting_.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
    return cache_->ready();
}

MapView::Patch MapView::paintPatch(SDL_Rect bounds, const MapDisplay& display, int scale, bool downsampled,
                                   PreviousImage previous, bool reuseGround) const {
    Patch patch{};
    patch.bounds = bounds;
    const auto& window = cache_->world();
    const MapRegion region{bounds.x - window.origin.x, bounds.y - window.origin.y, bounds.w, bounds.h};
    patch.provisional = region.x < ScrollingWindow::padding || region.y < ScrollingWindow::padding ||
                        region.x + region.width > window.size.width - ScrollingWindow::padding ||
                        region.y + region.height > window.size.height - ScrollingWindow::padding;
    const VisualMap map{window};
    if (!reuseGround) {
        patch.ground = display.activeLayer() == MapLayer::Water && scale > 1
            ? waterBackground(paintMap(map, display, region), scale)
            : paintTerrain(map, display, region, assets_, scale, previous);
        if (!patch.ground.valid()) { return patch; }
    }
    const auto& ground = reuseGround ? windowColors_ : patch.ground;
    const bool rivers = display.activeLayer() == MapLayer::Water ||
        (display.activeLayer() == MapLayer::Terrain &&
         (display.activeMode() == MapMode::Normal || display.climateOpacity < 1.f));
    if (display.showResources() || display.showSettlements() || (rivers && !map.rivers.empty())) {
        patch.overlay = ground;
        if (display.showResources()) {
            patch.resources = paintResources(patch.overlay, {bounds.w, bounds.h}, resourceMask(window, region));
        }
        paintRivers(patch.overlay, map, display, region, downsampled ? .71f : 0.f);
        patch.settlements = paintSettlements(patch.overlay, map, display, region);
    }
    return patch;
}

bool MapView::publish(SDL_Renderer* renderer, Patch&& patch) {
    const auto& ground = patch.ground.valid() ? patch.ground : windowColors_;
    if (!upload(renderer, texture_, patch.overlay.valid() ? patch.overlay : ground)) { return false; }
    if (patch.ground.valid()) { windowColors_ = std::move(patch.ground); }
    labels2D_ = std::move(patch.resources);
    settlementLabels2D_ = std::move(patch.settlements);
    painted_ = patch.bounds;
    provisional_ = patch.provisional;
    return true;
}

bool MapView::prepareWindow(SDL_Renderer* renderer, const MapDisplay& display) {
    updateCache();
    const auto visible = visibleCells(camera_, viewport_);
    const bool terrain = display.activeLayer() == MapLayer::Terrain &&
                         (display.activeMode() == MapMode::Normal || display.climateOpacity < 1.f);
    const bool showRivers = terrain || display.activeLayer() == MapLayer::Water;
    const int scale = showRivers
        ? terrainScale(renderer, camera_.zoom, std::max(viewport_.w, viewport_.h)) : 1;
    const int margin = std::min(kMargin, kMarginPixels / scale);
    const SDL_Rect next{visible.x - margin, visible.y - margin,
                        visible.w + 2 * margin, visible.h + 2 * margin};
    // При уменьшении текстуры SDL может пропустить целый ряд пикселей ручья.
    const bool downsampled = scale == kGroundScale && camera_.zoom < scale;
    const bool sameStyle = !display.threeD && !repaint_ && scale == textureScale_ && resources2D_ == display.showResources() &&
        settlements2D_ == display.showSettlements() && downsampledStreams_ == downsampled;
    const auto covers = [&](SDL_Rect bounds) {
        return visible.x > bounds.x && visible.y > bounds.y &&
               visible.x + visible.w < bounds.x + bounds.w && visible.y + visible.h < bounds.y + bounds.h;
    };
    // Не меняем окно, пока фоновая отрисовка читает его клетки.
    if (painting_.valid()) {
        if (sameStyle && covers(painted_) && !loaded()) { return true; }
        ahead_ = painting_.get();
    }
    if (!sameStyle) { ahead_.reset(); }

    // Размер рабочей области не должен меняться на клетку из-за дробного сдвига камеры.
    const GridSize span{int(std::ceil(viewport_.w / camera_.zoom)) + 1 + 2 * margin,
                        int(std::ceil(viewport_.h / camera_.zoom)) + 1 + 2 * margin};
    const auto before = cache_->world().origin;
    if (!cache_->prepare({next.x, next.y}, span, !display.threeD)) { return false; }
    const auto& world = cache_->world();
    const bool moved = before != world.origin;
    // 3D использует те же клетки, но строит свою текстуру без полей прокрутки.
    if (display.threeD) {
        if (moved && provisional_) { repaint_ = true; }
        return true;
    }
    const auto loadedArea = [&](SDL_Rect bounds) {
        return bounds.x >= world.origin.x + kSeaSpan && bounds.y >= world.origin.y + kSeaSpan &&
               bounds.x + bounds.w <= world.origin.x + world.size.width - kSeaSpan &&
               bounds.y + bounds.h <= world.origin.y + world.size.height - kSeaSpan;
    };
    if (ahead_ && ((moved && ahead_->provisional) || !loadedArea(ahead_->bounds))) { ahead_.reset(); }
    const bool refresh = moved && provisional_;
    const bool oversized = painted_.w > 2 * next.w || painted_.h > 2 * next.h;
    const bool shift = scale != textureScale_ || oversized || !covers(painted_) || !loadedArea(painted_);
    const auto overlap = [&](SDL_Rect bounds) -> PreviousImage {
        if (repaint_ || scale != textureScale_ || !SDL_HasRectIntersection(&bounds, &painted_)) { return {}; }
        return {&windowColors_, (bounds.x - painted_.x) * scale, (bounds.y - painted_.y) * scale};
    };
    if (!shift && sameStyle && !refresh) {
        // Начинаем рисовать следующую текстуру, когда пройдена четверть запаса.
        // Пока она готовится, камера свободно движется по предыдущей.
        const int dx = next.x - painted_.x, dy = next.y - painted_.y;
        const int travel = std::max(std::abs(dx), std::abs(dy));
        if (travel >= margin / 4 && travel < margin) {
            SDL_Rect target = next;
            target.x = painted_.x + dx * margin / travel;
            target.y = painted_.y + dy * margin / travel;
            if (ahead_ && std::abs(ahead_->bounds.x - target.x) < margin / 2 &&
                          std::abs(ahead_->bounds.y - target.y) < margin / 2) { return true; }
            if (!loadedArea(target)) { return true; }
            const auto previous = overlap(target);
            ahead_.reset();
            painting_ = std::async(std::launch::async, [this, target, display, scale, downsampled, previous] {
                return paintPatch(target, display, scale, downsampled, previous, false);
            });
        }
        return true;
    }

    if (shift && ahead_ && covers(ahead_->bounds) && ahead_->ground.valid() && !oversized) {
        if (!publish(renderer, std::move(*ahead_))) { return false; }
    } else {
        const auto bounds = shift ? next : painted_;
        const bool reuse = !shift && !repaint_;
        auto patch = paintPatch(bounds, display, scale, downsampled, overlap(bounds), reuse);
        if ((!reuse && !patch.ground.valid()) || !publish(renderer, std::move(patch))) { return false; }
    }
    ahead_.reset();
    resources2D_ = display.showResources();
    settlements2D_ = display.showSettlements();
    downsampledStreams_ = downsampled;
    textureScale_ = scale;
    repaint_ = false;
    return true;
}

VisualMap MapView::activeMap(const VisualMap& base) const {
    return cache_ ? VisualMap{cache_->world()} : base;
}

bool MapView::prepareView(SDL_Renderer* renderer, const VisualMap& base, const MapDisplay& display) {
    if (viewport_.w < 1 || viewport_.h < 1) { return true; }
    if (display.threeD && !threeD_ && cache_) {
        // При входе показываем весь участок под 2D-камерой. Угол обзора сохраняем.
        orbit_.zoom = 1.f;
        orbit_.offsetX = orbit_.offsetY = 0.f;
        previewColors_ = {};
        frameDirty_ = true;
    }
    threeD_ = display.threeD;
    if (!threeD_) { return !cache_ || prepareWindow(renderer, display); }
    const bool resources = base.generatedWorld() && display.showResources();
    const bool settlements = base.generatedWorld() && display.showSettlements();
    if (!frameDirty_ && frameWireframe_ == display.wireframe && resources3D_ == resources &&
        settlements3D_ == settlements) { return true; }

    if (cache_ && !previewColors_.valid() && !prepareWindow(renderer, display)) { return false; }
    const auto map = activeMap(base);
    MapRegion region{0, 0, map.width, map.height};
    if (cache_) {
        const auto area = visibleCells(camera_, viewport_);
        const auto origin = cache_->world().origin;
        region = {area.x - origin.x, area.y - origin.y, area.w, area.h};
        if (!previewColors_.valid()) {
            ground_ = {};
            previewColors_ = paintMap(map, display, region);
        }
    }
    if (display.layer == MapLayer::Terrain && assets_.hasAtlas() && !ground_.valid()) {
        ground_ = paintTerrain(map, display, region, assets_, terrainScale3D(region));
    }
    const auto& colors = cache_ ? previewColors_ : colors_;
    auto frame = renderTerrain3D(map, colors, display, orbit_, static_cast<int>(viewport_.w),
                                 static_cast<int>(viewport_.h), ground_.valid() ? &ground_ : nullptr, region);
    labels3D_.clear();
    if (resources) {
        // Буфер выбора уже учитывает берег и участки, скрытые за склонами.
        const auto mask = resourceMask(*map.generatedWorld(), region);
        std::vector<Resource> visible(frame.cells.size());
        for (std::size_t i = 0; i < frame.cells.size(); ++i) {
            const int cell = frame.cells[i];
            if (cell < 0) { continue; }
            const int x = cellX(cell, map.width) - region.x;
            const int y = cellY(cell, map.width) - region.y;
            visible[i] = mask[idx(x, y, region.width)];
        }
        labels3D_ = paintResources(frame.image, {frame.image.width, frame.image.height}, visible, frame.overlayPixels);
    }
    highlightCell(frame, selectedCell());
    if (frame.image.pixels.empty() || !upload(renderer, preview_, frame.image)) {
        threeD_ = false;
        return false;
    }
    frame_ = std::move(frame);
    frameDirty_ = false;
    frameWireframe_ = display.wireframe;
    resources3D_ = resources;
    settlements3D_ = settlements;
    return true;
}

void MapView::handleEvent(SDL_Renderer* renderer, const SDL_Event& windowEvent) {
    if (colors_.pixels.empty()) { return; }
    SDL_Event event = windowEvent;
    SDL_ConvertEventToRenderCoordinates(renderer, &event);

    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        moveMouse({event.motion.x, event.motion.y}, event.motion.state);
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        clearHover();
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        zoom(event.wheel);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        handleButton(event.button);
        break;
    case SDL_EVENT_KEY_DOWN:
        if (event.key.key != SDLK_HOME) { break; }
        if (threeD_) {
            orbit_ = {};
            frameDirty_ = true;
        } else {
            fit();
        }
        break;
    default:
        break;
    }
}

void MapView::moveMouse(SDL_FPoint point, SDL_MouseButtonFlags buttons) {
    // Разность преобразованных позиций учитывает масштаб экрана.
    const auto previous = std::exchange(mouse_, point);
    if (!previous) { return; }
    const float dx = point.x - previous->x;
    const float dy = point.y - previous->y;
    if (buttons & SDL_BUTTON_RMASK) {
        if (!threeD_) {
            pan(camera_, dx, dy);
            clampCamera();
            return;
        }
        orbit_.offsetX += dx;
        orbit_.offsetY += dy;
        frameDirty_ = true;
    } else if (threeD_ && press_ && (buttons & SDL_BUTTON_LMASK) && distance(point, *press_) >= kDragThreshold) {
        orbit_.rotate(dx, dy);
        frameDirty_ = true;
    }
}

void MapView::handleButton(const SDL_MouseButtonEvent& button) {
    if (button.button == SDL_BUTTON_RIGHT && button.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        mouse_ = SDL_FPoint{button.x, button.y};
        return;
    }
    if (button.button != SDL_BUTTON_LEFT) { return; }
    const SDL_FPoint point{button.x, button.y};
    // В 2D выбираем клетку при нажатии, в 3D ждём отпускания для отличия от поворота.
    if (button.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        const auto start = std::exchange(press_, std::nullopt);
        if (threeD_ && start && distance(point, *start) < kDragThreshold) {
            selectCell(cellAt(point));
        }
        return;
    }
    if (!SDL_PointInRectFloat(&point, &viewport_)) { return; }
    if (threeD_) {
        press_ = point;
        mouse_ = point;
    } else {
        selectCell(cellAt(point));
    }
}

void MapView::zoom(const SDL_MouseWheelEvent& wheel) {
    const float steps = wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -wheel.y : wheel.y;
    if (threeD_) {
        orbit_.zoomAt(wheel.mouse_x - viewport_.x - viewport_.w * .5f,
                      wheel.mouse_y - viewport_.y - viewport_.h * .5f, steps);
        frameDirty_ = true;
    } else {
        const SDL_FPoint cursor{wheel.mouse_x, wheel.mouse_y};
        zoomAt(camera_, cursor, std::pow(kZoomStep, steps));
        clampCamera(cursor);
    }
}

void MapView::setViewport(const SDL_FRect& area) {
    if (SDL_RectsEqualFloat(&area, &viewport_)) { return; }
    viewport_ = area;
    if (cache_ && threeD_) { previewColors_ = {}; }
    frameDirty_ = true;
    if (autoFit_) {
        fit();
    } else {
        clampCamera();
    }
}

void MapView::fit() {
    if (colors_.width > 0 && colors_.height > 0 && viewport_.w > 0 && viewport_.h > 0) {
        camera_ = fitCamera(colors_.width, colors_.height, viewport_);
        if (cache_) { clampCamera(); }
    }
    autoFit_ = true;
}

void MapView::clampCamera(std::optional<SDL_FPoint> anchor) {
    autoFit_ = false;
    if (!cache_) {
        clampToMap(camera_, colors_.width, colors_.height, viewport_);
        return;
    }
    const auto minZoom = std::max(viewport_.w, viewport_.h) / kMaxVisibleSide;
    if (camera_.zoom < minZoom) {
        const SDL_FPoint center{viewport_.x + viewport_.w * .5f, viewport_.y + viewport_.h * .5f};
        zoomAt(camera_, anchor.value_or(center), minZoom / camera_.zoom);
    }
    // Ограничены лишь представимые координаты шума с учётом запаса за экраном.
    constexpr double low = limits::cellCoordinate.min + kMargin + kMapPadding;
    constexpr double end = limits::cellCoordinate.max + 1 - kMargin - kMapPadding;
    const double scale = camera_.zoom;
    camera_.x = std::clamp(camera_.x, low - viewport_.x / scale, end - (viewport_.x + viewport_.w) / scale);
    camera_.y = std::clamp(camera_.y, low - viewport_.y / scale, end - (viewport_.y + viewport_.h) / scale);
}

std::optional<SDL_Point> MapView::cellAt(SDL_FPoint point) const {
    if (!SDL_PointInRectFloat(&point, &viewport_)) { return {}; }
    if (!threeD_) { return cellAtScreen(camera_, point); }
    if (frameDirty_) { return {}; }
    const auto cell = frame_.pick(static_cast<int>(point.x - viewport_.x), static_cast<int>(point.y - viewport_.y));
    if (cell < 0) { return {}; }
    if (cache_) {
        const auto& window = cache_->world();
        return SDL_Point{window.origin.x + cellX(cell, window.size.width),
                         window.origin.y + cellY(cell, window.size.width)};
    }
    return SDL_Point{cellX(cell, colors_.width), cellY(cell, colors_.width)};
}

void MapView::selectCell(std::optional<SDL_Point> cell) {
    selected_ = cell;
    frameDirty_ = true;
}

int32_t MapView::localIndex(std::optional<SDL_Point> cell) const {
    if (!cell) { return -1; }
    if (cache_) {
        const auto bounds = threeD_ ? visibleCells(camera_, viewport_) : painted_;
        if (!SDL_PointInRect(&*cell, &bounds)) { return -1; }
        const auto& window = cache_->world();
        return idx(cell->x - window.origin.x, cell->y - window.origin.y, window.size.width);
    }
    return inBounds(cell->x, cell->y, colors_.width, colors_.height) ? idx(cell->x, cell->y, colors_.width) : -1;
}

int32_t MapView::selectedCell() const {
    return localIndex(selected_);
}

int32_t MapView::hoveredCell() const {
    return mouse_ ? localIndex(cellAt(*mouse_)) : -1;
}

void MapView::drawMinimap(SDL_Renderer* renderer, const MapDisplay& display, const VisualMap& base) {
    if (viewport_.w <= 0 || viewport_.h <= 0) { return; }
    if (camera_.zoom * colors_.width <= viewport_.w + .5f &&
        camera_.zoom * colors_.height <= viewport_.h + .5f) { return; }

    if (!minimap_) {
        // На границе стартовой области в 2D могут находиться озёра и пляжи.
        // Для этих слоёв берём соседей из кэша, как и для основной карты.
        const auto layer = display.activeLayer();
        const bool needsNeighbors = layer == MapLayer::Terrain || layer == MapLayer::Water;
        if (cache_ && needsNeighbors) {
            updateCache();
            const World* start = cache_->minimap({colors_.width, colors_.height});
            if (!start) { return; }
            const MapRegion crop{-start->origin.x, -start->origin.y, colors_.width, colors_.height};
            const VisualMap map{*start};
            auto image = paintMap(map, display, crop);
            paintRivers(image, map, display, crop);
            if (!upload(renderer, minimap_, image)) { return; }
        } else if (needsNeighbors && !base.rivers.empty()) {
            auto image = colors_;
            paintRivers(image, base, display, {0, 0, base.width, base.height});
            if (!upload(renderer, minimap_, image)) { return; }
        } else if (!upload(renderer, minimap_, colors_)) {
            return;
        }
    }
    if (minimapSection(camera_, viewport_, minimap_.get(), cache_.has_value())) { autoFit_ = false; }
}

void MapView::draw(SDL_Renderer* renderer) {
    if (threeD_) {
        if (preview_) {
            SDL_RenderTexture(renderer, preview_.get(), nullptr, &viewport_);
            icons_.draw(renderer, labels3D_, viewport_.x, viewport_.y, 1.f);
            icons_.drawSettlements(renderer, frame_.settlementLabels, viewport_.x, viewport_.y, 1.f);
        }
        return;
    }
    if (!texture_) { return; }
    const auto bounds = cache_ ? painted_ : SDL_Rect{0, 0, colors_.width, colors_.height};
    // Программный рендерер SDL масштабирует всю переданную область до отсечения.
    // При большом зуме даже запас за экраном может занять гигабайты.
    const auto visible = visibleCells(camera_, viewport_);
    // Одна дополнительная клетка закрывает округление дробного масштаба по краям.
    const SDL_Rect guard{visible.x - 1, visible.y - 1, visible.w + 2, visible.h + 2};
    SDL_Rect part;
    if (!SDL_GetRectIntersection(&guard, &bounds, &part)) { return; }
    const float scale = textureScale_;
    const SDL_FRect source{(part.x - bounds.x) * scale, (part.y - bounds.y) * scale,
                           part.w * scale, part.h * scale};
    const auto projected = cellsToScreen(camera_, part);
    // У программного рендерера SDL целочисленная сетка. Округляем общие границы
    // вместо независимого усечения позиции и размера прямоугольника.
    const float left = std::round(projected.x), top = std::round(projected.y);
    const SDL_FRect mapScreen{left, top, std::round(projected.x + projected.w) - left,
                              std::round(projected.y + projected.h) - top};
    const SDL_Rect clip{static_cast<int>(viewport_.x), static_cast<int>(viewport_.y),
                        static_cast<int>(viewport_.w), static_cast<int>(viewport_.h)};
    SDL_SetRenderClipRect(renderer, &clip);
    SDL_RenderTexture(renderer, texture_.get(), &source, &mapScreen);
    const auto world = cellsToScreen(camera_, bounds);
    icons_.draw(renderer, labels2D_, world.x, world.y, camera_.zoom);
    icons_.drawSettlements(renderer, settlementLabels2D_, world.x, world.y, camera_.zoom);

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    if (mouse_) { drawCellOutline(renderer, cellAt(*mouse_), kHoverColor); }
    drawCellOutline(renderer, selected_, kSelectedColor);
    SDL_SetRenderClipRect(renderer, nullptr);
}

void MapView::drawCellOutline(SDL_Renderer* renderer, std::optional<SDL_Point> cell, Pixel color) const {
    if (localIndex(cell) < 0) { return; }
    const auto cellScreen = cellsToScreen(camera_, {cell->x, cell->y, 1, 1});
    SDL_SetRenderDrawColor(renderer, color[0], color[1], color[2], color[3]);
    SDL_RenderRect(renderer, &cellScreen);
}

} // namespace genesis
