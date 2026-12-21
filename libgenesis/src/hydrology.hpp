#pragma once

#include <span>

#include "genesis/world.hpp"

namespace genesis {

// Заполняет начальную поверхность обхода. До выделения русел массив
// channel служит маской выходов, с которых начинается обход.
void initializeFlood(World& world, bool scrolling);

// D8 по служебной поверхности. Если спуска нет, возвращает -1.
int32_t steepestNeighbor(GridSize size, int32_t cell, std::span<const double> surface);

// Направления и порядок обхода уже заполнены.
void accumulateFlow(World& world);

} // namespace genesis
