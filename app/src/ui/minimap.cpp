#include "ui/minimap.hpp"

#include <algorithm>
#include <array>

#include "imgui.h"

#include "cartography/pixel_image.hpp"
#include "genesis/grid.hpp"
#include "genesis/visual_map.hpp"

namespace genesis {

void Minimap::setBackground(SDL_Renderer* renderer, const PixelImage& image, int32_t columns, int32_t rows) {
    // SDL оборачивает внешний буфер через void*. При масштабировании исходная поверхность только читается.
    auto* pixels = const_cast<std::array<uint8_t, 4>*>(image.pixels.data());
    const SurfacePtr source(SDL_CreateSurfaceFrom(image.width, image.height, SDL_PIXELFORMAT_RGBA32,
                                                  pixels, image.width * 4));
    // У миниатюры отдельная текстура: SDL-бэкенд ImGui сам меняет фильтр у переданной ему текстуры.
    const SurfacePtr small(source ? SDL_ScaleSurface(source.get(), std::min({columns, image.width, 256}),
        std::min({rows, image.height, 256}), SDL_SCALEMODE_LINEAR) : nullptr);
    texture_.reset(small ? SDL_CreateTextureFromSurface(renderer, small.get()) : nullptr);
    if (!texture_) { SDL_Log("Cannot create minimap: %s", SDL_GetError()); }
}

bool Minimap::draw(Camera& camera, const SDL_FRect& viewport, const VisualMap& map) const {
    if (!texture_ || viewport.w <= 0 || viewport.h <= 0) { return false; }
    const int width = map.terrain.spec.width, height = map.terrain.spec.height;
    if (camera.zoom * width <= viewport.w + 0.5f && camera.zoom * height <= viewport.h + 0.5f) {
        return false;
    }
    if (!ImGui::CollapsingHeader("Мини-карта", ImGuiTreeNodeFlags_DefaultOpen)) { return false; }

    const float available = ImGui::GetContentRegionAvail().x;
    if (available < 1) { return false; }
    const float unit = std::min(available / width, 9.0f * ImGui::GetFontSize() / height);
    const ImVec2 size{width * unit, height * unit};
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (available - size.x) / 2);
    ImGui::InvisibleButton("##minimap", size);
    const ImVec2 lo = ImGui::GetItemRectMin();
    const ImVec2 hi = ImGui::GetItemRectMax();
    const bool moving = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    if (moving) {
        // Мышь и миниатюра в координатах ImGui, центр основной области в пикселях SDL.
        const ImVec2 mouse = ImGui::GetMousePos();
        camera.x = (mouse.x - lo.x) / unit - (viewport.x + viewport.w / 2) / camera.zoom;
        camera.y = (mouse.y - lo.y) / unit - (viewport.y + viewport.h / 2) / camera.zoom;
        clampToMap(camera, width, height, viewport);
    }
    if (!moving && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
        ImGui::SetTooltip("Щёлкни или перетащи рамку, чтобы переместить обзор");
    }

    auto& draw = *ImGui::GetWindowDrawList();
    draw.PushClipRect(lo, hi, true);
    draw.AddImage(reinterpret_cast<ImTextureID>(texture_.get()), lo, hi);
    for (const int32_t cell : map.cities) {
        const float x = lo.x + (cellX(cell, width) + 0.5f) * unit;
        const float y = lo.y + (cellY(cell, width) + 0.5f) * unit;
        draw.AddRectFilled({x - 2, y - 2}, {x + 2, y + 2}, IM_COL32(50, 37, 29, 255));
        draw.AddRectFilled({x - 1, y - 1}, {x + 1, y + 1}, IM_COL32(247, 185, 90, 255));
    }

    const auto worldMin = screenToWorld(camera, {viewport.x, viewport.y});
    const auto worldMax = screenToWorld(camera, {viewport.x + viewport.w, viewport.y + viewport.h});
    const ImVec2 a{std::max(lo.x, lo.x + worldMin.x * unit), std::max(lo.y, lo.y + worldMin.y * unit)};
    const ImVec2 b{std::min(hi.x, lo.x + worldMax.x * unit), std::min(hi.y, lo.y + worldMax.y * unit)};
    draw.AddRect(a, b, IM_COL32(38, 34, 30, 255), 0.0f, 3.0f);
    draw.AddRect(a, b, IM_COL32(255, 246, 220, 255));
    draw.PopClipRect();
    return moving;
}

} // namespace genesis
