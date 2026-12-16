#pragma once

#include <cstdint>

#include "genesis/world.hpp"
#include "genesis/world_spec.hpp"

namespace genesis {

// Ссылки на общие события действительны только в пределах одной попытки.
struct GenContext {
    const WorldSpec& spec;
    EventId terrain = kNoEvent;
    EventId water = kNoEvent;
    EventId atmosphere = kNoEvent;
    EventId hydrology = kNoEvent;
    EventId land = kNoEvent;
};

class Stage {
public:
    virtual ~Stage() = default;
    virtual void apply(World& draft, GenContext& context) const = 0;
};

struct HydrologyStage final : Stage {
    void apply(World& world, GenContext& context) const override;
};

struct ResourceStage final : Stage {
    void apply(World& world, GenContext& context) const override;
};

struct SettlementStage final : Stage {
    void apply(World& world, GenContext& context) const override;
};

struct TradeStage final : Stage {
    void apply(World& world, GenContext& context) const override;
};

struct RoadStage final : Stage {
    void apply(World& world, GenContext& context) const override;
};

[[nodiscard]] int32_t oppositeBank(const World& world, int32_t cell, int32_t river);

// Одинаковые настройки можно использовать для нескольких независимых попыток.
class Pipeline {
public:
    explicit Pipeline(const WorldSpec& spec) : spec_(spec) {}
    [[nodiscard]] World run(uint64_t seed) const;

private:
    WorldSpec spec_;
};

} // namespace genesis
