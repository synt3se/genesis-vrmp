#include "render/resource_icons.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace genesis {

void ResourceIcons::load(SDL_Renderer* renderer) {
    loaded_ = true;
    const auto* base = SDL_GetBasePath();
    if (!base) {
        SDL_Log("Cannot locate map icons: %s", SDL_GetError());
        return;
    }
    const std::string folder = std::string(base) + "assets/map-symbols/";
    const auto icon = [&](TexturePtr& texture, const char* filename) {
        const auto path = folder + filename;
        if (auto* image = SDL_LoadPNG(path.c_str())) {
            texture.reset(SDL_CreateTextureFromSurface(renderer, image));
            SDL_DestroySurface(image);
        }
        if (!texture) {
            SDL_Log("Cannot load %s: %s", path.c_str(), SDL_GetError());
            return;
        }
        SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_LINEAR);
    };
    icon(icons_[static_cast<std::size_t>(Resource::Timber)], "timber.png");
    icon(icons_[static_cast<std::size_t>(Resource::Grain)], "grain.png");
    icon(icons_[static_cast<std::size_t>(Resource::Stone)], "stone.png");
    icon(icons_[static_cast<std::size_t>(Resource::Iron)], "ore.png");
    icon(city_, "city.png");
    icon(bridge_, "bridge.png");
}

void ResourceIcons::draw(SDL_Renderer* renderer, std::span<const ResourceLabel> labels,
                         float x, float y, float scale) {
    if (labels.empty()) { return; }
    if (!loaded_) { load(renderer); }
    for (const auto& label : labels) {
        const float side = std::floor(std::min({32.f, scale * .85f * std::sqrt(float(label.area)),
                                                scale * 2 * label.radius}));
        if (side < 12.f) { continue; }
        const auto& icon = icons_[static_cast<std::size_t>(label.kind)];
        if (!icon) { continue; }
        const SDL_FRect target{std::round(x + (label.x + .5f) * scale - side * .5f),
                              std::round(y + (label.y + .5f) * scale - side * .5f), side, side};
        SDL_RenderTexture(renderer, icon.get(), nullptr, &target);
    }
}

void ResourceIcons::drawSettlements(SDL_Renderer* renderer, std::span<const SettlementLabel> labels,
                                    float x, float y, float scale) {
    if (labels.empty()) { return; }
    if (!loaded_) { load(renderer); }
    for (const auto& label : labels) {
        const auto& icon = label.bridge ? bridge_ : city_;
        if (!icon) { continue; }
        const float width = std::floor(std::min(label.bridge ? 36.f : 48.f, label.width * scale));
        if (width < (label.bridge ? 18.f : 10.f)) { continue; }
        const float height = std::round(width * icon->h / icon->w);
        const SDL_FRect target{std::round(x + label.x * scale - width * .5f),
                               std::round(y + label.y * scale - height * .5f), width, height};
        SDL_RenderTextureRotated(renderer, icon.get(), nullptr, &target, label.angle, nullptr, SDL_FLIP_NONE);
    }
}

} // namespace genesis
