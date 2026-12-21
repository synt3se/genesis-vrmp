#pragma once

#include "render/camera.hpp"

namespace genesis {

bool minimapSection(Camera& camera, const SDL_FRect& viewport, SDL_Texture* texture, bool scrolling);

} // namespace genesis
