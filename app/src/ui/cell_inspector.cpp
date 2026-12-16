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

const char* resourceName(Resource kind) {
    return kResourceNames[static_cast<std::size_t>(kind)];
}

void explainSettlement(const World& world, int number) {
    const auto& village = world.settlements[number - 1];
    const auto& event = world.log.events()[village.event];
    const auto& reason = std::get<SettlementFounded>(event.data);
    ImGui::Text("Оценка места %.2f из 1", reason.score);
    ImGui::TextWrapped("Вода %.2f, ресурсы %.2f, земля %.2f, переправа %.2f.",
                       reason.water, reason.resources, reason.land, reason.crossing);
    ImGui::Text("Промысел: %s", resourceName(village.specialty));
    for (std::size_t i = 1; i < village.stock.size(); ++i) {
        if (village.stock[i]) {
            ImGui::Text("%s: %d уч.", kResourceNames[i], village.stock[i]);
        }
    }
    if (village.demand == Resource::None) {
        ImGui::TextWrapped("Нет потребности в поставках.");
    }
    for (const auto& trade : world.trades) {
        if (trade.buyer == number - 1) {
            ImGui::Text("Спрос: %s", resourceName(trade.goods));
            if (trade.supplier < 0) {
                ImGui::TextWrapped("Нет доступного поставщика.");
            } else {
                ImGui::Text("Поставщик: %s", world.settlements[trade.supplier].name.c_str());
            }
        }
    }
}

void explainRoad(const World& world, const RoadPath& road) {
    const auto& cause = std::get<RoadBuilt>(world.log.events()[road.event].data);
    const auto& seller = world.settlements[cause.to];
    const auto& buyer = world.settlements[cause.from];
    const auto goods = static_cast<std::size_t>(cause.goods);
    ImGui::TextWrapped("Дорога нужна для поставки ресурса «%s».", resourceName(cause.goods));
    ImGui::Text("Поставщик: %s (%d уч.)", seller.name.c_str(), seller.stock[goods]);
    ImGui::Text("Покупатель: %s (%d уч.)", buyer.name.c_str(), buyer.stock[goods]);
    ImGui::Text("Стоимость прокладки %.1f", cause.cost);
}

void cellDetails(const VisualMap& map, int32_t cell) {
    const World* world = map.generatedWorld();
    if (const int number = cityNumber(map, cell)) {
        if (world) {
            ImGui::Text("%s · №%d", world->settlements[number - 1].name.c_str(), number);
        } else {
            ImGui::Text("Поселение %d", number);
        }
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

void transportSection(const VisualMap& map, int& roadNumber, int32_t requested) {
    if (!requested && map.roads.empty() && map.cities.empty()) { return; }
    if (!ImGui::CollapsingHeader("Пути и поселения", ImGuiTreeNodeFlags_DefaultOpen)) { return; }
    ImGui::Text("Поселений: %zu   Дорог: %zu", map.cities.size(), map.roads.size());
    if (static_cast<int32_t>(map.cities.size()) < requested) {
        ImGui::TextWrapped("Из %d запрошенных поселений удалось разместить %zu.", requested,
                           map.cities.size());
    }
    if (const auto* world = map.generatedWorld()) {
        const auto count = std::count_if(world->trades.begin(), world->trades.end(),
                                         [](const Trade& trade) { return trade.supplier >= 0; });
        if (world->trades.empty()) {
            ImGui::TextWrapped("Спроса на поставки нет.");
        } else {
            ImGui::Text("Поставок: %zu из %zu", static_cast<std::size_t>(count), world->trades.size());
        }
    }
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
    const auto& path = map.roads[roadNumber - 1];
    if (const auto* world = map.generatedWorld()) {
        explainRoad(*world, path);
        return;
    }
    const auto& road = path.cells;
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
    if (const int number = cityNumber(map, selectedCell)) {
        explainSettlement(*world, number);
    } else {
        // По общей трассе могут идти несколько поставок. Детали каждой дороги доступны в списке выше.
        for (std::size_t i = 0; i < world->roads.size(); ++i) {
            const auto& road = world->roads[i];
            if (std::find(road.cells.begin(), road.cells.end(), selectedCell) == road.cells.end()) {
                continue;
            }
            const auto& cause = std::get<RoadBuilt>(world->log.events()[road.event].data);
            ImGui::TextWrapped("№%zu  %s → %s · %s", i + 1, world->settlements[cause.to].name.c_str(),
                               world->settlements[cause.from].name.c_str(), resourceName(cause.goods));
        }
    }
    if (world->patch[selectedCell] >= 0) {
        ImGui::Text("Промысловый участок №%d", world->patch[selectedCell]);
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
