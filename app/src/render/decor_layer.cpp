#include "render/decor_layer.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "genesis/grid.hpp"
#include "genesis/visual_map.hpp"

namespace genesis {
namespace {

// Плотность обзорного слоя. Размеры объектов задаются отдельно от разрешения исходного PNG.
constexpr int kCell = 16;
constexpr int kSprite = 32;
constexpr int kColumns = 3;
constexpr int kVariants = 5;

enum Kind { Spruce, Broadleaf, Shrub, Boulder, Reeds, Meadow, None };

struct SpriteStyle {
    const char* name;
    int size;  // Сторона кадра в пикселях обзорного слоя (16 пикселей на клетку).
};

constexpr std::array<SpriteStyle, None> kStyles{{
    {"spruce", 20}, {"broadleaf", 20}, {"shrub", 14},
    {"boulder", 14}, {"reeds", 16}, {"meadow", 12}
}};

SurfacePtr loadSprites(Kind kind) {
    const char* name = kStyles[kind].name;
    const char* base = SDL_GetBasePath();
    if (!base) {
        SDL_Log("Cannot locate decor sprites: %s", SDL_GetError());
        return {};
    }
    const std::string path = std::string(base) + "assets/terrain/decor-" + name + ".png";
    SurfacePtr sheet(SDL_LoadPNG(path.c_str()));
    if (!sheet) {
        SDL_Log("Cannot load %s: %s", path.c_str(), SDL_GetError());
        return {};
    }
    if (sheet->w != kColumns * kSprite || sheet->h != 2 * kSprite) {
        SDL_Log("Expected 96 x 64 for %s, got %d x %d", name, sheet->w, sheet->h);
        return {};
    }
    SDL_SetSurfaceBlendMode(sheet.get(), SDL_BLENDMODE_BLEND);
    if (kind != Spruce && kind != Broadleaf) {
        return sheet;
    }
    // Тень движется и масштабируется вместе со стволом в обоих режимах зума.
    SurfacePtr shaded(SDL_CreateSurface(sheet->w, sheet->h, SDL_PIXELFORMAT_RGBA32));
    if (!shaded || !SDL_ClearSurface(shaded.get(), 0, 0, 0, 0)) {
        return sheet;
    }
    const auto color = SDL_MapSurfaceRGBA(shaded.get(), 41, 58, 38, 105);
    for (int i = 0; i < kVariants; ++i) {
        SDL_Rect shadow{i % kColumns * kSprite + 16, i / kColumns * kSprite + 28, 8, 3};
        SDL_FillSurfaceRect(shaded.get(), &shadow, color);
    }
    if (!SDL_BlitSurface(sheet.get(), nullptr, shaded.get(), nullptr)) {
        return sheet;
    }
    SDL_SetSurfaceBlendMode(shaded.get(), SDL_BLENDMODE_BLEND);
    return shaded;
}

// Координатный хеш позволяет менять плотность одного биома без перестановки декора в остальных.
uint64_t decorHash(uint64_t seed, int x, int y) {
    const uint64_t position = (uint64_t{static_cast<uint32_t>(y)} << 32) | static_cast<uint32_t>(x);
    uint64_t h = seed + position * UINT64_C(0x9e3779b97f4a7c15);
    h = (h ^ (h >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    h = (h ^ (h >> 27)) * UINT64_C(0x94d049bb133111eb);
    return h ^ (h >> 31);
}

Kind decorFor(Biome biome, uint64_t hash) {
    // Старшие биты выбирают семейство независимо от проверки плотности.
    const auto mix = hash >> 32;
    switch (biome) {
    case Biome::Forest:
        if (hash % 4 == 0) {
            return mix % 3 == 0 ? Broadleaf : Spruce;
        }
        break;
    case Biome::Grassland:
        if (hash % 11 == 0) {
            return mix % 4 == 0 ? Shrub : Meadow;
        }
        break;
    case Biome::Swamp:
        if (hash % 7 == 0) {
            return Reeds;
        }
        break;
    case Biome::Hills:
    case Biome::Mountain:
        if (hash % 19 == 0) {
            return Boulder;
        }
        break;
    default:
        break;
    }
    return None;
}

std::vector<uint8_t> blockedCells(const VisualMap& map) {
    const World& world = map.terrain;
    std::vector<uint8_t> blocked(world.biome.size());
    for (std::size_t i = 0; i < blocked.size(); ++i) {
        blocked[i] = world.elevation[i] < world.seaLevel || world.biome[i] == Biome::Ocean ||
                     world.biome[i] == Biome::Lake;
    }
    for (const auto& road : map.roads) {
        for (const auto cell : road) {
            blocked[cell] = 1;
        }
    }
    for (const auto& river : map.rivers) {
        blocked[river.from] = 1;
        blocked[river.to] = 1;
    }
    for (const auto city : map.cities) {
        blocked[city] = 1;
    }
    return blocked;
}

bool hasClearance(const std::vector<uint8_t>& blocked, int width, int x, int y) {
    // Крона и короткая тень помещаются в три столбца и два ряда вокруг основания.
    for (int row = y - 1; row <= y; ++row) {
        for (int column = x - 1; column <= x + 1; ++column) {
            if (blocked[idx(column, row, width)]) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

void DecorLayer::rebuild(SDL_Renderer* renderer, const VisualMap& map) {
    layer_.reset();
    stamps_.clear();
    const World& world = map.terrain;
    const int width = world.spec.width, height = world.spec.height;
    if (width < 3 || height < 2 || width > std::numeric_limits<int>::max() / kCell ||
        height > std::numeric_limits<int>::max() / kCell ||
        static_cast<uint64_t>(width) * height != world.biome.size() ||
        world.biome.size() != world.elevation.size()) {
        return;
    }
    if (!loaded_) {
        for (std::size_t i = 0; i < kStyles.size(); ++i) {
            sheets_[i] = loadSprites(static_cast<Kind>(i));
            if (sheets_[i]) {
                textures_[i].reset(SDL_CreateTextureFromSurface(renderer, sheets_[i].get()));
                if (textures_[i]) {
                    SDL_SetTextureScaleMode(textures_[i].get(), SDL_SCALEMODE_NEAREST);
                } else {
                    SDL_Log("Cannot upload %s: %s", kStyles[i].name, SDL_GetError());
                    sheets_[i].reset();
                }
            }
        }
        loaded_ = true;
    }
    SurfacePtr canvas(SDL_CreateSurface(width * kCell, height * kCell, SDL_PIXELFORMAT_RGBA32));
    if (!canvas || !SDL_ClearSurface(canvas.get(), 0, 0, 0, 0)) {
        SDL_Log("Cannot create decor layer: %s", SDL_GetError());
        return;
    }
    const auto blocked = blockedCells(map);
    for (int y = 1; y < height; ++y) {
        for (int x = 1; x < width - 1; ++x) {
            const auto h = decorHash(world.seed, x, y);
            const Kind kind = decorFor(world.biome[idx(x, y, width)], h);
            if (kind == None || !sheets_[kind] || !hasClearance(blocked, width, x, y)) {
                continue;
            }
            const int variant = static_cast<int>((h >> 8) % kVariants);
            const int footX = x * kCell + kCell / 2 + static_cast<int>((h >> 16) % 5) - 2;
            const int footY = y * kCell + 13;
            SDL_Rect source{variant % kColumns * kSprite, variant / kColumns * kSprite, kSprite, kSprite};
            const int size = kStyles[kind].size;
            // (16, 29) в исходном кадре - точка опоры, общая для всех вариантов.
            SDL_Rect target{footX - size / 2, footY - (29 * size + kSprite / 2) / kSprite, size, size};
            if (!SDL_BlitSurfaceScaled(sheets_[kind].get(), &source, canvas.get(), &target, SDL_SCALEMODE_NEAREST)) {
                SDL_Log("Cannot paint decor sprite: %s", SDL_GetError());
                return;
            }
            Stamp stamp{static_cast<std::size_t>(kind), {}, {}};
            SDL_RectToFRect(&source, &stamp.source);
            SDL_RectToFRect(&target, &stamp.target);
            stamps_.push_back(stamp);
        }
    }
    if (!stamps_.empty()) {
        layer_.reset(SDL_CreateTextureFromSurface(renderer, canvas.get()));
        if (!layer_) {
            SDL_Log("Cannot upload decor layer: %s", SDL_GetError());
            return;
        }
        SDL_SetTextureBlendMode(layer_.get(), SDL_BLENDMODE_BLEND);
        // Жёсткая альфа сохраняет силуэт каждой ветки и при дробном зуме камеры.
        SDL_SetTextureScaleMode(layer_.get(), SDL_SCALEMODE_NEAREST);
    }
}

void DecorLayer::draw(SDL_Renderer* renderer, const SDL_FRect& mapBounds) const {
    if (!layer_) {
        return;
    }
    const float sx = mapBounds.w / layer_->w;
    const float sy = mapBounds.h / layer_->h;
    if (sx <= 1.0f && sy <= 1.0f) {
        SDL_RenderTexture(renderer, layer_.get(), nullptr, &mapBounds);
        return;
    }
    // Вблизи читаем исходный кадр 32 x 32: увеличение обзорной текстуры потеряло бы мелкие ветки.
    int width = 0, height = 0;
    SDL_GetCurrentRenderOutputSize(renderer, &width, &height);
    const SDL_FRect view{0, 0, static_cast<float>(width), static_cast<float>(height)};
    for (const Stamp& stamp : stamps_) {
        const SDL_FRect dst{mapBounds.x + stamp.target.x * sx, mapBounds.y + stamp.target.y * sy,
                            stamp.target.w * sx, stamp.target.h * sy};
        if (!SDL_HasRectIntersectionFloat(&view, &dst)) {
            continue;
        }
        SDL_RenderTexture(renderer, textures_[stamp.sheet].get(), &stamp.source, &dst);
    }
}

} // namespace genesis
