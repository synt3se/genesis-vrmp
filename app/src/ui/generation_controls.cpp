#include "ui/sidebar.hpp"

#include "imgui.h"

#include "genesis/generation.hpp"
#include "ui/redraw.hpp"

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
    ImGui::SetItemTooltip("Континентальность задаёт берег и ограничивает рост гор у моря.");
    changed |= slider("эрозия", t.erosionScale, limits::erosionScale);
    ImGui::SetItemTooltip("Размер областей с разной прочностью грунта.");
    changed |= slider("пики и долины", t.peaksValleysScale, limits::peaksValleysScale);
    ImGui::SetItemTooltip("При большем масштабе вершины и долины расположены дальше друг от друга.");
    changed |= slider("сдвиг эрозии", t.erosionBias, limits::erosionBias, "%+.2f");
    ImGui::SetItemTooltip("Чем выше эрозия, тем слабее грунт и тем ниже горы.");
    ImGui::PopItemWidth();
    return changed;
}

} // namespace

bool generationSection(GenerationRequest& request, bool& openSplines, Redraw& redraw) {
    if (!ImGui::CollapsingHeader("Генерация", ImGuiTreeNodeFlags_DefaultOpen)) {
        return false;
    }
    auto& spec = request.spec;
    const uint64_t seedStep = 1;
    bool changed = ImGui::InputScalar("seed", ImGuiDataType_U64, &request.seed, &seedStep);
    // Только кнопки +/- у seed поддерживают автоповтор при удержании.
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::GetIO().WantTextInput) {
        redraw.request();
    }
    changed |= slider("ширина", spec.width, limits::side);
    changed |= slider("высота", spec.height, limits::side);
    const GridSize size{spec.width, spec.height};
    ImGui::TextWrapped("%d × %d м  ·  клетка %d × %d м", size.widthMeters(), size.heightMeters(),
                       kCellSizeMeters, kCellSizeMeters);
    if (ImGui::TreeNodeEx("Рельеф", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= terrainControls(spec.terrain);
        openSplines = ImGui::Button("Сплайны рельефа...", ImVec2(-1, 0));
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
