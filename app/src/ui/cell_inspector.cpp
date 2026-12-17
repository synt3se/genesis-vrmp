#include "ui/sidebar.hpp"

#include "imgui.h"

#include "genesis/grid.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

void cellDetails(const VisualMap& map, int32_t cell) {
    const World* world = map.generatedWorld();
    const int32_t x = cellX(cell, map.width);
    const int32_t y = cellY(cell, map.width);
    ImGui::Text("Клетка (%d, %d)", x, y);
    if (world) {
        ImGui::Text("Центр (%d, %d) м", cellCenterMeters(x), cellCenterMeters(y));
    }
    ImGui::Text("Высота %.3f", map.elevation[cell]);
    if (map.isWater(cell)) {
        ImGui::Text("%s · глубина %.3f", map.isOcean(cell) ? "Море" : "Озеро", map.waterDepthAt(cell));
    }
    if (!world) { return; }
    const auto& sample = world->terrain.samples[cell];
    ImGui::Text("Континентальность %+.3f", sample.continentalness);
    ImGui::Text("Эрозия %+.3f", sample.erosion);
    ImGui::Text("Пики и долины %+.3f", sample.peaksValleys);
}

} // namespace

void inspectorSection(const VisualMap& map, int32_t selectedCell) {
    if (!ImGui::CollapsingHeader("Инспектор", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    if (selectedCell < 0) {
        ImGui::TextDisabled("Выбери клетку левой кнопкой");
        return;
    }
    cellDetails(map, selectedCell);
    const World* world = map.generatedWorld();
    if (!world) {
        return;
    }
    if (world->isWater(selectedCell)) {
        ImGui::TextWrapped("%s", world->isOcean(selectedCell)
            ? "Море соединено с краем карты через соседние по стороне клетки воды."
            : "У озера нет выхода к краю карты по воде.");
    }
}

void cellTooltip(const VisualMap& map, int32_t hoveredCell) {
    if (hoveredCell < 0 || ImGui::GetIO().WantCaptureMouse || ImGui::IsMouseDragging(ImGuiMouseButton_Left) ||
        ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        return;
    }
    if (ImGui::BeginTooltip()) {
        cellDetails(map, hoveredCell);
        ImGui::EndTooltip();
    }
}

} // namespace genesis
