#include "genesis/visual_map.hpp"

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

bool loadDemoMap(const char* path, VisualMap& target) {
    if (!path) { return false; }
    const std::u8string utf8(path, path + std::char_traits<char>::length(path));
    std::ifstream in{std::filesystem::path(utf8)};
    in.imbue(std::locale::classic());
    int version = 0;
    if (!tag(in, "GENESIS_VISUAL_MAP") || !(in >> version) || version != 1 || !tag(in, "world")) {
        return false;
    }
    // Сначала проверяем весь файл. При ошибке открытая карта остаётся доступной.
    VisualMap map;
    auto& terrain = map.terrain;
    auto& spec = terrain.spec;
    if (!(in >> spec.width >> spec.height) || spec.width < 1 || spec.width > 256 ||
        spec.height < 1 || spec.height > 256) {
        return false;
    }
    in >> std::ws;
    if (in.peek() == '-' || !(in >> terrain.seed >> spec.waterFraction >> terrain.seaLevel) ||
        !unitRange(spec.waterFraction) || !unitRange(terrain.seaLevel)) {
        return false;
    }
    const int32_t cells = spec.width * spec.height;
    int count = 0;
    if (!section(in, "cells", cells, count) || count != cells) { return false; }
    terrain.elevation.resize(cells);
    terrain.biome.resize(cells);
    map.depths.resize(cells);
    map.resource.resize(cells);
    for (int32_t i = 0; i < cells; ++i) {
        int biome = 0;
        int resource = 0;
        if (!(in >> terrain.elevation[i] >> biome >> map.depths[i] >> resource) ||
            !unitRange(terrain.elevation[i]) || !unitRange(map.depths[i]) ||
            biome < 0 || biome >= kBiomeCount || resource < 0 || resource >= kResourceCount) {
            return false;
        }
        terrain.biome[i] = static_cast<Biome>(biome);
        map.resource[i] = static_cast<Resource>(resource);
    }
    if (!section(in, "cities", cells, count)) { return false; }
    map.cities.resize(count);
    for (auto& city : map.cities) {
        if (!readCell(in, cells, city)) { return false; }
    }
    if (!section(in, "roads", cells, count)) { return false; }
    map.roads.resize(count);
    for (auto& road : map.roads) {
        int length = 0;
        if (!(in >> length) || length < 2 || length > cells) { return false; }
        road.resize(length);
        for (int i = 0; i < length; ++i) {
            if (!readCell(in, cells, road[i]) || (i > 0 && !adjacent(road[i - 1], road[i], spec.width))) {
                return false;
            }
        }
    }
    if (!section(in, "rivers", cells, count)) { return false; }
    map.rivers.resize(count);
    for (auto& river : map.rivers) {
        if (!readCell(in, cells, river.from) || !readCell(in, cells, river.to) ||
            !adjacent(river.from, river.to, spec.width) || !(in >> river.width) ||
            !std::isfinite(river.width) || river.width <= 0.0f) {
            return false;
        }
    }
    if (!tag(in, "end")) { return false; }
    in >> std::ws;
    if (!in.eof() || in.bad()) { return false; }
    target = std::move(map);
    return true;
}

} // namespace genesis
