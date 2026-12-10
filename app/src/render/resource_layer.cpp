#include "render/resource_layer.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "imgui.h"

#include "genesis/grid.hpp"
#include "genesis/visual_map.hpp"

namespace genesis {
namespace {

struct Symbol {
    const char* file;
    ImU32 color;
};

// Порядок совпадает с Resource в формате снимка. Нулевое значение означает пустую клетку.
constexpr std::array kSymbols{
    Symbol{nullptr, 0},
    Symbol{"ore.png", IM_COL32(249, 118, 71, 255)},
    Symbol{"fish.png", IM_COL32(88, 225, 247, 255)},
    Symbol{"timber.png", IM_COL32(245, 198, 83, 255)},
    Symbol{"stone.png", IM_COL32(198, 181, 232, 255)},
};
static_assert(kSymbols.size() == kResourceCount);
constexpr float kSpriteThreshold = 16.0f;
constexpr float kSpriteSize = 32.0f;
constexpr ImU32 kInk = IM_COL32(44, 37, 39, 255);

float logicalCellSize(const Camera& camera) {
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    return camera.zoom / std::max(scale.x, scale.y);
}

void drawDot(ImDrawList& draw, ImVec2 center, float size, ImU32 color) {
    const ImVec2 a{std::floor(center.x - size / 2), std::floor(center.y - size / 2)};
    const ImVec2 b{a.x + size, a.y + size};
    if (size >= 4) {
        draw.AddRectFilled(a, b, kInk);
        draw.AddRectFilled({a.x + 1, a.y + 1}, {b.x - 1, b.y - 1}, color);
    } else {
        draw.AddRectFilled(a, b, color);
    }
}

} // namespace

void ResourceLayer::loadSymbols(SDL_Renderer* renderer) {
    const char* base = SDL_GetBasePath();
    if (!base) {
        SDL_Log("Cannot locate resource icons: %s", SDL_GetError());
        return;
    }
    const std::string folder = std::string(base) + "assets/map-symbols/";
    for (std::size_t i = 1; i < kinds_.size(); ++i) {
        const auto path = folder + kSymbols[i].file;
        const SurfacePtr image(SDL_LoadPNG(path.c_str()));
        if (image) {
            kinds_[i].icon.reset(SDL_CreateTextureFromSurface(renderer, image.get()));
        }
        if (!kinds_[i].icon) {
            SDL_Log("Cannot load %s: %s", path.c_str(), SDL_GetError());
        }
    }
}

void ResourceLayer::setMap(const VisualMap& map) {
    for (auto& kind : kinds_) { kind.centers.clear(); }
    const int width = map.terrain.spec.width;
    if (width <= 0 || map.resource.size() != map.terrain.elevation.size()) { return; }
    // Группируем при смене карты. Тогда и легенда, и отрисовка используют один набор точек.
    for (int32_t cell = 0; cell < static_cast<int32_t>(map.resource.size()); ++cell) {
        const auto resource = map.resource[cell];
        if (resource != Resource::None) {
            kinds_[static_cast<std::size_t>(resource)].centers.push_back(
                {cellX(cell, width) + 0.5f, cellY(cell, width) + 0.5f});
        }
    }
}

void ResourceLayer::drawMap(const Camera& camera, const SDL_FRect& viewport) const {
    if (viewport.w <= 0 || viewport.h <= 0) { return; }
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    const auto* main = ImGui::GetMainViewport();
    // Камера работает в пикселях рендерера, ImGui работает в координатах окна.
    const auto logical = [&](float x, float y) -> ImVec2 {
        return {main->Pos.x + x / scale.x, main->Pos.y + y / scale.y};
    };
    const ImVec2 lo = logical(viewport.x, viewport.y);
    const ImVec2 hi = logical(viewport.x + viewport.w, viewport.y + viewport.h);
    const float cellSize = logicalCellSize(camera);
    const bool detailed = cellSize >= kSpriteThreshold;
    const float half = std::min(kSpriteSize, std::floor(0.82f * cellSize)) / 2;
    const float dot = std::clamp(std::floor(0.65f * cellSize), 1.0f, 9.0f);
    const float margin = std::max(half, dot);

    auto& draw = *ImGui::GetBackgroundDrawList();
    const auto& io = ImGui::GetPlatformIO();
    draw.PushClipRect(lo, hi, true);
    if (detailed) { draw.AddCallback(io.DrawCallback_SetSamplerNearest, nullptr); }
    for (std::size_t i = 1; i < kinds_.size(); ++i) {
        const auto& kind = kinds_[i];
        if (!kind.visible) { continue; }
        for (const auto& cell : kind.centers) {
            const auto p = worldToScreen(camera, {cell.x, cell.y, 0, 0});
            const ImVec2 center = logical(p.x, p.y);
            if (center.x + margin < lo.x || center.x - margin > hi.x ||
                center.y + margin < lo.y || center.y - margin > hi.y) { continue; }
            if (detailed && kind.icon) {
                const ImVec2 a{std::floor(center.x - half), std::floor(center.y - half)};
                const ImVec2 b{a.x + 2 * half, a.y + 2 * half};
                draw.AddImage(reinterpret_cast<ImTextureID>(kind.icon.get()), a, b);
            } else {
                drawDot(draw, center, dot, kSymbols[i].color);
            }
        }
    }
    if (detailed) { draw.AddCallback(io.DrawCallback_SetSamplerLinear, nullptr); }
    draw.PopClipRect();
}

void ResourceLayer::drawLegend(const Camera& camera) {
    if (!ImGui::BeginTable("##resources", 3)) { return; }
    ImGui::TableSetupColumn("Ресурс", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Метка", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Клеток", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();
    const float size = ImGui::GetTextLineHeight();
    for (std::size_t i = 1; i < kinds_.size(); ++i) {
        auto& kind = kinds_[i];
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Checkbox(kResourceNames[i], &kind.visible);
        ImGui::TableSetColumnIndex(1);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        drawDot(*ImGui::GetWindowDrawList(), {pos.x + size / 2, pos.y + size / 2}, 8, kSymbols[i].color);
        ImGui::Dummy({size, size});
        if (kind.icon) {
            ImGui::SameLine();
            ImGui::Image(reinterpret_cast<ImTextureID>(kind.icon.get()), {size, size});
        }
        ImGui::TableSetColumnIndex(2);
        ImGui::Text("%zu", kind.centers.size());
    }
    ImGui::EndTable();
    if (logicalCellSize(camera) < kSpriteThreshold) {
        ImGui::TextDisabled("Приблизь карту, чтобы увидеть значки.");
    }
}

} // namespace genesis
