#include "ui/sidebar.hpp"

#include <algorithm>

#include "imgui.h"

#include "genesis/generation.hpp"

namespace genesis {
namespace {

constexpr auto kClamp = ImGuiSliderFlags_AlwaysClamp;

bool slider(const char* label, int32_t& value, limits::Range<int32_t> range, const char* format = "%d") {
    return ImGui::SliderScalar(label, ImGuiDataType_S32, &value, &range.min, &range.max, format, kClamp);
}

bool slider(const char* label, float& value, limits::Range<float> range, const char* format = "%.0f м") {
    return ImGui::SliderFloat(label, &value, range.min, range.max, format, kClamp);
}

bool climateAndPopulationControls(WorldSpec& spec, std::optional<float>& pendingDensity) {
    auto& terrain = spec.terrain;
    constexpr auto baseLabel = "Базовая температура";
    constexpr auto seasonLabel = "Сезонная поправка";
    constexpr auto densityLabel = "Плотность населения";
    const float labelWidth = std::max(ImGui::CalcTextSize(baseLabel).x, ImGui::CalcTextSize(densityLabel).x)
                             + ImGui::GetStyle().ItemInnerSpacing.x;
    const bool narrow = ImGui::GetContentRegionAvail().x < labelWidth + 6.f * ImGui::GetFontSize();
    ImGui::PushItemWidth(narrow ? -1.f : -labelWidth);
    if (narrow) { ImGui::TextUnformatted(baseLabel); }
    bool changed = slider(narrow ? "##baseTemperature" : baseLabel, terrain.baseTemperature,
                          limits::baseTemperature, "%+.1f °C");
    ImGui::SetItemTooltip("%s", "Температура на уровне воды до поправок на местный климат и высоту.\n"
                                "Пустыни возникают при местной температуре от +18 °C и влажности ниже 32 %.");
    if (narrow) { ImGui::TextUnformatted(seasonLabel); }
    changed |= slider(narrow ? "##seasonalOffset" : seasonLabel, terrain.seasonalOffset,
                      limits::seasonalOffset, "%+.1f °C");
    ImGui::SetItemTooltip("Прибавляется к температуре каждой клетки после генерации.\n"
                          "Меняет снег, лёд и вид леса. Границы пустынь и болот сохраняются.\n"
                          "Ctrl + щелчок — ввести точное значение.");
    if (narrow) { ImGui::TextUnformatted(densityLabel); }
    // Пока движется ползунок, показываем выбранное значение. Дороги строим один раз при отпускании.
    float density = pendingDensity.value_or(spec.populationDensity);
    if (slider(narrow ? "##populationDensity" : densityLabel, density, limits::populationDensity, "%.2f дер./район")) {
        pendingDensity = density;
    }
    if (pendingDensity && !ImGui::IsItemActive()) {
        changed |= spec.populationDensity != *pendingDensity;
        spec.populationDensity = *pendingDensity;
        pendingDensity.reset();
    }
    ImGui::SetItemTooltip("Среднее число деревень на район 128 × 128 клеток (около 4,2 км²).\n"
                          "При 0 деревень и дорог нет. При 1,5 в районе может быть одна или две деревни.\n"
                          "Если не хватает ровной земли, полей или леса, деревень будет меньше.\n"
                          "Отпустите ползунок, чтобы обновить карту.");
    ImGui::PopItemWidth();
    return changed;
}

bool terrainControls(TerrainSettings& t) {
    ImGui::TextUnformatted("Масштабы шума");
    ImGui::PushItemWidth(-ImGui::CalcTextSize("пики и долины   ").x);
    bool changed = slider("материки", t.continentalnessScale, limits::continentalnessScale);
    ImGui::SetItemTooltip("Чем меньше масштаб, тем чаще встречаются отдельные озёра.\n"
                          "Площадь воды регулируется узлом «Берег» в редакторе сплайнов.");
    changed |= slider("эрозия", t.erosionScale, limits::erosionScale);
    ImGui::SetItemTooltip("Размер областей с разной прочностью грунта.");
    changed |= slider("пики и долины", t.peaksValleysScale, limits::peaksValleysScale);
    ImGui::SetItemTooltip("При большем масштабе вершины и долины расположены дальше друг от друга.");
    changed |= slider("температура", t.temperatureScale, limits::temperatureScale);
    ImGui::SetItemTooltip("Чем больше масштаб, тем шире тёплые и холодные области.");
    changed |= slider("влажность", t.humidityScale, limits::humidityScale);
    ImGui::SetItemTooltip("Чем больше масштаб, тем шире влажные и сухие области.");
    changed |= slider("сдвиг эрозии", t.erosionBias, limits::erosionBias, "%+.2f");
    ImGui::SetItemTooltip("Чем выше эрозия, тем слабее грунт и тем ниже горы.");
    ImGui::PopItemWidth();
    return changed;
}

} // namespace

GenerationActions generationSection(GenerationRequest& request, std::optional<float>& pendingDensity) {
    if (!ImGui::CollapsingHeader("Генерация", ImGuiTreeNodeFlags_DefaultOpen)) {
        pendingDensity.reset();
        return {};
    }
    GenerationActions actions;
    auto& spec = request.spec;
    const uint64_t seedStep = 1;
    actions.changed = ImGui::InputScalar("seed", ImGuiDataType_U64, &request.seed, &seedStep);
    // Только кнопки +/- у seed поддерживают автоповтор при удержании.
    actions.repeatSeed = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
                         !ImGui::GetIO().WantTextInput;
    actions.changed |= slider("ширина", spec.width, limits::side);
    ImGui::SetItemTooltip("Ширина стартовой области и 3D-карты. В 2D можно выйти за её пределы.");
    actions.changed |= slider("высота", spec.height, limits::side);
    ImGui::SetItemTooltip("Высота стартовой области и 3D-карты. В 2D можно выйти за её пределы.");
    const GridSize size{spec.width, spec.height};
    ImGui::TextWrapped("%d × %d м  ·  клетка %d × %d м", size.widthMeters(), size.heightMeters(),
                       kCellSizeMeters, kCellSizeMeters);
    actions.changed |= climateAndPopulationControls(spec, pendingDensity);
    if (ImGui::TreeNodeEx("Рельеф", ImGuiTreeNodeFlags_DefaultOpen)) {
        actions.changed |= terrainControls(spec.terrain);
        actions.openSplines = ImGui::Button("Сплайны рельефа...", ImVec2(-1, 0));
        ImGui::TreePop();
    }
    if (ImGui::SmallButton("Сбросить настройки")) {
        request = {.seed = request.seed};
        actions.changed = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Пробел: seed +1");
    return actions;
}

} // namespace genesis
