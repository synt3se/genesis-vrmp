#pragma once

#include <cstddef>
#include <functional>

namespace genesis {

// Синхронно обрабатывает непересекающиеся диапазоны [begin, end) клеток.
// Вызовы могут идти параллельно. Исключение передаётся вызывающему потоку после завершения всех диапазонов.
void forCellRanges(std::size_t count, const std::function<void(std::size_t, std::size_t)>& process);

} // namespace genesis
