#include "render/load_symbol.hpp"

namespace genesis {

SurfacePtr loadAssetPng(const std::string& relativePath) {
    const char* base = SDL_GetBasePath();
    if (!base) {
        SDL_Log("Cannot locate %s: %s", relativePath.c_str(), SDL_GetError());
        return {};
    }
    const std::string path = std::string(base) + "assets/" + relativePath;
    SurfacePtr image(SDL_LoadPNG(path.c_str()));
    if (!image) {
        SDL_Log("Cannot load %s: %s", path.c_str(), SDL_GetError());
    }
    return image;
}

TexturePtr loadSymbol(SDL_Renderer* renderer, const char* file, SDL_ScaleMode mode) {
    const auto image = loadAssetPng(std::string("map-symbols/") + file);
    if (!image) { return {}; }
    TexturePtr texture(SDL_CreateTextureFromSurface(renderer, image.get()));
    if (!texture || !SDL_SetTextureScaleMode(texture.get(), mode)) {
        SDL_Log("Cannot prepare %s: %s", file, SDL_GetError());
    }
    return texture;
}

} // namespace genesis
