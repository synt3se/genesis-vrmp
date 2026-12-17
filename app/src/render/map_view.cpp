#include "render/map_view.hpp"

#include <cmath>
#include <limits>
#include <utility>

#include "cartography/pixel_image.hpp"
#include "genesis/grid.hpp"
#include "visual_map.hpp"

namespace genesis {

namespace {

constexpr int kBytesPerPixel = 4;
static_assert(sizeof(decltype(PixelImage::pixels)::value_type) == kBytesPerPixel);
constexpr float kZoomStep = 1.15f;  // множитель зума на одно деление колеса
constexpr SDL_Color kHoverColor{255, 255, 255, 110};
constexpr SDL_Color kSelectedColor{255, 210, 60, 255};

TexturePtr createMapTexture(SDL_Renderer* renderer, int32_t width, int32_t height) {
    // STREAMING: текстура перезаливается при каждой перегенерации
    TexturePtr texture(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                         width, height));
    if (!texture) {
        SDL_Log("SDL_CreateTexture: %s", SDL_GetError());
        return nullptr;
    }
    // PIXELART сохраняет клетки резкими и одинаковой ширины при дробном зуме
    if (!SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_PIXELART)) {
        SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST);
    }
    return texture;
}

bool upload(SDL_Renderer* renderer, TexturePtr& texture, const PixelImage& image) {
    TexturePtr next;
    if (!texture || texture->w != image.width || texture->h != image.height) {
        next = createMapTexture(renderer, image.width, image.height);
        if (!next) { return false; }
    }
    auto* target = next ? next.get() : texture.get();
    if (!SDL_UpdateTexture(target, nullptr, image.pixels.data(), image.width * kBytesPerPixel)) {
        SDL_Log("SDL_UpdateTexture: %s", SDL_GetError());
        return false;
    }
    if (next) { texture = std::move(next); }
    return true;
}

} // namespace

bool MapView::setBackground(SDL_Renderer* renderer, PixelImage image) {
    const int columns = image.width;
    const int rows = image.height;
    if (columns <= 0 || rows <= 0 || int64_t{columns} * rows > std::numeric_limits<int32_t>::max() ||
        image.width > std::numeric_limits<int>::max() / kBytesPerPixel ||
        static_cast<uint64_t>(image.width) * image.height != image.pixels.size()) {
        SDL_Log("Invalid map or image dimensions");
        return false;
    }

    if (!upload(renderer, texture_, image)) { return false; }
    minimap_.setBackground(renderer, image, columns, rows);
    colors_ = std::move(image);
    dirty_ = true;
    if (columns != columns_ || rows != rows_) {
        columns_ = columns;
        rows_ = rows;
        selectedCell_ = -1;
        autoFit_ = true;
        fit();
    }
    return true;
}

bool MapView::prepareView(SDL_Renderer* renderer, const VisualMap& map, const MapDisplay& display) {
    threeD_ = display.threeD;
    if (!threeD_ || viewport_.w < 1 || viewport_.h < 1) { return true; }
    if (!dirty_ && wireframe_ == display.wireframe) { return true; }

    auto frame = renderTerrain3D(map, colors_, display, orbit_, static_cast<int>(viewport_.w),
                                 static_cast<int>(viewport_.h));
    if (selectedCell_ >= 0) {
        for (std::size_t i = 0; i < frame.cells.size(); ++i) {
            if (frame.cells[i] == selectedCell_) {
                frame.image.pixels[i] = mixRgb(frame.image.pixels[i], {255, 210, 60, 255}, .8f);
            }
        }
    }
    if (frame.image.pixels.empty() || !upload(renderer, preview_, frame.image)) {
        threeD_ = false;
        return false;
    }
    frame_ = std::move(frame);
    dirty_ = false;
    wireframe_ = display.wireframe;
    return true;
}

void MapView::handleEvent(SDL_Renderer* renderer, const SDL_Event& windowEvent) {
    if (!texture_) { return; }
    // Координаты окна и рендерера расходятся при масштабировании экрана
    SDL_Event event = windowEvent;
    SDL_ConvertEventToRenderCoordinates(renderer, &event);

    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const SDL_FPoint now{event.motion.x, event.motion.y};
        // Разница позиций, а не xrel: позиции уже в координатах рендерера
        if (mouseInWindow_) {
            const float dx = now.x - mouse_.x, dy = now.y - mouse_.y;
            if (event.motion.state & SDL_BUTTON_RMASK) {
                if (threeD_) {
                    orbit_.offsetX += dx;
                    orbit_.offsetY += dy;
                    dirty_ = true;
                } else {
                    pan(camera_, dx, dy);
                    clampToMap(camera_, columns_, rows_, viewport_);
                    autoFit_ = false;
                }
            } else if (threeD_ && leftDown_ && (event.motion.state & SDL_BUTTON_LMASK) &&
                       std::hypot(now.x - press_.x, now.y - press_.y) >= 4) {
                orbit_.rotate(dx, dy);
                dirty_ = true;
            }
        }
        mouse_ = now;
        mouseInWindow_ = true;
        break;
    }
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        mouseInWindow_ = false;
        break;
    case SDL_EVENT_MOUSE_WHEEL: {
        // Степень, потому что тачпад присылает дробные деления
        float notches = event.wheel.y;
        if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
            notches = -notches;
        }
        if (threeD_) {
            orbit_.zoomAt(event.wheel.mouse_x - viewport_.x - viewport_.w * .5f,
                          event.wheel.mouse_y - viewport_.y - viewport_.h * .5f, notches);
            dirty_ = true;
            break;
        }
        zoomAt(camera_, SDL_FPoint{event.wheel.mouse_x, event.wheel.mouse_y}, std::pow(kZoomStep, notches));
        clampToMap(camera_, columns_, rows_, viewport_);
        autoFit_ = false;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const SDL_FPoint point{event.button.x, event.button.y};
        if (event.button.button == SDL_BUTTON_LEFT && SDL_PointInRectFloat(&point, &viewport_)) {
            if (threeD_) {
                press_ = mouse_ = point;
                leftDown_ = mouseInWindow_ = true;
            } else {
                selectedCell_ = cellAt(point);
                dirty_ = true;
            }
        }
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.button == SDL_BUTTON_LEFT && leftDown_) {
            leftDown_ = false;
            if (threeD_ && std::hypot(event.button.x - press_.x, event.button.y - press_.y) < 4) {
                selectedCell_ = cellAt({event.button.x, event.button.y});
                dirty_ = true;
            }
        }
        break;
    case SDL_EVENT_KEY_DOWN:
        if (event.key.key == SDLK_HOME && threeD_) {
            orbit_ = {};
            dirty_ = true;
        } else if (event.key.key == SDLK_HOME) {
            autoFit_ = true;
            fit();
        }
        break;
    default:
        break;
    }
}

void MapView::setViewport(const SDL_FRect& area) {
    if (SDL_RectsEqualFloat(&area, &viewport_)) {
        return;
    }
    viewport_ = area;
    dirty_ = true;
    if (autoFit_) {
        fit();
    } else {
        clampToMap(camera_, columns_, rows_, viewport_);
    }
}

void MapView::fit() {
    if (columns_ > 0 && rows_ > 0 && viewport_.w > 0.0f && viewport_.h > 0.0f) {
        camera_ = fitCamera(columns_, rows_, viewport_);
    }
}

int32_t MapView::cellAt(SDL_FPoint point) const {
    if (!SDL_PointInRectFloat(&point, &viewport_)) { return -1; }
    if (threeD_) {
        if (dirty_) { return -1; }
        return frame_.pick(static_cast<int>(point.x - viewport_.x), static_cast<int>(point.y - viewport_.y));
    }
    return pickCell(camera_, point, columns_, rows_);
}

int32_t MapView::hoveredCell() const {
    return mouseInWindow_ ? cellAt(mouse_) : -1;
}

void MapView::drawMinimap(const VisualMap& map) {
    if (minimap_.draw(camera_, viewport_, map)) {
        autoFit_ = false;
    }
}

void MapView::draw(SDL_Renderer* renderer) {
    if (threeD_) {
        if (preview_) { SDL_RenderTexture(renderer, preview_.get(), nullptr, &viewport_); }
        return;
    }
    if (!texture_) { return; }
    const SDL_FRect mapWorld{0.0f, 0.0f, static_cast<float>(columns_), static_cast<float>(rows_)};
    const SDL_FRect mapScreen = worldToScreen(camera_, mapWorld);
    SDL_RenderTexture(renderer, texture_.get(), nullptr, &mapScreen);

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    drawCellOutline(renderer, hoveredCell(), kHoverColor);
    drawCellOutline(renderer, selectedCell_, kSelectedColor);
}

void MapView::drawCellOutline(SDL_Renderer* renderer, int32_t cell, SDL_Color color) const {
    if (cell < 0) {
        return;
    }
    const SDL_FRect cellWorld{static_cast<float>(cellX(cell, columns_)),
                              static_cast<float>(cellY(cell, columns_)), 1.0f, 1.0f};
    const SDL_FRect cellScreen = worldToScreen(camera_, cellWorld);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderRect(renderer, &cellScreen);
}

} // namespace genesis
