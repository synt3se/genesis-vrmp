#include "ui/minimap.hpp"

#include <algorithm>

#include "imgui.h"

namespace genesis {

bool minimapSection(Camera& camera, const SDL_FRect& viewport, SDL_Texture* texture, bool scrolling) {
    const char* title = scrolling ? "Стартовая область" : "Мини-карта";
    if (!ImGui::CollapsingHeader(title, ImGuiTreeNodeFlags_DefaultOpen)) { return false; }

    const int width = texture->w, height = texture->h;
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
        if (!scrolling) { clampToMap(camera, width, height, viewport); }
    }
    if (!moving && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
        ImGui::SetTooltip("Щёлкни или перетащи рамку, чтобы переместить обзор");
    }

    auto& draw = *ImGui::GetWindowDrawList();
    draw.PushClipRect(lo, hi, true);
    draw.AddImage(reinterpret_cast<ImTextureID>(texture), lo, hi);

    const auto worldMin = screenToWorld(camera, {viewport.x, viewport.y});
    const auto worldMax = screenToWorld(camera, {viewport.x + viewport.w, viewport.y + viewport.h});
    const ImVec2 a{std::max(lo.x, lo.x + worldMin.x * unit), std::max(lo.y, lo.y + worldMin.y * unit)};
    const ImVec2 b{std::min(hi.x, lo.x + worldMax.x * unit), std::min(hi.y, lo.y + worldMax.y * unit)};
    if (a.x < b.x && a.y < b.y) {
        draw.AddRect(a, b, IM_COL32(38, 34, 30, 255), 0.0f, 3.0f);
        draw.AddRect(a, b, IM_COL32(255, 246, 220, 255));
    }
    draw.PopClipRect();
    return moving;
}

} // namespace genesis
