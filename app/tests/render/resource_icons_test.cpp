#include "doctest.h"

#include "render/resource_icons.hpp"

namespace genesis {

TEST_CASE("Все четыре значка ресурсов видны в центре своих участков") {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    Surface target(SDL_CreateSurface(128, 32, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    REQUIRE(target);
    REQUIRE(SDL_ClearSurface(target.get(), 0, 0, 0, 0));
    RendererPtr renderer(SDL_CreateSoftwareRenderer(target.get()));
    REQUIRE(renderer);
    constexpr ResourceLabel labels[]{
        {Resource::Timber, 0, 0, 1, 1},
        {Resource::Grain, 1, 0, 1, 1},
        {Resource::Stone, 2, 0, 1, 1},
        {Resource::Iron, 3, 0, 1, 1},
    };
    ResourceIcons icons;
    icons.draw(renderer.get(), labels, 0, 0, 32);
    REQUIRE(SDL_FlushRenderer(renderer.get()));
    for (int x = 0; x < 128; x += 32) {
        Uint8 alpha = 0;
        REQUIRE(SDL_ReadSurfacePixel(target.get(), x + 16, 16, nullptr, nullptr, nullptr, &alpha));
        CHECK(alpha == 255);
        REQUIRE(SDL_ReadSurfacePixel(target.get(), x, 0, nullptr, nullptr, nullptr, &alpha));
        CHECK(alpha == 0);
    }
}

TEST_CASE("Значок деревни виден сразу, прямоугольный значок моста появляется при приближении") {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    Surface target(SDL_CreateSurface(168, 48, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    REQUIRE(target);
    REQUIRE(SDL_ClearSurface(target.get(), 0, 0, 0, 0));
    RendererPtr renderer(SDL_CreateSoftwareRenderer(target.get()));
    REQUIRE(renderer);
    constexpr SettlementLabel labels[]{
        {24, 24, 32, false}, {68, 24, 12, true}, {104, 24, 36, true}, {144, 24, 36, true, 90.f}
    };
    ResourceIcons icons;
    icons.drawSettlements(renderer.get(), labels, 0, 0, 1);
    REQUIRE(SDL_FlushRenderer(renderer.get()));
    const auto visible = [&](int x, int y) {
        Uint8 alpha = 0;
        REQUIRE(SDL_ReadSurfacePixel(target.get(), x, y, nullptr, nullptr, nullptr, &alpha));
        return alpha != 0;
    };
    CHECK(visible(24, 24));
    CHECK_FALSE(visible(68, 24));
    CHECK(visible(104, 24));
    CHECK_FALSE(visible(104, 12));
    CHECK(visible(144, 12));
    CHECK_FALSE(visible(132, 24));
}

} // namespace genesis
