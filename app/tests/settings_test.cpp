#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>

#include "doctest.h"
#include "settings_file.hpp"

namespace genesis {
namespace {

Settings editedSettings() {
    Settings settings;
    settings.generation.seed = std::numeric_limits<uint64_t>::max();
    settings.generation.spec = {.width = 73, .height = 129, .terrain = {1702.125f, 915.f, 333.f, -.12345678f}};
    auto& splines = settings.generation.spec.terrain.splines;
    splines.continentalness[splines.coastIndex] = -.11f;
    splines.erosion[2] = .123f;
    splines.peaksValleys[1] = -.6f;
    splines.setHeight(splines.coastIndex, 0, 0, .28f);
    splines.setHeight(6, 1, 3, .74123454f);
    settings.display = {.layer = MapLayer::PeaksValleys, .style = {47.25f, .45678912f}, .threeD = true};
    return settings;
}

void checkSettings(const Settings& actual, const Settings& expected) {
    CHECK(actual.generation.seed == expected.generation.seed);
    CHECK(actual.generation.spec.width == expected.generation.spec.width);
    CHECK(actual.generation.spec.height == expected.generation.spec.height);
    CHECK(actual.generation.spec.terrain == expected.generation.spec.terrain);
    CHECK(actual.display.layer == expected.display.layer);
    CHECK(actual.display.style == expected.display.style);
    CHECK(actual.display.threeD == expected.display.threeD);
    CHECK(actual.display.wireframe == expected.display.wireframe);
}

} // namespace

TEST_CASE("Параметры генерации, сплайны и вид карты сохраняются точно и воспроизводимо") {
    auto settings = editedSettings();
    Settings loaded;
    for (auto layer : {MapLayer::Terrain, MapLayer::Elevation, MapLayer::Water, MapLayer::Continentalness,
                       MapLayer::Erosion, MapLayer::PeaksValleys}) {
        settings.display.layer = layer;
        settings.display.threeD = layer != MapLayer::Elevation;
        settings.display.wireframe = layer == MapLayer::Water;
        std::stringstream saved;
        REQUIRE_FALSE(writeSettings(saved, settings));
        REQUIRE_FALSE(readSettings(saved, loaded));
        checkSettings(loaded, settings);

        std::ostringstream repeated;
        REQUIRE_FALSE(writeSettings(repeated, loaded));
        CHECK(repeated.str() == saved.str());
    }
}

TEST_CASE("Повреждённые или недопустимые настройки не заменяют текущие") {
    const auto initial = editedSettings();
    std::ostringstream saved;
    REQUIRE_FALSE(writeSettings(saved, {}));
    const auto valid = saved.str();
    const auto reject = [&](const std::string& text) {
        auto current = initial;
        std::istringstream input{text};
        REQUIRE(readSettings(input, current));
        checkSettings(current, initial);
    };
    reject("");
    reject(valid.substr(0, valid.size() / 2));
    reject(valid + "extra");

    const auto invalidValue = [&](std::string_view key, std::string_view value) {
        CAPTURE(key);
        CAPTURE(value);
        auto text = valid;
        const auto pos = text.find(key);
        REQUIRE(pos != std::string::npos);
        const auto start = pos + key.size();
        text.replace(start, text.find_first_of(" \n", start) - start, value);
        reject(text);
    };
    invalidValue("GENESIS_SETTINGS ", "99");
    invalidValue("seed ", "-1");
    invalidValue("seed ", "18446744073709551616");
    invalidValue("width ", "32px");
    invalidValue("height ", "257");
    invalidValue("erosionBias ", "nan");
    invalidValue("erosion -1 ", "-1");
    invalidValue("heights\n", "0.1"); // Разные высоты дна в одном узле C.
    invalidValue("layer ", "unknown");
    invalidValue("threeD ", "2");
    invalidValue("reliefExaggeration ", "81");
    invalidValue("ambient ", "-0.1");
}

TEST_CASE("Запись сообщает об ошибке в настройках или в потоке") {
    std::ostringstream output;
    Settings settings;
    settings.generation.spec.terrain.splines.heights[6][1][3] = 0.f;
    CHECK(writeSettings(output, settings));
    CHECK(output.str().empty());
    output.setstate(std::ios::badbit);
    CHECK(writeSettings(output, {}));
}

TEST_CASE("Путь к настройкам допускает пробелы, кириллицу и пропущенное расширение") {
    CHECK(settingsPath("карты/первый мир") == std::filesystem::path(u8"карты/первый мир.txt"));
    CHECK(settingsPath("world.TXT") == "world.TXT");
    CHECK(settingsPath("").empty());
    CHECK(settingsPath("folder/").empty());
    CHECK(settingsPath("other.dat").empty());
}

TEST_CASE("Настройки из файла воспроизводят карту, а неудачная запись сохраняет предыдущий файл") {
    namespace fs = std::filesystem;
    const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = fs::temp_directory_path() / ("genesis-settings-" + std::to_string(id));
    REQUIRE(fs::create_directory(dir));
    struct Cleanup {
        fs::path dir;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(dir, error);
        }
    } cleanup{dir};

    const auto path = dir / settingsPath("мой рельеф");
    const auto original = editedSettings();
    Settings loaded;
    REQUIRE(loadSettingsFile(path, loaded));
    REQUIRE_FALSE(saveSettingsFile(path, {}));
    REQUIRE_FALSE(saveSettingsFile(path, original));
    auto invalid = original;
    invalid.generation.spec.width = -1;
    REQUIRE(saveSettingsFile(path, invalid));
    REQUIRE_FALSE(loadSettingsFile(path, loaded));
    checkSettings(loaded, original);

    WorldGenerator before, after;
    REQUIRE_FALSE(before.generate(original.generation));
    REQUIRE_FALSE(after.generate(loaded.generation));
    CHECK(before.world().terrain.elevation == after.world().terrain.elevation);
    CHECK(before.world().terrain.samples == after.world().terrain.samples);
    CHECK(before.world().water.level() == after.world().water.level());
    for (int32_t cell = 0; cell < before.world().size.area(); ++cell) {
        REQUIRE(before.world().water.at(cell) == after.world().water.at(cell));
    }

    std::ofstream(path) << "GENESIS_SETTINGS 1\nseed 5\n";
    REQUIRE(loadSettingsFile(path, loaded));
    checkSettings(loaded, original);
}

} // namespace genesis
