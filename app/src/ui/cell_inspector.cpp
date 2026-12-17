#include "ui/sidebar.hpp"

#include <cstddef>
#include <variant>

#include "imgui.h"

#include "genesis/grid.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"
#include "visual_types.hpp"

namespace genesis {
namespace {

void cellDetails(const VisualMap& map, int32_t cell) {
    const World* world = map.generatedWorld();
    ImGui::Text("клетка (%d, %d)", cellX(cell, map.width), cellY(cell, map.width));
    ImGui::Text("высота %.3f", map.elevation[cell]);
    if (map.hasBiomes()) {
        ImGui::Text("Биом: %s", kBiomeNames[static_cast<std::size_t>(map.biomeAt(cell))]);
    }
    if (map.isWater(cell)) {
        ImGui::Text("Глубина %.3f", map.waterDepthAt(cell));
        return;
    }
    if (!world) {
        return;
    }
    if (world->hydro.isRiver(cell)) {
        ImGui::Text("Река, поток %.1f", world->hydro.flow[cell]);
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
        ImGui::TextWrapped("Рядом пресная вода. На ровном берегу с малым перепадом высот почва переувлажнена.");
        break;
    case GroundRule::Beach:
        ImGui::TextWrapped("Пляж сформировался на низком пологом берегу моря.");
        break;
    case GroundRule::Desert:
        ImGui::TextWrapped("Почве не хватает влаги.");
        break;
    case GroundRule::Forest:
        ImGui::TextWrapped("Для леса достаточно тепла, осадков и влаги в почве.");
        break;
    case GroundRule::Hills:
        ImGui::TextWrapped("В окрестности заметный перепад высот.");
        break;
    case GroundRule::Grassland:
        ImGui::TextWrapped("Здесь растёт трава. Условия для других биомов не выполнены.");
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
    if (world->hydro.isRiver(selectedCell)) {
        const auto& event = world->log.events()[world->log.riverEventAt(selectedCell)];
        const auto& river = std::get<RiverFormed>(event.data);
        if (river.sourceThreshold > 0.0) {
            const double rain = world->atmosphere.precipitation[selectedCell];
            ImGui::TextWrapped("Исток. С соседних клеток стекло %.2f, здесь выпало %.2f. "
                               "Для начала русла при таком спуске нужно %.2f.",
                               river.flow - rain, rain, river.sourceThreshold);
        } else {
            ImGui::TextWrapped("%s", event.because.size() > 1
                ? "Здесь сливаются притоки." : "Русло начинается выше по течению.");
        }
    } else if (source >= 0) {
        const char* kind = world->hydro.isRiver(source) ? "река" : "озеро";
        ImGui::TextWrapped("Берег увлажняет %s у клетки (%d, %d).", kind,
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
