#include "pipeline.hpp"

#include "nature.hpp"

namespace genesis {
namespace {

class TerrainStage final : public Stage {
public:
    void apply(World& world, GenContext& context) const override {
        world.terrain = buildTerrain(world.size, world.seed, context.spec.terrain);
        context.terrain = world.log.append(ReliefFormed{world.seed});
    }
};

class WaterStage final : public Stage {
public:
    void apply(World& world, GenContext& context) const override {
        const double limit = context.spec.waterFraction;
        world.water = WaterBodies(world.size, world.terrain.elevation, limit);
        context.water = world.log.append(WaterClassified{limit, world.water.level()}, {context.terrain});
    }
};

class AtmosphereStage final : public Stage {
public:
    void apply(World& world, GenContext& context) const override {
        const auto& climate = context.spec.climate;
        world.atmosphere = buildAtmosphere(world.size, world.seed, climate, world.terrain, world.water);

        // Перенос осадков учитывает поверхность водоёмов только при ветре.
        const AtmosphereCalculated event{climate.wind, climate.biomeScale};
        context.atmosphere = climate.wind == 0
            ? world.log.append(event, {context.terrain})
            : world.log.append(event, {context.terrain, context.water});
    }
};

class SiteStage final : public Stage {
public:
    void apply(World& world, GenContext& context) const override {
        world.land = inspectLand(world.size, world.terrain, world.water, world.atmosphere, world.hydro);
        context.land = world.log.append(LandAssessed{}, {context.terrain, context.water,
                                                          context.atmosphere, context.hydrology});
    }
};

void recordGround(CausalLog& log, const GroundChosen& choice, const GenContext& context) {
    // Учитываем только данные, нужные сработавшему правилу. Например, у гор нет
    // зависимости от осадков через влажность почвы.
    switch (choice.rule) {
    case GroundRule::Cliff:
    case GroundRule::Massif:
    case GroundRule::Beach:
        log.append(choice, {context.terrain, context.water});
        break;
    case GroundRule::Swamp:
        log.append(choice, {context.water, context.land});
        break;
    case GroundRule::Forest:
    case GroundRule::Desert:
        log.append(choice, {context.land, context.atmosphere});
        break;
    case GroundRule::Hills:
    case GroundRule::Grassland:
        log.append(choice, {context.land});
        break;
    case GroundRule::None:
        break;
    }
}

class BiomeStage final : public Stage {
public:
    void apply(World& world, GenContext& context) const override {
        world.biomes.ground.resize(world.size.area(), Biome::Grassland);
        world.biomes.snow.assign(world.size.area(), 0);

        for (int32_t cell = 0; cell < world.size.area(); ++cell) {
            if (world.isWater(cell)) {
                continue;
            }
            const auto [ground, rule] = classifyLand(world, cell);
            world.biomes.ground[cell] = ground;
            recordGround(world.log, {cell, rule, world.terrain.elevation[cell], world.terrain.uplift[cell]},
                         context);

            // Оба решения пишем сразу, но снег не зависит от того, что лежит под ним.
            if (const auto snow = snowAt(world.atmosphere, cell)) {
                world.biomes.snow[cell] = 1;
                world.log.append(*snow, {context.water, context.atmosphere});
            }
        }
    }
};

} // namespace

World Pipeline::run(uint64_t seed) const {
    GenContext context{spec_};
    World world;
    world.size = {spec_.width, spec_.height};
    world.seed = seed;
    world.log = CausalLog(world.size.area());

    const TerrainStage terrain;
    const WaterStage water;
    const AtmosphereStage atmosphere;
    const HydrologyStage hydrology;
    const SiteStage site;
    const BiomeStage biomes;
    const ResourceStage resources;
    const SettlementStage settlements;
    const TradeStage trade;
    const RoadStage roads;
    const Stage* const stages[] = {&terrain, &water, &atmosphere, &hydrology, &site, &biomes,
                                   &resources, &settlements, &trade, &roads};
    for (const Stage* stage : stages) {
        stage->apply(world, context);
    }
    return world;
}

} // namespace genesis
