#pragma once

#include <vector>

#include "cartography/pixel_image.hpp"
#include "map_display.hpp"

namespace genesis {

struct VisualMap;

struct OrbitCamera {
    float yaw = -0.55f;
    float pitch = 0.78f;
    float zoom = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;

    void rotate(float dx, float dy);
    void zoomAt(float x, float y, float steps);
};

// Pixel coordinates are local to the map viewport. The ID buffer follows
// the same depth test as the image, so ridges hide cells from picking too.
struct TerrainFrame {
    PixelImage image;
    std::vector<int32_t> cells;

    [[nodiscard]] int32_t pick(int x, int y) const;
};

TerrainFrame renderTerrain3D(const VisualMap& map, const PixelImage& colors, const MapDisplay& display,
                             const OrbitCamera& camera, int width, int height);

} // namespace genesis
