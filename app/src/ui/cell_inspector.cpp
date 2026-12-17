#include "ui/sidebar.hpp"

#include "imgui.h"

#include "genesis/grid.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

void cellDetails(const VisualMap& map, int32_t cell) {
    const World* world = map.generatedWorld();
    ImGui::Text("клетка (%d, %d)", cellX(cell, map.width), cellY(cell, map.width));
    ImGui::Text("высота %.3f", map.elevation[cell]);
    if (map.isWater(cell)) {
        ImGui::Text("%s · глубина %.3f", map.isOcean(cell) ? "Море" : "Озеро", map.waterDepthAt(cell));
        return;
    }
    if (!world) { return; }
    ImGui::Text("Подъём хребта %.3f", world->terrain.uplift[cell]);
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
