#pragma once

#include <vector>

namespace genesis {

    struct VisualMap;

    // Координаты в клетках, угол настила в градусах по часовой стрелке от оси X.
    struct RoadCrossing {
        float x = 0;
        float y = 0;
        double angle = 0;
        std::vector<int> roads;

        bool onRoad(int roadNumber) const;
    };

    std::vector<RoadCrossing> findRoadCrossings(const VisualMap& map);

} // namespace genesis
