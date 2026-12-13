#include "ui/sidebar.hpp"

#include <algorithm>
#include <cstddef>
#include <string>

#include "imgui.h"

#include "genesis/grid.hpp"
#include "genesis/visual_map.hpp"
#include "visual_types.hpp"

namespace genesis {

namespace {

constexpr int32_t kMinMapSize = 32;
constexpr int32_t kMaxMapSize = 256;
constexpr double kMinWaterFraction = 0.0;
constexpr double kMaxWaterFraction = 1.0;

// Ширина в высотах шрифта, чтобы панель масштабировалась вместе с DPI
constexpr float kSidebarWidthInFonts = 20.0f;
constexpr float kSidebarMinWidthInFonts = 14.0f;
constexpr float kSidebarMaxWidthShare = 0.4f;

int cityNumber(const VisualMap& map, int32_t cell) {
    const auto it = std::find(map.cities.begin(), map.cities.end(), cell);
    return it == map.cities.end() ? 0 : static_cast<int>(it - map.cities.begin()) + 1;
}

void cellDetails(const VisualMap& map, int32_t cell) {
    const World& world = map.terrain;
    if (const int number = cityNumber(map, cell)) {
        ImGui::Text("Поселение %d", number);
    }
    const auto index = static_cast<std::size_t>(cell);
    if (map.resource.size() == world.elevation.size()) {
        const auto kind = static_cast<std::size_t>(map.resource[index]);
        ImGui::Text("Ресурс: %s", kResourceNames[kind]);
    }
    const int32_t width = world.spec.width;
    ImGui::Text("клетка (%d, %d)", cellX(cell, width), cellY(cell, width));
    ImGui::Text("высота %.3f", world.elevation[index]);
    if (world.biome.size() == world.elevation.size()) {
        ImGui::Text("Биом: %s", kBiomeNames[static_cast<std::size_t>(world.biome[index])]);
    }
}

} // namespace

bool beginSidebar() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float fontSize = ImGui::GetFontSize();
    const float height = viewport->WorkSize.y;
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(ImVec2(fontSize * kSidebarWidthInFonts, height), ImGuiCond_FirstUseEver);
    // Высота всегда во всё окно, ширину пользователь меняет за правый край
    ImGui::SetNextWindowSizeConstraints(ImVec2(fontSize * kSidebarMinWidthInFonts, height),
                                        ImVec2(viewport->WorkSize.x * kSidebarMaxWidthShare, height));
    return ImGui::Begin("Sidebar", nullptr,
                        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);
}

float sidebarWidthInPixels() {
    return ImGui::GetWindowWidth() * ImGui::GetIO().DisplayFramebufferScale.x;
}

float endSidebar() {
    const float width = sidebarWidthInPixels();
    ImGui::End();
    return width;
}

bool generationSection(uint64_t& seed, WorldSpec& spec) {
    if (!ImGui::CollapsingHeader("Генерация", ImGuiTreeNodeFlags_DefaultOpen)) {
        return false;
    }
    bool changed = false;
    const uint64_t seedStep = 1;
    changed |= ImGui::InputScalar("seed", ImGuiDataType_U64, &seed, &seedStep);
    constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
    changed |= ImGui::SliderScalar("ширина", ImGuiDataType_S32, &spec.width, &kMinMapSize, &kMaxMapSize,
                                   nullptr, clamp);
    changed |= ImGui::SliderScalar("высота", ImGuiDataType_S32, &spec.height, &kMinMapSize, &kMaxMapSize,
                                   nullptr, clamp);
    changed |= ImGui::SliderScalar("доля воды", ImGuiDataType_Double, &spec.waterFraction, &kMinWaterFraction,
                                   &kMaxWaterFraction, "%.2f", clamp);
    ImGui::SetItemTooltip("Вода займёт не более %.0f%% карты. Клетки одной высоты затапливаются вместе.",
                          100.0 * spec.waterFraction);
    ImGui::TextDisabled("Пробел: следующий seed");
    return changed;
}

bool viewSection(MapDisplay& display, const VisualMap& map, bool hasDecor) {
    if (!ImGui::CollapsingHeader("Вид", ImGuiTreeNodeFlags_DefaultOpen)) {
        return false;
    }
    const MapLayer previousLayer = display.layer;
    if (ImGui::RadioButton("Карта", display.layer == MapLayer::Terrain)) {
        display.layer = MapLayer::Terrain;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Высоты", display.layer == MapLayer::Elevation)) {
        display.layer = MapLayer::Elevation;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Вода", display.layer == MapLayer::Water)) {
        display.layer = MapLayer::Water;
    }
    if (!map.resource.empty() && ImGui::RadioButton("Ресурсы", display.layer == MapLayer::Resources)) {
        display.layer = MapLayer::Resources;
    }
    bool changed = backgroundLayer(display.layer) != backgroundLayer(previousLayer);
    if (display.layer == MapLayer::Water && !map.rivers.empty()) {
        changed |= ImGui::Checkbox("Направление течения", &display.flowArrows);
    }
    if (display.layer == MapLayer::Terrain) {
        const float labelWidth = ImGui::CalcTextSize("рассеянный свет").x + ImGui::GetStyle().ItemInnerSpacing.x;
        ImGui::PushItemWidth(-labelWidth);
        changed |= ImGui::SliderFloat("рельеф", &display.style.reliefExaggeration, 0.0f, 80.0f, "%.0f");
        changed |= ImGui::SliderFloat("рассеянный свет", &display.style.ambient, 0.0f, 1.0f, "%.2f");
        ImGui::PopItemWidth();
        if (hasDecor) {
            ImGui::Checkbox("Декор", &display.showDecor);
        }
    }
    ImGui::TextDisabled("ПКМ: сдвиг, колесо: зум, Home: по центру");
    return changed;
}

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
    const auto& road = map.roads[roadNumber - 1];
    // Снимок хранит клетки концов. Связь с поселением показываем только при совпадении клетки.
    const int start = cityNumber(map, road.front());
    const int end = cityNumber(map, road.back());
    if (start && end) {
        ImGui::Text("Поселения %d и %d", start, end);
    } else {
        const int w = map.terrain.spec.width;
        ImGui::Text("(%d, %d) - (%d, %d)", cellX(road.front(), w), cellY(road.front(), w),
                    cellX(road.back(), w), cellY(road.back(), w));
    }
    ImGui::Text("Клеток в пути: %zu", road.size());
}

void snapshotInfo(const World& world) {
    ImGui::TextUnformatted("Снимок карты");
    ImGui::Text("Seed %llu  |  %d x %d", static_cast<unsigned long long>(world.seed),
                world.spec.width, world.spec.height);
}

void waterLegend(std::size_t riverSegments, bool isSnapshot) {
    if (!ImGui::CollapsingHeader("Вода на карте", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    ImGui::TextUnformatted("Синим — море, бирюзовым — озёра.");
    ImGui::TextUnformatted("Чем темнее вода, тем глубже.");
    if (isSnapshot) {
        ImGui::TextUnformatted("Голубые линии — реки.");
        ImGui::Text("Речных отрезков: %zu", riverSegments);
    } else {
        ImGui::TextWrapped("В этой карте нет данных о руслах.");
    }
}

void elevationLegend(float seaLevel) {
    if (!ImGui::CollapsingHeader("Шкала высоты", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    const float width = ImGui::GetContentRegionAvail().x;
    if (width <= 0.0f) {
        return;
    }
    ImGui::Dummy(ImVec2(width, ImGui::GetTextLineHeight()));
    const ImVec2 left = ImGui::GetItemRectMin();
    const ImVec2 right = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilledMultiColor(left, right, IM_COL32_BLACK, IM_COL32_WHITE, IM_COL32_WHITE, IM_COL32_BLACK);
    const float seaX = left.x + (right.x - left.x) * seaLevel;
    draw->AddLine(ImVec2(seaX, left.y), ImVec2(seaX, right.y), IM_COL32(255, 195, 70, 255), 2.0f);
    ImGui::TextUnformatted("0");
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(right.x - ImGui::CalcTextSize("1").x, ImGui::GetCursorScreenPos().y));
    ImGui::TextUnformatted("1");
    ImGui::Text("Уровень моря %.3f", seaLevel);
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
