#include "render/map_view.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "cartography/map_image.hpp"
#include "genesis/grid.hpp"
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

bool MapView::setBackground(SDL_Renderer* renderer, PixelImage image, const GenerationRequest* request) {
    if (!image.valid() || image.width > std::numeric_limits<int>::max() / kBytesPerPixel) {
        SDL_Log("Invalid map or image dimensions");
        return false;
    }
    if (request) {
        if (!cache_) { cache_.emplace(); }
        if (cache_->configure(request->seed, request->spec.terrain)) {
            painted_ = {};
            if (request->seed != window_.seed) {
                window_ = {};
                windowColors_ = {};
                texture_.reset();
            }
        }
        repaint_ = true;
    } else if (!upload(renderer, texture_, image)) {
        return false;
    }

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

bool MapView::prepareWindow(SDL_Renderer* renderer, const MapDisplay& display) {
    const auto visible = visibleCells(camera_, viewport_);
    const SDL_Rect next{visible.x - kMargin, visible.y - kMargin,
                        visible.w + 2 * kMargin, visible.h + 2 * kMargin};
    PreviousImage previous;
    const bool oversized = painted_.w > 2 * next.w || painted_.h > 2 * next.h;
    if (oversized || visible.x <= painted_.x || visible.y <= painted_.y ||
        visible.x + visible.w >= painted_.x + painted_.w ||
        visible.y + visible.h >= painted_.y + painted_.h) {
        const GridOrigin origin{next.x - kOceanSpan, next.y - kOceanSpan};
        const GridSize size{next.w + 2 * kOceanSpan, next.h + 2 * kOceanSpan};
        if (!cache_->assemble(origin, size, window_)) { return false; }
        if (!repaint_) {
            previous = {&windowColors_, next.x - painted_.x, next.y - painted_.y};
        }
        painted_ = next;
        repaint_ = true;
    }
    if (!repaint_) { return true; }
    windowColors_ = paintMap(VisualMap{window_}, display, {kOceanSpan, kOceanSpan, painted_.w, painted_.h}, previous);
    if (!upload(renderer, texture_, windowColors_)) { return false; }
    repaint_ = false;
    return true;
}

VisualMap MapView::activeMap(const VisualMap& base) const {
    return cache_ && !threeD_ ? VisualMap{window_} : base;
}

bool MapView::prepareView(SDL_Renderer* renderer, const VisualMap& map, const MapDisplay& display) {
    threeD_ = display.threeD;
    if (viewport_.w < 1 || viewport_.h < 1) { return true; }
    if (!threeD_) { return !cache_ || prepareWindow(renderer, display); }
    if (!frameDirty_ && frameWireframe_ == display.wireframe) { return true; }

    auto frame = renderTerrain3D(map, colors_, display, orbit_, static_cast<int>(viewport_.w),
                                 static_cast<int>(viewport_.h));
    highlightCell(frame, selectedCell());
    if (frame.image.pixels.empty() || !upload(renderer, preview_, frame.image)) {
        threeD_ = false;
        return false;
    }
    frame_ = std::move(frame);
    frameDirty_ = false;
    frameWireframe_ = display.wireframe;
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
    constexpr double low = limits::cellCoordinate.min + kMargin + kOceanSpan;
    constexpr double end = limits::cellCoordinate.max + 1 - kMargin - kOceanSpan;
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
    return SDL_Point{cellX(cell, colors_.width), cellY(cell, colors_.width)};
}

void MapView::selectCell(std::optional<SDL_Point> cell) {
    selected_ = cell;
    frameDirty_ = true;
}

int32_t MapView::localIndex(std::optional<SDL_Point> cell) const {
    if (!cell) { return -1; }
    if (cache_ && !threeD_) {
        if (!SDL_PointInRect(&*cell, &painted_)) { return -1; }
        return idx(cell->x - window_.origin.x, cell->y - window_.origin.y, window_.size.width);
    }
    return inBounds(cell->x, cell->y, colors_.width, colors_.height) ? idx(cell->x, cell->y, colors_.width) : -1;
}

int32_t MapView::selectedCell() const {
    return localIndex(selected_);
}

int32_t MapView::hoveredCell() const {
    return mouse_ ? localIndex(cellAt(*mouse_)) : -1;
}

void MapView::drawMinimap(SDL_Renderer* renderer, const MapDisplay& display) {
    if (viewport_.w <= 0 || viewport_.h <= 0) { return; }
    if (camera_.zoom * colors_.width <= viewport_.w + .5f &&
        camera_.zoom * colors_.height <= viewport_.h + .5f) { return; }

    if (!minimap_) {
        // На границе стартовой области в 2D могут находиться озёра и пляжи.
        // Для этих слоёв берём соседей из кэша, как и для основной карты.
        const bool needsNeighbors = display.activeMode() == MapMode::Normal &&
            (display.layer == MapLayer::Terrain || display.layer == MapLayer::Water);
        if (cache_ && needsNeighbors) {
            World start;
            const MapRegion crop{kOceanSpan, kOceanSpan, colors_.width, colors_.height};
            const GridSize size{crop.width + 2 * kOceanSpan, crop.height + 2 * kOceanSpan};
            if (!cache_->assemble({-kOceanSpan, -kOceanSpan}, size, start) ||
                !upload(renderer, minimap_, paintMap(VisualMap{start}, display, crop))) {
                return;
            }
        } else if (!upload(renderer, minimap_, colors_)) {
            return;
        }
    }
    if (minimapSection(camera_, viewport_, minimap_.get(), cache_.has_value())) { autoFit_ = false; }
}

void MapView::draw(SDL_Renderer* renderer) {
    if (threeD_) {
        if (preview_) { SDL_RenderTexture(renderer, preview_.get(), nullptr, &viewport_); }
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
    const SDL_FRect source{float(part.x - bounds.x), float(part.y - bounds.y), float(part.w), float(part.h)};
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
