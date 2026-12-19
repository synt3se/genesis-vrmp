#include "ui/sidebar.hpp"

#include "imgui.h"

#include "genesis/grid.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

void cellDetails(const VisualMap& map, int32_t cell) {
    const World* world = map.generatedWorld();
    const auto origin = world ? world->origin : GridOrigin{};
    const int32_t x = origin.x + cellX(cell, map.width);
    const int32_t y = origin.y + cellY(cell, map.width);
    ImGui::Text("Клетка (%d, %d)", x, y);
    if (world) {
        ImGui::Text("Центр (%lld, %lld) м", static_cast<long long>(cellCenterMeters(x)),
                    static_cast<long long>(cellCenterMeters(y)));
        ImGui::TextUnformatted("Биом");
        ImGui::SameLine();
        biomeLabel(world->biomeAt(cell), world->hasSnow(cell));
        const auto climate = world->climateAt(cell);
        ImGui::Text("Температура %+.1f °C", climate.temperature);
        ImGui::Text("Влажность %.1f %%", climate.humidity * 100.f);
    }
    ImGui::Text("Высота %.3f", map.elevation[cell]);
    if (map.isWater(cell)) {
        if (world) {
            ImGui::Text("Глубина %.3f", map.waterDepthAt(cell));
        } else {
            ImGui::Text("%s · глубина %.3f", map.isSea(cell) ? "Море" : "Озеро", map.waterDepthAt(cell));
        }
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
    if (world->biomeAt(selectedCell) == Biome::Mountain) {
        ImGui::TextWrapped("На высоких вершинах снег держится при низкой температуре и достаточной влажности.");
    } else if (world->isWater(selectedCell)) {
        if (const auto span = world->water.seaSpan()) {
            ImGui::TextWrapped("В 2D море занимает не менее %d клеток в ширину или высоту.", span);
            return;
        }
        ImGui::TextWrapped("%s", world->isSea(selectedCell)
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
