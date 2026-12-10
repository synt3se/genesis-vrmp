#include "render/map_view.hpp"

#include <cmath>
#include <limits>
#include <utility>

#include "cartography/pixel_image.hpp"
#include "genesis/grid.hpp"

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

} // namespace

bool MapView::setBackground(SDL_Renderer* renderer, const PixelImage& image, int32_t columns, int32_t rows) {
    if (columns <= 0 || rows <= 0 || int64_t{columns} * rows > std::numeric_limits<int32_t>::max() ||
        image.width <= 0 || image.height <= 0 ||
        image.width > std::numeric_limits<int>::max() / kBytesPerPixel ||
        static_cast<uint64_t>(image.width) * image.height != image.pixels.size()) {
        SDL_Log("Invalid map or image dimensions");
        return false;
    }

    // Подготавливаем новую текстуру отдельно. При ошибке создания или загрузки
    // предыдущая текстура и размеры сетки остаются согласованными.
    TexturePtr next;
    if (!texture_ || texture_->w != image.width || texture_->h != image.height) {
        next = createMapTexture(renderer, image.width, image.height);
        if (!next) {
            return false;
        }
    }
    SDL_Texture* target = next ? next.get() : texture_.get();
    if (!SDL_UpdateTexture(target, nullptr, image.pixels.data(), image.width * kBytesPerPixel)) {
        SDL_Log("SDL_UpdateTexture: %s", SDL_GetError());
        return false;
    }
    if (next) {
        texture_ = std::move(next);
    }
    minimap_.setBackground(renderer, image, columns, rows);
    // Детализация рисунка может измениться при том же мире. Камера и выбор привязаны к клеткам.
    if (columns != columns_ || rows != rows_) {
        columns_ = columns;
        rows_ = rows;
        selectedCell_ = -1;
        autoFit_ = true;
        fit();
    }
    return true;
}

void MapView::handleEvent(SDL_Renderer* renderer, const SDL_Event& windowEvent, const VisualMap* transport) {
    if (!texture_) { return; }
    // Координаты окна и рендерера расходятся при масштабировании экрана
    SDL_Event event = windowEvent;
    SDL_ConvertEventToRenderCoordinates(renderer, &event);

    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const SDL_FPoint now{event.motion.x, event.motion.y};
        // Разница позиций, а не xrel: позиции уже в координатах рендерера
        if ((event.motion.state & SDL_BUTTON_RMASK) != 0 && mouseInWindow_) {
            pan(camera_, now.x - mouse_.x, now.y - mouse_.y);
            clampToMap(camera_, columns_, rows_, viewport_);
            autoFit_ = false;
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
        zoomAt(camera_, SDL_FPoint{event.wheel.mouse_x, event.wheel.mouse_y}, std::pow(kZoomStep, notches));
        clampToMap(camera_, columns_, rows_, viewport_);
        autoFit_ = false;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const SDL_FPoint point{event.button.x, event.button.y};
        if (event.button.button == SDL_BUTTON_LEFT && SDL_PointInRectFloat(&point, &viewport_)) {
            selectedCell_ = cellAt(point, transport);
        }
        break;
    }
    case SDL_EVENT_KEY_DOWN:
        if (event.key.key == SDLK_HOME) {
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

int32_t MapView::cellAt(SDL_FPoint point, const VisualMap* transport) const {
    if (!SDL_PointInRectFloat(&point, &viewport_)) { return -1; }
    if (transport) {
        const int32_t city = transport_.cityAt(*transport, camera_, point);
        if (city >= 0) { return city; }
        const int32_t label = labels_.cellAt(point);
        if (label >= 0) { return label; }
    }
    return pickCell(camera_, point, columns_, rows_);
}

int32_t MapView::hoveredCell(const VisualMap* transport) const {
    return mouseInWindow_ ? cellAt(mouse_, transport) : -1;
}

void MapView::drawMinimap(const VisualMap& map) {
    if (minimap_.draw(camera_, viewport_, map)) {
        autoFit_ = false;
    }
}

void MapView::drawCityLabels(const VisualMap* transport, int roadNumber) {
    labels_.draw(transport, camera_, viewport_, roadNumber);
}

void MapView::draw(SDL_Renderer* renderer, const VisualMap* transport, int roadNumber, bool showDecor) {
    if (!texture_) { return; }
    const SDL_FRect mapWorld{0.0f, 0.0f, static_cast<float>(columns_), static_cast<float>(rows_)};
    const SDL_FRect mapScreen = worldToScreen(camera_, mapWorld);
    SDL_RenderTexture(renderer, texture_.get(), nullptr, &mapScreen);

    if (transport) {
        if (showDecor) {
            decor_.draw(renderer, mapScreen);
        }
        transport_.draw(renderer, *transport, camera_, viewport_, roadNumber);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    drawCellOutline(renderer, hoveredCell(transport), kHoverColor);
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
