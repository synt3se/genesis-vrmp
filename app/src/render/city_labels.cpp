#include "render/city_labels.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "imgui.h"

#include "genesis/world.hpp"
#include "render/transport_layer.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

constexpr ImU32 kInk = IM_COL32(40, 35, 38, 255);
constexpr ImU32 kText = IM_COL32(255, 251, 237, 255);
constexpr ImU32 kEndpoint = IM_COL32(255, 221, 100, 255);

// Сетка живёт в координатах окна. Один резерв закрывает место для значков и уже поставленных подписей.
class LabelSpace {
public:
    explicit LabelSpace(SDL_FRect area) : area_(area),
        columns_(static_cast<int>(std::ceil(area.w / kStep))), rows_(static_cast<int>(std::ceil(area.h / kStep))),
        used_(static_cast<std::size_t>(columns_) * rows_) {}

    void reserve(SDL_FRect rect) {
        const auto cells = bins(rect);
        for (int y = cells.y; y < cells.y + cells.h; ++y) {
            std::fill_n(used_.begin() + y * columns_ + cells.x, cells.w, uint8_t{1});
        }
    }

    bool fits(SDL_FRect rect) const {
        if (rect.x < area_.x || rect.y < area_.y || rect.x + rect.w > area_.x + area_.w ||
            rect.y + rect.h > area_.y + area_.h) { return false; }
        const auto cells = bins(rect);
        for (int y = cells.y; y < cells.y + cells.h; ++y) {
            const auto first = used_.begin() + y * columns_ + cells.x;
            if (std::find(first, first + cells.w, uint8_t{1}) != first + cells.w) { return false; }
        }
        return true;
    }

private:
    SDL_Rect bins(SDL_FRect r) const {
        const int x = std::clamp(int(std::floor((r.x - area_.x) / kStep)), 0, columns_);
        const int y = std::clamp(int(std::floor((r.y - area_.y) / kStep)), 0, rows_);
        const int endX = std::clamp(int(std::ceil((r.x + r.w - area_.x) / kStep)), 0, columns_);
        const int endY = std::clamp(int(std::ceil((r.y + r.h - area_.y) / kStep)), 0, rows_);
        return {x, y, endX - x, endY - y};
    }

    static constexpr float kStep = 4;
    SDL_FRect area_;
    int columns_;
    int rows_;
    std::vector<uint8_t> used_;
};

void drawText(ImDrawList& draw, ImVec2 pos, float fontSize, ImU32 color, const char* text) {
    ImFont* font = ImGui::GetFont();
    for (const ImVec2 d : {ImVec2{-1, 0}, ImVec2{1, 0}, ImVec2{0, -1}, ImVec2{0, 1}}) {
        draw.AddText(font, fontSize, {pos.x + d.x, pos.y + d.y}, kInk, text);
    }
    draw.AddText(font, fontSize, pos, color, text);
}

} // namespace

int32_t CityLabels::cellAt(SDL_FPoint screen) const {
    for (const auto& label : drawn_) {
        if (SDL_PointInRectFloat(&screen, &label.pixels)) { return label.cell; }
    }
    return -1;
}

void CityLabels::draw(const VisualMap* map, const Camera& camera, const SDL_FRect& viewport, int roadNumber) {
    drawn_.clear();
    if (!map || viewport.w <= 0 || viewport.h <= 0) { return; }
    const std::vector<int32_t>* path = nullptr;
    if (roadNumber > 0 && static_cast<std::size_t>(roadNumber) <= map->roads.size()) {
        path = &map->roads[roadNumber - 1].cells;
        if (path->empty()) { return; }
    }
    if (map->cities.empty() && !path) { return; }

    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    const ImVec2 origin = ImGui::GetMainViewport()->Pos;
    const auto logical = [&](SDL_FRect p) -> SDL_FRect {
        return {origin.x + p.x / scale.x, origin.y + p.y / scale.y, p.w / scale.x, p.h / scale.y};
    };
    const SDL_FRect area = logical(viewport);
    LabelSpace space(area);
    const int width = map->width;
    const auto iconRect = [&](int32_t cell) { return logical(cityMarkerRect(camera, width, cell)); };
    for (int32_t cell : map->cities) {
        space.reserve(iconRect(cell));
    }

    auto& draw = *ImGui::GetBackgroundDrawList();
    draw.PushClipRect({area.x, area.y}, {area.x + area.w, area.y + area.h}, true);
    const float fontSize = std::round(ImGui::GetFontSize() * 1.2f);
    const auto place = [&](int32_t cell, SDL_FRect icon, const std::string& text) {
        const ImVec2 size = ImGui::GetFont()->CalcTextSizeA(fontSize, 100000.0f, 0, text.c_str());
        const float w = size.x + 4, h = size.y + 2;
        if (w > area.w || h > area.h) { return; }
        const float x = std::clamp(icon.x + (icon.w - w) / 2, area.x, area.x + area.w - w);
        const float y = std::clamp(icon.y + (icon.h - h) / 2, area.y, area.y + area.h - h);
        // Если у конца выбранного пути тесно, оставляем номер чуть дальше и проводим выноску.
        const int attempts = path ? 4 : 1;
        for (int step = 0; step < attempts; ++step) {
            const float gap = 4 + step * fontSize;
            const std::array<SDL_FRect, 4> candidates{{
                {x, icon.y - h - gap, w, h}, {x, icon.y + icon.h + gap, w, h},
                {icon.x + icon.w + gap, y, w, h}, {icon.x - w - gap, y, w, h}
            }};
            for (const auto& r : candidates) {
                if (!space.fits(r)) { continue; }
                space.reserve(r);
                if (step > 0) {
                    const ImVec2 tip{std::clamp(icon.x + icon.w / 2, r.x, r.x + r.w),
                                     std::clamp(icon.y + icon.h / 2, r.y, r.y + r.h)};
                    const ImVec2 base{std::clamp(tip.x, icon.x, icon.x + icon.w),
                                      std::clamp(tip.y, icon.y, icon.y + icon.h)};
                    draw.AddLine(base, tip, kInk, 3.0f);
                    draw.AddLine(base, tip, kEndpoint, 1.0f);
                }
                const ImVec2 pos{std::round(r.x + 2), std::round(r.y + 1)};
                drawText(draw, pos, fontSize, path ? kEndpoint : kText, text.c_str());
                drawn_.push_back({cell, {(r.x - origin.x) * scale.x, (r.y - origin.y) * scale.y,
                                         r.w * scale.x, r.h * scale.y}});
                return;
            }
        }
    };
    // У дороги может быть конец без поселения. Бронируем обе метки до раскладки текста.
    struct FreeEnd {
        int32_t cell;
        SDL_FRect pin;
    };
    std::array<FreeEnd, 2> ends{};
    int endCount = 0;
    if (path) {
        for (const int32_t cell : {path->front(), path->back()}) {
            if ((endCount && ends[0].cell == cell) ||
                std::find(map->cities.begin(), map->cities.end(), cell) != map->cities.end()) { continue; }
            const SDL_FRect center{cellX(cell, width) + 0.5f, cellY(cell, width) + 0.5f, 0, 0};
            const auto p = logical(worldToScreen(camera, center));
            const SDL_FRect pin{p.x - 3, p.y - 3, 6, 6};
            if (!SDL_HasRectIntersectionFloat(&pin, &area)) { continue; }
            ends[endCount++] = {cell, pin};
            space.reserve(pin);
            draw.AddRectFilled({pin.x, pin.y}, {pin.x + pin.w, pin.y + pin.h}, kInk);
            draw.AddRectFilled({pin.x + 1, pin.y + 1}, {pin.x + 5, pin.y + 5}, kEndpoint);
        }
    }
    for (std::size_t i = 0; i < map->cities.size(); ++i) {
        const int32_t cell = map->cities[i];
        if (path && cell != path->front() && cell != path->back()) { continue; }
        const auto rect = iconRect(cell);
        if (SDL_HasRectIntersectionFloat(&rect, &area)) {
            const auto* world = map->generatedWorld();
            place(cell, rect, world ? world->settlements[i].name : "№" + std::to_string(i + 1));
        }
    }
    for (int i = 0; i < endCount; ++i) {
        const auto [cell, pin] = ends[i];
        const auto coords = std::to_string(cellX(cell, width)) + ", " + std::to_string(cellY(cell, width));
        place(cell, pin, "(" + coords + ")");
    }
    draw.PopClipRect();
}

} // namespace genesis
