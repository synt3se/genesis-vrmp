#include "pipeline.hpp"

#include <algorithm>
#include <initializer_list>

#include "nature.hpp"

namespace genesis {
namespace {

// К этому моменту обе ветви, рельеф и осадки, готовы. В журнале сохраняется
// одинаковый порядок событий независимо от того, какая из них изменилась.
void recordEnvironment(World& world, GenContext& context) {
    world.log = CausalLog(world.size.area());
    context.terrain = world.log.append(ReliefFormed{world.seed});
    const WaterClassified water{context.spec.waterFraction, world.water.level()};
    context.water = world.log.append(water, {context.terrain});

    const auto& climate = context.spec.climate;
    const AtmosphereCalculated event{climate.wind, climate.biomeScale};
    context.atmosphere = climate.wind == 0
        ? world.log.append(event, {context.terrain})
        : world.log.append(event, {context.terrain, context.water});
    recordRivers(world, context);
}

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

void buildBiomes(World& world, const GenContext& context) {
    world.biomes.ground.assign(world.size.area(), Biome::Grassland);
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

} // namespace

bool Pipeline::changed(GenerationStage stage) const {
    return std::find(changes.begin(), changes.end(), stage) != changes.end();
}

void Pipeline::evaluate(const GenerationRequest& request, bool restart) {
    using S = GenerationStage;
    auto& world = result.world;
    const auto previous = result.request;
    const auto& old = previous.spec;
    const auto& spec = request.spec;
    const bool resized = spec.width != world.size.width || spec.height != world.size.height;
    const bool newMap = restart || resized || request.seed != world.seed;
    result.request = request;
    world.size = {spec.width, spec.height};
    world.seed = request.seed;
    changes.clear();

    // Узлы перечислены в топологическом порядке. Изменение любого входа
    // распространяется на зависимые узлы за один проход по графу.
    const auto affected = [&](S stage, std::initializer_list<S> inputs, bool settingsChanged = false,
                              bool enabled = true, bool wasEnabled = true) {
        const bool upstream = std::any_of(inputs.begin(), inputs.end(), [&](S s) { return changed(s); });
        const bool run = enabled && (settingsChanged || upstream || !wasEnabled);
        const bool clear = !enabled && wasEnabled;
        if (run || clear) {
            changes.push_back(stage);
        }
        return run || clear;
    };

    if (affected(S::Terrain, {}, newMap || spec.terrain != old.terrain)) {
        world.terrain = buildTerrain(world.size, world.seed, spec.terrain);
    }
    if (affected(S::Water, {S::Terrain}, spec.waterFraction != old.waterFraction)) {
        world.water = WaterBodies(world.size, world.terrain.elevation, spec.waterFraction);
    }
    const auto& climate = spec.climate;
    if (affected(S::Temperature, {S::Terrain}, climate.temperature != old.climate.temperature)) {
        world.atmosphere.temperature = buildTemperature(world.terrain, climate.temperature);
    }
    // При штиле осадки не зависят от границы воды.
    const auto rainInput = climate.wind == 0 ? S::Terrain : S::Water;
    if (affected(S::Precipitation, {rainInput},
                 climate.wind != old.climate.wind || climate.biomeScale != old.climate.biomeScale)) {
        world.atmosphere.precipitation = buildPrecipitation(world.size, world.seed, climate,
                                                           world.terrain, world.water);
    }
    if (affected(S::Drainage, {S::Terrain, S::Water})) {
        routeDrainage(world.size, world.terrain, world.water, world.hydro, drainageOrder_);
    }
    if (affected(S::Rivers, {S::Drainage, S::Precipitation})) {
        accumulateFlow(world.terrain, world.atmosphere.precipitation, drainageOrder_, world.hydro);
        recordEnvironment(world, context_);
        afterRivers_ = world.log.events().size();
    }
    if (affected(S::Relief, {S::Terrain, S::Water})) {
        measureRelief(world.size, world.terrain, world.water, world.land);
    }
    if (affected(S::Freshwater, {S::Rivers, S::Water, S::Terrain})) {
        locateFreshwater(world.size, world.terrain, world.water, world.hydro, world.land);
    }
    if (affected(S::Moisture, {S::Temperature, S::Precipitation, S::Freshwater})) {
        updateMoisture(world.water, world.atmosphere, world.land);
    }
    if (affected(S::Biomes, {S::Relief, S::Moisture, S::Temperature, S::Precipitation})) {
        world.log.truncate(afterRivers_);
        context_.land = world.log.append(LandAssessed{}, {context_.terrain, context_.water,
                                                         context_.atmosphere, context_.hydrology});
        buildBiomes(world, context_);
        afterBiomes_ = world.log.events().size();
        afterResources_ = afterBiomes_;
    }

    const auto features = request.features;
    const auto before = previous.features;
    if (affected(S::Resources, {S::Biomes, S::Rivers}, false, features.resources, before.resources)) {
        world.log.truncate(afterBiomes_);
        if (features.resources) {
            ResourceStage{}.apply(world, context_);
        }
        afterResources_ = world.log.events().size();
    }
    // Даже при выключенном промысле деревни и инспектор читают поля каждой клетки.
    if (!features.resources && (resized || changed(S::Resources))) {
        world.resource.assign(world.size.area(), Resource::None);
        world.patch.assign(world.size.area(), -1);
    }
    if (affected(S::Villages, {S::Biomes, S::Resources, S::Rivers}, spec.cityCount != old.cityCount,
                 features.villages, before.villages)) {
        world.log.truncate(afterResources_);
        world.cities.clear();
        world.settlements.clear();
        if (features.villages) {
            SettlementStage{}.apply(world, context_);
        }
    }
    const bool market = features.resources && features.villages;
    const bool hadMarket = before.resources && before.villages;
    if (affected(S::Trade, {S::Villages}, false, market, hadMarket)) {
        world.trades.clear();
        if (market) {
            TradeStage{}.apply(world, context_);
        }
    }
    if (affected(S::Roads, {S::Trade, S::Relief, S::Rivers}, false, market, hadMarket)) {
        world.roads.clear();
        if (market) {
            RoadStage{}.apply(world, context_);
        }
    }
}

} // namespace genesis
