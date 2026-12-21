#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "doctest.h"
#include "settings_file.hpp"

namespace genesis {
namespace {

Settings editedSettings() {
    Settings settings;
    settings.generation.seed = std::numeric_limits<uint64_t>::max();
    settings.generation.spec = {.width = 73, .height = 129, .terrain = {1702.125f, 915.f, 333.f, -.12345678f}};
    settings.generation.spec.populationDensity = 2.375f;
    settings.generation.spec.terrain.temperatureScale = 3048.125f;
    settings.generation.spec.terrain.humidityScale = 932.8125f;
    settings.generation.spec.terrain.baseTemperature = -7.625f;
    settings.generation.spec.terrain.seasonalOffset = 12.375f;
    auto& splines = settings.generation.spec.terrain.splines;
    splines.continentalness[splines.coastIndex] = -.11f;
    splines.erosion[2] = .123f;
    splines.peaksValleys[1] = -.6f;
    splines.setHeight(splines.coastIndex, 0, 0, .28f);
    splines.setHeight(6, 1, 3, .74123454f);
    settings.display = {.layer = MapLayer::PeaksValleys, .style = {47.25f, .45678912f},
                        .threeD = true, .mode2D = MapMode::Humidity, .climateOpacity = .375f,
                        .resources = false, .flowArrows = true, .settlements = false};
    return settings;
}

void checkSettings(const Settings& actual, const Settings& expected) {
    CHECK(actual.generation.seed == expected.generation.seed);
    CHECK(actual.generation.spec.width == expected.generation.spec.width);
    CHECK(actual.generation.spec.height == expected.generation.spec.height);
    CHECK(actual.generation.spec.populationDensity == expected.generation.spec.populationDensity);
    CHECK(actual.generation.spec.terrain == expected.generation.spec.terrain);
    CHECK(actual.display.layer == expected.display.layer);
    CHECK(actual.display.style == expected.display.style);
    CHECK(actual.display.threeD == expected.display.threeD);
    CHECK(actual.display.wireframe == expected.display.wireframe);
    CHECK(actual.display.mode2D == expected.display.mode2D);
    CHECK(actual.display.climateOpacity == expected.display.climateOpacity);
    CHECK(actual.display.resources == expected.display.resources);
    CHECK(actual.display.flowArrows == expected.display.flowArrows);
    CHECK(actual.display.settlements == expected.display.settlements);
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

TEST_CASE("Версия 9 сохраняет плотность населения, климат и настройки 2D при просмотре в 3D") {
    auto settings = editedSettings();
    for (auto [mode, name] : {std::pair{MapMode::Normal, "normal"},
                              std::pair{MapMode::Temperature, "temperature"},
                              std::pair{MapMode::Humidity, "humidity"}}) {
        settings.display.mode2D = mode;
        std::stringstream saved;
        REQUIRE_FALSE(writeSettings(saved, settings));
        CHECK(saved.view().starts_with("GENESIS_SETTINGS 9\n"));
        CHECK(saved.view().find("height 129\npopulationDensity 2.375\ncontinentalnessScale ") != std::string_view::npos);
        CHECK(saved.view().find("wireframe 0\nresources 0\nflowArrows 1\nsettlements 0\n") != std::string_view::npos);
        CHECK(saved.view().find("temperatureScale 3048.125\nhumidityScale 932.8125\n"
                                "baseTemperature -7.625\nseasonalOffset 12.375\n") != std::string_view::npos);
        const auto modeFields = std::string("mode2D ") + name + "\nclimateOpacity 0.375\nthreeD 1\n";
        CHECK(saved.view().find(modeFields) != std::string_view::npos);
        Settings loaded;
        REQUIRE_FALSE(readSettings(saved, loaded));
        checkSettings(loaded, settings);
    }
}

TEST_CASE("Сохраняются обе границы плотности от 0 до 4 деревень на район") {
    for (float density : {0.f, 4.f}) {
        Settings settings;
        settings.generation.spec.populationDensity = density;
        std::stringstream saved;
        REQUIRE_FALSE(writeSettings(saved, settings));
        Settings loaded;
        REQUIRE_FALSE(readSettings(saved, loaded));
        CHECK(loaded.generation.spec.populationDensity == density);
    }
}

TEST_CASE("Базовая температура и сезонная поправка сохраняются на обеих границах диапазонов") {
    for (auto [temperature, offset] : {std::pair{-20.f, -50.f}, std::pair{40.f, 50.f}}) {
        Settings settings;
        settings.generation.spec.terrain.baseTemperature = temperature;
        settings.generation.spec.terrain.seasonalOffset = offset;
        std::stringstream saved;
        REQUIRE_FALSE(writeSettings(saved, settings));
        Settings loaded;
        REQUIRE_FALSE(readSettings(saved, loaded));
        CHECK(loaded.generation.spec.terrain.baseTemperature == temperature);
        CHECK(loaded.generation.spec.terrain.seasonalOffset == offset);
    }
}

TEST_CASE("Непрозрачность климатического слоя принимает оба граничных значения") {
    for (float opacity : {0.f, 1.f}) {
        Settings settings;
        settings.display.climateOpacity = opacity;
        std::stringstream saved;
        REQUIRE_FALSE(writeSettings(saved, settings));
        Settings loaded;
        REQUIRE_FALSE(readSettings(saved, loaded));
        CHECK(loaded.display.climateOpacity == opacity);
    }
}

TEST_CASE("Старые версии сохраняют рельеф и получают начальные значения отсутствующих полей") {
    int version = 0;
    SUBCASE("Версия 1 без климата") { version = 1; }
    SUBCASE("Версия 2 без непрозрачности") { version = 2; }
    SUBCASE("Версия 3 без видимости ресурсов") { version = 3; }
    SUBCASE("Версия 4 без стрелок течения") { version = 4; }
    SUBCASE("Версия 5 без базовой температуры") { version = 5; }
    SUBCASE("Версия 6 без сезонной поправки") { version = 6; }
    SUBCASE("Версия 7 без поселений") { version = 7; }
    SUBCASE("Версия 8 без плотности населения") { version = 8; }
    std::stringstream legacy;
    legacy << "GENESIS_SETTINGS " << version << "\nseed 71\nwidth 96\nheight 120\n"
              "continentalnessScale 1536\nerosionScale 1152\npeaksValleysScale 512\n";
    if (version >= 2) { legacy << "temperatureScale 3100\nhumidityScale 1024\n"; }
    if (version >= 6) { legacy << "baseTemperature -4.5\n"; }
    if (version >= 7) { legacy << "seasonalOffset 0\n"; }
    legacy << "erosionBias 0.1\n"
              "continentalness -1 -0.6 -0.34 -0.18 0.08 0.4 0.75 1\n"
              "erosion -1 -0.3 0.05 0.42 1\npeaksValleys -1 -0.4 -0.08 0.32 1\nheights\n";
    for (const char* h : {"0.01", "0.07", "0.21", "0.3", "0.33", "0.45", "0.71", "0.95"}) {
        for (int i = 0; i < 25; ++i) { legacy << h << ' '; }
    }
    legacy << "\nlayer elevation\n";
    if (version >= 2) { legacy << "mode2D temperature\n"; }
    if (version >= 3) { legacy << "climateOpacity 0.25\n"; }
    legacy << "threeD 0\nwireframe 1\n";
    if (version >= 4) { legacy << "resources 0\n"; }
    if (version >= 5) { legacy << "flowArrows 1\n"; }
    if (version >= 8) { legacy << "settlements 0\n"; }
    legacy << "reliefExaggeration 24\nambient 0.5\nend\n";
    auto loaded = editedSettings();
    REQUIRE_FALSE(readSettings(legacy, loaded));
    const auto& terrain = loaded.generation.spec.terrain;
    CHECK(loaded.generation.seed == 71);
    CHECK(loaded.generation.spec.populationDensity == .75f);
    CHECK(terrain.continentalnessScale == 1536.f);
    CHECK(terrain.splines.coastContinentalness() == -.18f);
    CHECK(terrain.splines.heights[6][1][3] == .71f);
    CHECK(loaded.display.layer == MapLayer::Elevation);
    CHECK(terrain.temperatureScale == (version == 1 ? 2048.f : 3100.f));
    CHECK(terrain.humidityScale == (version == 1 ? 1280.f : 1024.f));
    CHECK(terrain.baseTemperature == (version >= 6 ? -4.5f : 14.f));
    CHECK(terrain.seasonalOffset == 0.f);
    CHECK(loaded.display.mode2D == (version == 1 ? MapMode::Normal : MapMode::Temperature));
    CHECK(loaded.display.climateOpacity == (version >= 3 ? .25f : .55f));
    CHECK(loaded.display.resources == (version < 4));
    CHECK(loaded.display.flowArrows == (version >= 5));
    CHECK(loaded.display.settlements == (version < 8));

    auto missingFields = legacy.str();
    missingFields.replace(0, missingFields.find('\n'), "GENESIS_SETTINGS " + std::to_string(version + 1));
    std::istringstream malformed{missingFields};
    REQUIRE(readSettings(malformed, loaded));

    std::stringstream upgraded;
    REQUIRE_FALSE(writeSettings(upgraded, loaded));
    CHECK(upgraded.view().starts_with("GENESIS_SETTINGS 9\n"));
    CHECK(upgraded.view().find("populationDensity 0.75\n") != std::string_view::npos);
    CHECK(upgraded.view().find("seasonalOffset 0\n") != std::string_view::npos);
    Settings restored;
    REQUIRE_FALSE(readSettings(upgraded, restored));
    checkSettings(restored, loaded);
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
    invalidValue("GENESIS_SETTINGS ", "1");
    invalidValue("GENESIS_SETTINGS ", "2");
    invalidValue("GENESIS_SETTINGS ", "3");
    invalidValue("GENESIS_SETTINGS ", "4");
    invalidValue("GENESIS_SETTINGS ", "5");
    invalidValue("GENESIS_SETTINGS ", "6");
    invalidValue("GENESIS_SETTINGS ", "7");
    invalidValue("GENESIS_SETTINGS ", "8");
    invalidValue("seed ", "-1");
    invalidValue("seed ", "18446744073709551616");
    invalidValue("width ", "32px");
    invalidValue("height ", "257");
    invalidValue("populationDensity ", "-0.01");
    invalidValue("populationDensity ", "4.01");
    invalidValue("populationDensity ", "nan");
    invalidValue("populationDensity ", "inf");
    invalidValue("populationDensity ", "0.75%");
    invalidValue("erosionBias ", "nan");
    invalidValue("temperatureScale ", "511");
    invalidValue("humidityScale ", "4097");
    invalidValue("humidityScale ", "nan");
    invalidValue("baseTemperature ", "-20.01");
    invalidValue("baseTemperature ", "40.01");
    invalidValue("baseTemperature ", "nan");
    invalidValue("baseTemperature ", "14°C");
    invalidValue("seasonalOffset ", "-50.01");
    invalidValue("seasonalOffset ", "50.01");
    invalidValue("seasonalOffset ", "nan");
    invalidValue("seasonalOffset ", "10°C");
    invalidValue("erosion -1 ", "-1");
    invalidValue("heights\n", "0.1"); // Разные высоты дна в одном узле C.
    invalidValue("layer ", "unknown");
    invalidValue("mode2D ", "unknown");
    invalidValue("climateOpacity ", "-0.01");
    invalidValue("climateOpacity ", "1.01");
    invalidValue("climateOpacity ", "nan");
    invalidValue("climateOpacity ", "55%");
    invalidValue("threeD ", "2");
    invalidValue("resources ", "2");
    invalidValue("flowArrows ", "2");
    invalidValue("settlements ", "2");
    invalidValue("reliefExaggeration ", "81");
    invalidValue("ambient ", "-0.1");
}

TEST_CASE("Запись сообщает об ошибке в настройках или в потоке") {
    std::ostringstream output;
    Settings settings;
    settings.generation.spec.terrain.splines.heights[6][1][3] = 0.f;
    CHECK(writeSettings(output, settings));
    settings = {};
    settings.display.mode2D = static_cast<MapMode>(99);
    CHECK(writeSettings(output, settings));
    settings = {};
    settings.display.climateOpacity = std::numeric_limits<float>::quiet_NaN();
    CHECK(writeSettings(output, settings));
    settings = {};
    settings.generation.spec.terrain.temperatureScale = std::numeric_limits<float>::infinity();
    CHECK(writeSettings(output, settings));
    settings = {};
    settings.generation.spec.terrain.baseTemperature = std::numeric_limits<float>::infinity();
    CHECK(writeSettings(output, settings));
    settings = {};
    settings.generation.spec.terrain.seasonalOffset = std::numeric_limits<float>::infinity();
    CHECK(writeSettings(output, settings));
    settings = {};
    settings.generation.spec.populationDensity = std::numeric_limits<float>::quiet_NaN();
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
    CHECK(before.world().settlements == after.world().settlements);
    CHECK(before.world().roads == after.world().roads);
    for (int32_t cell = 0; cell < before.world().size.area(); ++cell) {
        REQUIRE(before.world().water.at(cell) == after.world().water.at(cell));
        REQUIRE(before.world().climateAt(cell) == after.world().climateAt(cell));
        REQUIRE(before.world().biomeAt(cell) == after.world().biomeAt(cell));
        REQUIRE(before.world().phenomenaAt(cell) == after.world().phenomenaAt(cell));
    }

    std::ofstream(path) << "GENESIS_SETTINGS 1\nseed 5\n";
    REQUIRE(loadSettingsFile(path, loaded));
    checkSettings(loaded, original);
}

} // namespace genesis
