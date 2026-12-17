#pragma once

#include <string>

#include "sdl_ptr.hpp"

namespace genesis {

SurfacePtr loadAssetPng(const std::string& relativePath);

} // namespace genesis
