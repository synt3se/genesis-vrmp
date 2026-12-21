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
// Для дорог нужны два соседних района целиком и зона доступа к древесине.
inline constexpr int32_t kMapPadding = kSeaSpan + 2 * kDistrictSide + 20;

class TerrainCache {
public:
    static constexpr int32_t tileSide = 64;
    // До 48 × 48 блоков при максимальном отдалении с запасом для прокрутки и дорог.
    static constexpr std::size_t defaultCapacity = 48 * 48;

    explicit TerrainCache(std::size_t capacity = defaultCapacity);
    TerrainCache(const TerrainCache&) = delete;
    TerrainCache& operator=(const TerrainCache&) = delete;

    // Возвращает true, если нужно собрать окно заново. Для текущего окна
    // передаём тот же запас, что при assemble, чтобы сохранить охват дорог.
    bool configure(uint64_t seed, const TerrainSettings& settings, World* window = nullptr, int32_t padding = 0,
                   float populationDensity = kDefaultPopulationDensity);
    // Для миниатюры достаточно рельефа, водоёмов и русел.
    [[nodiscard]] bool assembleLandscape(GridOrigin origin, GridSize size, World& world);
    // Начальный участок с запасом kSeaSpan. Обновляется только при показе миниатюры.
    [[nodiscard]] const World* minimap(GridSize area);
    // Для дорог учитываем только районы, затрагивающие изображение внутри запаса.
    [[nodiscard]] bool assemble(GridOrigin origin, GridSize size, World& world, int32_t padding = 0);

    [[nodiscard]] std::size_t size() const { return tiles_.size(); }
    [[nodiscard]] std::size_t generatedTiles() const { return generated_; }

private:
    using Key = std::pair<int32_t, int32_t>;
    struct Tile {
        Terrain terrain;
        std::list<Key>::iterator position;
        TerrainSettings settings;
    };

    const Terrain* tile(Key key);

    RoadCache roads_;
    GenerationRequest request_;
    std::size_t capacity_;
    std::size_t generated_ = 0;
    std::list<Key> recent_;
    std::map<Key, Tile> tiles_;
    World start_;
    TerrainSettings startSettings_;
};

} // namespace genesis
