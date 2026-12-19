#include "ui/sidebar.hpp"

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

GenerationActions generationSection(GenerationRequest& request) {
    if (!ImGui::CollapsingHeader("Генерация", ImGuiTreeNodeFlags_DefaultOpen)) {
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
