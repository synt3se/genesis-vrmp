#pragma once

#include <string>

#include "sdl_ptr.hpp"

namespace genesis {

SurfacePtr loadAssetPng(const std::string& relativePath);
TexturePtr loadSymbol(SDL_Renderer* renderer, const char* file, SDL_ScaleMode mode);

} // namespace genesis
