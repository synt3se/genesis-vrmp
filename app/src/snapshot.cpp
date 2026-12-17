#include "snapshot.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <locale>
#include <string>
#include <utility>

namespace genesis {
namespace {

bool tag(std::istream& in, const char* expected) {
    std::string actual;
    return (in >> actual) && actual == expected;
}

bool unitRange(double value) {
    return value >= 0.0 && value <= 1.0;
}

bool section(std::istream& in, const char* name, int maximum, int& count) {
    return tag(in, name) && (in >> count) && count >= 0 && count <= maximum;
}

bool readCell(std::istream& in, int32_t count, int32_t& cell) {
    return (in >> cell) && cell >= 0 && cell < count;
}

bool adjacent(int32_t first, int32_t second, int32_t width) {
    const int dx = std::abs(first % width - second % width);
    const int dy = std::abs(first / width - second / width);
    return std::max(dx, dy) == 1;
}

} // namespace

bool readSnapshot(std::istream& in, Snapshot& target) {
    int version = 0;
    if (!tag(in, "GENESIS_VISUAL_MAP") || !(in >> version) || version != 2 || !tag(in, "world")) {
        return false;
    }
    // Сначала проверяем весь файл. При ошибке открытая карта остаётся доступной.
    Snapshot map;
    if (!(in >> map.width >> map.height) || map.width < 1 || map.width > 256 ||
        map.height < 1 || map.height > 256) {
        return false;
    }
    in >> std::ws;
    // В заголовке v2 после seed записана прежняя доля воды. Для просмотра нужны только готовые отметки.
    double legacyFraction = 0.0;
    if (in.peek() == '-' || !(in >> map.seed >> legacyFraction >> map.seaLevel) ||
        !unitRange(legacyFraction) || !unitRange(map.seaLevel)) {
        return false;
    }
    const int32_t cells = map.width * map.height;
    int count = 0;
    if (!section(in, "cells", cells, count) || count != cells) { return false; }
    map.elevation.resize(cells);
    map.water.resize(cells);
    map.depths.resize(cells);
    for (int32_t i = 0; i < cells; ++i) {
        int surface = 0;
        if (!(in >> map.elevation[i] >> surface >> map.depths[i]) ||
            !unitRange(map.elevation[i]) || !unitRange(map.depths[i]) ||
            surface < 0 || surface > 9) {
            return false;
        }
        // В формате v2 метки 0 и 1 обозначают море и озеро, остальные — сушу.
        map.water[i] = surface == 0 ? WaterKind::Ocean : surface == 1 ? WaterKind::Lake : WaterKind::Dry;
    }
    if (!section(in, "rivers", cells, count)) { return false; }
    // Проверяем оставшуюся секцию старого формата, не загружая её в модель.
    for (int i = 0; i < count; ++i) {
        int32_t from, to;
        float width;
        if (!readCell(in, cells, from) || !readCell(in, cells, to) ||
            !adjacent(from, to, map.width) || !(in >> width) || !std::isfinite(width) || width <= 0.0f) {
            return false;
        }
    }
    if (!tag(in, "end")) { return false; }
    in >> std::ws;
    if (!in.eof() || in.bad()) { return false; }
    target = std::move(map);
    return true;
}

bool loadDemoMap(const char* path, Snapshot& target) {
    if (!path) { return false; }
    const std::u8string utf8(path, path + std::char_traits<char>::length(path));
    std::ifstream in{std::filesystem::path(utf8)};
    in.imbue(std::locale::classic());
    return readSnapshot(in, target);
}

} // namespace genesis
