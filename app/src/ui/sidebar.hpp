#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "genesis/climate.hpp"

namespace genesis {

struct MapDisplay;
struct VisualMap;
struct GenerationRequest;
struct TerrainSplines;

struct GenerationActions {
    bool changed = false;
    bool repeatSeed = false;
    bool openSplines = false;
};

// Панель слева на всю высоту окна. Секции рисуются между begin и end, только если begin вернул true.
// Ширина панели нужна камере до обработки ввода мини-карты в этом же кадре.
bool beginSidebar();
float sidebarWidthInPixels();
void endSidebar();

GenerationActions generationSection(GenerationRequest& request, std::optional<float>& pendingDensity);
void viewSection(MapDisplay& display, const TerrainSplines* splines);
void snapshotInfo(const VisualMap& map);
void showMapError(const std::string& message);
void biomeLabel(Biome biome);
void surfaceLabels(bool snow, bool ice);
void waterLegend(bool generated);
void elevationLegend(std::optional<float> level);
void inspectorSection(const VisualMap& map, int32_t selectedCell);
void cellTooltip(const VisualMap& map, int32_t hoveredCell);

} // namespace genesis
