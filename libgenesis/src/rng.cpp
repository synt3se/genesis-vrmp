#include "genesis/rng.hpp"

#include <cassert>

namespace genesis {

uint32_t Rng::below(uint32_t bound) {
    assert(bound > 0 && "below(0): пустой диапазон");
    // Метод Лемира: старшая половина произведения 32-битного числа на bound.
    // Значения с младшей половиной меньше 2^32 mod bound отбрасываются, иначе малые числа чаще
    uint64_t product = uint64_t{static_cast<uint32_t>(next() >> 32)} * bound;
    auto low = static_cast<uint32_t>(product);
    if (low < bound) {
        const uint32_t threshold = static_cast<uint32_t>(0u - bound) % bound;
        while (low < threshold) {
            product = uint64_t{static_cast<uint32_t>(next() >> 32)} * bound;
            low = static_cast<uint32_t>(product);
        }
    }
    return static_cast<uint32_t>(product >> 32);
}

double Rng::unit() {
    // 53 старших бита: ровно столько помещается в мантиссу double, деление на 2^53 точное
    return static_cast<double>(next() >> 11) * 0x1.0p-53;
}

Rng stream(uint64_t master, std::string_view name) {
    return Rng(mix64(master ^ fnv1a64(name)));
}

} // namespace genesis
