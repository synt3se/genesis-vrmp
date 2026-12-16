#pragma once

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace genesis {

using EventId = int32_t;
inline constexpr EventId kNoEvent = -1;

enum class GroundRule : uint8_t {
    None, Cliff, Massif, Swamp, Beach, Desert, Forest, Hills, Grassland
};

struct ReliefFormed {
    uint64_t seed = 0;
};

struct WaterClassified {
    double limit = 0.0;
    std::optional<float> level;
};

struct AtmosphereCalculated {
    int32_t wind = 0;
    int32_t biomeScale = 0;
};

struct LandAssessed {};

// Пологая вершина и отвесная скала получают один тайл по разным причинам.
struct GroundChosen {
    int32_t cell = -1;
    GroundRule rule = GroundRule::None;
    float elevation = 0.0f;
    float uplift = 0.0f;
};

struct SnowFormed {
    int32_t cell = -1;
    float temperature = 0.0f;
    float precipitation = 0.0f;
    float threshold = 0.0f;  // Верхняя граница температуры для снега, в градусах Цельсия.
    float requiredPrecipitation = 0.0f;
};

using EventData = std::variant<ReliefFormed, WaterClassified, AtmosphereCalculated,
                               LandAssessed, GroundChosen, SnowFormed>;

struct Event {
    EventData data;
    std::vector<EventId> because;
};

class CausalLog {
public:
    CausalLog() = default;
    explicit CausalLog(int32_t cells);

    EventId append(EventData data, std::initializer_list<EventId> because = {});

    [[nodiscard]] std::span<const Event> events() const { return events_; }
    [[nodiscard]] EventId groundEventAt(int32_t cell) const { return cells_[cell].ground; }
    [[nodiscard]] EventId snowEventAt(int32_t cell) const { return cells_[cell].snow; }
    [[nodiscard]] GroundRule groundRuleAt(int32_t cell) const;

private:
    // Индекс не дублирует решения и остаётся действительным при росте вектора событий.
    struct CellEvents {
        EventId ground = kNoEvent;
        EventId snow = kNoEvent;
    };

    std::vector<Event> events_;
    std::vector<CellEvents> cells_;
};

} // namespace genesis
