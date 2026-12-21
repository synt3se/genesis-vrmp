#pragma once

#include <cstdint>
#include <map>
#include <string_view>
#include <vector>

#include "genesis/cell_phenomena.hpp"
#include "genesis/climate.hpp"
#include "genesis/grid.hpp"
#include "genesis/hydrology.hpp"
#include "genesis/settlements.hpp"
#include "genesis/terrain_splines.hpp"
#include "genesis/water_bodies.hpp"

namespace genesis {

inline constexpr std::string_view GEN_VERSION = "v3";

struct TerrainSample {
    float continentalness = 0.f;
    float erosion = 0.f;  // С учётом смещения, как на входе сплайна.
    float peaksValleys = 0.f;
    float temperatureNoise = 0.f;
    float humidityNoise = 0.f;

    bool operator==(const TerrainSample&) const = default;
};

[[nodiscard]] float terrainHeight(TerrainSample sample);
[[nodiscard]] float terrainHeight(TerrainSample sample, const TerrainSplines& splines);
[[nodiscard]] CellPhenomena terrainPhenomena(const TerrainSample& sample, float elevation, float seaLevel,
                                            float baseTemperature = Climate::defaultBaseTemperature,
                                            float seasonalOffset = 0.f);

struct Terrain {
    std::vector<float> elevation;
    std::vector<TerrainSample> samples;
    std::vector<CellPhenomena> phenomena;
    float baseTemperature = Climate::defaultBaseTemperature;
    float seasonalOffset = 0.f;
    std::vector<Climate> climate; // До сезонной поправки.
    // Эти два слоя заполняются после определения берегов всего участка.
    std::vector<Biome> biomes;
    std::vector<Resource> potentialResources;
};

struct World {
    GridSize size{};
    uint64_t seed = 0;
    std::string_view version = GEN_VERSION;

    Terrain terrain;
    WaterBodies water;
    GridOrigin origin{};
    Hydrology hydro;
    std::vector<Settlement> settlements;
    std::vector<Road> roads;
    std::map<int32_t, VillageSupply> supplies; // По индексу центра деревни.
    float populationDensity = kDefaultPopulationDensity;
    std::vector<SettlementSite> settlementSites;

    [[nodiscard]] bool isWater(int32_t cell) const { return water.at(cell) != WaterKind::Dry; }
    [[nodiscard]] bool isSea(int32_t cell) const { return water.at(cell) == WaterKind::Sea; }

    // Условия генерации и текущая погода с сезонной поправкой.
    [[nodiscard]] Climate generationClimateAt(int32_t cell) const;
    [[nodiscard]] Climate climateAt(int32_t cell) const;
    [[nodiscard]] Biome biomeAt(int32_t cell) const;
    // Участок до выпадения снега и доступный сейчас ресурс.
    [[nodiscard]] Resource potentialResourceAt(int32_t cell) const;
    [[nodiscard]] Resource resourceAt(int32_t cell) const;
    [[nodiscard]] CellPhenomena phenomenaAt(int32_t cell) const;
    [[nodiscard]] bool hasSnow(int32_t cell) const {
        return !terrain.phenomena.empty() && terrain.phenomena[cell].has(CellPhenomenon::Snow);
    }
    [[nodiscard]] bool hasIce(int32_t cell) const { return phenomenaAt(cell).has(CellPhenomenon::Ice); }

    [[nodiscard]] float waterDepthAt(int32_t cell) const {
        // У затопленной клетки на отметке уровня глубина может быть нулевой.
        return isWater(cell) ? *water.level() - terrain.elevation[cell] : 0.0f;
    }
};

} // namespace genesis
