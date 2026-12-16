#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace genesis {

struct MapDisplay;
struct VisualMap;
struct GenerationRequest;

// Панель слева на всю высоту окна. Секции рисуются между begin и end, только если begin вернул true.
// Ширина панели нужна камере до обработки ввода мини-карты в этом же кадре.
bool beginSidebar();
float sidebarWidthInPixels();
void endSidebar();

// true требует пересчета мира или фонового изображения соответственно.
bool generationSection(GenerationRequest& request);
bool viewSection(MapDisplay& display, const VisualMap& map, bool hasDecor);
void snapshotInfo(const VisualMap& map);
void showMapError(const std::string& message);
void transportSection(const VisualMap& map, int& roadNumber, int32_t requested);
void waterLegend(std::size_t riverSegments);
void elevationLegend(std::optional<float> level);
void inspectorSection(const VisualMap& map, int32_t selectedCell);
void cellTooltip(const VisualMap& map, int32_t hoveredCell);

} // namespace genesis
