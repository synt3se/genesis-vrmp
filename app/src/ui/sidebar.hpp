#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace genesis {

struct MapDisplay;
struct VisualMap;
struct GenerationRequest;
struct TerrainSplines;
class Redraw;

// Панель слева на всю высоту окна. Секции рисуются между begin и end, только если begin вернул true.
// Ширина панели нужна камере до обработки ввода мини-карты в этом же кадре.
bool beginSidebar();
float sidebarWidthInPixels();
void endSidebar();

// true требует пересчета мира или фонового изображения соответственно.
bool generationSection(GenerationRequest& request, bool& openSplines, Redraw& redraw);
bool viewSection(MapDisplay& display, const TerrainSplines* splines);
void snapshotInfo(const VisualMap& map);
void showMapError(const std::string& message);
void waterLegend();
void elevationLegend(std::optional<float> level);
void inspectorSection(const VisualMap& map, int32_t selectedCell);
void cellTooltip(const VisualMap& map, int32_t hoveredCell);

} // namespace genesis
