#include "ui/sidebar.hpp"

#include <cstddef>

#include "imgui.h"

#include "genesis/grid.hpp"
#include "visual_types.hpp"

namespace genesis {

namespace {

constexpr int32_t kMinMapSize = 32;
constexpr int32_t kMaxMapSize = 256;
constexpr double kMinWaterFraction = 0.05;
constexpr double kMaxWaterFraction = 0.95;

// Ширина в высотах шрифта, чтобы панель масштабировалась вместе с DPI
constexpr float kSidebarWidthInFonts = 20.0f;
constexpr float kSidebarMinWidthInFonts = 14.0f;
constexpr float kSidebarMaxWidthShare = 0.4f;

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

float endSidebar() {
    const float width = ImGui::GetWindowWidth() * ImGui::GetIO().DisplayFramebufferScale.x;
    // End вызывается всегда, даже если Begin вернул false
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
    changed |= ImGui::SliderScalar("ширина", ImGuiDataType_S32, &spec.width, &kMinMapSize, &kMaxMapSize);
    changed |= ImGui::SliderScalar("высота", ImGuiDataType_S32, &spec.height, &kMinMapSize, &kMaxMapSize);
    changed |= ImGui::SliderScalar("доля воды", ImGuiDataType_Double, &spec.waterFraction, &kMinWaterFraction,
                                   &kMaxWaterFraction, "%.2f");
    ImGui::TextDisabled("Пробел: следующий seed");
    return changed;
}

bool viewSection(MapDisplay& display, bool& showDemo) {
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
    bool changed = display.layer != previousLayer;
    if (display.layer == MapLayer::Terrain) {
        changed |= ImGui::SliderFloat("рельеф", &display.style.reliefExaggeration, 0.0f, 80.0f, "%.0f");
        changed |= ImGui::SliderFloat("рассеянный свет", &display.style.ambient, 0.0f, 1.0f, "%.2f");
    }
    ImGui::Checkbox("демо ImGui", &showDemo);
    ImGui::TextDisabled("ПКМ: сдвиг, колесо: зум, Home: по центру");
    if (showDemo) {
        ImGui::ShowDemoWindow(&showDemo);
    }
    return changed;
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

void inspectorSection(const World& world, int32_t selectedCell) {
    if (!ImGui::CollapsingHeader("Инспектор", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    if (selectedCell < 0) {
        ImGui::TextDisabled("Выбери клетку левой кнопкой");
        return;
    }
    const int32_t w = world.spec.width;
    const float elevation = world.elevation[static_cast<size_t>(selectedCell)];
    ImGui::Text("клетка (%d, %d)", cellX(selectedCell, w), cellY(selectedCell, w));
    ImGui::Text("высота %.3f", elevation);
    if (world.biome.size() == world.elevation.size()) {
        const Biome biome = world.biome[selectedCell];
        ImGui::Text("Биом: %s", kBiomeNames[static_cast<std::size_t>(biome)]);
    }
}

} // namespace genesis
