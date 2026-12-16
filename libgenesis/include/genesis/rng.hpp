#pragma once

#include <cstdint>
#include <string_view>

namespace genesis {

// FNV-1a 64. Байты через unsigned char: char на x86 знаковый, на ARM нет, и хеши бы разошлись
constexpr uint64_t fnv1a64(std::string_view text) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (const unsigned char c : text) {
        h ^= c;
        h *= 0x100000001b3ull;
    }
    return h;
}

// Финализатор SplitMix64: биекция на uint64, соседние входы дают несвязанные выходы
constexpr uint64_t mix64(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

// SplitMix64 со своими распределениями: распределения из <random> зависят от стандартной
// библиотеки, и один seed дал бы разные карты на libstdc++ и libc++
class Rng {
public:
    explicit constexpr Rng(uint64_t seed) : state_(seed) {}

    constexpr uint64_t next() {
        state_ += 0x9e3779b97f4a7c15ull;
        return mix64(state_);
    }

    // Равномерно в [0, bound). bound == 0 - ошибка программиста
    uint32_t below(uint32_t bound);

    // Равномерно в [0, 1)
    double unit();

private:
    uint64_t state_ = 0;
};

// Именованный поток: стадия получает одни и те же числа, сколько бы ни потратили другие стадии
Rng stream(uint64_t master, std::string_view name);

} // namespace genesis
