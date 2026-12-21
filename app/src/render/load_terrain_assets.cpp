#include "render/load_terrain_assets.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace genesis {
namespace {

PixelImage loadSheet(const std::string& path, int width, int height) {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    Surface source(SDL_LoadPNG(path.c_str()), SDL_DestroySurface);
    if (!source) {
        SDL_Log("Cannot load %s: %s", path.c_str(), SDL_GetError());
        return {};
    }
    if (source->w != width || source->h != height) {
        SDL_Log("Expected %d x %d for %s, got %d x %d", width, height, path.c_str(), source->w, source->h);
        return {};
    }
    Surface rgba(SDL_ConvertSurface(source.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    PixelImage image{width, height, std::vector<Pixel>(width * height)};
    if (!rgba || !SDL_LockSurface(rgba.get())) {
        SDL_Log("Cannot read RGBA pixels from %s: %s", path.c_str(), SDL_GetError());
        return {};
    }
    const auto* pixels = static_cast<const Uint8*>(rgba->pixels);
    for (int y = 0; y < height; ++y) {
        std::memcpy(image.pixels.data() + y * width, pixels + y * rgba->pitch, width * sizeof(Pixel));
    }
    SDL_UnlockSurface(rgba.get());
    return image;
}

} // namespace

TerrainAssets loadTerrainAssets() {
    const char* base = SDL_GetBasePath();
    if (!base) {
        SDL_Log("Cannot locate terrain assets: %s", SDL_GetError());
        return {};
    }
    const std::string directory = std::string(base) + "assets/terrain/";
    TerrainAssets assets;
    assets.atlas = loadSheet(directory + "genesis-biomes.png", 4 * kTileSize, 3 * kTileSize);
    // В порядке DecorKind.
    constexpr std::array names{"spruce", "broadleaf", "shrub", "boulder", "reeds", "meadow"};
    static_assert(names.size() == assets.decor.size());
    for (std::size_t i = 0; i < names.size(); ++i) {
        assets.decor[i] = loadSheet(directory + "decor-" + names[i] + ".png", 3 * kTileSize, 2 * kTileSize);
    }
    return assets;
}

} // namespace genesis
