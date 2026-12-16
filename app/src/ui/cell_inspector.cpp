#include "ui/sidebar.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <variant>

#include "imgui.h"

#include "genesis/grid.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"
#include "visual_types.hpp"

namespace genesis {
namespace {

int cityNumber(const VisualMap& map, int32_t cell) {
    const auto it = std::find(map.cities.begin(), map.cities.end(), cell);
    return it == map.cities.end() ? 0 : static_cast<int>(it - map.cities.begin()) + 1;
}

void cellDetails(const VisualMap& map, int32_t cell) {
    if (const int number = cityNumber(map, cell)) {
        ImGui::Text("Поселение %d", number);
    }
    if (map.resource.size() == map.elevation.size()) {
        const auto kind = static_cast<std::size_t>(map.resource[cell]);
        ImGui::Text("Ресурс: %s", kResourceNames[kind]);
    }
    ImGui::Text("клетка (%d, %d)", cellX(cell, map.width), cellY(cell, map.width));
    ImGui::Text("высота %.3f", map.elevation[cell]);
    if (map.hasBiomes()) {
        ImGui::Text("Биом: %s", kBiomeNames[static_cast<std::size_t>(map.biomeAt(cell))]);
    }
    if (map.isWater(cell)) {
        ImGui::Text("Глубина %.3f", map.waterDepthAt(cell));
        return;
    }
    const World* world = map.generatedWorld();
    if (!world) {
        return;
    }
    if (map.biomeAt(cell) == Biome::Snow) {
        ImGui::Text("Под снегом: %s", kBiomeNames[static_cast<std::size_t>(world->groundAt(cell))]);
    }
    ImGui::Text("Температура %.1f °C", world->atmosphere.temperature[cell]);
    ImGui::Text("Осадки %.3f   Влага %.3f", world->atmosphere.precipitation[cell],
                world->land.moisture[cell]);
    ImGui::Text("Уклон %.3f   Перепад %.3f", world->land.slope[cell], world->land.relief[cell]);
    ImGui::Text("Подъём хребта %.3f", world->terrain.uplift[cell]);
}

void explainLand(const CausalLog& log, int32_t cell) {
    const auto groundId = log.groundEventAt(cell);
    if (groundId == kNoEvent) {
        return;
    }
    const auto& ground = std::get<GroundChosen>(log.events()[groundId].data);
    switch (ground.rule) {
    case GroundRule::Cliff:
        ImGui::TextWrapped("Здесь крутой склон и большой перепад высот.");
        break;
    case GroundRule::Massif:
        ImGui::TextWrapped("Участок входит в горный массив при высоте %.3f и подъёме %.3f.",
                           ground.elevation, ground.uplift);
        break;
    case GroundRule::Swamp:
        ImGui::TextWrapped("У озера почва на пологом берегу насыщена влагой.");
        break;
    case GroundRule::Beach:
        ImGui::TextWrapped("Пляж сформировался на низком пологом берегу моря.");
        break;
    case GroundRule::Desert:
        ImGui::TextWrapped("Почве не хватает влаги.");
        break;
    case GroundRule::Forest:
        ImGui::TextWrapped("Для леса достаточно тепла и влаги.");
        break;
    case GroundRule::Hills:
        ImGui::TextWrapped("В окрестности заметный перепад высот.");
        break;
    case GroundRule::Grassland:
        ImGui::TextWrapped("На этом ровном участке условия для других биомов не выполнены.");
        break;
    case GroundRule::None:
        break;
    }
    // Снег и основание - отдельные решения даже на одной и той же вершине.
    const auto snowId = log.snowEventAt(cell);
    if (snowId != kNoEvent) {
        const auto& snow = std::get<SnowFormed>(log.events()[snowId].data);
        ImGui::TextWrapped("Снег сохраняется при %.2f °C (порог %.1f °C). "
                           "Осадки %.3f при минимуме %.3f.",
                           snow.temperature, snow.threshold, snow.precipitation, snow.requiredPrecipitation);
    }
}

} // namespace

void transportSection(const VisualMap& map, int& roadNumber) {
    if (map.roads.empty() && map.cities.empty()) { return; }
    if (!ImGui::CollapsingHeader("Пути и поселения", ImGuiTreeNodeFlags_DefaultOpen)) { return; }
    ImGui::Text("Поселений: %zu   Дорог: %zu", map.cities.size(), map.roads.size());
    if (map.roads.empty()) { return; }

    ImGui::SetNextItemWidth(-1.0f);
    const auto label = [](int number) -> std::string {
        return number == 0 ? "Все дороги" : "Дорога " + std::to_string(number);
    };
    if (ImGui::BeginCombo("##road", label(roadNumber).c_str())) {
        for (int i = 0; i <= static_cast<int>(map.roads.size()); ++i) {
            if (ImGui::Selectable(label(i).c_str(), i == roadNumber)) {
                roadNumber = i;
            }
            if (i == roadNumber) { ImGui::SetItemDefaultFocus(); }
        }
        ImGui::EndCombo();
    }
    if (roadNumber == 0) { return; }
    const auto& road = map.roads[roadNumber - 1].cells;
    // Снимок хранит клетки концов. Связь с поселением показываем только при совпадении клетки.
    const int start = cityNumber(map, road.front());
    const int end = cityNumber(map, road.back());
    if (start && end) {
        ImGui::Text("Поселения %d и %d", start, end);
    } else {
        const int w = map.width;
        ImGui::Text("(%d, %d) - (%d, %d)", cellX(road.front(), w), cellY(road.front(), w),
                    cellX(road.back(), w), cellY(road.back(), w));
    }
    ImGui::Text("Клеток в пути: %zu", road.size());
}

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
        return;
    }
    explainLand(world->log, selectedCell);
    const int32_t source = world->land.freshwaterSource[selectedCell];
    if (source >= 0) {
        ImGui::TextWrapped("Берег увлажняет озеро у клетки (%d, %d).",
                           cellX(source, map.width), cellY(source, map.width));
    }
}

void cellTooltip(const VisualMap& map, int32_t hoveredCell) {
    if (hoveredCell < 0 || ImGui::GetIO().WantCaptureMouse || ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        return;
    }
    if (ImGui::BeginTooltip()) {
        cellDetails(map, hoveredCell);
        ImGui::EndTooltip();
    }
}

} // namespace genesis
