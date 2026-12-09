#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace genesis {

// Порядок соответствует листу PNG: слева направо, сверху вниз.
// У леса и луга по два рисунка, хотя каждому соответствует один биом.
enum class TerrainTile : uint8_t {
    Ocean, Lake, Beach, Grassland,
    Forest, Swamp, Desert, Hills,
    Mountain, Snow, ForestVariant, GrasslandVariant
};

class TerrainAtlas {
public:
    static constexpr int kTileSize = 32;

    static std::optional<TerrainAtlas> fromRgba(int width, int height, int pitch, std::span<const uint8_t> pixels) {
        if (width != kWidth || height != kHeight || pitch < kRowBytes) {
            return std::nullopt;
        }

        // pitch - расстояние в байтах между началами соседних строк.
        // У последней строки достаточно самих пикселей, без выравнивания после них.
        const auto required = static_cast<uint64_t>(pitch) * (kHeight - 1) + kRowBytes;
        if (pixels.size() < required) {
            return std::nullopt;
        }

        TerrainAtlas atlas;
        const auto stride = static_cast<std::size_t>(pitch);
        for (std::size_t row = 0; row < kHeight; ++row) {
            // Копируем только рисунок. После загрузки декодер может освободить
            // исходное изображение, а у атласа останутся собственные пиксели.
            std::copy_n(pixels.data() + row * stride, kRowBytes,
                        atlas.pixels_.data() + row * kRowBytes);
        }
        atlas.measureTileColors();
        return atlas;
    }

    std::array<uint8_t, 4> color(TerrainTile tile, int x, int y) const {
        const int index = static_cast<int>(tile);
        assert(index < kColumns * kRows);
        assert(x >= 0 && x < kTileSize && y >= 0 && y < kTileSize);

        const int sheetX = (index % kColumns) * kTileSize + x;
        const int sheetY = (index / kColumns) * kTileSize + y;
        const auto* rgba = pixels_.data() + sheetY * kRowBytes + sheetX * kChannels;
        return {rgba[0], rgba[1], rgba[2], rgba[3]};
    }

    const std::array<int, 3>& meanColor(TerrainTile tile) const {
        return meanColors_[static_cast<std::size_t>(tile)];
    }

private:
    static constexpr int kColumns = 4;
    static constexpr int kRows = 3;
    static constexpr int kChannels = 4;
    static constexpr int kWidth = kColumns * kTileSize;
    static constexpr int kHeight = kRows * kTileSize;
    static constexpr int kRowBytes = kWidth * kChannels;

    TerrainAtlas() : pixels_(kHeight * kRowBytes) {}

    void measureTileColors() {
        for (std::size_t i = 0; i < meanColors_.size(); ++i) {
            auto& mean = meanColors_[i];
            for (int y = 0; y < kTileSize; ++y) {
                for (int x = 0; x < kTileSize; ++x) {
                    const auto pixel = color(static_cast<TerrainTile>(i), x, y);
                    for (int c = 0; c < 3; ++c) { mean[c] += pixel[c]; }
                }
            }
            for (int& c : mean) { c = (c + kTileSize * kTileSize / 2) / (kTileSize * kTileSize); }
        }
    }

    std::vector<uint8_t> pixels_;
    std::array<std::array<int, 3>, kColumns * kRows> meanColors_{};
};

} // namespace genesis
