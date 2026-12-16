#include "ui/sidebar.hpp"

#include "imgui.h"

#include "map_display.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

// Ширина в высотах шрифта, чтобы панель масштабировалась вместе с DPI
constexpr float kSidebarWidthInFonts = 20.0f;
constexpr float kSidebarMinWidthInFonts = 14.0f;
constexpr float kSidebarMaxWidthShare = 0.4f;

void layerSelector(MapLayer& layer, const VisualMap& map) {
    struct Choice {
        MapLayer value = MapLayer::Terrain;
        const char* name = "";
        bool available = true;
    };
    // У снимка сохранена только поверхность. Климат и основание под снегом есть у генератора.
    const bool generated = map.generatedWorld() != nullptr;
    const Choice choices[] = {
        {MapLayer::Terrain, "Карта"}, {MapLayer::Elevation, "Высоты"}, {MapLayer::Water, "Вода"},
        {MapLayer::Resources, "Ресурсы", !map.resource.empty()},
        {MapLayer::Ground, "Земля без снега", generated}, {MapLayer::Temperature, "Температура", generated},
        {MapLayer::Moisture, "Влажность", generated}, {MapLayer::Relief, "Равнины и склоны", generated}
    };
    const char* current = "";
    for (const auto& choice : choices) {
        if (layer == choice.value) {
            current = choice.name;
        }
    }
    ImGui::SetNextItemWidth(-1.0f);
    if (!ImGui::BeginCombo("##layer", current)) {
        return;
    }
    for (const auto& [value, name, available] : choices) {
        if (!available) { continue; }
        if (ImGui::Selectable(name, value == layer)) {
            layer = value;
        }
        if (layer == value) {
            ImGui::SetItemDefaultFocus();
        }
    }
    ImGui::EndCombo();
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

bool viewSection(MapDisplay& display, const VisualMap& map, bool hasDecor) {
    if (!ImGui::CollapsingHeader("Вид", ImGuiTreeNodeFlags_DefaultOpen)) {
        return false;
    }
    const MapLayer previousLayer = display.layer;
    layerSelector(display.layer, map);
    if (display.layer == MapLayer::Temperature) {
        ImGui::TextWrapped("Голубой: мороз. Оранжевый: тепло.");
    } else if (display.layer == MapLayer::Moisture) {
        ImGui::TextWrapped("От песочного к зелёному влажность растёт.");
    } else if (display.layer == MapLayer::Relief) {
        ImGui::TextWrapped("Зелёный: равнины. Охра: холмы. Коричневый: крутые склоны.");
    }
    bool changed = backgroundLayer(display.layer) != backgroundLayer(previousLayer);
    if (display.layer == MapLayer::Water && !map.rivers.empty()) {
        changed |= ImGui::Checkbox("Направление течения", &display.flowArrows);
    }
    if (display.layer == MapLayer::Terrain || display.layer == MapLayer::Ground) {
        const float labelWidth = ImGui::CalcTextSize("рассеянный свет").x
                               + ImGui::GetStyle().ItemInnerSpacing.x;
        ImGui::PushItemWidth(-labelWidth);
        changed |= ImGui::SliderFloat("рельеф", &display.style.reliefExaggeration, 0.0f, 80.0f, "%.0f");
        changed |= ImGui::SliderFloat("рассеянный свет", &display.style.ambient, 0.0f, 1.0f, "%.2f");
        ImGui::PopItemWidth();
        if (hasDecor && display.layer == MapLayer::Terrain) {
            ImGui::Checkbox("Декор", &display.showDecor);
        }
    }
    ImGui::TextDisabled("ПКМ: сдвиг, колесо: зум, Home: центр");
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

void elevationLegend(std::optional<float> level) {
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
    draw->AddRectFilledMultiColor(left, right, IM_COL32_BLACK, IM_COL32_WHITE,
                                  IM_COL32_WHITE, IM_COL32_BLACK);
    if (level) {
        const float seaX = left.x + (right.x - left.x) * level.value();
        draw->AddLine(ImVec2(seaX, left.y), ImVec2(seaX, right.y), IM_COL32(255, 195, 70, 255), 2.0f);
    }
    ImGui::TextUnformatted("0");
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(right.x - ImGui::CalcTextSize("1").x, ImGui::GetCursorScreenPos().y));
    ImGui::TextUnformatted("1");
    if (level) {
        ImGui::Text("Уровень моря %.3f", *level);
    } else {
        ImGui::TextUnformatted("На карте нет воды");
    }
}

} // namespace genesis
