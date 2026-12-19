#pragma once

#include <cstddef>
#include <list>
#include <map>
#include <utility>

#include "genesis/generation.hpp"

namespace genesis {

// В бесконечном мире у водоёма нет края карты. Море занимает не менее
// 128 клеток по одной из осей. Такой же запас вокруг окна гарантирует,
// что граница расчёта не повлияет на тип воды ни в одной видимой клетке.
inline constexpr int32_t kSeaSpan = 128;

class TerrainCache {
public:
    static constexpr int32_t tileSide = 64;
    // До 38 × 38 блоков в окне с запасом при максимальном отдалении.
    static constexpr std::size_t defaultCapacity = 1536; // 156 МиБ для пяти шумов, высот и явлений.

    explicit TerrainCache(std::size_t capacity = defaultCapacity);
    TerrainCache(const TerrainCache&) = delete;
    TerrainCache& operator=(const TerrainCache&) = delete;

    // Параметры уже проверены генератором основной карты.
    bool configure(uint64_t seed, const TerrainSettings& settings);
    // Область задаёт вызывающий код с учётом запаса для освещения и водоёмов.
    [[nodiscard]] bool assemble(GridOrigin origin, GridSize size, World& world);

    [[nodiscard]] std::size_t size() const { return tiles_.size(); }
    [[nodiscard]] std::size_t generatedTiles() const { return generated_; }

private:
    using Key = std::pair<int32_t, int32_t>;
    struct Tile {
        Terrain terrain;
        std::list<Key>::iterator position;
        bool heightsDirty = false;
    };

    const Terrain* tile(Key key);

    GenerationRequest request_;
    std::size_t capacity_;
    std::size_t generated_ = 0;
    std::list<Key> recent_;
    std::map<Key, Tile> tiles_;
};

} // namespace genesis
