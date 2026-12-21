#pragma once

#include <array>

#include "cartography/resource_areas.hpp"
#include "cartography/settlements.hpp"
#include "sdl_ptr.hpp"

namespace genesis {

class ResourceIcons {
public:
    void draw(SDL_Renderer* renderer, std::span<const ResourceLabel> labels, float x, float y, float scale);
    void drawSettlements(SDL_Renderer* renderer, std::span<const SettlementLabel> labels, float x, float y, float scale);

private:
    void load(SDL_Renderer* renderer);

    bool loaded_ = false;
    std::array<TexturePtr, static_cast<std::size_t>(Resource::Iron) + 1> icons_;
    TexturePtr city_, bridge_;
};

} // namespace genesis
