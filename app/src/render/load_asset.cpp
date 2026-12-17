#include "render/load_asset.hpp"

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

} // namespace genesis
