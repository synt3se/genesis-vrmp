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
    EventId land = kNoEvent;
};

class Stage {
public:
    virtual ~Stage() = default;
    virtual void apply(World& draft, GenContext& context) const = 0;
};

// Одинаковые настройки можно использовать для нескольких независимых попыток.
class Pipeline {
public:
    explicit Pipeline(const WorldSpec& spec) : spec_(spec) {}
    [[nodiscard]] World run(uint64_t seed) const;

private:
    WorldSpec spec_;
};

} // namespace genesis
