#include "ui/spline_editor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "imgui.h"

namespace genesis {
namespace {

using Axis = SplineAxis;
constexpr std::array kAxes{Axis::Continentalness, Axis::Erosion, Axis::PeaksValleys};
constexpr ImU32 kMuted = IM_COL32(153, 171, 190, 255);
constexpr ImU32 kPanel = IM_COL32(27, 35, 46, 255);
constexpr ImU32 kSea = IM_COL32(93, 179, 246, 255);
constexpr ImU32 kGrid = IM_COL32(57, 69, 84, 255);

struct AxisLabel {
    const char* name;
    const char* shortName;
    ImU32 color;
};

constexpr AxisLabel label(Axis axis) {
    switch (axis) {
    case Axis::Continentalness: return {"Континентальность", "C", IM_COL32(102, 198, 255, 255)};
    case Axis::Erosion: return {"Эрозия", "E", IM_COL32(249, 183, 99, 255)};
    case Axis::PeaksValleys: return {"Пики и долины", "P&V", IM_COL32(110, 224, 175, 255)};
    }
    return {};
}

void textAt(ImDrawList& draw, ImVec2 pos, ImU32 color, const char* text, float align = 0.f) {
    pos.x -= align * ImGui::CalcTextSize(text).x;
    pos.y -= ImGui::GetFontSize() * .5f;
    draw.AddText(pos, color, text);
}

struct Plot {
    const TerrainSplines& splines;
    Axis axis;
    float x, y, width, height;

    ImVec2 point(float input, float h) const {
        return {x + (input + 1.f) * .5f * width, y + (1.f - h) * height};
    }

    std::optional<SplineCursor> nearest(SplineCursor cursor, ImVec2 mouse, float radius) const {
        std::optional<SplineCursor> result;
        const auto inputs = splineKnots(splines, axis);
        for (std::size_t i = 0; i < inputs.size(); ++i) {
            cursor.index(axis) = i;
            const auto pos = point(inputs[i], cursor.height(splines));
            const float distance = std::hypot(pos.x - mouse.x, pos.y - mouse.y);
            if (distance < radius) {
                result = cursor;
                radius = distance;
            }
        }
        return result;
    }

    void grid(ImDrawList& draw, float selectedX) const {
        const float unit = ImGui::GetFontSize();
        const float sea = point(0, splines.coastHeight()).y;
        draw.AddRectFilled({x, sea}, {x + width, y + height}, IM_COL32(43, 105, 163, 42));
        textAt(draw, {x - 2.5f * unit, y}, kMuted, "H", .5f);
        const auto info = label(axis);
        char coordinate[24];
        std::snprintf(coordinate, sizeof coordinate, "%s %+.3f", info.shortName, selectedX);
        const float half = ImGui::CalcTextSize(coordinate).x * .5f;
        const float anchor = std::clamp(point(selectedX, 0).x, x + half, x + width - half);
        textAt(draw, {anchor, y + height + unit}, info.color, coordinate, .5f);
        for (int i = 0; i <= 4; ++i) {
            const float xx = x + width * i / 4.f;
            const float yy = y + height * i / 4.f;
            draw.AddLine({xx, y}, {xx, y + height}, kGrid);
            draw.AddLine({x, yy}, {x + width, yy}, kGrid);
            constexpr const char* ticks[] = {"-1", "-0.5", "0", "0.5", "1"};
            if (std::abs(xx - anchor) > half + ImGui::CalcTextSize(ticks[i]).x * .5f + unit * .5f) {
                textAt(draw, {xx, y + height + unit}, kMuted, ticks[i], .5f);
            }
            if (i % 2 == 0) {
                textAt(draw, {x - unit * .8f, yy}, kMuted, ticks[4 - i / 2], 1.f);
            }
        }
        for (float xx = x; xx < x + width; xx += unit * .65f) {
            draw.AddLine({xx, sea}, {std::min(xx + unit * .36f, x + width), sea}, IM_COL32(93, 179, 246, 145));
        }
    }

    void curve(ImDrawList& draw, SplineCursor cursor) const {
        const float unit = ImGui::GetFontSize();
        const auto color = label(axis).color;
        const auto inputs = splineKnots(splines, axis);
        const auto selected = cursor.index(axis);
        const auto marker = point(inputs[selected], cursor.height(splines));
        draw.AddLine({marker.x, y}, {marker.x, y + height}, (color & 0x00ffffff) | IM_COL32(0, 0, 0, 112));

        // Каждый отрезок включает оба конца, даже если его ширина меньше пикселя.
        const auto at = [&](float x) {
            return point(x, terrainHeight(cursor.sample(splines, axis, x), splines));
        };
        draw.PathLineTo(at(inputs.front()));
        for (std::size_t i = 1; i < inputs.size(); ++i) {
            for (int step = 1; step <= 32; ++step) {
                draw.PathLineTo(at(std::lerp(inputs[i - 1], inputs[i], step / 32.f)));
            }
        }
        draw.PathStroke(color, unit * .16f);
        for (std::size_t i = 0; i < inputs.size(); ++i) {
            const auto pos = at(inputs[i]);
            const bool coast = axis == Axis::Continentalness && i == splines.coastIndex;
            if (coast) {
                draw.AddCircle(pos, .60f * unit, kSea, 0, .08f * unit);
            }
            const float radius = (i == selected ? .39f : .28f) * unit;
            draw.AddCircleFilled(pos, radius + .10f * unit, kPanel);
            draw.AddCircleFilled(pos, radius, i == selected ? IM_COL32_WHITE : color);
            if (i == selected) {
                draw.AddCircleFilled(pos, radius * .55f, color);
            }
        }
    }
};

void pointTooltip(const TerrainSplines& splines, Axis axis, SplineCursor point) {
    const auto i = point.index(axis);
    const auto x = splineKnots(splines, axis)[i];
    const auto h = point.height(splines);
    const auto name = label(axis).shortName;
    if (point.canDragHeight(axis)) {
        const bool coast = axis == Axis::Continentalness && i == splines.coastIndex;
        const auto [low, high] = point.heightRange(splines);
        const char* hint = "";
        if (coast) {
            hint = "\nСдвиг влево уменьшает площадь воды, вправо — увеличивает.";
        } else if (axis == Axis::Continentalness && i == splines.coastIndex + 1) {
            hint = "\nСдвиньте узел вправо, чтобы расширить прибрежную равнину.";
        } else if (axis == Axis::Continentalness && i == splines.coastIndex + 2) {
            hint = "\nХолмы. Меняйте высоты на графике P&V для выбранной эрозии.";
        } else if (axis == Axis::Continentalness && i == splines.coastIndex + 3) {
            hint = "\nСдвиньте узел вправо, чтобы сделать подъём от холмов к горам положе.";
        }
        ImGui::SetTooltip("%s%s %+.3f    H %.3f\nВысота от %.3f до %.3f%s",
                          coast ? "Берег    " : "", name, x, h, low, high, hint);
    } else {
        ImGui::SetTooltip("%s %+.3f    H %.3f\nВысота дна и берега задаётся на графике C.", name, x, h);
    }
}

} // namespace

void SplineEditor::toolbar(TerrainSplines& splines) {
    const float unit = ImGui::GetFontSize();
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.28f);
    ImGui::TextUnformatted("Сплайны рельефа");
    ImGui::PopFont();
    const float button = 6.1f * unit;
    ImGui::SameLine(right - 3 * button - 2 * ImGui::GetStyle().ItemSpacing.x);
    ImGui::BeginDisabled(!history_.canUndo());
    if (ImGui::Button("Отменить", {button, 0}) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)) {
        history_.undo(splines);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!history_.canRedo());
    if (ImGui::Button("Повторить", {button, 0}) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y)) {
        history_.redo(splines);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(splines == TerrainSplines{});
    if (ImGui::Button("Сбросить", {button, 0})) {
        splines = TerrainSplines{};
    }
    ImGui::SetItemTooltip("Восстановить исходные сплайны, сохранив seed и масштабы шума.");
    ImGui::EndDisabled();
}

void SplineEditor::coordinates(TerrainSplines& splines) {
    const float width = ImGui::GetContentRegionAvail().x;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    float labels = ImGui::CalcTextSize("Высота H").x;
    for (const auto axis : kAxes) { labels += ImGui::CalcTextSize(label(axis).shortName).x; }
    const float field = (width - labels - 10 * spacing) / 4;
    for (const auto axis : kAxes) {
        const auto info = label(axis);
        const auto inputs = splineKnots(splines, axis);
        const auto i = cursor_.index(axis);
        float value = inputs[i];
        if (axis != Axis::Continentalness) { ImGui::SameLine(0, 2 * spacing); }
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(info.color), "%s", info.shortName);
        ImGui::SameLine();
        ImGui::PushID(info.shortName);
        const bool endpoint = i == 0 || i + 1 == inputs.size();
        ImGui::BeginDisabled(endpoint);
        ImGui::SetNextItemWidth(field);
        if (ImGui::InputFloat("##x", &value, 0, 0, "%+.3f", ImGuiInputTextFlags_AutoSelectAll)) {
            cursor_.setCoordinate(splines, axis, value);
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", endpoint ? "Крайние координаты закреплены на -1 и +1."
                                            : "Координата общая для всех профилей этой оси.");
        }
        ImGui::PopID();
    }
    ImGui::SameLine(0, 2 * spacing);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Высота H");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(field);
    float h = cursor_.height(splines);
    if (ImGui::InputFloat("##height", &h, 0, 0, "%.3f", ImGuiInputTextFlags_AutoSelectAll)) {
        cursor_.setHeight(splines, h);
    }
    if (ImGui::IsItemHovered()) {
        const auto [low, high] = cursor_.heightRange(splines);
        ImGui::SetTooltip("Высота выбранного узла от %.3f до %.3f.", low, high);
    }
}

void SplineEditor::graph(TerrainSplines& splines, Axis axis, float height) {
    const auto info = label(axis);
    ImGui::PushID(info.shortName);
    const auto inputs = splineKnots(splines, axis);
    auto& selected = cursor_.index(axis);
    auto& draw = *ImGui::GetWindowDrawList();
    const float unit = ImGui::GetFontSize();
    const auto top = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float right = top.x + width;
    draw.AddRectFilled(top, {right, top.y + height}, kPanel, .45f * unit);

    const float center = top.y + unit * 1.16f;
    textAt(draw, {top.x + unit, center}, info.color, info.name);
    // В заголовке остаются две другие координаты в порядке C, E, P&V.
    const auto first = axis == Axis::Continentalness ? Axis::Erosion : Axis::Continentalness;
    const auto second = axis == Axis::PeaksValleys ? Axis::Erosion : Axis::PeaksValleys;
    const auto value = [&](Axis a) { return splineKnots(splines, a)[cursor_.index(a)]; };
    char fixed[96];
    std::snprintf(fixed, sizeof fixed, "%s %+.3f    %s %+.3f",
                  label(first).shortName, value(first), label(second).shortName, value(second));
    textAt(draw, {right - unit * 8.6f, center}, kMuted, fixed, 1.f);
    ImGui::SetCursorScreenPos({right - 7.3f * unit, center - ImGui::GetFrameHeight() * .5f});
    ImGui::BeginDisabled(selected == 0);
    if (ImGui::ArrowButton("##prev", ImGuiDir_Left)) { --selected; }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::Text("%zu / %zu", selected + 1, inputs.size());
    ImGui::SameLine();
    ImGui::BeginDisabled(selected + 1 == inputs.size());
    if (ImGui::ArrowButton("##next", ImGuiDir_Right)) { ++selected; }
    ImGui::EndDisabled();

    const Plot plot{splines, axis, top.x + 3.2f * unit, top.y + 2.65f * unit,
                    width - 4.7f * unit, height - 4.65f * unit};
    const float hit = .65f * unit;
    ImGui::SetCursorScreenPos({plot.x - hit, plot.y - hit});
    ImGui::InvisibleButton("##curve", {plot.width + 2 * hit, plot.height + 2 * hit});
    if (ImGui::IsItemHovered() && !drag_) {
        if (const auto point = plot.nearest(cursor_, ImGui::GetMousePos(), hit)) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            pointTooltip(splines, axis, *point);
            if (ImGui::IsItemActivated()) {
                cursor_ = *point;
                drag_.emplace(splines, cursor_, axis);
            }
        }
    }
    if (ImGui::IsItemActive() && drag_ && drag_->axis() == axis) {
        const bool lockX = ImGui::GetIO().KeyShift || selected == 0 || selected + 1 == inputs.size();
        if (cursor_.canDragHeight(axis)) {
            ImGui::SetMouseCursor(lockX ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeAll);
        } else {
            ImGui::SetMouseCursor(lockX ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_ResizeEW);
        }
        const auto delta = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 1.f);
        drag_->move(splines, delta.x * 2.f / plot.width, -delta.y / plot.height, lockX);
    }
    plot.grid(draw, inputs[selected]);
    plot.curve(draw, cursor_);
    ImGui::SetCursorScreenPos({top.x, top.y + height - unit});
    ImGui::Dummy({width, unit});
    ImGui::PopID();
}

bool SplineEditor::draw(TerrainSplines& splines) {
    // Сброс из основной панели также можно отменить в редакторе.
    if (!history_.matches(splines)) {
        history_.record(splines);
        drag_.reset();
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) { drag_.reset(); }
    const auto before = splines;
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    const float unit = ImGui::GetFontSize();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {unit, unit * .85f});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, unit * .26f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {unit * .5f, unit * .55f});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(16, 22, 30, 255));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(37, 49, 64, 255));
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(43, 61, 81, 255));
    if (ImGui::Begin("##splines", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings)) {
        toolbar(splines);
        coordinates(splines);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kMuted),
                           "Перетащите точку или введите значения. С Shift меняется только высота.");
        const float spacing = ImGui::GetStyle().ItemSpacing.y;
        const float available = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeight() - spacing;
        if (ImGui::BeginChild("##graphs", {0, std::max(available, unit * 6.f)})) {
            const float height = std::max(10.f * unit, std::floor((available - 2.f * spacing) / 3.f));
            for (const auto axis : kAxes) { graph(splines, axis, height); }
        }
        ImGui::EndChild();
        if (ImGui::Button("Берег")) { cursor_.c = splines.coastIndex; }
        ImGui::SetItemTooltip("Выберите берег и уменьшите C, чтобы сократить площадь воды.");
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kSea), "C %+.3f   H %.3f",
                           splines.coastContinentalness(), splines.coastHeight());
        ImGui::SameLine(0, unit);
        ImGui::TextDisabled("%s", cursor_.c <= splines.coastIndex ? "Высота общая для всех E и P&V."
                                                                 : "Координата X общая для всей оси.");
    }
    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);

    history_.record(splines, drag_.has_value());
    return splines != before;
}

} // namespace genesis
