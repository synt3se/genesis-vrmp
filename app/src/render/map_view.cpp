#include "render/map_view.hpp"

#include <cmath>
#include <limits>
#include <utility>

#include "genesis/grid.hpp"
#include "ui/minimap.hpp"

namespace genesis {
namespace {

constexpr int kBytesPerPixel = sizeof(Pixel);
static_assert(kBytesPerPixel == 4);
constexpr float kZoomStep = 1.15f;
constexpr float kDragThreshold = 4.0f;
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

bool MapView::setBackground(SDL_Renderer* renderer, PixelImage image) {
    const auto count = int64_t{image.width} * image.height;
    if (image.width <= 0 || image.height <= 0 || count > std::numeric_limits<int32_t>::max() ||
        image.width > std::numeric_limits<int>::max() / kBytesPerPixel ||
        static_cast<std::size_t>(count) != image.pixels.size()) {
        SDL_Log("Invalid map or image dimensions");
        return false;
    }
    if (!upload(renderer, texture_, image)) { return false; }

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

bool MapView::prepareView(SDL_Renderer* renderer, const VisualMap& map, const MapDisplay& display) {
    threeD_ = display.threeD;
    if (!threeD_ || viewport_.w < 1 || viewport_.h < 1) { return true; }
    if (!frameDirty_ && frameWireframe_ == display.wireframe) { return true; }

    auto frame = renderTerrain3D(map, colors_, display, orbit_, static_cast<int>(viewport_.w),
                                 static_cast<int>(viewport_.h));
    highlightCell(frame, selectedCell_);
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
    if (!texture_) { return; }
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
        zoomAt(camera_, {wheel.mouse_x, wheel.mouse_y}, std::pow(kZoomStep, steps));
        clampCamera();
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
    autoFit_ = true;
    if (colors_.width > 0 && colors_.height > 0 && viewport_.w > 0 && viewport_.h > 0) {
        camera_ = fitCamera(colors_.width, colors_.height, viewport_);
    }
}

void MapView::clampCamera() {
    autoFit_ = false;
    clampToMap(camera_, colors_.width, colors_.height, viewport_);
}

int32_t MapView::cellAt(SDL_FPoint point) const {
    if (!SDL_PointInRectFloat(&point, &viewport_)) { return -1; }
    if (!threeD_) { return pickCell(camera_, point, colors_.width, colors_.height); }
    if (frameDirty_) { return -1; }
    return frame_.pick(static_cast<int>(point.x - viewport_.x), static_cast<int>(point.y - viewport_.y));
}

void MapView::selectCell(int32_t cell) {
    selectedCell_ = cell;
    frameDirty_ = true;
}

int32_t MapView::hoveredCell() const {
    return mouse_ ? cellAt(*mouse_) : -1;
}

void MapView::drawMinimap(SDL_Renderer* renderer) {
    if (viewport_.w <= 0 || viewport_.h <= 0) { return; }
    if (camera_.zoom * colors_.width <= viewport_.w + .5f &&
        camera_.zoom * colors_.height <= viewport_.h + .5f) { return; }

    // ImGui меняет фильтр текстуры. Загружаем отдельную копию только при увеличении карты.
    if (!minimap_ && !upload(renderer, minimap_, colors_)) { return; }
    if (minimapSection(camera_, viewport_, minimap_.get())) { autoFit_ = false; }
}

void MapView::draw(SDL_Renderer* renderer) {
    if (threeD_) {
        if (preview_) { SDL_RenderTexture(renderer, preview_.get(), nullptr, &viewport_); }
        return;
    }
    if (!texture_) { return; }
    const SDL_FRect mapWorld{0.f, 0.f, static_cast<float>(colors_.width), static_cast<float>(colors_.height)};
    const SDL_FRect mapScreen = worldToScreen(camera_, mapWorld);
    SDL_RenderTexture(renderer, texture_.get(), nullptr, &mapScreen);

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    drawCellOutline(renderer, hoveredCell(), kHoverColor);
    drawCellOutline(renderer, selectedCell_, kSelectedColor);
}

void MapView::drawCellOutline(SDL_Renderer* renderer, int32_t cell, Pixel color) const {
    if (cell < 0) { return; }
    const SDL_FRect cellWorld{static_cast<float>(cellX(cell, colors_.width)),
                              static_cast<float>(cellY(cell, colors_.width)), 1.f, 1.f};
    const SDL_FRect cellScreen = worldToScreen(camera_, cellWorld);
    SDL_SetRenderDrawColor(renderer, color[0], color[1], color[2], color[3]);
    SDL_RenderRect(renderer, &cellScreen);
}

} // namespace genesis
