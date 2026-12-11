#pragma once

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace RM {

struct MapClick {
    std::optional<std::uint32_t> is_send_all;
    std::optional<std::string> robot_id;
    std::optional<std::uint32_t> mode;
    std::optional<std::uint32_t> enemy_id;
    std::optional<std::uint32_t> ascii;
    std::optional<std::uint32_t> type;
    std::optional<float> map_x;
    std::optional<float> map_y;
};

struct PerformanceSelection {
    std::optional<std::uint32_t> shooter;
    std::optional<std::uint32_t> chassis;
    std::optional<std::uint32_t> sentry_control;
};

inline bool isValidMapClickCmd(const MapClick &command) {
    if (!command.is_send_all || *command.is_send_all > 2 ||
        !command.mode || *command.mode < 1 || *command.mode > 2 ||
        !command.type || *command.type < 1 || *command.type > 4 ||
        (command.robot_id && command.robot_id->size() > 7) ||
        (command.map_x && !std::isfinite(*command.map_x)) ||
        (command.map_y && !std::isfinite(*command.map_y)))
        return false;

    const auto ascii = command.ascii.value_or(0);
    if (*command.type != 4)
        return ascii == 0;
    return (ascii >= 'C' && ascii <= 'L') || ascii == 'N' || ascii == 'O' ||
           (ascii >= 'Q' && ascii <= 'Z');
}

} // namespace RM
