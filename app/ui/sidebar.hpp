#pragma once

#include <cstddef>
#include <cstdint>

#include "genesis/world.hpp"
#include "map_display.hpp"

namespace genesis {

    struct VisualMap;

    // Панель слева на всю высоту окна. Секции рисуются между begin и end, только если begin вернул true.
    // Ширина панели нужна камере до обработки ввода мини-карты в этом же кадре.
    bool beginSidebar();
    float sidebarWidthInPixels();
    float endSidebar();

    // Секции возвращают true, если пользователь изменил данные
    bool generationSection(uint64_t& seed, WorldSpec& spec);
    bool viewSection(MapDisplay& display, bool& showDemo, bool hasRivers, bool hasResources);
    void snapshotInfo(const World& world);
    void transportSection(const VisualMap& map, int& roadNumber);
    void waterLegend(std::size_t riverSegments, bool isSnapshot);
    void elevationLegend(float seaLevel);
    void inspectorSection(const VisualMap& map, int32_t selectedCell);
    void cellTooltip(const VisualMap& map, int32_t hoveredCell);

} // namespace genesis
