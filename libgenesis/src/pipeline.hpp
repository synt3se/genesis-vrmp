#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "genesis/generation.hpp"

namespace genesis {

struct GenContext {
    const WorldSpec& spec;
    EventId terrain = kNoEvent;
    EventId water = kNoEvent;
    EventId atmosphere = kNoEvent;
    EventId hydrology = kNoEvent;
    EventId land = kNoEvent;
};

struct ResourceStage {
    void apply(World& world, GenContext& context) const;
};

struct SettlementStage {
    void apply(World& world, GenContext& context) const;
};

struct TradeStage {
    void apply(World& world, GenContext& context) const;
};

struct RoadStage {
    void apply(World& world, GenContext& context) const;
};

[[nodiscard]] int32_t oppositeBank(const World& world, int32_t cell, int32_t river);
void recordRivers(World& world, GenContext& context);

class Pipeline {
public:
    Pipeline() { result.request.features = {false, false}; }
    Pipeline(const Pipeline&) = delete;
    Pipeline& operator=(const Pipeline&) = delete;

    [[nodiscard]] std::optional<InputError> run(const GenerationRequest& request, bool restart);
    [[nodiscard]] bool changed(GenerationStage stage) const;

    GenerationOutcome result;
    std::vector<GenerationStage> changes;

private:
    void evaluate(const GenerationRequest& request, bool restart);

    GenContext context_{result.request.spec};
    std::vector<int32_t> drainageOrder_;
    std::size_t afterRivers_ = 0;
    std::size_t afterBiomes_ = 0;
    std::size_t afterResources_ = 0;
};

} // namespace genesis
