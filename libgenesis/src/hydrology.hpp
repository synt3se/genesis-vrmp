#pragma once

#include <span>

#include "genesis/world.hpp"

namespace genesis {

// Строгий минимум на суше с низкой влажностью и полным кольцом соседей.
bool drainsIntoGround(const World& world, int32_t cell);

// D8 по служебной поверхности. Если спуска нет, возвращает -1.
int32_t steepestNeighbor(GridSize size, int32_t cell, std::span<const double> surface);

// Порядок клеток суши от выходов к истокам, направления уже заполнены.
void accumulateFlow(World& world, std::span<const int32_t> order);

} // namespace genesis
