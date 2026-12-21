#include "settings.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <iomanip>
#include <istream>
#include <locale>
#include <ostream>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>

namespace genesis {
namespace {

constexpr std::array<std::string_view, 6> kLayers{
    "terrain", "elevation", "water", "continentalness", "erosion", "peaksValleys"
};
constexpr std::array<std::string_view, 3> kModes{"normal", "temperature", "humidity"};
constexpr int kVersion = 9;

constexpr const auto& names(MapLayer) { return kLayers; }
constexpr const auto& names(MapMode) { return kModes; }

std::optional<InputError> validate(const Settings& settings) {
    if (auto error = validateWorldSpec(settings.generation.spec)) { return error; }
    const auto& display = settings.display;
    if (static_cast<std::size_t>(display.layer) >= kLayers.size()) {
        return InputError{"layer", "Неизвестный слой карты."};
    }
    if (static_cast<std::size_t>(display.mode2D) >= kModes.size()) {
        return InputError{"mode2D", "Неизвестный режим 2D-карты."};
    }
    if (!limits::Range<float>{0.f, 1.f}.contains(display.climateOpacity)) {
        return InputError{"climateOpacity", "Непрозрачность климатического слоя должна быть от 0 до 1."};
    }
    if (!limits::Range<float>{0.f, 80.f}.contains(display.style.reliefExaggeration)) {
        return InputError{"reliefExaggeration", "Масштаб Z должен быть от 0 до 80."};
    }
    if (!limits::Range<float>{0.f, 1.f}.contains(display.style.ambient)) {
        return InputError{"ambient", "Освещённость должна быть от 0 до 1."};
    }
    return {};
}

// Для полей, которых нет в старых версиях, остаются начальные значения Settings.
void fields(auto& settings, int version, auto field) {
    auto row = [&](std::string_view name, auto& values) {
        std::apply([&](auto&... v) { field(name, v...); }, values);
    };
    auto& spec = settings.generation.spec;
    auto& t = spec.terrain;
    auto& s = t.splines;
    field("seed", settings.generation.seed);
    field("width", spec.width);
    field("height", spec.height);
    if (version >= 9) { field("populationDensity", spec.populationDensity); }
    field("continentalnessScale", t.continentalnessScale);
    field("erosionScale", t.erosionScale);
    field("peaksValleysScale", t.peaksValleysScale);
    if (version >= 2) {
        field("temperatureScale", t.temperatureScale);
        field("humidityScale", t.humidityScale);
    }
    if (version >= 6) { field("baseTemperature", t.baseTemperature); }
    if (version >= 7) { field("seasonalOffset", t.seasonalOffset); }
    field("erosionBias", t.erosionBias);
    row("continentalness", s.continentalness);
    row("erosion", s.erosion);
    row("peaksValleys", s.peaksValleys);
    field("heights");
    for (auto& section : s.heights) {
        for (auto& profile : section) { row("", profile); }
    }
    auto& d = settings.display;
    field("layer", d.layer);
    if (version >= 2) { field("mode2D", d.mode2D); }
    if (version >= 3) { field("climateOpacity", d.climateOpacity); }
    field("threeD", d.threeD);
    field("wireframe", d.wireframe);
    if (version >= 4) { field("resources", d.resources); }
    if (version >= 5) { field("flowArrows", d.flowArrows); }
    if (version >= 8) { field("settlements", d.settlements); }
    field("reliefExaggeration", d.style.reliefExaggeration);
    field("ambient", d.style.ambient);
    field("end");
}

bool tag(std::istream& in, std::string_view name) {
    std::string token;
    return (in >> std::setw(64) >> token) && token == name;
}

template<class T>
bool readValue(std::istream& in, T& value) {
    std::string token;
    if (!(in >> std::setw(64) >> token) || token.size() == 64) { return false; }
    if constexpr (std::is_enum_v<T>) {
        const auto& options = names(value);
        const auto found = std::ranges::find(options, token);
        if (found == options.end()) { return false; }
        value = static_cast<T>(found - options.begin());
        return true;
    } else if constexpr (std::is_same_v<T, bool>) {
        value = token == "1";
        return value || token == "0";
    } else {
        const char* end = token.data() + token.size();
        const auto [pos, error] = std::from_chars(token.data(), end, value);
        return error == std::errc{} && pos == end;
    }
}

template<class T>
void appendValue(std::string& text, T value) {
    if (text.back() != '\n') { text += ' '; }
    if constexpr (std::is_enum_v<T>) {
        text += names(value)[static_cast<std::size_t>(value)];
    } else if constexpr (std::is_same_v<T, bool>) {
        text += value ? '1' : '0';
    } else {
        char buffer[64];
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
        text.append(buffer, result.ptr);
    }
}

} // namespace

std::optional<InputError> readSettings(std::istream& in, Settings& target) {
    std::istream data(in.rdbuf());
    data.imbue(std::locale::classic());
    int version = 0;
    if (!in || !tag(data, "GENESIS_SETTINGS") || !readValue(data, version) || version < 1 || version > kVersion) {
        return InputError{"settings", "Поддерживаются версии GENESIS_SETTINGS от 1 до " +
                                     std::to_string(kVersion) + "."};
    }
    Settings candidate;
    std::optional<InputError> error;
    fields(candidate, version, [&](std::string_view name, auto&... values) {
        if (error) { return; }
        if ((!name.empty() && !tag(data, name)) || !(readValue(data, values) && ...)) {
            error = InputError{std::string(name.empty() ? "heights" : name), "Поле пропущено или повреждено."};
        }
    });
    if (error) { return error; }
    data >> std::ws;
    if (!data.eof() || data.bad()) { return InputError{"settings", "Лишние данные после конца файла."}; }
    if (auto invalid = validate(candidate)) { return invalid; }
    target = candidate;
    return {};
}

std::optional<InputError> writeSettings(std::ostream& out, const Settings& settings) {
    if (auto error = validate(settings)) { return error; }
    std::string text = "GENESIS_SETTINGS " + std::to_string(kVersion) + '\n';
    fields(settings, kVersion, [&](std::string_view name, const auto&... values) {
        text += name;
        (appendValue(text, values), ...);
        text += '\n';
    });
    if (!out.write(text.data(), static_cast<std::streamsize>(text.size()))) {
        return InputError{"settings", "Не удалось записать настройки."};
    }
    return {};
}

} // namespace genesis
