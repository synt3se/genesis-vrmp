#include "ui/biome_legend.hpp"

#include <cstddef>

#include "imgui.h"

#include "cartography/pixel_image.hpp"
#include "genesis/grid.hpp"
#include "genesis/world.hpp"

namespace genesis {

void BiomeLegend::update(const World& world, const PixelImage& image) {
    entries_ = {};
    cellCount_ = 0;

    const int32_t width = world.spec.width;
    const int32_t height = world.spec.height;
    if (width <= 0 || height <= 0 || world.biome.size() != static_cast<uint64_t>(width) * height ||
        image.width < width || image.height < height ||
        image.width % width != 0 || image.height % height != 0 ||
        image.pixels.size() != static_cast<uint64_t>(image.width) * image.height) {
        return;
    }

    const int32_t tileWidth = image.width / width;
    const int32_t tileHeight = image.height / height;
    for (int32_t y = 0; y < height; ++y) {
        for (int32_t x = 0; x < width; ++x) {
            const Biome biome = world.biome[idx(x, y, width)];
            Entry& entry = entries_[static_cast<std::size_t>(biome)];
            ++entry.count;

            // На скруглённых стыках угол может получить фактуру соседа. Центр сохраняет свой биом.
            const int32_t px = x * tileWidth + tileWidth / 2;
            const int32_t py = y * tileHeight + tileHeight / 2;
            const auto& pixel = image.pixels[idx(px, py, image.width)];
            for (std::size_t channel = 0; channel < entry.colorSum.size(); ++channel) {
                entry.colorSum[channel] += pixel[channel];
            }
        }
    }
    cellCount_ = static_cast<uint32_t>(world.biome.size());
}

void BiomeLegend::draw() const {
    if (!ImGui::CollapsingHeader("Легенда биомов", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    if (cellCount_ == 0) {
        ImGui::TextDisabled("Нет данных о биомах");
        return;
    }
    if (!ImGui::BeginTable("##biomes", 3)) {
        return;
    }

    ImGui::TableSetupColumn("Биом", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Клеток", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Доля", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();

    const float size = ImGui::GetTextLineHeight();
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const Entry& entry = entries_[i];
        if (entry.count == 0) {
            continue;
        }

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        const auto& rgb = entry.colorSum;
        const ImU32 color = IM_COL32(rgb[0] / entry.count, rgb[1] / entry.count, rgb[2] / entry.count, 255);
        ImGui::Dummy(ImVec2(size, size));
        ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), color);
        ImGui::SameLine();
        ImGui::TextUnformatted(kBiomeNames[i]);

        ImGui::TableSetColumnIndex(1);
        ImGui::Text("%u", static_cast<unsigned>(entry.count));
        ImGui::TableSetColumnIndex(2);
        const double percent = 100.0 * entry.count / cellCount_;
        if (percent < 0.1) {
            ImGui::TextUnformatted("<0.1%");
        } else {
            ImGui::Text("%.1f%%", percent);
        }
    }
    ImGui::EndTable();
}

} // namespace genesis
