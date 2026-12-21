#include "ui/sidebar.hpp"

#include <algorithm>

#include "imgui.h"

#include "genesis/grid.hpp"
#include "genesis/world.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

const char* resourceName(Resource resource) {
    switch (resource) {
    case Resource::Timber: return "Древесина";
    case Resource::Grain: return "Зерно";
    case Resource::Stone: return "Камень";
    case Resource::Iron: return "Железная руда";
    case Resource::None: return "—";
    }
    return "—";
}

void riverDetails(const VisualMap& map, int32_t cell, GridOrigin origin) {
    int32_t next;
    if (const auto* world = map.generatedWorld()) {
        const auto& hydro = world->hydro;
        if (!hydro.isRiver(cell)) { return; }
        ImGui::Text("Сток реки %.2f", hydro.flow[cell]);
        if (hydro.isInlandSink(cell)) {
            ImGui::TextUnformatted("Река уходит в грунт");
            return;
        }
        next = hydro.downstream[cell];
        if (next >= 0) {
            // У устья сравниваем с поверхностью воды, а не с высотой дна.
            const float downstream = map.isWater(next) ? *map.level : map.elevation[next];
            const double drop = double(map.elevation[cell]) - downstream;
            ImGui::Text(drop < 1e-8 ? "Падение %.3g" : "Падение %.8f", drop);
        }
    } else {
        const auto segment = std::ranges::find(map.rivers, cell, &RiverSegment::from);
        if (segment == map.rivers.end()) { return; }
        ImGui::Text("Ширина реки %.2f", segment->width);
        next = segment->to;
    }
    if (next < 0) {
        ImGui::TextUnformatted("Река уходит за край карты");
    } else {
        ImGui::TextWrapped("Течение к клетке (%d, %d)", origin.x + cellX(next, map.width),
                           origin.y + cellY(next, map.width));
    }
}

void supplyDetails(const World& world, Resource resource, SupplyRoute route) {
    const auto* name = resourceName(resource);
    if (route.deposit < 0) {
        ImGui::TextWrapped("%s — нет дороги", name);
        return;
    }
    const int cell = route.via >= 0 ? route.via : route.deposit;
    const auto* source = route.via >= 0 ? "деревни" : resource == Resource::Stone ? "карьера" : "рудника";
    ImGui::TextWrapped("%s из %s (%d, %d)", name, source,
                       world.origin.x + cellX(cell, world.size.width),
                       world.origin.y + cellY(cell, world.size.width));
}

void settlementDetails(const World& world, int32_t cell) {
    for (const auto& site : world.settlements) {
        if (std::ranges::find(site.cells, cell) == site.cells.end()) { continue; }
        const auto x = world.origin.x + cellX(site.center, world.size.width);
        const auto y = world.origin.y + cellY(site.center, world.size.width);
        constexpr float cellHectares = kCellSizeMeters * kCellSizeMeters / 10000.f;
        ImGui::TextWrapped("Деревня (%d, %d) · %.2f га", x, y, site.cells.size() * cellHectares);
        ImGui::Text("До поля %d м · до леса %d м", site.fieldSteps * kCellSizeMeters,
                    site.timberSteps * kCellSizeMeters);
        if (const auto it = world.supplies.find(site.center); it != world.supplies.end()) {
            supplyDetails(world, Resource::Stone, it->second.stone);
            supplyDetails(world, Resource::Iron, it->second.iron);
        }
        break;
    }
    for (const auto& road : world.roads) {
        if (std::ranges::find(road.cells, cell) == road.cells.end()) { continue; }
        const auto* crossing = world.hydro.isRiver(cell) ? "Мост" : "Дорога";
        const auto* route = road.destination == Resource::Iron ? "к железной руде"
                          : road.destination == Resource::Stone ? "к камню" : "между поселениями";
        ImGui::Text("%s %s", crossing, route);
        break;
    }
}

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
        biomeLabel(world->biomeAt(cell));
        surfaceLabels(world->hasSnow(cell), world->hasIce(cell));
        ImGui::Text("Ресурс  %s", resourceName(world->resourceAt(cell)));
        settlementDetails(*world, cell);
        const auto climate = world->climateAt(cell);
        if (world->terrain.seasonalOffset != 0.f) {
            ImGui::Text("При генерации %+.1f °C", world->generationClimateAt(cell).temperature);
            ImGui::Text("Температура сейчас %+.1f °C", climate.temperature);
        } else {
            ImGui::Text("Температура %+.1f °C", climate.temperature);
        }
        ImGui::Text("Влажность %.1f %%", climate.humidity * 100.f);
    }
    const bool river = world && world->hydro.isRiver(cell);
    ImGui::Text("Высота %.*f", river ? 8 : 3, map.elevation[cell]);
    if (map.isWater(cell)) {
        if (world) {
            ImGui::Text("Глубина %.3f", map.waterDepthAt(cell));
        } else {
            ImGui::Text("%s · глубина %.3f", map.isSea(cell) ? "Море" : "Озеро", map.waterDepthAt(cell));
        }
    }
    riverDetails(map, cell, origin);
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
    if (world && world->isWater(selectedCell)) {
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
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 24.f * ImGui::GetFontSize());
        cellDetails(map, hoveredCell);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

} // namespace genesis
