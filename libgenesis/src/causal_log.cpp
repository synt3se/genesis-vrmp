#include "genesis/causal_log.hpp"

#include <algorithm>
#include <cassert>
#include <utility>

namespace genesis {

CausalLog::CausalLog(int32_t cells) : cells_(cells) {
    events_.reserve(cells + 4);
}

EventId CausalLog::append(EventData data, std::vector<EventId> because) {
    const auto id = static_cast<EventId>(events_.size());
    // Все основания уже существуют. Такое ограничение исключает цикл в истории.
    assert(std::all_of(because.begin(), because.end(), [id](EventId p) { return p >= 0 && p < id; }));

    if (const auto* ground = std::get_if<GroundChosen>(&data)) {
        cells_[ground->cell].ground = id;
    } else if (const auto* snow = std::get_if<SnowFormed>(&data)) {
        cells_[snow->cell].snow = id;
    } else if (const auto* river = std::get_if<RiverFormed>(&data)) {
        cells_[river->cell].river = id;
    } else if (const auto* resource = std::get_if<ResourceFound>(&data)) {
        cells_[resource->cell].resource = id;
    }
    events_.push_back({std::move(data), std::move(because)});
    return id;
}

GroundRule CausalLog::groundRuleAt(int32_t cell) const {
    const EventId id = groundEventAt(cell);
    return id == kNoEvent ? GroundRule::None : std::get<GroundChosen>(events_[id].data).rule;
}

} // namespace genesis
