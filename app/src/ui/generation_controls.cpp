#include "ui/sidebar.hpp"

#include "imgui.h"

#include "genesis/generation.hpp"

namespace genesis {
namespace {

constexpr auto kClamp = ImGuiSliderFlags_AlwaysClamp;

bool slider(const char* label, int32_t& value, limits::Range<int32_t> range, const char* format = "%d") {
    return ImGui::SliderScalar(label, ImGuiDataType_S32, &value, &range.min, &range.max, format, kClamp);
}

bool slider(const char* label, float& value, limits::Range<float> range, const char* format = "%.3f") {
    return ImGui::SliderFloat(label, &value, range.min, range.max, format, kClamp);
}

bool slider(const char* label, double& value, limits::Range<double> range, const char* format = "%.2f") {
    return ImGui::SliderScalar(label, ImGuiDataType_Double, &value, &range.min, &range.max, format, kClamp);
}

bool terrainControls(TerrainSettings& t) {
    ImGui::PushItemWidth(-ImGui::CalcTextSize("частота низин   ").x);
    bool changed = slider("частота низин", t.lowlandFrequency, limits::lowlandFrequency);
    changed |= slider("гребни", t.ridgeFrequency, limits::ridgeFrequency);
    changed |= slider("поле эрозии", t.erosionFrequency, limits::erosionFrequency);
    changed |= slider("эрозия", t.erosion, limits::erosion);
    changed |= slider("подъём гор", t.mountainLift, limits::mountainLift);
    changed |= slider("основание", t.baseAmplitude, limits::baseAmplitude);
    changed |= slider("подножия", t.foothillHeight, limits::foothillHeight, "%.3f");
    changed |= slider("долины", t.valleyDepth, limits::valleyDepth);
    changed |= ImGui::Checkbox("Растянуть высоты до 0...1", &t.normalize);
    ImGui::PopItemWidth();
    return changed;
}

bool climateControls(ClimateSettings& climate) {
    ImGui::PushItemWidth(-ImGui::CalcTextSize("температура   ").x);
    bool changed = slider("масштаб", climate.biomeScale, limits::biomeScale, "%d%%");
    ImGui::SetItemTooltip("Масштаб зон осадков. Чем больше, тем крупнее леса и луга в среднем.");
    changed |= slider("температура", climate.temperature, limits::temperature, "%.1f °C");
    ImGui::SetItemTooltip("Температура на высоте 0.25. При подъёме на 0.1 холоднее на 3.2 °C.");
    const char* winds[] = {"На запад", "Без ветра", "На восток"};
    int wind = climate.wind - limits::wind.min;
    if (ImGui::Combo("ветер", &wind, winds, 3)) {
        climate.wind = wind + limits::wind.min;
        changed = true;
    }
    ImGui::PopItemWidth();
    return changed;
}

} // namespace

bool generationSection(GenerationRequest& request) {
    if (!ImGui::CollapsingHeader("Генерация", ImGuiTreeNodeFlags_DefaultOpen)) {
        return false;
    }
    auto& spec = request.spec;
    const uint64_t seedStep = 1;
    bool changed = ImGui::InputScalar("seed", ImGuiDataType_U64, &request.seed, &seedStep);
    changed |= slider("ширина", spec.width, limits::side);
    changed |= slider("высота", spec.height, limits::side);
    changed |= slider("доля воды", spec.waterFraction, limits::waterFraction);
    ImGui::SetItemTooltip("Вода займёт не более %.0f%% карты. Клетки одной высоты затапливаются вместе.",
                          100.0 * spec.waterFraction);
    changed |= ImGui::Checkbox("Поселения", &request.features.villages);
    ImGui::SetItemTooltip("Без поселений дороги и поставки не создаются.");
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Ресурсы", &request.features.resources);
    ImGui::SetItemTooltip("Без ресурсов деревни остаются без промыслов, поставок и дорог.");
    ImGui::BeginDisabled(!request.features.villages);
    changed |= slider("деревень", spec.cityCount, limits::cityCount);
    ImGui::EndDisabled();
    if (ImGui::TreeNode("Рельеф")) {
        changed |= terrainControls(spec.terrain);
        ImGui::TreePop();
    }
    if (ImGui::TreeNodeEx("Климат и биомы", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= climateControls(spec.climate);
        ImGui::TreePop();
    }
    if (ImGui::SmallButton("Сбросить настройки")) {
        request = {.seed = request.seed};
        changed = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Пробел: seed +1");
    return changed;
}

} // namespace genesis
