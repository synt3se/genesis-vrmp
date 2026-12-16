#include "render/load_terrain_atlas.hpp"

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <span>

#include "render/load_symbol.hpp"

namespace genesis {

    std::optional<TerrainAtlas> loadTerrainAtlas() {
        constexpr auto kPath = "terrain/genesis-biomes.png";
        const auto source = loadAssetPng(kPath);
        if (!source) { return std::nullopt; }
        // PNG может хранить пиксели через палитру. Для TerrainAtlas порядок байтов всегда RGBA.
        SurfacePtr rgba(SDL_ConvertSurface(source.get(), SDL_PIXELFORMAT_RGBA32));
        if (!rgba) {
            SDL_Log("Cannot convert terrain atlas %s: %s", kPath, SDL_GetError());
            return std::nullopt;
        }
        if (!SDL_LockSurface(rgba.get())) {
            SDL_Log("Cannot access terrain atlas %s: %s", kPath, SDL_GetError());
            return std::nullopt;
        }
        const auto* data = static_cast<const uint8_t*>(rgba->pixels);
        const size_t size = static_cast<size_t>(rgba->pitch) * rgba->h;
        auto atlas = TerrainAtlas::fromRgba(rgba->w, rgba->h, rgba->pitch, std::span(data, size));
        SDL_UnlockSurface(rgba.get());
        if (!atlas) {
            SDL_Log("Invalid terrain atlas %s (%d x %d)", kPath, rgba->w, rgba->h);
        }
        return atlas;
    }

} // namespace genesis
