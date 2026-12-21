#include "ui/sidebar.hpp"

#include "imgui.h"

#include "cartography/map_image.hpp"
#include "genesis/terrain_splines.hpp"
#include "visual_map.hpp"

namespace genesis {
namespace {

// Ширина в высотах шрифта, чтобы панель масштабировалась вместе с DPI
constexpr float kSidebarWidthInFonts = 20.0f;
constexpr float kSidebarMinWidthInFonts = 14.0f;
constexpr float kSidebarMaxWidthShare = 0.4f;

ImU32 uiColor(Pixel color) {
    return IM_COL32(color[0], color[1], color[2], color[3]);
}

const char* biomeName(Biome biome) {
    switch (biome) {
    case Biome::Sea: return "Море";
    case Biome::Lake: return "Озеро";
    case Biome::Meadow: return "Луг";
    case Biome::Forest: return "Лес";
    case Biome::Beach: return "Пляж";
    case Biome::Swamp: return "Болото";
    case Biome::Desert: return "Пустыня";
    case Biome::Taiga: return "Тайга";
    case Biome::Mountain: return "Горы";
    }
    return "";
}

void colorLabel(Pixel color, const char* text) {
    const float side = ImGui::GetTextLineHeight();
    ImGui::Dummy({side, side});
    ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                              uiColor(color), 2.f);
    ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
    ImGui::TextUnformatted(text);
}

void biomeLegend() {
    if (!ImGui::CollapsingHeader("Биомы")) { return; }
    const int columns = ImGui::GetContentRegionAvail().x >= 16.f * ImGui::GetFontSize() ? 3 : 2;
    if (ImGui::BeginTable("##biomes", columns, ImGuiTableFlags_SizingStretchSame)) {
        for (auto biome : {Biome::Sea, Biome::Lake, Biome::Beach, Biome::Swamp, Biome::Meadow,
                           Biome::Forest, Biome::Desert, Biome::Taiga, Biome::Mountain}) {
            if (ImGui::TableNextColumn()) { biomeLabel(biome); }
        }
        ImGui::EndTable();
    }
    ImGui::Separator();
    surfaceLabels(true, true);
}

void legendLabels(float width, const char* low, const char* high, const char* center = nullptr) {
    const float left = ImGui::GetCursorPosX();
    ImGui::TextUnformatted(low);
    if (center) {
        ImGui::SameLine(left + (width - ImGui::CalcTextSize(center).x) * .5f);
        ImGui::TextUnformatted(center);
    }
    ImGui::SameLine(left + width - ImGui::CalcTextSize(high).x);
    ImGui::TextUnformatted(high);
}

void heatmapLegend(MapMode mode) {
    const float width = ImGui::GetContentRegionAvail().x;
    if (width <= 0.f) { return; }
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float height = ImGui::GetTextLineHeight();
    ImGui::Dummy(ImVec2(width, height));
    auto* draw = ImGui::GetWindowDrawList();
    constexpr int steps = 60;
    ImU32 previous = uiColor(heatmapColor(mode, 0.f));
    float left = start.x;
    for (int i = 1; i <= steps; ++i) {
        const float fraction = static_cast<float>(i) / steps;
        const float right = start.x + width * fraction;
        const ImU32 color = uiColor(heatmapColor(mode, fraction));
        draw->AddRectFilledMultiColor({left, start.y}, {right, start.y + height},
                                       previous, color, color, previous);
        left = right;
        previous = color;
    }
    if (mode == MapMode::Temperature) {
        legendLabels(width, "−20 °C", "+40 °C", "+10 °C");
    } else {
        legendLabels(width, "0 %", "100 %", "50 %");
    }
}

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
    legendLabels(width, low, high);
}

void layerControls(MapDisplay& display, const TerrainSplines* splines) {
    int layer = static_cast<int>(display.layer);
    const char* layers[] = {
        splines ? "Биомы и рельеф" : "Рельеф и вода", "Высоты", "Водоёмы",
        "Континентальность (C)", "Эрозия (E)", "Пики и долины (P&V)"
    };
    // В снимке v2 нет полей шума.
    const int count = splines ? IM_ARRAYSIZE(layers) : static_cast<int>(MapLayer::Continentalness);
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##layer", &layer, layers, count);
    display.layer = static_cast<MapLayer>(layer);
    if (display.layer == MapLayer::Water) {
        ImGui::Checkbox("Направление течения", &display.flowArrows);
        ImGui::SetItemTooltip("%s", "Стрелки показывают, куда течёт река. Приблизь карту, чтобы увидеть их на мелких реках.");
    } else if (display.layer == MapLayer::Continentalness && splines) {
        const float coast = splines->coastContinentalness();
        grayscaleLegend("-1  море", "материк  +1", (coast + 1.0f) * 0.5f);
        ImGui::Text("Берег при C = %.3f", coast);
    } else if (display.layer == MapLayer::Erosion) {
        grayscaleLegend("-1  слабая", "сильная  +1");
    } else if (display.layer == MapLayer::PeaksValleys) {
        grayscaleLegend("-1  долина", "пик  +1");
    }
    if (display.threeD || display.layer == MapLayer::Terrain) {
        ImGui::PushItemWidth(-ImGui::CalcTextSize("масштаб Z   ").x);
        ImGui::SliderFloat("масштаб Z", &display.style.reliefExaggeration,
                           0.0f, 80.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (display.layer == MapLayer::Terrain) {
            ImGui::SliderFloat("свет", &display.style.ambient, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
        ImGui::PopItemWidth();
    }
    if (splines && display.layer == MapLayer::Terrain) { biomeLegend(); }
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

void biomeLabel(Biome biome) {
    colorLabel(biomeColor(biome), biomeName(biome));
}

void surfaceLabels(bool snow, bool ice) {
    if (snow) { colorLabel(kSnowColor, "Снег"); }
    if (snow && ice) { ImGui::SameLine(); }
    if (ice) { colorLabel(kIceColor, "Лёд"); }
}

void viewSection(MapDisplay& display, const TerrainSplines* splines) {
    ImGui::Checkbox("3D", &display.threeD);
    if (display.threeD) {
        ImGui::SameLine();
        ImGui::Checkbox("Сетка", &display.wireframe);
    }
    if (splines && display.activeMode() == MapMode::Normal && display.layer == MapLayer::Terrain) {
        const auto toggle = [](const char* label, bool& enabled) {
            ImGui::SameLine();
            const float width = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x +
                                ImGui::CalcTextSize(label).x;
            if (ImGui::GetContentRegionAvail().x < width) { ImGui::NewLine(); }
            ImGui::Checkbox(label, &enabled);
        };
        toggle("Ресурсы", display.resources);
        ImGui::SetItemTooltip("%s", "Древесина в лесах и тайге, камень и железная руда в горах.\n"
                                    "Зерно доступно на лугах без снега.\n"
                                    "Приблизь карту, чтобы увидеть значки на мелких участках.");
        toggle("Поселения", display.settlements);
        ImGui::SetItemTooltip("Выбери участок деревни, чтобы узнать расстояние до поля и леса\n"
                              "и откуда привозят камень и железную руду.");
    }
    if (!display.threeD && splines) {
        auto& mode = display.mode2D;
        if (ImGui::RadioButton("Обычная карта", mode == MapMode::Normal)) {
            mode = MapMode::Normal;
            display.layer = MapLayer::Terrain;
        }
        if (ImGui::RadioButton("Температура", mode == MapMode::Temperature)) { mode = MapMode::Temperature; }
        if (ImGui::RadioButton("Влажность", mode == MapMode::Humidity)) { mode = MapMode::Humidity; }
    }
    if (splines && display.activeMode() != MapMode::Normal) {
        heatmapLegend(display.activeMode());
        float percent = display.climateOpacity * 100.f;
        ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Наложение   ").x);
        if (ImGui::SliderFloat("Наложение", &percent, 0.f, 100.f, "%.0f %%", ImGuiSliderFlags_AlwaysClamp)) {
            display.climateOpacity = percent / 100.f;
        }
        ImGui::SetItemTooltip("%s", "0 % — обычная карта с биомами и тенями.\n100 % — только цвета шкалы.");
    } else {
        layerControls(display, splines);
    }
    if (display.threeD) {
        ImGui::TextDisabled("ЛКМ: поворот, ПКМ: сдвиг");
    } else {
        ImGui::TextDisabled("%s", splines ? "ПКМ: свободный сдвиг по миру" : "ПКМ: сдвиг");
    }
    ImGui::TextDisabled("Колесо: зум, Home: центр");
}

void snapshotInfo(const VisualMap& map) {
    ImGui::TextUnformatted("Снимок карты");
    ImGui::Text("Seed %llu  |  %d x %d", static_cast<unsigned long long>(map.seed),
                map.width, map.height);
}

void showMapError(const std::string& message) {
    ImGui::TextWrapped("%s", message.c_str());
}

void waterLegend(bool generated) {
    if (!ImGui::CollapsingHeader("Вода на карте", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    ImGui::TextWrapped("Море показано синим, озёра — бирюзовым, реки — голубым.");
    if (generated) { surfaceLabels(false, true); }
    ImGui::TextWrapped("Чем темнее открытая вода в море или озере, тем глубже.");
    ImGui::TextWrapped("Выбери клетку реки, чтобы узнать направление течения.");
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
