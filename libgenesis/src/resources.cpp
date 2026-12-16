#include "pipeline.hpp"

#include <vector>

#include "genesis/rng.hpp"
#include "noise.hpp"

namespace genesis {
namespace {

bool accessibleCoast(const World& world, int32_t cell) {
    for (const int32_t next : neighbors4(world.size, cell)) {
        if (next >= 0 && !world.isWater(next) && !world.hydro.isRiver(next)) {
            return true;
        }
    }
    return false;
}

// Один промысел может занимать много клеток. Обход по строкам даёт ему минимальный индекс.
void groupPatches(World& world) {
    std::vector<int32_t> pending;
    for (int32_t start = 0; start < world.size.area(); ++start) {
        const auto kind = world.resource[start];
        if (kind == Resource::None || world.patch[start] >= 0) {
            continue;
        }
        pending.push_back(start);
        world.patch[start] = start;
        while (!pending.empty()) {
            const int32_t cell = pending.back();
            pending.pop_back();
            for (const int32_t next : neighbors4(world.size, cell)) {
                if (next >= 0 && world.patch[next] < 0 && world.resource[next] == kind) {
                    world.patch[next] = start;
                    pending.push_back(next);
                }
            }
        }
    }
}

} // namespace

void ResourceStage::apply(World& world, GenContext& context) const {
    world.resource.assign(world.size.area(), Resource::None);
    world.patch.assign(world.size.area(), -1);
    const auto ore = oreNoise(world.size, world.seed);
    auto fish = stream(world.seed, "fish");
    auto timber = stream(world.seed, "timber");
    auto stone = stream(world.seed, "stone");
    for (int32_t i = 0; i < world.size.area(); ++i) {
        auto& kind = world.resource[i];
        if (world.isWater(i)) {
            if (accessibleCoast(world, i) && fish.unit() < .15) {
                kind = Resource::Fish;
                world.log.append(ResourceFound{i, kind}, {context.water, context.hydrology});
            }
            continue;
        }
        if (world.hydro.isRiver(i)) {
            continue;
        }
        // Снежный покров скрывает породу на карте, но не уничтожает месторождение.
        const auto ground = world.groundAt(i);
        if (ground == Biome::Forest && timber.unit() < .12) {
            kind = Resource::Timber;
        } else if ((ground == Biome::Hills || ground == Biome::Mountain) && ore[i] > .60f) {
            kind = Resource::Ore;
        } else if (ground == Biome::Mountain && stone.unit() < .08) {
            kind = Resource::Stone;
        }
        if (kind != Resource::None) {
            world.log.append(ResourceFound{i, kind}, {world.log.groundEventAt(i), context.hydrology});
        }
    }
    groupPatches(world);
}

} // namespace genesis
