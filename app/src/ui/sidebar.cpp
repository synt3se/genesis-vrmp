#include "ui/sidebar.hpp"

#include "imgui.h"

#include "genesis/terrain_splines.hpp"
#include "map_display.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

// Ширина в высотах шрифта, чтобы панель масштабировалась вместе с DPI
constexpr float kSidebarWidthInFonts = 20.0f;
constexpr float kSidebarMinWidthInFonts = 14.0f;
constexpr float kSidebarMaxWidthShare = 0.4f;

void grayscaleLegend(const char* low, const char* high, std::optional<float> mark = {}) {
    const float width = ImGui::GetContentRegionAvail().x;
    if (width <= 0.0f) {
        return;
    }
    ImGui::Dummy(ImVec2(width, ImGui::GetTextLineHeight()));
    const ImVec2 left = ImGui::GetItemRectMin();
    const ImVec2 right = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilledMultiColor(left, right, IM_COL32_BLACK, IM_COL32_WHITE,
                                  IM_COL32_WHITE, IM_COL32_BLACK);
    if (mark) {
        const float x = left.x + (right.x - left.x) * mark.value();
        draw->AddLine(ImVec2(x, left.y), ImVec2(x, right.y), IM_COL32(255, 195, 70, 255), 2.0f);
    }
    ImGui::TextUnformatted(low);
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(right.x - ImGui::CalcTextSize(high).x, ImGui::GetCursorScreenPos().y));
    ImGui::TextUnformatted(high);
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

void endSidebar() {
    ImGui::End();
}

bool viewSection(MapDisplay& display, const TerrainSplines* splines) {
    ImGui::Checkbox("3D", &display.threeD);
    if (display.threeD) {
        ImGui::SameLine();
        ImGui::Checkbox("Сетка", &display.wireframe);
    }
    int layer = static_cast<int>(display.layer);
    const char* layers[] = {
        "Рельеф и вода", "Высоты", "Водоёмы",
        "Континентальность (C)", "Эрозия (E)", "Пики и долины (P&V)"
    };
    // В снимке v2 нет полей шума.
    const int count = splines ? IM_ARRAYSIZE(layers) : static_cast<int>(MapLayer::Continentalness);
    ImGui::SetNextItemWidth(-1);
    bool changed = ImGui::Combo("##layer", &layer, layers, count);
    display.layer = static_cast<MapLayer>(layer);
    if (display.layer == MapLayer::Continentalness && splines) {
        const float coast = splines->coastContinentalness();
        grayscaleLegend("-1  океан", "материк  +1", (coast + 1.0f) * 0.5f);
        ImGui::Text("Берег при C = %.3f", coast);
    } else if (display.layer == MapLayer::Erosion) {
        grayscaleLegend("-1  слабая", "сильная  +1");
    } else if (display.layer == MapLayer::PeaksValleys) {
        grayscaleLegend("-1  долина", "пик  +1");
    }
    if (display.threeD || display.layer == MapLayer::Terrain) {
        ImGui::PushItemWidth(-ImGui::CalcTextSize("масштаб Z   ").x);
        changed |= ImGui::SliderFloat("масштаб Z", &display.style.reliefExaggeration,
                                     0.0f, 80.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (display.layer == MapLayer::Terrain) {
            changed |= ImGui::SliderFloat("свет", &display.style.ambient, 0.0f, 1.0f, "%.2f",
                                         ImGuiSliderFlags_AlwaysClamp);
        }
        ImGui::PopItemWidth();
    }
    if (display.threeD) {
        ImGui::TextDisabled("ЛКМ: поворот, ПКМ: сдвиг");
    } else {
        ImGui::TextDisabled("ПКМ: сдвиг");
    }
    ImGui::TextDisabled("Колесо: зум, Home: центр");
    return changed;
}

void snapshotInfo(const VisualMap& map) {
    ImGui::TextUnformatted("Снимок карты");
    ImGui::Text("Seed %llu  |  %d x %d", static_cast<unsigned long long>(map.seed),
                map.width, map.height);
}

void showMapError(const std::string& message) {
    ImGui::TextWrapped("%s", message.c_str());
}

void waterLegend() {
    if (!ImGui::CollapsingHeader("Вода на карте", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    ImGui::TextUnformatted("Синим — море, бирюзовым — озёра.");
    ImGui::TextUnformatted("Чем темнее вода, тем глубже.");
}

void elevationLegend(std::optional<float> level) {
    if (!ImGui::CollapsingHeader("Шкала высоты", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    grayscaleLegend("0", "1", level);
    if (level) {
        ImGui::Text("Уровень моря %.3f", *level);
    } else {
        ImGui::TextUnformatted("На карте нет воды");
    }
}

} // namespace genesis
