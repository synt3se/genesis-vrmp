#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace genesis {

struct World;

inline constexpr int32_t kWaterOutlet = -2;
inline constexpr int32_t kInlandSink = -3; // В сухой замкнутой впадине вода уходит в грунт.

struct RiverSegment {
    int32_t from;
    int32_t to; // Клетка суши, клетка водоёма или -1 на сухом краю карты.
    float width;

    bool operator==(const RiverSegment&) const = default;
};

struct Hydrology {
    // -1 на сухом краю конечной карты или за пределами водосбора в 2D.
    std::vector<int32_t> downstream; // Индекс соседа, kWaterOutlet в воде, kInlandSink в сухой впадине.
    std::vector<double> flow;
    std::vector<uint8_t> channel;
    std::vector<RiverSegment> rivers;
    // Суша в пределах водосбора, от выходов к истокам. Порядок обхода
    // сохраняется для повторного выделения русел при смене температуры.
    std::vector<int32_t> order;

    [[nodiscard]] bool isRiver(int32_t cell) const {
        return cell >= 0 && static_cast<std::size_t>(cell) < channel.size() && channel[cell] != 0;
    }

    [[nodiscard]] bool isInlandSink(int32_t cell) const {
        return cell >= 0 && static_cast<std::size_t>(cell) < downstream.size() && downstream[cell] == kInlandSink;
    }
};

// Конечная карта с готовыми высотами, климатическими шумами и водоёмами.
void buildHydrology(World& world);

// После изменения температуры генерации границы пустынь могут сдвинуться.
// Высоты, водоёмы и влажность должны совпадать с расчётом стока.
void refreshRiverChannels(World& world);

} // namespace genesis
